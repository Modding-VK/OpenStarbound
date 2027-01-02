#include "StarFile.hpp"
#include "StarLogicalSectorPerformanceBudget.hpp"
#include "StarLogicalTemplatePool.hpp"
#include "StarLogicalWindow.hpp"
#include "StarRoot.hpp"
#include "StarThread.hpp"
#include "StarWorldGeneration.hpp"
#include "StarWorldGenerationTestDirectory.hpp"
#include "StarWorldStorage.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <future>
#include <thread>

#include "gtest/gtest.h"

using namespace Star;

namespace {

constexpr auto HangLimit = std::chrono::seconds(10);

// Completes every logical stage without a WorldServer and counts the work that
// region threads ask for.
struct CountingFacade : WorldGeneratorFacade {
  std::atomic<unsigned> sectorLoads{0};
  std::atomic<unsigned> preparations{0};
  std::atomic<bool> holdPreparation{false};
  std::atomic<unsigned> heldPreparations{0};
  std::atomic<bool> holdStage{false};
  std::atomic<unsigned> heldStages{0};
  std::atomic<unsigned> commits{0};
  // Set once the preview is off or the storage is gone. Only region threads
  // call the logical functions, so any later call is work that outlived them.
  std::atomic<bool> closed{false};
  std::atomic<unsigned> lateCalls{0};

  void noteLogicalCall() {
    if (closed)
      ++lateCalls;
  }
  static void waitWhile(std::atomic<bool>& hold, std::atomic<unsigned>& held) {
    if (!hold)
      return;
    ++held;
    while (hold)
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    --held;
  }

  SectorGenerationResult generateSectorLevel(WorldStorage*, Sector const&, SectorGenerationLevel, bool) override {
    return SectorGenerationResult{true, {}};
  }
  void sectorLoadLevelChanged(WorldStorage*, Sector const&, SectorLoadLevel level) override {
    if (level != SectorLoadLevel::None)
      ++sectorLoads;
  }
  bool prepareLogicalBaseTiles(WorldStorage*, LogicalGenerationSnapshot const&, ServerTileSectorArray::Array&) override {
    noteLogicalCall();
    ++preparations;
    waitWhile(holdPreparation, heldPreparations);
    noteLogicalCall();
    return true;
  }
  LogicalGenerationResult prepareLogicalGenerationStage(WorldStorage*, LogicalGenerationSnapshot const& snapshot) override {
    noteLogicalCall();
    ++preparations;
    waitWhile(holdStage, heldStages);
    noteLogicalCall();
    LogicalGenerationResult result;
    result.ready = true;
    result.sector = snapshot.sector;
    result.stage = snapshot.stage;
    return result;
  }
  bool commitLogicalGenerationStage(WorldStorage*, LogicalGenerationResult const&) override {
    noteLogicalCall();
    ++commits;
    return true;
  }
  void terraformSector(WorldStorage*, Sector const&) override {}
  void initEntity(WorldStorage*, EntityId, EntityPtr const&) override {}
  void destructEntity(WorldStorage*, EntityPtr const&) override {}
  bool entityKeepAlive(WorldStorage*, EntityPtr const&) const override { return false; }
  bool entityPersistent(WorldStorage*, EntityPtr const&) const override { return false; }
  RpcPromise<Vec2I> enqueuePlacement(List<BiomeItemDistribution>, Maybe<DungeonId>) override {
    return RpcPromise<Vec2I>::createFailed("fixture has no placements");
  }
};

struct PoolSlot {
  std::atomic<unsigned> users{0};
};

// Borrows from the template pool at the same points as WorldGenerator.
struct PoolFacade : CountingFacade {
  using Pool = LogicalTemplatePool<PoolSlot>;
  Pool pool{2};
  std::atomic<unsigned> sharedSlots{0};

  void use(PoolSlot& slot) {
    if (slot.users++ > 0)
      ++sharedSlots;
    std::this_thread::sleep_for(std::chrono::microseconds(300));
    --slot.users;
  }

  void logicalGenerationStarting() override { pool.open(); }
  void logicalGenerationStopping() override { pool.close(); }
  void logicalGenerationStopped() override { pool.releaseIdle(); }

  bool prepareLogicalBaseTiles(WorldStorage* storage, LogicalGenerationSnapshot const& snapshot, ServerTileSectorArray::Array& tiles) override {
    auto lease = pool.acquireCompute();
    if (!lease)
      return false;
    use(*lease);
    return CountingFacade::prepareLogicalBaseTiles(storage, snapshot, tiles);
  }
  LogicalGenerationResult prepareLogicalGenerationStage(WorldStorage* storage, LogicalGenerationSnapshot const& snapshot) override {
    auto lease = pool.acquireCompute();
    if (!lease)
      return {};
    use(*lease);
    return CountingFacade::prepareLogicalGenerationStage(storage, snapshot);
  }
  struct HeldCommitLease : LogicalCommitTemplate {
    Pool::Lease lease;
    explicit HeldCommitLease(Pool::Lease lease) : lease(std::move(lease)) {}
  };

  void prepareLogicalCommit(LogicalGenerationSnapshot const&, LogicalGenerationResult& result) override {
    auto lease = pool.acquireCommit();
    if (!lease)
      return;
    use(*lease);
    // The result owns a LogicalCommitTemplate. The lease stays alive until that
    // result is destroyed, after the commit. lent stays empty: this facade does
    // not sample a world template.
    auto held = make_shared<HeldCommitLease>(std::move(lease));
    result.commitTemplate = held;
  }
};

class LogicalWindowPreviewToggleTest : public testing::Test {
protected:
  Star::Test::GenerationTestDirectory source;
  Star::Test::GenerationTestDirectory storageDirectory;
  Star::Test::GenerationTestDirectory mods;
  std::unique_ptr<Root> root;
  shared_ptr<CountingFacade> facade;
  std::unique_ptr<WorldStorage> storage;

  void SetUp() override {
    ASSERT_EQ(RootBase::singletonPtr(), nullptr);
    writeAssets();
    Root::Settings settings{};
    settings.assetsSettings.assetTimeToLive = 60.0f;
    settings.assetsSettings.audioDecompressLimit = 0.0f;
    settings.assetsSettings.workerPoolSize = 0;
    settings.assetSources = {source.path()};
    settings.storageDirectory = storageDirectory.path();
    settings.defaultConfiguration = JsonObject{
        {"configurationVersion", 1}, {"safe", JsonObject{{"allowRemoteAssets", false}}}};
    settings.logLevel = LogLevel::Error;
    settings.quiet = false;
    settings.includeUGC = false;
    root = std::make_unique<Root>(settings);
    // Region threads swallow exceptions. Fail here if the fixture is incomplete.
    ASSERT_NO_THROW(root->entityFactory());

    facade = make_shared<CountingFacade>();
    // 8x8 physical sectors, so 4x4 logical regions.
    storage = std::make_unique<WorldStorage>(Vec2U(256, 256), File::ephemeralFile(), facade);
  }

  void TearDown() override {
    if (facade) {
      facade->holdPreparation = false;
      facade->holdStage = false;
    }
    if (storage)
      storage->setLogicalTilePrepareHold(false);
    storage.reset();
    root.reset();
    EXPECT_EQ(RootBase::singletonPtr(), nullptr);
  }

  void writeAssets() {
    source.write("preload.config", "[]");
    source.write("_metadata", "{\"name\":\"preview-toggle-fixture\"}");
    source.write("client.config", "{\"defaultFootstepSound\":\"\"}");
    source.write("metamaterials.config", "[]");
    source.write("humanoid.config", "{\"humanoidTiming\":{}}");
    source.write("worldstorage.config",
        "{\"sectorTimeToLive\":[60,60],\"generationQueueTimeToLive\":60,\"forceUnloadTries\":1,"
        "\"replacementMaterialId\":65534,\"replacementModId\":0,\"replacementLiquidId\":0}");
    source.write("liquids.config", R"({
      "liquidEngineParameters": {
        "lateralMoveFactor": 0, "spreadOverfillUpFactor": 0, "spreadOverfillLateralFactor": 0,
        "spreadOverfillDownFactor": 0, "pressureEqualizeFactor": 0, "pressureMoveFactor": 0,
        "maximumPressureLevelImbalance": 0, "minimumLivenPressureChange": 0,
        "minimumLivenLevelChange": 0, "minimumLiquidLevel": 0, "interactTransformationLevel": 0
      },
      "backgroundDrain": 0
    })");
    source.write("versioning.config", "{}");
    auto versioning = File::relativeTo(source.path(), "versioning");
    File::makeDirectory(versioning);
    File::writeFile(String("{}"), File::relativeTo(versioning, "subVersioning.config"));
    source.write("player.config", R"({
      "defaultHumanoidIdentity": {}, "humanoidTiming": {},
      "metaBoundBox": [-1, -1, 1, 1],
      "movementParameters": {}, "zeroGMovementParameters": {}, "statusControllerSettings": {},
      "footstepTiming": 1, "footstepSensor": [0, 0],
      "underwaterSensor": [0, 0], "underwaterMinWaterLevel": 1,
      "splashConfig": {
        "splashSpeedMin": 1, "splashMinWaterLevel": 1,
        "splashBottomSensor": [0, 0], "splashTopSensor": [0, 0],
        "numSplashParticles": 0, "splashYVelocityFactor": 0,
        "splashParticle": {}, "splashParticleVariance": {}
      },
      "companionsConfig": {}, "deploymentConfig": {}, "effectsAnimator": "",
      "teleportInTime": 1, "teleportOutTime": 1, "deployInTime": 1, "deployOutTime": 1,
      "bodyMaterialKind": "", "genericScriptContexts": {}
    })");
  }

  // A thread stuck in join cannot be recovered, and the storage destructor
  // would wait for it too. End the process so the suite reports a failure
  // instead of hanging.
  static void requireReturns(char const* what, std::function<void()> action) {
    std::packaged_task<void()> task(std::move(action));
    auto done = task.get_future();
    std::thread worker(std::move(task));
    if (done.wait_for(HangLimit) != std::future_status::ready) {
      std::fprintf(stderr, "[  FAILED  ] %s did not return within %d s\n", what, (int)HangLimit.count());
      std::fflush(nullptr);
      std::_Exit(1);
    }
    worker.join();
    done.get();
  }

  static bool waitFor(std::function<bool()> condition) {
    auto deadline = std::chrono::steady_clock::now() + HangLimit;
    while (!condition()) {
      if (std::chrono::steady_clock::now() >= deadline)
        return false;
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
  }

  bool sectorActive(WorldStorage::Sector sector) {
    storage->lockLogicalWindowLive();
    bool active = storage->sectorActive(sector);
    storage->unlockLogicalWindowLive();
    return active;
  }

  bool liveLockFreeForAnotherThread() {
    return std::async(std::launch::async, [this] {
      // A held lock leaves this waiting, so callers run it in requireReturns.
      storage->lockLogicalWindowLive();
      storage->unlockLogicalWindowLive();
      return true;
    }).get();
  }

  static List<Vec2U> firstRegions() { return {Vec2U(0, 0), Vec2U(1, 0), Vec2U(0, 1), Vec2U(1, 1)}; }
};

}

// WorldServerThread::update holds the live lock when WorldServer::update reads
// the option, so this is the state in which the panel turns it off.
TEST_F(LogicalWindowPreviewToggleTest, TurningOffWithTheLiveLockHeldReturns) {
  storage->setLogicalWindowPreview(true);
  storage->publishLogicalWindow(firstRegions(), 1);
  ASSERT_TRUE(waitFor([&] { return sectorActive({0, 0}); }));

  requireReturns("Turning the preview off with the live lock held", [&] {
    storage->lockLogicalWindowLive();
    // Every region thread wakes at least once and blocks on the lock.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    storage->setLogicalWindowPreview(false);
    storage->unlockLogicalWindowLive();
  });
  EXPECT_FALSE(storage->logicalWindowPreviewEnabled());
}

TEST_F(LogicalWindowPreviewToggleTest, TurningOffRestoresEveryHoldOfTheCaller) {
  storage->setLogicalWindowPreview(true);
  storage->publishLogicalWindow(firstRegions(), 1);
  ASSERT_TRUE(waitFor([&] { return sectorActive({0, 0}); }));

  requireReturns("Turning the preview off with two holds", [&] {
    storage->lockLogicalWindowLive();
    storage->lockLogicalWindowLive();
    storage->setLogicalWindowPreview(false);

    std::atomic<bool> entered{false};
    std::thread other([&] {
      storage->lockLogicalWindowLive();
      entered = true;
      storage->unlockLogicalWindowLive();
    });
    storage->unlockLogicalWindowLive();
    EXPECT_TRUE(storage->logicalWindowLiveHeldByThisThread());
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_FALSE(entered);
    storage->unlockLogicalWindowLive();
    EXPECT_FALSE(storage->logicalWindowLiveHeldByThisThread());
    other.join();
    EXPECT_TRUE(entered);
  });
  requireReturns("Taking the live lock from another thread", [&] { EXPECT_TRUE(liveLockFreeForAnotherThread()); });
}

TEST_F(LogicalWindowPreviewToggleTest, RegionThreadsStartNoWorkAfterTheRequest) {
  storage->setLogicalWindowPreview(true);
  requireReturns("Turning the preview off before the first sector", [&] {
    storage->lockLogicalWindowLive();
    storage->publishLogicalWindow(firstRegions(), 1);
    // The threads start and block on the lock before they load anything.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    storage->setLogicalWindowPreview(false);
    storage->unlockLogicalWindowLive();
  });
  EXPECT_EQ(facade->sectorLoads, 0u);
  EXPECT_EQ(facade->preparations, 0u);
}

TEST_F(LogicalWindowPreviewToggleTest, TurningOffWaitsForAStageThatAlreadyStarted) {
  facade->holdPreparation = true;
  storage->setLogicalWindowPreview(true);
  storage->publishLogicalWindow({Vec2U(0, 0)}, 1);
  ASSERT_TRUE(waitFor([&] { return facade->heldPreparations > 0; }));

  std::atomic<bool> returned{false};
  requireReturns("Turning the preview off during a stage", [&] {
    std::thread release([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      EXPECT_FALSE(returned);
      facade->holdPreparation = false;
    });
    storage->lockLogicalWindowLive();
    storage->setLogicalWindowPreview(false);
    returned = true;
    EXPECT_EQ(facade->heldPreparations, 0u);
    storage->unlockLogicalWindowLive();
    release.join();
  });
}

TEST_F(LogicalWindowPreviewToggleTest, OffPublishesNothingAndOnRunsAgain) {
  uint64_t epoch = 0;
  for (unsigned cycle = 0; cycle < 3; ++cycle) {
    // A different region each time, so an earlier cycle cannot satisfy it.
    Vec2U region(cycle, 0);
    WorldStorage::Sector sector{cycle * 2, 0};
    requireReturns("Turning the preview on", [&] {
      storage->lockLogicalWindowLive();
      storage->setLogicalWindowPreview(true);
      storage->publishLogicalWindow({region}, ++epoch);
      storage->unlockLogicalWindowLive();
    });
    ASSERT_TRUE(waitFor([&] { return sectorActive(sector); })) << "cycle " << cycle;

    requireReturns("Turning the preview off", [&] {
      storage->lockLogicalWindowLive();
      storage->setLogicalWindowPreview(false);
      storage->unlockLogicalWindowLive();
    });

    unsigned loads = facade->sectorLoads;
    unsigned preparations = facade->preparations;
    storage->publishLogicalWindow({Vec2U(3, 3)}, ++epoch);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_EQ(facade->sectorLoads, loads);
    EXPECT_EQ(facade->preparations, preparations);
    EXPECT_FALSE(sectorActive({6, 6}));
  }
}

// The lock is free during the join, so a stage that already started commits
// into the live storage. Everything it uses must outlive it.
TEST_F(LogicalWindowPreviewToggleTest, StageInProgressCommitsBeforeTheRequestReturns) {
  facade->holdStage = true;
  storage->setLogicalWindowPreview(true);
  storage->publishLogicalWindow(firstRegions(), 1);
  ASSERT_TRUE(waitFor([&] { return facade->heldStages > 0; }));
  ASSERT_EQ(facade->commits, 0u);

  requireReturns("Turning the preview off with stages in progress", [&] {
    std::thread release([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      facade->holdStage = false;
    });
    storage->lockLogicalWindowLive();
    storage->setLogicalWindowPreview(false);
    facade->closed = true;
    storage->unlockLogicalWindowLive();
    release.join();
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  EXPECT_GT(facade->commits, 0u);
  EXPECT_EQ(facade->lateCalls, 0u);
}

TEST_F(LogicalWindowPreviewToggleTest, DestroyingTheStorageWaitsForStagesInProgress) {
  facade->holdStage = true;
  storage->setLogicalWindowPreview(true);
  storage->publishLogicalWindow(firstRegions(), 1);
  ASSERT_TRUE(waitFor([&] { return facade->heldStages > 0; }));

  requireReturns("Destroying the storage with stages in progress", [&] {
    std::thread release([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      facade->holdStage = false;
    });
    storage.reset();
    facade->closed = true;
    release.join();
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  EXPECT_EQ(facade->lateCalls, 0u);
}

TEST_F(LogicalWindowPreviewToggleTest, RepeatedTogglesWithPendingWorkReturn) {
  List<Vec2U> regions;
  for (unsigned x = 0; x < 4; ++x) {
    for (unsigned y = 0; y < 4; ++y)
      regions.append(Vec2U(x, y));
  }
  requireReturns("Toggling the preview with pending work", [&] {
    for (uint64_t cycle = 1; cycle <= 40; ++cycle) {
      facade->closed = false;
      storage->lockLogicalWindowLive();
      storage->setLogicalWindowPreview(true);
      storage->publishLogicalWindow(regions, cycle);
      storage->unlockLogicalWindowLive();
      std::this_thread::sleep_for(std::chrono::milliseconds(cycle % 5));
      storage->lockLogicalWindowLive();
      storage->setLogicalWindowPreview(false);
      facade->closed = true;
      storage->unlockLogicalWindowLive();
    }
  });
  EXPECT_EQ(facade->lateCalls, 0u);
}

// With the preview off, sectors that region threads left unfinished go through
// the ordinary path on the caller's thread.
TEST_F(LogicalWindowPreviewToggleTest, OrdinaryActivationWorksAfterTurningOff) {
  storage->setLogicalWindowPreview(true);
  storage->publishLogicalWindow({Vec2U(0, 0)}, 1);
  requireReturns("Turning off and activating a sector", [&] {
    storage->lockLogicalWindowLive();
    storage->setLogicalWindowPreview(false);
    storage->activateSector({1, 1});
    EXPECT_TRUE(waitFor([&] { return storage->sectorActive({1, 1}); }));
    storage->unlockLogicalWindowLive();
  });
}

TEST_F(LogicalWindowPreviewToggleTest, TurningOffClosesTheTemplatePool) {
  auto poolFacade = make_shared<PoolFacade>();
  storage = std::make_unique<WorldStorage>(Vec2U(256, 256), File::ephemeralFile(), poolFacade);
  List<Vec2U> regions;
  for (unsigned x = 0; x < 4; ++x) {
    for (unsigned y = 0; y < 4; ++y)
      regions.append(Vec2U(x, y));
  }

  requireReturns("Turning the preview off while threads wait for a template", [&] {
    for (uint64_t cycle = 1; cycle <= 30; ++cycle) {
      poolFacade->closed = false;
      storage->lockLogicalWindowLive();
      storage->lockLogicalWindowLive();
      storage->setLogicalWindowPreview(true);
      storage->publishLogicalWindow(regions, cycle);
      storage->unlockLogicalWindowLive();
      storage->unlockLogicalWindowLive();
      std::this_thread::sleep_for(std::chrono::milliseconds(cycle % 7));

      storage->lockLogicalWindowLive();
      storage->lockLogicalWindowLive();
      storage->setLogicalWindowPreview(false);
      poolFacade->closed = true;
      EXPECT_FALSE(poolFacade->pool.acquireCompute());
      auto usage = poolFacade->pool.usage();
      EXPECT_EQ(usage.computeLeases + usage.commitLeases + usage.waiting + usage.commitWaiting, 0u);
      EXPECT_EQ(usage.idle, 0u);
      storage->unlockLogicalWindowLive();
      storage->unlockLogicalWindowLive();
    }
  });
  EXPECT_EQ(poolFacade->lateCalls, 0u);
  EXPECT_EQ(poolFacade->sharedSlots, 0u);

  poolFacade->closed = false;
  storage->setLogicalWindowPreview(true);
  storage->publishLogicalWindow(regions, 100);
  EXPECT_TRUE(waitFor([&] {
    for (unsigned x = 0; x < 8; ++x) {
      for (unsigned y = 0; y < 8; ++y) {
        if (!sectorActive({x, y}))
          return false;
      }
    }
    return true;
  }));
  requireReturns("Destroying the storage with the preview on", [&] { storage.reset(); });
}

// SectorThreadTerrain on: tile decode finishes without the live lock, so
// another thread can take that lock before the prepared tiles are installed.
TEST_F(LogicalWindowPreviewToggleTest, PreviewOnPreparesTilesWithoutTheLiveLock) {
  storage->setLogicalTilePrepareHold(true);
  storage->setLogicalWindowPreview(true);
  storage->publishLogicalWindow(firstRegions(), 1);

  ASSERT_TRUE(waitFor([&] { return storage->logicalTilePrepareHeld(); }));
  EXPECT_GT(storage->logicalTileLoadsPreparedOutsideLiveLock(), 0u);
  requireReturns("Taking the live lock while tiles are prepared", [&] {
    EXPECT_TRUE(liveLockFreeForAnotherThread());
  });

  storage->setLogicalTilePrepareHold(false);
  ASSERT_TRUE(waitFor([&] { return sectorActive({0, 0}); }));
  EXPECT_TRUE(storage->logicalWindowPreviewEnabled());
}

// SectorThreadTerrain off: loadSector still brings tiles in on the caller, and
// the unlocked prepare path does not run.
TEST_F(LogicalWindowPreviewToggleTest, PreviewOffLoadSectorStaysOnTheLegacyPath) {
  EXPECT_FALSE(storage->logicalWindowPreviewEnabled());
  ASSERT_TRUE(waitFor([&] {
    storage->loadSector({0, 0});
    return storage->sectorLoadLevel({0, 0}) >= SectorLoadLevel::Tiles;
  }));
  EXPECT_GE((uint8_t)storage->sectorLoadLevel({0, 0}), (uint8_t)SectorLoadLevel::Tiles);
  EXPECT_EQ(storage->logicalTileLoadsPreparedOutsideLiveLock(), 0u);
}

// SectorThreadTerrain off: the legacy queue still generates, and publish does
// not start a region runtime. sectorWorkers still names the legacy pool.
TEST_F(LogicalWindowPreviewToggleTest, PreviewOffKeepsTheLegacyQueueAndWorkerPool) {
  EXPECT_FALSE(storage->logicalWindowPreviewEnabled());
  root->configuration()->set("worldThreading", JsonObject{
      {"logicalWindowPreview", false}, {"performanceMode", "aggressive"}, {"sectorWorkers", 8}});

  storage->publishLogicalWindow(firstRegions(), 1);
  EXPECT_EQ(storage->lastLogicalRegionPassDeadlineMilliseconds(), 0u);
  EXPECT_EQ(storage->logicalComputeLeaseLimit(), 0u);

  size_t const workersBefore = worldSectorWorkerPool().getWorkerCount();
  storage->queueSectorActivation({0, 0});
  size_t const queued = storage->generationQueueSize();
  EXPECT_GT(queued, 0u);

  storage->generateQueue({}, 2.0);
  EXPECT_TRUE(storage->generationQueueSize() < queued
      || storage->sectorGenerationLevel({0, 0}).isValid()
      || sectorActive({0, 0}));
  EXPECT_EQ(worldSectorWorkerPool().getWorkerCount(), workersBefore);
  EXPECT_FALSE(storage->logicalWindowPreviewEnabled());
  EXPECT_EQ(storage->lastLogicalRegionPassDeadlineMilliseconds(), 0u);
}

// A published sector that nobody requested may finish generation, then it
// leaves the active set. The requested sector stays active.
TEST_F(LogicalWindowPreviewToggleTest, UnrequestedAdvanceSectorDoesNotStayActive) {
  storage->setLogicalWindowPreview(true);
  storage->publishLogicalWindow(firstRegions(), 1);
  List<WorldStorage::Sector> requested;
  requested.append({0, 0});
  storage->noteSectorRequests(requested);

  bool advanceActiveWithoutRequest = false;
  ASSERT_TRUE(waitFor([&] {
    storage->lockLogicalWindowLive();
    auto level = storage->sectorGenerationLevel({2, 0});
    bool advanceActive = storage->sectorActive({2, 0});
    bool requestedActive = storage->sectorActive({0, 0});
    auto load = storage->sectorLoadLevelOrNone({2, 0});
    storage->unlockLogicalWindowLive();
    if (level && *level == SectorGenerationLevel::Complete && advanceActive)
      advanceActiveWithoutRequest = true;
    return requestedActive && level && *level == SectorGenerationLevel::Complete
        && !advanceActive
        && load >= SectorLoadLevel::Tiles && load < SectorLoadLevel::Loaded;
  }));
  EXPECT_FALSE(advanceActiveWithoutRequest);
  EXPECT_TRUE(sectorActive({0, 0}));
}

// Prefetch loads tiles to advance work. Once the prefetch queue drops the
// sector and nobody requested it, the tiles leave memory before the sector TTL.
TEST_F(LogicalWindowPreviewToggleTest, PrefetchSectorLeavesMemoryWhenNoLongerQueued) {
  storage->queueSectorPrefetch({3, 3});
  storage->generateQueue({}, 2.0);
  ASSERT_TRUE(waitFor([&] {
    storage->generateQueue({}, 0.25);
    auto level = storage->sectorGenerationLevel({3, 3});
    return level && *level >= SectorGenerationLevel::BaseTiles;
  }));
  EXPECT_FALSE(sectorActive({3, 3}));

  ASSERT_TRUE(waitFor([&] {
    storage->tick(0.05f, nullptr);
    return storage->sectorLoadLevelOrNone({3, 3}) == SectorLoadLevel::None;
  }));

  // Leaving memory is not enough. The unload write must still be readable.
  ASSERT_TRUE(waitFor([&] {
    storage->loadSector({3, 3});
    return storage->sectorLoadLevel({3, 3}) >= SectorLoadLevel::Tiles;
  }));
  auto restored = storage->sectorGenerationLevel({3, 3});
  ASSERT_TRUE(restored);
  EXPECT_GE(*restored, SectorGenerationLevel::BaseTiles);
}
