#include "StarBiomePlacement.hpp"
#include "StarLogicalSectorPerformanceBudget.hpp"
#include "StarLogicalWindowTestWorld.hpp"
#include "StarThread.hpp"
#include "StarSkyParameters.hpp"
#include "StarWorldGeneration.hpp"
#include "StarWorldParameters.hpp"
#include "StarWorldTemplate.hpp"
#include "StarNetPackets.hpp"
#include "StarWorldClientState.hpp"

using namespace Star;

namespace {

class LogicalWindowSectorTableTest : public Star::Test::LogicalWindowTestWorld {
protected:
  bool regionActive(RectI const& region) {
    server->lockLogicalWindowLive();
    bool active = server->regionActive(region);
    server->unlockLogicalWindowLive();
    return active;
  }

  void setThreading(bool preview, char const* performanceMode, unsigned sectorWorkers = 0) {
    root->configuration()->set("worldThreading", JsonObject{
        {"logicalWindowPreview", preview},
        {"performanceMode", performanceMode},
        {"sectorWorkers", sectorWorkers}});
  }

  // With workers and the preview off, generateRegion only queues the sector.
  bool waitForRegion(RectI const& region) {
    return waitFor([&] { return regionActive(region); });
  }
};

}

// Every generated region adds sectors to the table while the threads of the
// regions before it still visit their complete sectors. The caller holds no
// lock, like the one that creates a world. Only ThreadSanitizer can see an
// unlocked lookup here; without it this checks that all regions finish.
TEST_F(LogicalWindowSectorTableTest, RegionsGenerateWhileTheSectorTableGrows) {
  // The sector worker pool is created once. Ask for workers before the first
  // world, so a later preview-off test still has them.
  setThreading(true, "aggressive", 8);
  requireReturns("Generating regions across the world", [&] {
    createWorld();
    for (int x = 16; x < 2048; x += 384) {
      for (int y : {16, 144})
        server->generateRegion(RectI::withSize({x, y}, {1, 1}));
      EXPECT_TRUE(regionActive(RectI::withSize({x, 16}, {1, 1})));
    }
  });
}

TEST_F(LogicalWindowSectorTableTest, NewWorldUsesBudgetLeasesAndFollowsAModeChange) {
  unsigned const cores = Thread::numberOfProcessors();
  for (auto const* mode : {"legacy", "adaptive", "aggressive", "dynamic"}) {
    setThreading(true, mode);
    requireReturns("Creating a world for the template pool", [&] { createWorld(); });
    auto const budget = logicalSectorPerformanceBudget(mode, cores);
    EXPECT_EQ(server->logicalComputeLeaseLimit(), budget.computeLeases) << mode;

    setThreading(true, "aggressive");
    EXPECT_EQ(server->logicalComputeLeaseLimit(),
        logicalSectorPerformanceBudget("aggressive", cores).computeLeases) << mode;

    requireReturns("Stopping the world", [&] {
      if (thread)
        thread->stop();
      thread.reset();
      server.reset();
    });
  }
}

TEST_F(LogicalWindowSectorTableTest, RegionPassDeadlineMatchesBudgetWhenPreviewIsOn) {
  unsigned const cores = Thread::numberOfProcessors();
  // createWorld generates the spawn halo and then stops the region runtime.
  // {16, 16} is inside that halo, so a later generateRegion can return while
  // the new runtime still holds its initial 4 ms. {512, 16} is outside the
  // halo: generateRegion waits until a published pass records the budget and
  // finishes that sector.
  RectI const region = RectI::withSize({512, 16}, {1, 1});
  for (auto const* mode : {"legacy", "adaptive", "aggressive", "dynamic"}) {
    setThreading(true, mode);
    requireReturns("Creating a world for the region deadline", [&] { createWorld(); });
    EXPECT_TRUE(server->logicalWindowPreviewEnabled()) << mode;
    EXPECT_FALSE(regionActive(region)) << mode;
    requireReturns("Generating with the region deadline", [&] {
      server->generateRegion(region);
    });
    auto const budget = logicalSectorPerformanceBudget(mode, cores);
    EXPECT_EQ(server->lastLogicalRegionPassDeadlineMilliseconds(), budget.regionPassDeadlineMilliseconds) << mode;

    requireReturns("Stopping the world", [&] {
      if (thread)
        thread->stop();
      thread.reset();
      server.reset();
    });
  }
}

TEST_F(LogicalWindowSectorTableTest, PreviewOffComputesCaveLiquidAndFinalizeOnWorkers) {
  setThreading(false, "aggressive", 8);
  requireReturns("Generating with CaveLiquid and Finalize off the world thread", [&] {
    createWorld();
    server->generateRegion(RectI::withSize({16, 16}, {1, 1}));
  });
  EXPECT_FALSE(server->logicalWindowPreviewEnabled());
  EXPECT_TRUE(waitForRegion(RectI::withSize({16, 16}, {1, 1})));
  // The pool is process-wide and keeps the size chosen on first use. This
  // suite asks for workers before any world starts, so the two stages must
  // have run on them.
  ASSERT_GT(worldSectorWorkerPool().getWorkerCount(), 0u);
  EXPECT_GT(server->ownerStagesComputedOnWorkers(), 0u);
}

TEST_F(LogicalWindowSectorTableTest, PreviewOnDoesNotUseOwnerStageWorkers) {
  setPreview(true);
  requireReturns("Generating with the logical window preview", [&] {
    createWorld();
    server->generateRegion(RectI::withSize({512, 16}, {1, 1}));
  });
  EXPECT_TRUE(server->logicalWindowPreviewEnabled());
  EXPECT_TRUE(regionActive(RectI::withSize({512, 16}, {1, 1})));
  EXPECT_EQ(server->ownerStagesComputedOnWorkers(), 0u);
}

TEST_F(LogicalWindowSectorTableTest, PreviewOffReloadsSavedCompleteSectors) {
  setThreading(false, "aggressive", 8);
  String path = File::relativeTo(storageDirectory.path(), "saved-world");
  // The fixture world is 2048x256 and has no terrain layout, so init starts
  // at (0, 128) and queues that point padded by playerStartInitialGenRadius 8.
  // {16, 16} is a different sector. Preview off returns from createWorld
  // before the halo is Complete, and waiting only for {16, 16} can save the
  // halo below CaveLiquid. The reload then finishes those sectors on workers.
  RectI const requested = RectI::withSize({16, 16}, {1, 1});
  RectI const spawnHalo = RectI::integral(RectF(Vec2F(0.0f, 128.0f), Vec2F(0.0f, 128.0f))).padded(8);
  requireReturns("Generating a world that will be saved", [&] {
    createWorld(File::open(path, IOMode::ReadWrite));
    server->generateRegion(requested);
  });
  EXPECT_TRUE(waitForRegion(requested));
  EXPECT_TRUE(waitForRegion(spawnHalo));
  ASSERT_GT(worldSectorWorkerPool().getWorkerCount(), 0u);
  EXPECT_GT(server->ownerStagesComputedOnWorkers(), 0u);
  requireReturns("Stopping the saved world", [&] {
    if (thread)
      thread->stop();
    thread.reset();
    server.reset();
  });

  requireReturns("Reloading the saved world", [&] {
    // createWorld writes a new database and clears the file. Open the saved
    // world so Complete sectors come back from disk.
    server = make_shared<WorldServer>(File::open(path, IOMode::ReadWrite));
    thread = std::make_unique<WorldServerThread>(server, InstanceWorldId("fixture"));
    server->generateRegion(requested);
  });
  EXPECT_TRUE(waitForRegion(requested));
  EXPECT_TRUE(waitForRegion(spawnHalo));
  // A Complete sector comes back from disk. CaveLiquid and Finalize do not run again.
  EXPECT_EQ(server->ownerStagesComputedOnWorkers(), 0u);
}

// With the preview off and workers, the generation thread runs generateQueue.
// The queue asks for CaveLiquid and Finalize without waiting, so those stages
// must finish on the workers after the region is signalled.
TEST_F(LogicalWindowSectorTableTest, PreviewOffQueueFinishesCaveLiquidAndFinalizeOnWorkers) {
  setThreading(false, "aggressive", 8);
  RectI const region = RectI::withSize({512, 16}, {1, 1});
  requireReturns("Starting a world whose queue will generate a far region", [&] {
    createWorld();
    EXPECT_FALSE(regionActive(region));
    thread->start();
    thread->executeAction([&](WorldServerThread*, WorldServer* world) {
      world->signalRegion(region);
    });
  });
  ASSERT_TRUE(waitFor([&] {
    if (thread->serverErrorOccurred())
      return true;
    bool active = false;
    thread->executeAction([&](WorldServerThread*, WorldServer* world) {
      active = world->regionActive(region);
    });
    return active;
  }));
  EXPECT_FALSE(thread->serverErrorOccurred());
  bool active = false;
  uint64_t stages = 0;
  thread->executeAction([&](WorldServerThread*, WorldServer* world) {
    active = world->regionActive(region);
    stages = world->ownerStagesComputedOnWorkers();
  });
  EXPECT_TRUE(active);
  ASSERT_GT(worldSectorWorkerPool().getWorkerCount(), 0u);
  EXPECT_GT(stages, 0u);
}

TEST_F(LogicalWindowSectorTableTest, PreviewOffComputesBaseTilesAndFinalizeOnWorkers) {
  setThreading(false, "aggressive", 8);
  requireReturns("Generating with BaseTiles off the requesting thread", [&] {
    createWorld();
    server->generateRegion(RectI::withSize({16, 16}, {1, 1}));
  });
  EXPECT_FALSE(server->logicalWindowPreviewEnabled());
  EXPECT_TRUE(waitForRegion(RectI::withSize({16, 16}, {1, 1})));
  ASSERT_GT(worldSectorWorkerPool().getWorkerCount(), 0u);
  EXPECT_GT(server->baseTilesComputedOnWorkers(), 0u);
  EXPECT_GT(server->ownerStagesComputedOnWorkers(), 0u);
}

TEST_F(LogicalWindowSectorTableTest, PreviewOffFloatingDungeonComputesFinalizeOnWorkers) {
  setThreading(false, "aggressive", 8);
  requireReturns("Creating a floating dungeon world with the preview off", [&] {
    auto worldTemplate = make_shared<WorldTemplate>(generateFloatingDungeonWorldParameters("fixture"), SkyParameters(), 1);
    server = make_shared<WorldServer>(worldTemplate, File::ephemeralFile());
    thread = std::make_unique<WorldServerThread>(server, InstanceWorldId("fixture"));
  });
  EXPECT_FALSE(server->logicalWindowPreviewEnabled());
  ASSERT_GT(worldSectorWorkerPool().getWorkerCount(), 0u);
  ASSERT_TRUE(waitFor([&] { return server->ownerStagesComputedOnWorkers() > 0u; }));
  EXPECT_GT(server->ownerStagesComputedOnWorkers(), 0u);
}

TEST_F(LogicalWindowSectorTableTest, PreviewOffKeepsLegacyGeneration) {
  setThreading(false, "aggressive", 8);
  requireReturns("Generating with SectorThreadTerrain off", [&] {
    createWorld();
    server->generateRegion(RectI::withSize({16, 16}, {1, 1}));
  });
  EXPECT_FALSE(server->logicalWindowPreviewEnabled());
  EXPECT_TRUE(waitForRegion(RectI::withSize({16, 16}, {1, 1})));
  EXPECT_EQ(server->lastLogicalRegionPassDeadlineMilliseconds(), 0u);
  // The unused template pool is still sized at world creation. The legacy
  // queue and sectorWorkers pool are the path that generated this region.
  EXPECT_EQ(server->logicalComputeLeaseLimit(),
      logicalSectorPerformanceBudget("aggressive", Thread::numberOfProcessors()).computeLeases);
}

// The default fixture world has no biome layout, so it never asks the factory
// to generate. This world has open ground, and its biome places a microdungeon
// on the first air tile above that ground.
class LogicalWindowMicroDungeonFactoryTest : public Star::Test::LogicalWindowTestWorld {
protected:
  void writeAssets() override {
    LogicalWindowTestWorld::writeAssets();
    source.write("terrestrial_worlds.config", R"({"useSecondaryEnvironmentBiomeIndex": false})");
    source.write("surface.terrain", R"({"name": "surface", "type": "flatSurface"})");
    source.write("none.terrain", R"({"name": "none", "type": "constant", "value": -1})");
    Json damageTable = JsonObject{{"damageFactors", JsonObject()}, {"damageRecovery", 1}};
    source.write("dungeonblock.material", Json(JsonObject{{"materialName", "dungeonblock"}, {"materialId", 1},
        {"category", "fixture"}, {"damageTable", damageTable}}).printJson());
    source.write("dungeonbiome.biome", Json(JsonObject{{"name", "dungeonbiome"}, {"friendlyName", "dungeonbiome"},
        {"mainBlock", "dungeonblock"},
        {"surfacePlaceables", JsonObject{{"items", JsonArray{JsonObject{
            {"mode", "floor"}, {"type", "microdungeon"},
            {"distribution", JsonObject{{"type", "random"}, {"blockProbability", 1}}},
            {"microdungeons", JsonArray{"surfaceroom"}}}}}}}}).printJson());
    // A sector plan only accepts a dungeon that fits in the sector padded by
    // 31 tiles. The floating-world room is 96 tiles wide and does not fit.
    source.write("surfaceroom.dungeon", R"({
      "metadata": {"name": "surfaceroom", "species": "", "anchor": ["room"], "gravity": 0},
      "tiles": [{"value": [255, 255, 255, 255], "brush": [["clear"]]}],
      "parts": [{"name": "room", "rules": [], "def": ["image", "surfaceroom.png"]}]
    })");
    Image::filled({8, 8}, Vec4B::filled(255)).writePng(
        File::open(File::relativeTo(source.path(), "surfaceroom.png"), IOMode::Write | IOMode::Truncate));
  }
};

// A network client receives ready sectors. A byte budget of one byte still
// sends the first sector, and leaves the rest pending for a later update.
TEST_F(LogicalWindowSectorTableTest, NetworkClientHonorsSectorAndByteBudgets) {
  setThreading(false, "legacy", 0);
  source.write("worldserver.config", R"({
    "scriptContexts": {"fixture": ["/world.lua"]},
    "luaGcPause": 1.5, "luaGcStepMultiplier": 1.0,
    "fallingBlocksImmediateUpwardPropogateProbability": 0,
    "tileEntityBreakCheckInterval": 1,
    "spawnDungeonRetries": 1,
    "playerActiveRegionPad": [2, 2],
    "playerStartInitialGenRadius": 8,
    "playerStartRegionSize": [2, 4],
    "playerStartRegionMaximumTries": 1,
    "playerStartRegionMaximumVerticalSearch": 4,
    "playerSpaceStartRegionSize": [2, 4],
    "playerSpaceStartDistanceIncrement": 4,
    "playerSpaceStartMaximumTries": 2,
    "worldEdgeForceRegionHeight": 1, "worldEdgeForceRegionForce": 1, "worldEdgeForceRegionVelocity": 1,
    "sectorSendBudgetPerClient": 8,
    "sectorSendByteBudgetPerClient": 1,
    "interpolationSettings": {
      "local": {"entityUpdateDelta": 1}, "normal": {"entityUpdateDelta": 1}
    },
    "fidelitySettings": {"medium": {
      "wiringUpdate": [1, 0], "liquidUpdate": [1, 0], "fallingBlocksUpdate": [1, 0],
      "blockDamageUpdate": [1, 0], "worldStorageTick": [1, 0], "worldStorageGenerate": [1, 0],
      "environmentUpdate": [1, 0],
      "worldStorageGenerationLevelLimit": 1, "worldStorageGenerationTimeLimit": 1,
      "worldStoragePrefetchPad": 0
    }}
  })");
  root->reload();
  requireReturns("Creating a world for the send budget", [&] { createWorld(); });
  RectI const region = RectI::withSize({16, 16}, {96, 64});
  server->generateRegion(region);
  ASSERT_TRUE(waitForRegion(region));
  ASSERT_TRUE(server->addClient(1, SpawnTargetPosition(Vec2F(40, 40)), true, true, NetCompatibilityRules()));
  // The client asks for the sectors in its window. Without that request the
  // server has nothing to send, and the byte cap is never exercised.
  server->handleIncomingPackets(1, {make_shared<WorldStartAcknowledgePacket>()});
  WorldClientState clientState;
  clientState.setWindow(region);
  server->handleIncomingPackets(1, {make_shared<WorldClientStateUpdatePacket>(clientState.writeDelta())});

  auto countTileArrays = [&]() {
    unsigned count = 0;
    for (auto const& packet : server->getOutgoingPackets(1)) {
      if (packet->type() == PacketType::TileArrayUpdate)
        ++count;
    }
    return count;
  };
  server->getOutgoingPackets(1);

  unsigned firstUpdate = 0;
  ASSERT_TRUE(waitFor([&] {
    server->update(0.1f);
    firstUpdate = countTileArrays();
    return firstUpdate > 0;
  }));
  EXPECT_EQ(firstUpdate, 1u);

  unsigned later = 0;
  ASSERT_TRUE(waitFor([&] {
    server->update(0.1f);
    later += countTileArrays();
    return later > 0;
  }));
  EXPECT_GE(later, 1u);
}

TEST_F(LogicalWindowMicroDungeonFactoryTest, PreviewOffComputesMicroDungeonFactoryOnWorkers) {
  root->configuration()->set("worldThreading", JsonObject{
      {"logicalWindowPreview", false},
      {"performanceMode", "aggressive"},
      {"sectorWorkers", 8}});
  // flatSurface is terrain while y is below the layer base height. The first
  // air tile is that height, and floor microdungeons are selected there.
  constexpr int SurfaceY = 100;
  RectI const surfaceRegion = RectI::withSize({1600, SurfaceY}, {1, 1});
  requireReturns("Generating a world whose biome places a microdungeon", [&] {
    TerrestrialWorldParameters::TerrestrialRegion region;
    region.biome = "dungeonbiome";
    region.blockSelector = "surface";
    for (auto selector : {&region.fgCaveSelector, &region.bgCaveSelector, &region.fgOreSelector, &region.bgOreSelector, &region.subBlockSelector})
      *selector = "none";
    auto layer = [&](int bottom) {
      TerrestrialWorldParameters::TerrestrialLayer result{};
      result.layerMinHeight = bottom;
      result.layerBaseHeight = SurfaceY;
      result.primaryRegion = region;
      result.primarySubRegion = region;
      result.secondaryRegionSizeRange = Vec2F(1, 1);
      result.subRegionSizeRange = Vec2F(0.1f, 0.1f);
      return result;
    };
    auto parameters = make_shared<TerrestrialWorldParameters>();
    parameters->typeName = "fixture";
    parameters->primaryBiome = "dungeonbiome";
    parameters->worldSize = Vec2U(2048, 256);
    parameters->gravity = 80;
    parameters->blendSize = 30;
    parameters->beamUpRule = BeamUpRule::Surface;
    parameters->coreLayer = layer(0);
    parameters->subsurfaceLayer = layer(32);
    parameters->surfaceLayer = layer(64);
    parameters->atmosphereLayer = layer(192);
    parameters->spaceLayer = layer(224);
    server = make_shared<WorldServer>(make_shared<WorldTemplate>(parameters, SkyParameters(), 1), File::ephemeralFile());
    thread = std::make_unique<WorldServerThread>(server, InstanceWorldId("fixture"));
    server->generateRegion(surfaceRegion);
  });
  EXPECT_FALSE(server->logicalWindowPreviewEnabled());
  ASSERT_GT(worldSectorWorkerPool().getWorkerCount(), 0u);
  ASSERT_TRUE(waitFor([&] { return server->regionActive(surfaceRegion); }));
  EXPECT_GT(server->baseTilesComputedOnWorkers(), 0u);
  EXPECT_GT(server->microDungeonFactoriesComputedOnWorkers(), 0u);
  unsigned dungeonTiles = 0;
  for (int x = 1568; x < 1632; ++x) {
    for (int y = 64; y < 160; ++y) {
      if (server->dungeonId({x, y}) != NoDungeonId)
        ++dungeonTiles;
    }
  }
  EXPECT_GT(dungeonTiles, 0u);
}
