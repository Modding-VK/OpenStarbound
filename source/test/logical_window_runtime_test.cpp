#include "StarLogicalSectorRuntime.hpp"
#include "StarLogicalSectorPerformanceBudget.hpp"
#include "StarLogicalWindow.hpp"
#include "StarThread.hpp"

#include "gtest/gtest.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <stdexcept>
#include <thread>

using namespace Star;

TEST(LogicalWindowRuntimeTest, ClampsWindowSizeAndKeepsPreviewOffByDefault) {
  EXPECT_EQ(clampLogicalWindowSize(0), 2u);
  EXPECT_EQ(clampLogicalWindowSize(2), 2u);
  EXPECT_EQ(clampLogicalWindowSize(8), 8u);
  EXPECT_EQ(clampLogicalWindowSize(9), 8u);
  EXPECT_FALSE(logicalWindowPreviewEnabled(false));
  EXPECT_TRUE(logicalWindowPreviewEnabled(true));
  EXPECT_EQ(logicalWindowGenerationHaloRadius(), 2u);
}

TEST(LogicalWindowRuntimeTest, BuildsCenteredWindowAndPhysicalRegion) {
  WorldRegionPartition partition(WorldGeometry(64 * 12, 64 * 12));
  auto regions = logicalWindowRegions(partition, Vec2I(64 * 4, 64 * 4), 2);
  EXPECT_EQ(regions.size(), 4u);
  auto withHalo = logicalWindowRegionsWithHalo(partition, Vec2I(64 * 4, 64 * 4), 2);
  EXPECT_GT(withHalo.size(), regions.size());
  auto physical = physicalSectorsForLogicalRegion(partition, Vec2U(2, 2));
  EXPECT_EQ(physical.size(), 4u);
}

TEST(LogicalWindowRuntimeTest, GenerationHaloCoversThreePhysicalSectors) {
  EXPECT_EQ(logicalWindowGenerationHaloRadius(), 2u);
  WorldRegionPartition partition(WorldGeometry(64 * 40, 64 * 40));
  // Window region outer sector, then the three physical sectors the Complete
  // chain needs. Those three sectors occupy two logical regions.
  auto window = logicalWindowRegions(partition, Vec2I(64 * 20, 64 * 20), 2);
  unsigned maxRegionX = 0;
  for (auto const& region : window)
    maxRegionX = std::max(maxRegionX, region.x());
  auto halo = logicalWindowRegionsWithHalo(partition, Vec2I(64 * 20, 64 * 20), 2);
  bool hasFirst = false;
  bool hasSecond = false;
  for (auto const& region : halo) {
    if (region.x() == maxRegionX + 1)
      hasFirst = true;
    if (region.x() == maxRegionX + 2)
      hasSecond = true;
  }
  EXPECT_TRUE(hasFirst);
  EXPECT_TRUE(hasSecond);
}

TEST(LogicalWindowRuntimeTest, WindowSizeEightPublishesSixtyFourRegions) {
  WorldRegionPartition partition(WorldGeometry(64 * 40, 64 * 40));
  auto regions = logicalWindowRegions(partition, Vec2I(64 * 20, 64 * 20), 8);
  EXPECT_EQ(regions.size(), 64u);
}

TEST(LogicalWindowRuntimeTest, WrapsHorizontalWindow) {
  WorldRegionPartition partition(WorldGeometry(64 * 4, 64 * 4));
  // Tile y=64 is logical region y=1. N=3 shifts one region left, so x=0 wraps
  // to the last logical column.
  auto regions = logicalWindowRegions(partition, Vec2I(0, 64), 3);
  std::set<std::pair<unsigned, unsigned>> seen;
  for (auto const& region : regions)
    seen.insert({region.x(), region.y()});
  EXPECT_TRUE(seen.count({0, 1}));
  EXPECT_TRUE(seen.count({3, 1}));
  EXPECT_FALSE(regions.empty());
}

namespace {

class FakeLogicalHost : public LogicalSectorHost {
public:
  List<Vec2U> physicalSectors(Vec2U const& region) override {
    List<Vec2U> sectors;
    sectors.append(Vec2U(region.x() * 2, region.y() * 2));
    return sectors;
  }
  List<Vec2U> adjacentPhysicalSectors(Vec2U const& sector) override {
    List<Vec2U> adjacent;
    adjacent.append(sector);
    return adjacent;
  }
  bool advancePhysicalSector(Vec2U const& sector) override {
    uint8_t before = 0;
    {
      std::lock_guard<std::mutex> lock(mutex);
      before = generation[{sector.x(), sector.y()}];
    }
    unsigned active = inFlight.fetch_add(1) + 1;
    unsigned observed = maxInFlight.load();
    while (active > observed && !maxInFlight.compare_exchange_weak(observed, active)) {
    }
    bool later = before >= 1;
    if (later) {
      unsigned laterActive = laterStageInFlight.fetch_add(1) + 1;
      unsigned laterObserved = maxLaterStageInFlight.load();
      while (laterActive > laterObserved && !maxLaterStageInFlight.compare_exchange_weak(laterObserved, laterActive)) {
      }
    }
    if (overlapDelayMs > 0)
      std::this_thread::sleep_for(std::chrono::milliseconds(overlapDelayMs));
    uint8_t level = 0;
    {
      std::lock_guard<std::mutex> lock(mutex);
      advanced.insert({sector.x(), sector.y()});
      auto& stored = generation[{sector.x(), sector.y()}];
      if (stored < 4)
        ++stored;
      loaded.insert({sector.x(), sector.y()});
      level = stored;
    }
    if (later)
      laterStageInFlight.fetch_sub(1);
    inFlight.fetch_sub(1);
    return level >= 4;
  }
  LogicalSectorFact captureFact(Vec2U const& sector) override {
    LogicalSectorFact fact;
    fact.sector = sector;
    std::lock_guard<std::mutex> lock(mutex);
    fact.generationLevel = generation[{sector.x(), sector.y()}];
    fact.loadLevel = fact.generationLevel ? 2 : 0;
    return fact;
  }
  void renewPhysicalSector(Vec2U const& sector) override {
    std::lock_guard<std::mutex> lock(mutex);
    renewed.insert({sector.x(), sector.y()});
  }
  void servicePhysicalSectorLifetime(Vec2U const& sector, float) override {
    std::lock_guard<std::mutex> lock(mutex);
    loaded.erase({sector.x(), sector.y()});
  }
  bool physicalSectorLoaded(Vec2U const& sector) override {
    std::lock_guard<std::mutex> lock(mutex);
    return loaded.count({sector.x(), sector.y()}) != 0;
  }
  Maybe<Vec2U> logicalRegionForPhysicalSector(Vec2U const& sector) override {
    return Vec2U(sector.x() / 2, sector.y() / 2);
  }

  std::map<std::pair<unsigned, unsigned>, uint8_t> generation;
  std::set<std::pair<unsigned, unsigned>> advanced;
  std::set<std::pair<unsigned, unsigned>> renewed;
  std::set<std::pair<unsigned, unsigned>> loaded;
  std::atomic<unsigned> inFlight{0};
  std::atomic<unsigned> maxInFlight{0};
  std::atomic<unsigned> laterStageInFlight{0};
  std::atomic<unsigned> maxLaterStageInFlight{0};
  unsigned overlapDelayMs = 0;
  std::mutex mutex;
};

class NeighborLogicalHost : public FakeLogicalHost {
public:
  List<Vec2U> adjacentPhysicalSectors(Vec2U const& sector) override {
    List<Vec2U> adjacent;
    adjacent.append(sector);
    adjacent.append(Vec2U(sector.x() + 1, sector.y()));
    return adjacent;
  }
};

class ThrowingLogicalHost : public FakeLogicalHost {
public:
  bool advancePhysicalSector(Vec2U const& sector) override {
    if (throwing.load()) {
      thrown.fetch_add(1);
      throw std::runtime_error("generation failed");
    }
    return FakeLogicalHost::advancePhysicalSector(sector);
  }

  std::atomic<bool> throwing{true};
  std::atomic<unsigned> thrown{0};
};

// Holds the first drain pass after its last sector is unloaded, before the
// thread decides to leave.
class DrainGateLogicalHost : public FakeLogicalHost {
public:
  void servicePhysicalSectorLifetime(Vec2U const& sector, float dt) override {
    FakeLogicalHost::servicePhysicalSectorLifetime(sector, dt);
    if (!drainReached.exchange(true))
      released.get_future().wait();
  }

  std::atomic<bool> drainReached{false};
  std::promise<void> released;
};

template <typename Condition>
bool waitUntil(Condition condition, std::chrono::seconds limit = std::chrono::seconds(5)) {
  auto deadline = std::chrono::steady_clock::now() + limit;
  while (!condition()) {
    if (std::chrono::steady_clock::now() >= deadline)
      return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return true;
}

}

TEST(LogicalWindowRuntimeTest, RegionPassAdvancesOwnedPhysicalSector) {
  FakeLogicalHost host;
  LogicalSectorRuntime runtime(host);
  runtime.runRegionPass(Vec2U(1, 1));
  EXPECT_TRUE(host.advanced.count({2, 2}));
  EXPECT_TRUE(runtime.fact(Vec2U(2, 2)).present);
  runtime.stop();
}

TEST(LogicalWindowRuntimeTest, RuntimeIsDestroyedBeforeTheHost) {
  std::atomic<bool> alive{true};
  std::atomic<bool> calledAfterDeath{false};
  std::atomic<int> advances{0};

  struct OrderHost : FakeLogicalHost {
    std::atomic<bool>* alive = nullptr;
    std::atomic<bool>* calledAfterDeath = nullptr;
    std::atomic<int>* advances = nullptr;

    ~OrderHost() override {
      alive->store(false);
    }

    bool advancePhysicalSector(Vec2U const& sector) override {
      if (!alive->load())
        calledAfterDeath->store(true);
      ++*advances;
      return FakeLogicalHost::advancePhysicalSector(sector);
    }
  };

  std::unique_ptr<LogicalSectorHost> host = std::make_unique<OrderHost>();
  auto* order = static_cast<OrderHost*>(host.get());
  order->alive = &alive;
  order->calledAfterDeath = &calledAfterDeath;
  order->advances = &advances;
  std::unique_ptr<LogicalSectorRuntime> runtime = std::make_unique<LogicalSectorRuntime>(*host);
  runtime->publishLogicalRegions({Vec2U(1, 1)}, 1);
  ASSERT_TRUE(waitUntil([&] { return advances.load() > 0; }));

  // Same order stopLogicalWindowThreads uses: the runtime joins its threads
  // while the host is still alive, and only then is the host destroyed.
  destroyLogicalSectorRuntimeBeforeHost(runtime, host);
  EXPECT_FALSE(runtime);
  EXPECT_FALSE(host);
  EXPECT_FALSE(calledAfterDeath.load());
}

namespace {

class ModeLogicalHost : public FakeLogicalHost {
public:
  String mode = "legacy";
  String performanceMode() override {
    return mode;
  }
};

}

TEST(LogicalWindowRuntimeTest, RegionPassDeadlineMatchesBudgetForEachMode) {
  ModeLogicalHost host;
  LogicalSectorRuntime runtime(host);
  unsigned const cores = Thread::numberOfProcessors();
  for (auto const* mode : {"legacy", "adaptive", "aggressive", "dynamic"}) {
    host.mode = mode;
    runtime.runRegionPass(Vec2U(1, 1));
    auto const budget = logicalSectorPerformanceBudget(mode, cores);
    EXPECT_EQ(runtime.lastRegionPassDeadlineMilliseconds(), budget.regionPassDeadlineMilliseconds) << mode;
  }
  runtime.stop();
}

TEST(LogicalWindowRuntimeTest, DefaultRegionPassKeepsTheLegacyDeadline) {
  FakeLogicalHost host;
  LogicalSectorRuntime runtime(host);
  runtime.runRegionPass(Vec2U(1, 1));
  EXPECT_EQ(runtime.lastRegionPassDeadlineMilliseconds(),
      logicalSectorPerformanceBudget("legacy", Thread::numberOfProcessors()).regionPassDeadlineMilliseconds);
  EXPECT_EQ(runtime.lastRegionPassDeadlineMilliseconds(), 4u);
  runtime.stop();
}

TEST(LogicalWindowRuntimeTest, LiveModeChangeUpdatesTheNextPassDeadline) {
  ModeLogicalHost host;
  LogicalSectorRuntime runtime(host);
  host.mode = "legacy";
  runtime.runRegionPass(Vec2U(1, 1));
  EXPECT_EQ(runtime.lastRegionPassDeadlineMilliseconds(), 4u);

  host.mode = "aggressive";
  runtime.runRegionPass(Vec2U(1, 1));
  EXPECT_EQ(runtime.lastRegionPassDeadlineMilliseconds(),
      logicalSectorPerformanceBudget("aggressive", Thread::numberOfProcessors()).regionPassDeadlineMilliseconds);
  EXPECT_EQ(runtime.lastRegionPassDeadlineMilliseconds(), 12u);
  runtime.stop();
}

TEST(LogicalWindowRuntimeTest, PublishedRegionsShareWorkersUpToTheAdvanceCeiling) {
  FakeLogicalHost host;
  LogicalSectorRuntime runtime(host);
  unsigned const cores = std::max(1u, Thread::numberOfProcessors());
  List<Vec2U> regions;
  for (unsigned i = 0; i < cores + 3; ++i)
    regions.append(Vec2U(i, 1));
  runtime.publishLogicalRegions(regions, 1);
  size_t const ceiling = logicalSectorPerformanceBudget("legacy", cores).regionAdvanceCeiling;
  ASSERT_TRUE(waitUntil([&] { return runtime.threadCount() > 0; }));
  EXPECT_LE(runtime.threadCount(), ceiling);
  EXPECT_LT(runtime.threadCount(), regions.size());
  ASSERT_TRUE(waitUntil([&] {
    for (auto const& region : regions) {
      if (!host.physicalSectorLoaded(Vec2U(region.x() * 2, region.y() * 2)))
        return false;
    }
    return true;
  }));
  runtime.stop();
}

TEST(LogicalWindowRuntimeTest, PublishedRegionStartsItsOwnThread) {
  FakeLogicalHost host;
  LogicalSectorRuntime runtime(host);
  List<Vec2U> regions;
  regions.append(Vec2U(1, 1));
  runtime.publishLogicalRegions(regions, 1);
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (!runtime.fact(Vec2U(2, 2)).present && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  EXPECT_EQ(runtime.threadCount(), 1u);
  EXPECT_TRUE(host.advanced.count({2, 2}));
  runtime.stop();
}

TEST(LogicalWindowRuntimeTest, MissingNeighborFactBlocksLaterGeneration) {
  NeighborLogicalHost host;
  LogicalSectorRuntime runtime(host);
  runtime.runRegionPass(Vec2U(1, 1));
  uint8_t firstLevel = host.generation[{2, 2}];
  EXPECT_EQ(firstLevel, 1);
  runtime.runRegionPass(Vec2U(1, 1));
  uint8_t secondLevel = host.generation[{2, 2}];
  // Neighbor (3, 2) belongs to the published region (1, 1) and has no fact
  // yet, so the later stage still waits.
  EXPECT_EQ(secondLevel, 1);
  runtime.stop();
}

namespace {

class BorderLogicalHost : public FakeLogicalHost {
public:
  List<Vec2U> physicalSectors(Vec2U const& region) override {
    List<Vec2U> sectors;
    unsigned x0 = region.x() * 2;
    unsigned y0 = region.y() * 2;
    sectors.append(Vec2U(x0, y0));
    sectors.append(Vec2U(x0 + 1, y0));
    sectors.append(Vec2U(x0, y0 + 1));
    sectors.append(Vec2U(x0 + 1, y0 + 1));
    return sectors;
  }
  List<Vec2U> adjacentPhysicalSectors(Vec2U const& sector) override {
    List<Vec2U> adjacent;
    for (int dy = -1; dy <= 1; ++dy) {
      for (int dx = -1; dx <= 1; ++dx) {
        int x = static_cast<int>(sector.x()) + dx;
        int y = static_cast<int>(sector.y()) + dy;
        if (x < 0 || y < 0)
          continue;
        adjacent.append(Vec2U(static_cast<unsigned>(x), static_cast<unsigned>(y)));
      }
    }
    return adjacent;
  }
  bool advancePhysicalSector(Vec2U const& sector) override {
    {
      std::lock_guard<std::mutex> lock(mutex);
      if (holdRegion && sector.x() / 2 == holdRegion->x() && sector.y() / 2 == holdRegion->y())
        return false;
    }
    return FakeLogicalHost::advancePhysicalSector(sector);
  }

  Maybe<Vec2U> holdRegion;
};

uint8_t generationOf(BorderLogicalHost& host, unsigned x, unsigned y) {
  std::lock_guard<std::mutex> lock(host.mutex);
  return host.generation[{x, y}];
}

}

TEST(LogicalWindowRuntimeTest, EdgeAdvancesWhenNeighborRegionIsUnpublished) {
  BorderLogicalHost host;
  LogicalSectorRuntime runtime(host);
  // Region (1, 1) owns physical sectors 2..3. Sector (4, 2) is region (2, 1),
  // which is outside the published set and must not stall the edge.
  for (int pass = 0; pass < 64; ++pass)
    runtime.runRegionPass(Vec2U(1, 1));
  EXPECT_EQ(generationOf(host, 3, 2), 4);
  EXPECT_EQ(generationOf(host, 2, 2), 4);
  {
    std::lock_guard<std::mutex> lock(host.mutex);
    EXPECT_EQ(host.advanced.count({4, 2}), 0u);
    EXPECT_EQ(host.advanced.count({4, 3}), 0u);
    uint8_t unpublishedLevel = host.generation[{4, 2}];
    EXPECT_EQ(unpublishedLevel, 0);
  }
  runtime.stop();
}

TEST(LogicalWindowRuntimeTest, PublishedDelayedNeighborStillBlocksEdge) {
  BorderLogicalHost host;
  host.holdRegion = Vec2U(2, 1);
  LogicalSectorRuntime runtime(host);
  List<Vec2U> regions;
  regions.append(Vec2U(1, 1));
  regions.append(Vec2U(2, 1));
  runtime.publishLogicalRegions(regions, 1);
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (generationOf(host, 3, 2) < 1 && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  EXPECT_EQ(generationOf(host, 3, 2), 1);
  std::this_thread::sleep_for(std::chrono::milliseconds(40));
  EXPECT_EQ(generationOf(host, 3, 2), 1);
  EXPECT_EQ(generationOf(host, 4, 2), 0);

  {
    std::lock_guard<std::mutex> lock(host.mutex);
    host.holdRegion.reset();
  }
  deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (generationOf(host, 3, 2) < 4 && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  EXPECT_EQ(generationOf(host, 3, 2), 4);
  EXPECT_GE(generationOf(host, 4, 2), 1);
  runtime.stop();
}

TEST(LogicalWindowRuntimeTest, TwoSectorThreadsGenerateAtTheSameTime) {
  ModeLogicalHost host;
  host.mode = "adaptive";
  host.overlapDelayMs = 40;
  LogicalSectorRuntime runtime(host);
  List<Vec2U> regions;
  regions.append(Vec2U(1, 1));
  regions.append(Vec2U(3, 3));
  runtime.publishLogicalRegions(regions, 1);
  auto const ceiling = logicalSectorPerformanceBudget("adaptive", Thread::numberOfProcessors()).regionAdvanceCeiling;
  unsigned const want = std::min<unsigned>(2u, static_cast<unsigned>(ceiling));
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (host.maxInFlight.load() < want && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  EXPECT_GE(host.maxInFlight.load(), want);
  EXPECT_LE(host.maxInFlight.load(), ceiling);
  runtime.stop();
}

TEST(LogicalWindowRuntimeTest, TwoSectorThreadsAdvancePastBaseTilesAtTheSameTime) {
  ModeLogicalHost host;
  host.mode = "adaptive";
  host.overlapDelayMs = 40;
  LogicalSectorRuntime runtime(host);
  List<Vec2U> regions;
  regions.append(Vec2U(1, 1));
  regions.append(Vec2U(3, 3));
  runtime.publishLogicalRegions(regions, 1);
  auto const ceiling = logicalSectorPerformanceBudget("adaptive", Thread::numberOfProcessors()).regionAdvanceCeiling;
  unsigned const wantLater = std::min<unsigned>(2u, static_cast<unsigned>(ceiling));
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (std::chrono::steady_clock::now() < deadline) {
    uint8_t left = 0;
    uint8_t right = 0;
    {
      std::lock_guard<std::mutex> lock(host.mutex);
      left = host.generation[{2, 2}];
      right = host.generation[{6, 6}];
    }
    if (left >= 1 && right >= 1 && host.maxLaterStageInFlight.load() >= wantLater)
      break;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  uint8_t leftLevel = 0;
  uint8_t rightLevel = 0;
  {
    std::lock_guard<std::mutex> lock(host.mutex);
    leftLevel = host.generation[{2, 2}];
    rightLevel = host.generation[{6, 6}];
  }
  EXPECT_GE(leftLevel, 1);
  EXPECT_GE(rightLevel, 1);
  EXPECT_GE(host.maxLaterStageInFlight.load(), wantLater);
  EXPECT_LE(host.maxInFlight.load(), ceiling);
  runtime.stop();
}

TEST(LogicalWindowRuntimeTest, StopJoinsInFlightAdvanceBeforeUnload) {
  FakeLogicalHost host;
  host.overlapDelayMs = 80;
  LogicalSectorRuntime runtime(host);
  List<Vec2U> regions;
  regions.append(Vec2U(1, 1));
  runtime.publishLogicalRegions(regions, 1);
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (host.inFlight.load() == 0 && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  EXPECT_GE(host.inFlight.load(), 1u);
  // unloadAll must not tear Lua down while this advance is still inside init.
  runtime.stop();
  EXPECT_EQ(host.inFlight.load(), 0u);
  EXPECT_EQ(runtime.threadCount(), 0u);
  unsigned advancesAfterStop = 0;
  {
    std::lock_guard<std::mutex> lock(host.mutex);
    advancesAfterStop = host.advanced.size();
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(40));
  {
    std::lock_guard<std::mutex> lock(host.mutex);
    EXPECT_EQ(host.advanced.size(), advancesAfterStop);
  }
  EXPECT_EQ(host.inFlight.load(), 0u);
}

TEST(LogicalWindowRuntimeTest, UnpublishedRegionDrainsAndStopsThread) {
  FakeLogicalHost host;
  LogicalSectorRuntime runtime(host);
  List<Vec2U> regions;
  regions.append(Vec2U(1, 1));
  runtime.publishLogicalRegions(regions, 1);
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (!host.physicalSectorLoaded(Vec2U(2, 2)) && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  runtime.resume(1.0f);
  runtime.publishLogicalRegions({}, 2);
  deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (runtime.threadCount() != 0 && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  EXPECT_EQ(runtime.threadCount(), 0u);
  runtime.stop();
}

// The region is published again while its drained thread is still on its way
// out. The replacement owns the region key from then on, so the old thread
// must not mark that key finished: the next publish would join a live thread.
TEST(LogicalWindowRuntimeTest, RepublishDuringThreadExitDoesNotJoinTheReplacement) {
  FakeLogicalHost host;
  LogicalSectorRuntime runtime(host);
  std::mutex gateMutex;
  std::condition_variable gate;
  bool firstExitReached = false;
  bool firstExitReleased = false;
  runtime.setRegionExitHook([&](Vec2U const&) {
    std::unique_lock<std::mutex> lock(gateMutex);
    if (firstExitReached)
      return;
    firstExitReached = true;
    gate.notify_all();
    gate.wait(lock, [&] { return firstExitReleased; });
  });

  List<Vec2U> regions;
  regions.append(Vec2U(1, 1));
  runtime.publishLogicalRegions(regions, 1);
  ASSERT_TRUE(waitUntil([&] { return host.physicalSectorLoaded(Vec2U(2, 2)); }));
  runtime.publishLogicalRegions({}, 2);
  {
    std::unique_lock<std::mutex> lock(gateMutex);
    ASSERT_TRUE(gate.wait_for(lock, std::chrono::seconds(5), [&] { return firstExitReached; }));
  }

  // Creates the replacement, then joins the thread held in the hook.
  auto republish = std::async(std::launch::async, [&] { runtime.publishLogicalRegions(regions, 3); });
  {
    std::lock_guard<std::mutex> lock(gateMutex);
    firstExitReleased = true;
  }
  gate.notify_all();
  republish.get();
  // The worker that drained the region is also the worker that serves the
  // republish. It can run again only after the exit hook returns.
  bool replacementRan = waitUntil([&] { return host.physicalSectorLoaded(Vec2U(2, 2)); });
  EXPECT_TRUE(replacementRan);

  auto next = std::async(std::launch::async, [&] { runtime.publishLogicalRegions(regions, 4); });
  bool returned = next.wait_for(std::chrono::seconds(5)) == std::future_status::ready;
  EXPECT_TRUE(returned) << "publish joined the live replacement thread";
  if (returned)
    EXPECT_EQ(runtime.threadCount(), 1u);
  // Also releases a publish stuck in join, so a regression fails, not hangs.
  runtime.stop();
  next.get();
  EXPECT_EQ(runtime.threadCount(), 0u);
}

// activateSector publishes once and then waits for the sector, so a publish
// that lands in the last drain pass must not be overwritten by it.
TEST(LogicalWindowRuntimeTest, RepublishDuringLastDrainPassKeepsTheRegionRunning) {
  DrainGateLogicalHost host;
  LogicalSectorRuntime runtime(host);
  List<Vec2U> regions;
  regions.append(Vec2U(1, 1));
  runtime.publishLogicalRegions(regions, 1);
  bool loaded = waitUntil([&] { return host.physicalSectorLoaded(Vec2U(2, 2)); });
  runtime.publishLogicalRegions({}, 2);
  bool draining = waitUntil([&] { return host.drainReached.load(); });
  bool unloaded = !host.physicalSectorLoaded(Vec2U(2, 2));
  runtime.publishLogicalRegions(regions, 3);
  host.released.set_value();
  ASSERT_TRUE(loaded && draining && unloaded);
  EXPECT_TRUE(waitUntil([&] { return host.physicalSectorLoaded(Vec2U(2, 2)); }))
      << "the drain discarded the publish";
  EXPECT_EQ(runtime.threadCount(), 1u);

  // The thread that stayed still drains and leaves on the next unpublish.
  runtime.publishLogicalRegions({}, 4);
  EXPECT_TRUE(waitUntil([&] { return runtime.threadCount() == 0; }));
}

TEST(LogicalWindowRuntimeTest, StopCollectsThreadsThatNeverDrained) {
  FakeLogicalHost host;
  LogicalSectorRuntime runtime(host);
  std::atomic<unsigned> drained{0};
  runtime.setRegionExitHook([&](Vec2U const&) { drained.fetch_add(1); });
  List<Vec2U> regions;
  for (unsigned x = 0; x < 8; ++x)
    regions.append(Vec2U(x, 1));
  runtime.publishLogicalRegions(regions, 1);
  EXPECT_EQ(runtime.threadCount(), 1u);
  auto stopped = std::async(std::launch::async, [&] { runtime.stop(); });
  ASSERT_EQ(stopped.wait_for(std::chrono::seconds(10)), std::future_status::ready);
  EXPECT_EQ(runtime.threadCount(), 0u);
  EXPECT_EQ(drained.load(), 0u);
}

TEST(LogicalWindowRuntimeTest, ExceptionStopsRegionThreadAndRecordsFailure) {
  ThrowingLogicalHost host;
  LogicalSectorRuntime runtime(host);
  List<Vec2U> regions;
  regions.append(Vec2U(1, 1));
  runtime.publishLogicalRegions(regions, 1);
  ASSERT_TRUE(waitUntil([&] { return runtime.failed(); }));
  EXPECT_EQ(host.thrown.load(), 1u);
  EXPECT_FALSE(runtime.failure().empty());
  EXPECT_EQ(runtime.threadCount(), 1u);

  // The failed pass is not retried, even if the host would succeed later.
  host.throwing.store(false);
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  EXPECT_EQ(host.thrown.load(), 1u);
  EXPECT_FALSE(host.physicalSectorLoaded(Vec2U(2, 2)));
  EXPECT_TRUE(runtime.failed());

  auto stopped = std::async(std::launch::async, [&] { runtime.stop(); });
  ASSERT_EQ(stopped.wait_for(std::chrono::seconds(10)), std::future_status::ready);
  EXPECT_EQ(runtime.threadCount(), 0u);
}

// The paused thread has checked the wait condition and still holds the mutex,
// but is not asleep yet. A stop() that notifies without the mutex is lost here.
TEST(LogicalWindowRuntimeTest, StopWakesThreadThatIsAboutToSleepInPause) {
  FakeLogicalHost host;
  LogicalSectorRuntime runtime(host);
  std::promise<void> aboutToSleep;
  std::promise<void> stopCalled;
  auto stopCalledFuture = stopCalled.get_future();
  bool entered = false;
  runtime.setPauseWaitHook([&](Vec2U const&) {
    if (entered)
      return;
    entered = true;
    aboutToSleep.set_value();
    stopCalledFuture.wait();
    // Leaves time for an unlocked notification to go out. A correct stop() is
    // blocked on the mutex meanwhile, so this never makes the test flaky.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  });

  runtime.pause();
  List<Vec2U> regions;
  regions.append(Vec2U(1, 1));
  runtime.publishLogicalRegions(regions, 1);
  ASSERT_EQ(aboutToSleep.get_future().wait_for(std::chrono::seconds(5)), std::future_status::ready);
  auto stopped = std::async(std::launch::async, [&] {
    stopCalled.set_value();
    runtime.stop();
  });
  bool returned = stopped.wait_for(std::chrono::seconds(5)) == std::future_status::ready;
  EXPECT_TRUE(returned) << "stop() lost its wakeup";
  // Notifies again, so a regression fails instead of hanging.
  runtime.resume(0.0f);
  stopped.get();
  EXPECT_EQ(runtime.threadCount(), 0u);
}

namespace {

class RegionQueueHost : public ModeLogicalHost {
public:
  List<SectorPlayerFocus> players;
  std::vector<std::pair<unsigned, unsigned>> order;

  List<Vec2U> physicalSectors(Vec2U const& region) override {
    List<Vec2U> sectors;
    unsigned const x = region.x() * 2;
    unsigned const y = region.y() * 2;
    sectors.append(Vec2U(x, y));
    sectors.append(Vec2U(x + 1, y));
    sectors.append(Vec2U(x, y + 1));
    sectors.append(Vec2U(x + 1, y + 1));
    return sectors;
  }
  void collectPlayerFocus(List<SectorPlayerFocus>& out) override {
    out.clear();
    for (auto const& player : players)
      out.append(player);
  }
  bool advancePhysicalSector(Vec2U const& sector) override {
    {
      std::lock_guard<std::mutex> lock(mutex);
      order.push_back({sector.x(), sector.y()});
    }
    return ModeLogicalHost::advancePhysicalSector(sector);
  }
};

}

TEST(LogicalWindowRuntimeTest, RegionQueueServesThePlayerSectorBeforeTheEdge) {
  RegionQueueHost host;
  host.mode = "adaptive";
  SectorPlayerFocus player;
  // Region (1,1) owns sectors (2,2), (3,2), (2,3) and (3,3).
  // The player stands in (3,3) and moves toward +x.
  player.x = 3.5f * 32.0f;
  player.y = 3.5f * 32.0f;
  player.vx = 2.0f;
  host.players.append(player);
  LogicalSectorRuntime runtime(host);
  runtime.runRegionPass(Vec2U(1, 1));
  ASSERT_FALSE(host.order.empty());
  EXPECT_EQ(host.order.front().first, 3u);
  EXPECT_EQ(host.order.front().second, 3u);
  runtime.stop();
}

TEST(LogicalWindowRuntimeTest, RegionQueueServesTheSectorAheadOfMovementBeforeTheFartherEdge) {
  RegionQueueHost host;
  host.mode = "adaptive";
  SectorPlayerFocus player;
  player.x = 2.5f * 32.0f;
  player.y = 3.5f * 32.0f;
  player.vx = 2.0f;
  host.players.append(player);
  LogicalSectorRuntime runtime(host);
  runtime.runRegionPass(Vec2U(1, 1));
  ASSERT_GE(host.order.size(), 2u);
  EXPECT_EQ(host.order[0].first, 2u);
  EXPECT_EQ(host.order[0].second, 3u);
  EXPECT_EQ(host.order[1].first, 3u);
  EXPECT_EQ(host.order[1].second, 3u);
  runtime.stop();
}

TEST(LogicalWindowRuntimeTest, LegacyRegionAdvancesStayWithinOneInFlightSlot) {
  ModeLogicalHost host;
  host.mode = "legacy";
  host.overlapDelayMs = 30;
  LogicalSectorRuntime runtime(host);
  List<Vec2U> regions;
  regions.append(Vec2U(1, 1));
  regions.append(Vec2U(3, 3));
  regions.append(Vec2U(5, 5));
  runtime.publishLogicalRegions(regions, 1);
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (host.maxInFlight.load() == 0 && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  std::this_thread::sleep_for(std::chrono::milliseconds(80));
  EXPECT_EQ(runtime.lastRegionAdvanceCeiling(), 1u);
  EXPECT_LE(host.maxInFlight.load(), 1u);
  EXPECT_EQ(runtime.threadCount(), 1u);
  runtime.stop();
}
