#include "StarFile.hpp"
#include "StarMaterialTypes.hpp"
#include "StarRoot.hpp"
#include "StarThread.hpp"
#include "StarWorldGenerationTestDirectory.hpp"
#include "StarWorldStorage.hpp"

#include <chrono>
#include <cstdio>
#include <functional>
#include <future>
#include <thread>

#include "gtest/gtest.h"

using namespace Star;

namespace {

constexpr auto HangLimit = std::chrono::seconds(10);

struct RecordingFacade : WorldGeneratorFacade {
  ServerTileSectorArray::Sector watched{2, 2};
  bool stopBeforeFinalize = false;
  List<SectorGenerationLevel> watchedLevels;

  SectorGenerationResult generateSectorLevel(WorldStorage*, Sector const& sector,
      SectorGenerationLevel level, bool) override {
    if (sector == watched)
      watchedLevels.append(level);
    if (stopBeforeFinalize && (level == SectorGenerationLevel::Finalize || level == SectorGenerationLevel::Terraform))
      return SectorGenerationResult{false, {}};
    return SectorGenerationResult{true, {}};
  }
  void sectorLoadLevelChanged(WorldStorage*, Sector const&, SectorLoadLevel) override {}
  void terraformSector(WorldStorage*, Sector const&) override {}
  void initEntity(WorldStorage*, EntityId, EntityPtr const&) override {}
  void destructEntity(WorldStorage*, EntityPtr const&) override {}
  bool entityKeepAlive(WorldStorage*, EntityPtr const&) const override { return false; }
  bool entityPersistent(WorldStorage*, EntityPtr const&) const override { return false; }
  RpcPromise<Vec2I> enqueuePlacement(List<BiomeItemDistribution>, Maybe<DungeonId>) override {
    return RpcPromise<Vec2I>::createFailed("fixture has no placements");
  }
};

class WorldStorageDiskThreadTest : public testing::Test {
protected:
  Star::Test::GenerationTestDirectory source;
  Star::Test::GenerationTestDirectory storageDirectory;
  std::unique_ptr<Root> root;
  shared_ptr<RecordingFacade> facade;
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
    settings.quiet = true;
    settings.includeUGC = false;
    root = std::make_unique<Root>(settings);
    ASSERT_NO_THROW(root->entityFactory());

    facade = make_shared<RecordingFacade>();
    storage = std::make_unique<WorldStorage>(Vec2U(256, 256), File::ephemeralFile(), facade);
  }

  void TearDown() override {
    if (storage)
      storage->setDiskWriteHold(false);
    storage.reset();
    root.reset();
    EXPECT_EQ(RootBase::singletonPtr(), nullptr);
  }

  void writeAssets() {
    source.write("preload.config", "[]");
    source.write("_metadata", "{\"name\":\"world-storage-disk-fixture\"}");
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

  static bool waitFor(std::function<bool()> ready) {
    auto deadline = std::chrono::steady_clock::now() + HangLimit;
    while (std::chrono::steady_clock::now() < deadline) {
      if (ready())
        return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
  }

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
};

}

// A later load must see the tiles of a write that is compressed and not yet
// inserted. Installation stays on the caller.
TEST_F(WorldStorageDiskThreadTest, ReloadSeesAWriteThatIsStillPending) {
  ServerTileSectorArray::Sector sector{1, 1};
  ASSERT_TRUE(waitFor([&] {
    storage->loadSector(sector);
    return storage->sectorLoadLevel(sector) >= SectorLoadLevel::Tiles;
  }));
  Vec2I tilePos = storage->tileArray()->sectorRegion(sector).min();
  storage->tileArray()->modifyTile(tilePos)->foreground = StructureMaterialId;

  storage->setDiskWriteHold(true);
  storage->unloadAll(true);
  ASSERT_TRUE(waitFor([&] { return storage->diskWriteHeld(); }));

  requireReturns("Reloading a sector while its write is pending", [&] {
    ASSERT_TRUE(waitFor([&] {
      storage->loadSector(sector);
      return storage->sectorLoadLevel(sector) >= SectorLoadLevel::Tiles;
    }));
  });
  EXPECT_EQ(storage->tileArray()->tile(tilePos).foreground, StructureMaterialId);
  EXPECT_TRUE(storage->diskWriteHeld());

  storage->setDiskWriteHold(false);
  WorldChunks chunks;
  requireReturns("Reading chunks after the held write", [&] {
    chunks = storage->readChunks();
  });
  storage.reset();

  storage = std::make_unique<WorldStorage>(chunks, facade);
  ASSERT_TRUE(waitFor([&] {
    storage->loadSector(sector);
    return storage->sectorLoadLevel(sector) >= SectorLoadLevel::Tiles;
  }));
  EXPECT_EQ(storage->tileArray()->tile(tilePos).foreground, StructureMaterialId);
}

// A saved sector below Complete resumes at the next generation level. A
// Complete sector is not generated again.
TEST_F(WorldStorageDiskThreadTest, SavedSectorBelowCompleteResumesGeneration) {
  ServerTileSectorArray::Sector sector = facade->watched;
  facade->stopBeforeFinalize = true;
  storage->activateSector(sector);
  ASSERT_TRUE(waitFor([&] {
    auto level = storage->sectorGenerationLevel(sector);
    return level && *level == SectorGenerationLevel::CaveLiquid;
  }));

  storage->lockPreviewOffGeneration();
  storage->unloadAll(true);
  storage->unlockPreviewOffGeneration();
  facade->watchedLevels.clear();
  facade->stopBeforeFinalize = false;

  storage->activateSector(sector);
  ASSERT_TRUE(waitFor([&] {
    auto level = storage->sectorGenerationLevel(sector);
    return level && *level == SectorGenerationLevel::Complete;
  }));
  ASSERT_FALSE(facade->watchedLevels.empty());
  EXPECT_TRUE(facade->watchedLevels.first() == SectorGenerationLevel::Finalize);
  EXPECT_TRUE(storage->sectorGenerationLevel(sector) == SectorGenerationLevel::Complete);

  storage->lockPreviewOffGeneration();
  storage->unloadAll(true);
  storage->unlockPreviewOffGeneration();
  facade->watchedLevels.clear();
  storage->activateSector(sector);
  ASSERT_TRUE(waitFor([&] {
    auto level = storage->sectorGenerationLevel(sector);
    return level && *level == SectorGenerationLevel::Complete;
  }));
  EXPECT_TRUE(facade->watchedLevels.empty());
  EXPECT_TRUE(storage->sectorGenerationLevel(sector) == SectorGenerationLevel::Complete);
}
