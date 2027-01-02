#include "StarLogicalSectorPerformanceBudget.hpp"
#include "StarLogicalSectorRuntime.hpp"
#include "StarLogicalTemplatePool.hpp"
#include "StarThread.hpp"
#include "StarWorldGenerationWorkerCache.hpp"

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

#include "gtest/gtest.h"

using namespace Star;

namespace {

struct Slot {
  static std::atomic<int> alive;
  static std::atomic<int> peakAlive;

  Slot() {
    int now = ++alive;
    int peak = peakAlive.load();
    while (now > peak && !peakAlive.compare_exchange_weak(peak, now)) {}
  }
  ~Slot() {
    --alive;
  }

  std::atomic<int> users{0};
  int value = 0;
};
std::atomic<int> Slot::alive{0};
std::atomic<int> Slot::peakAlive{0};

using Pool = LogicalTemplatePool<Slot>;

template <typename Condition>
bool waitUntil(Condition condition) {
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (!condition()) {
    if (std::chrono::steady_clock::now() >= deadline)
      return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return true;
}

class LogicalTemplatePoolTest : public testing::Test {
protected:
  void SetUp() override {
    ASSERT_EQ(Slot::alive.load(), 0);
    Slot::peakAlive.store(0);
  }
  void TearDown() override {
    EXPECT_EQ(Slot::alive.load(), 0);
  }
};

// Borrows in both roles, as a logical stage does: compute, give the slot back,
// get the commit slot, and only then take the live lock.
class LendingHost : public LogicalSectorHost {
public:
  explicit LendingHost(Pool& pool) : m_pool(pool) {}

  List<Vec2U> physicalSectors(Vec2U const& region) override {
    List<Vec2U> sectors;
    sectors.append(Vec2U(region[0] * 2, region[1] * 2));
    return sectors;
  }
  List<Vec2U> adjacentPhysicalSectors(Vec2U const&) override {
    return {};
  }
  bool advancePhysicalSector(Vec2U const&) override {
    {
      auto lease = m_pool.acquireCompute();
      if (!lease) {
        ++refused;
        return false;
      }
      ++computing;
      while (hold.load())
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      --computing;
    }
    auto lease = m_pool.acquireCommit();
    std::lock_guard<std::mutex> lock(live);
    ++commits;
    return false;
  }
  LogicalSectorFact captureFact(Vec2U const& sector) override {
    LogicalSectorFact fact;
    fact.sector = sector;
    return fact;
  }
  void renewPhysicalSector(Vec2U const&) override {}
  void servicePhysicalSectorLifetime(Vec2U const&, float) override {}
  bool physicalSectorLoaded(Vec2U const&) override {
    return true;
  }
  Maybe<Vec2U> logicalRegionForPhysicalSector(Vec2U const& sector) override {
    return Vec2U(sector[0] / 2, sector[1] / 2);
  }
  // These cases fill the template pool. The product ceiling stays on the
  // world host; this host lets every published region reach the pool.
  size_t regionAdvanceCeilingOverride() override {
    return 64;
  }

  std::atomic<bool> hold{true};
  std::atomic<int> computing{0};
  std::atomic<int> refused{0};
  std::atomic<int> commits{0};
  std::mutex live;

private:
  Pool& m_pool;
};

}

TEST_F(LogicalTemplatePoolTest, ComputeLimitFollowsProcessorsUpToEight) {
  EXPECT_EQ(Pool::computeLeasesFor(0), 1u);
  EXPECT_EQ(Pool::computeLeasesFor(1), 1u);
  EXPECT_EQ(Pool::computeLeasesFor(4), 4u);
  EXPECT_EQ(Pool::computeLeasesFor(8), 8u);
  EXPECT_EQ(Pool::computeLeasesFor(64), 8u);
}

TEST_F(LogicalTemplatePoolTest, NewPoolUsesBudgetLeasesAndFollowsALaterMode) {
  unsigned const cores = Thread::numberOfProcessors();
  for (auto const* mode : {"legacy", "adaptive", "aggressive", "dynamic"}) {
    auto const budget = logicalSectorPerformanceBudget(mode, cores);
    Pool pool(budget.computeLeases);
    EXPECT_EQ(pool.computeLimit(), budget.computeLeases) << mode;
    EXPECT_GE(pool.computeLimit(), 1u);
    EXPECT_LE(pool.computeLimit(), LogicalSectorMaximumComputeLeases);
    auto const later = logicalSectorPerformanceBudget("aggressive", cores);
    pool.setComputeLimit(later.computeLeases);
    EXPECT_EQ(pool.computeLimit(), later.computeLeases) << mode;
    EXPECT_EQ(later.computeLeases, logicalSectorComputeLeases("aggressive", cores));
  }
  Pool legacy(logicalSectorPerformanceBudget("legacy", cores).computeLeases);
  EXPECT_EQ(legacy.computeLimit(), 1u);
}

TEST_F(LogicalTemplatePoolTest, LimitHoldsUnderLoadAndSlotsAreNeverShared) {
  Pool pool(3);
  std::mutex live;
  std::atomic<int> computing{0};
  std::atomic<int> peakComputing{0};
  std::atomic<bool> shared{false};
  std::vector<std::thread> threads;
  for (int i = 0; i < 48; ++i) {
    threads.emplace_back([&] {
      auto use = [&](Slot& slot) {
        if (slot.users.fetch_add(1) != 0)
          shared = true;
        ++slot.value;
        std::this_thread::yield();
        slot.users.fetch_sub(1);
      };
      for (int pass = 0; pass < 50; ++pass) {
        {
          auto lease = pool.acquireCompute();
          if (!lease) {
            shared = true;
            return;
          }
          int now = ++computing;
          int peak = peakComputing.load();
          while (now > peak && !peakComputing.compare_exchange_weak(peak, now)) {}
          use(*lease);
          --computing;
        }
        auto lease = pool.acquireCommit();
        if (!lease) {
          shared = true;
          return;
        }
        std::lock_guard<std::mutex> lock(live);
        use(*lease);
      }
    });
  }
  for (auto& thread : threads)
    thread.join();

  EXPECT_FALSE(shared.load());
  EXPECT_LE(peakComputing.load(), 3);
  EXPECT_LE(Slot::peakAlive.load(), 4);
  auto usage = pool.usage();
  EXPECT_EQ(usage.computeLeases, 0u);
  EXPECT_EQ(usage.commitLeases, 0u);
  EXPECT_EQ(usage.waiting, 0u);
  EXPECT_EQ(usage.idle, size_t(Slot::alive.load()));
}

TEST_F(LogicalTemplatePoolTest, CommitDoesNotWaitWhenEveryComputeSlotIsLent) {
  Pool pool(2);
  auto first = pool.acquireCompute();
  auto second = pool.acquireCompute();
  auto waiting = std::async(std::launch::async, [&] { return bool(pool.acquireCompute()); });
  ASSERT_TRUE(waitUntil([&] { return pool.usage().waiting == 1; }));

  auto commit = std::async(std::launch::async, [&] { return bool(pool.acquireCommit()); });
  EXPECT_EQ(commit.wait_for(std::chrono::seconds(10)), std::future_status::ready);
  // The reserved slot goes back to the commits, not to the compute queue.
  EXPECT_EQ(pool.usage().waiting, 1u);

  pool.close();
  EXPECT_FALSE(waiting.get());
}

TEST_F(LogicalTemplatePoolTest, CommitsWaitInArrivalOrderAndShareOneSlot) {
  Pool pool(1);
  std::vector<int> order;
  std::vector<std::thread> threads;
  {
    auto held = pool.acquireCommit();
    for (int i = 0; i < 6; ++i) {
      threads.emplace_back([&, i] {
        auto lease = pool.acquireCommit();
        order.push_back(i);
      });
      ASSERT_TRUE(waitUntil([&] { return pool.usage().commitWaiting == size_t(i + 1); }));
    }
    // Waiting commits do not take a compute slot.
    auto compute = std::async(std::launch::async, [&] { return bool(pool.acquireCompute()); });
    ASSERT_EQ(compute.wait_for(std::chrono::seconds(10)), std::future_status::ready);
  }
  for (auto& thread : threads)
    thread.join();
  EXPECT_EQ(order, (std::vector<int>{0, 1, 2, 3, 4, 5}));
  EXPECT_EQ(Slot::peakAlive.load(), 2);
}

// The holder of the commit slot waits for the live lock, so the pool may close
// with a whole queue of commits behind it.
TEST_F(LogicalTemplatePoolTest, StopFinishesTheCommitsQueuedBehindTheLiveLock) {
  Pool pool(4);
  LendingHost host(pool);
  host.hold = false;
  LogicalSectorRuntime runtime(host);
  List<Vec2U> regions;
  for (unsigned i = 0; i < 6; ++i)
    regions.append(Vec2U(i, 1));

  std::unique_lock<std::mutex> live(host.live);
  runtime.publishLogicalRegions(regions, 1);
  ASSERT_TRUE(waitUntil([&] { return pool.usage().commitWaiting == 5; }));
  EXPECT_EQ(pool.usage().computeLeases, 0u);

  auto stopped = std::async(std::launch::async, [&] {
    pool.close();
    runtime.stop();
  });
  EXPECT_EQ(stopped.wait_for(std::chrono::milliseconds(50)), std::future_status::timeout);
  live.unlock();
  ASSERT_EQ(stopped.wait_for(std::chrono::seconds(10)), std::future_status::ready);
  EXPECT_GE(host.commits.load(), 6);
  EXPECT_EQ(pool.usage().commitLeases, 0u);
  EXPECT_EQ(pool.usage().commitWaiting, 0u);
}

TEST_F(LogicalTemplatePoolTest, WaitersAreServedInArrivalOrder) {
  Pool pool(1);
  std::vector<int> order;
  std::vector<std::thread> threads;
  {
    auto held = pool.acquireCompute();
    for (int i = 0; i < 6; ++i) {
      threads.emplace_back([&, i] {
        auto lease = pool.acquireCompute();
        order.push_back(i);
      });
      ASSERT_TRUE(waitUntil([&] { return pool.usage().waiting == size_t(i + 1); }));
    }
  }
  for (auto& thread : threads)
    thread.join();
  EXPECT_EQ(order, (std::vector<int>{0, 1, 2, 3, 4, 5}));
  EXPECT_EQ(Slot::peakAlive.load(), 1);
}

TEST_F(LogicalTemplatePoolTest, ExceptionReturnsTheLease) {
  Pool pool(1);
  EXPECT_THROW({
    auto lease = pool.acquireCompute();
    throw std::runtime_error("stage failed");
  }, std::runtime_error);
  EXPECT_THROW({
    auto lease = pool.acquireCommit();
    throw std::runtime_error("commit failed");
  }, std::runtime_error);
  EXPECT_EQ(pool.usage().computeLeases, 0u);
  EXPECT_EQ(pool.usage().commitLeases, 0u);

  auto again = std::async(std::launch::async, [&] { return bool(pool.acquireCompute()); });
  ASSERT_EQ(again.wait_for(std::chrono::seconds(10)), std::future_status::ready);
  EXPECT_TRUE(again.get());
}

TEST_F(LogicalTemplatePoolTest, ClosedPoolStillCommitsAndReopens) {
  Pool pool(1);
  pool.close();
  EXPECT_FALSE(bool(pool.acquireCompute()));
  EXPECT_TRUE(bool(pool.acquireCommit()));
  pool.releaseIdle();
  EXPECT_EQ(Slot::alive.load(), 0);
  pool.open();
  EXPECT_TRUE(bool(pool.acquireCompute()));
}

TEST_F(LogicalTemplatePoolTest, StopReturnsEveryLeaseWhileRegionThreadsWait) {
  Pool pool(2);
  LendingHost host(pool);
  LogicalSectorRuntime runtime(host);
  List<Vec2U> regions;
  for (unsigned i = 0; i < 12; ++i)
    regions.append(Vec2U(i, 1));
  runtime.publishLogicalRegions(regions, 1);
  ASSERT_TRUE(waitUntil([&] { return pool.usage().waiting == 10; }));
  EXPECT_EQ(host.computing.load(), 2);

  auto stopped = std::async(std::launch::async, [&] {
    pool.close();
    runtime.stop();
  });
  // The ten waiters leave without a slot, before either holder returns one.
  EXPECT_TRUE(waitUntil([&] { return host.refused.load() >= 10; }));
  host.hold = false;
  ASSERT_EQ(stopped.wait_for(std::chrono::seconds(10)), std::future_status::ready);

  auto usage = pool.usage();
  EXPECT_EQ(usage.computeLeases, 0u);
  EXPECT_EQ(usage.commitLeases, 0u);
  EXPECT_EQ(usage.waiting, 0u);
  EXPECT_LE(Slot::peakAlive.load(), 3);
  EXPECT_EQ(host.commits.load(), 2);
  pool.releaseIdle();
  EXPECT_EQ(Slot::alive.load(), 0);
}

TEST_F(LogicalTemplatePoolTest, WaitFailureRemovesTheComputeWaiterFromTheQueue) {
  Pool pool(1);
  auto held = pool.acquireCompute();
  pool.failNextWaitForTest();
  EXPECT_THROW(pool.acquireCompute(), std::runtime_error);
  EXPECT_EQ(pool.usage().waiting, 0u);

  auto again = std::async(std::launch::async, [&] { return bool(pool.acquireCompute()); });
  ASSERT_TRUE(waitUntil([&] { return pool.usage().waiting == 1; }));
  {
    Pool::Lease released(std::move(held));
  }
  ASSERT_EQ(again.wait_for(std::chrono::seconds(10)), std::future_status::ready);
  EXPECT_TRUE(again.get());
  EXPECT_EQ(pool.usage().waiting, 0u);
}

TEST_F(LogicalTemplatePoolTest, WaitFailureRemovesTheCommitWaiterFromTheQueue) {
  Pool pool(1);
  auto held = pool.acquireCommit();
  pool.failNextWaitForTest();
  EXPECT_THROW(pool.acquireCommit(), std::runtime_error);
  EXPECT_EQ(pool.usage().commitWaiting, 0u);

  auto again = std::async(std::launch::async, [&] { return bool(pool.acquireCommit()); });
  ASSERT_TRUE(waitUntil([&] { return pool.usage().commitWaiting == 1; }));
  {
    Pool::Lease released(std::move(held));
  }
  ASSERT_EQ(again.wait_for(std::chrono::seconds(10)), std::future_status::ready);
  EXPECT_TRUE(again.get());
  EXPECT_EQ(pool.usage().commitWaiting, 0u);
}

TEST_F(LogicalTemplatePoolTest, CloseWakesCommitWaitersAndTheyLeaveTheQueue) {
  Pool pool(1);
  auto held = pool.acquireCommit();
  auto waiting = std::async(std::launch::async, [&] { return bool(pool.acquireCommit()); });
  ASSERT_TRUE(waitUntil([&] { return pool.usage().commitWaiting == 1; }));

  pool.close();
  // The waiter leaves the queue. The commit slot is still held, so the waiter
  // asks again and stays queued until that lease returns.
  ASSERT_TRUE(waitUntil([&] { return pool.usage().commitWaiting == 1; }));
  {
    Pool::Lease released(std::move(held));
  }
  ASSERT_EQ(waiting.wait_for(std::chrono::seconds(10)), std::future_status::ready);
  EXPECT_TRUE(waiting.get());
  EXPECT_EQ(pool.usage().commitWaiting, 0u);
  EXPECT_EQ(pool.usage().commitLeases, 0u);
}

TEST_F(LogicalTemplatePoolTest, NewSourceOrRevisionReplacesTheLentCopy) {
  struct Copy {
    unsigned source;
    uint64_t revision;
  };
  WorldGenerationMemoryLedger ledger;
  LogicalTemplatePool<WorldGenerationWorkerCache<unsigned, Copy>> pool(1);
  int produced = 0;
  auto borrow = [&](std::shared_ptr<unsigned> const& source, uint64_t revision) {
    auto lease = pool.acquireCompute();
    ASSERT_TRUE(bool(lease));
    auto use = (*lease).get(source, revision, ledger, sizeof(Copy),
        +[](Copy const&) { return sizeof(Copy); },
        [&] { ++produced; return std::make_shared<Copy>(Copy{*source, revision}); });
    EXPECT_EQ(use.value()->source, *source);
    EXPECT_EQ(use.value()->revision, revision);
  };
  auto first = std::make_shared<unsigned>(1);
  auto second = std::make_shared<unsigned>(2);
  borrow(first, 1);
  borrow(first, 1);
  EXPECT_EQ(produced, 1);
  borrow(first, 2);
  EXPECT_EQ(produced, 2);
  borrow(second, 2);
  EXPECT_EQ(produced, 3);
  pool.releaseIdle();
  EXPECT_EQ(ledger.snapshot().estimatedBytes, 0u);
}
