#pragma once

#include "StarConfiguration.hpp"
#include "StarFile.hpp"
#include "StarImage.hpp"
#include "StarRoot.hpp"
#include "StarStagehand.hpp"
#include "StarStagehandDatabase.hpp"
#include "StarUniverseServer.hpp"
#include "StarWorldGenerationTestDirectory.hpp"
#include "StarWorldServer.hpp"
#include "StarWorldServerThread.hpp"
#include "StarWorldTemplate.hpp"

#include "gtest/gtest.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <future>
#include <memory>
#include <thread>

namespace Star::Test {

// Runs a real WorldServer, its WorldServerThread and its region threads on
// first-party fixture files. No installed game assets are needed.
class LogicalWindowTestWorld : public testing::Test {
protected:
  // Generous, because sanitizer builds generate slowly.
  static constexpr auto HangLimit = std::chrono::seconds(60);

  GenerationTestDirectory source;
  GenerationTestDirectory storageDirectory;
  GenerationTestDirectory universeDirectory;
  std::unique_ptr<Root> root;
  std::unique_ptr<UniverseServer> universe;
  WorldServerPtr server;
  std::unique_ptr<WorldServerThread> thread;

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
        {"configurationVersion", 1}, {"serverFidelity", "medium"},
        {"clearUniverseFiles", false}, {"maxPlayers", 1}, {"maxTeamSize", 1},
        {"safe", JsonObject{{"allowRemoteAssets", false}}}};
    settings.logLevel = LogLevel::Error;
    settings.quiet = false;
    settings.includeUGC = false;
    root = std::make_unique<Root>(settings);
    // Region threads swallow exceptions. Fail here if the fixture is incomplete.
    ASSERT_NO_THROW(root->entityFactory());
  }

  void TearDown() override {
    requireReturns("Stopping the world", [&] {
      if (thread)
        thread->stop();
      thread.reset();
      server.reset();
      // World scripts keep callbacks that point to the universe.
      universe.reset();
    });
    root.reset();
    EXPECT_EQ(RootBase::singletonPtr(), nullptr);
  }

  void setPreview(bool enabled) {
    root->configuration()->set("worldThreading", JsonObject{{"logicalWindowPreview", enabled}});
  }

  void createWorld(IODevicePtr const& storage = File::ephemeralFile()) {
    // Wide enough for regions outside the halo of the first ones.
    server = make_shared<WorldServer>(Vec2U(2048, 256), storage);
    thread = std::make_unique<WorldServerThread>(server, InstanceWorldId("fixture"));
  }

  // Not started. World scripts need one for their universe callbacks.
  void createUniverse() {
    universe = std::make_unique<UniverseServer>(universeDirectory.path(), true);
  }

  virtual String worldScript() const { return ""; }
  virtual String stagehandScript() const { return ""; }

  virtual void writeAssets() {
    source.write("preload.config", "[]");
    source.write("_metadata", "{\"name\":\"logical-window-fixture\"}");
    source.write("client.config",
        R"({"defaultFootstepSound": "", "windowMonitoringBorder": 0, "presenceEntityMonitoringBorder": 0})");
    source.write("metamaterials.config", "[]");
    source.write("humanoid.config", "{\"humanoidTiming\":{}}");
    source.write("worldstorage.config",
        "{\"sectorTimeToLive\":[60,60],\"generationQueueTimeToLive\":60,\"forceUnloadTries\":1}");
    source.write("versioning.config", R"({"WorldMetadata": 1})");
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
    source.write("universe_server.config", R"({
      "updateMeasureWindow": 0.5, "fidelityDecrementScore": -5, "fidelityIncrementScore": 5,
      "worldStorageInterval": 60000,
      "luaGcPause": 1.5, "luaGcStepMultiplier": 1.0,
      "scriptContexts": {}, "commandProcessorScripts": [], "speciesShips": {},
      "workerPoolThreads": 1, "networkWorkerThreads": 1
    })");
    source.write("celestial.config", R"({
      "planetOrbitalLevels": 1, "satelliteOrbitalLevels": 1, "chunkSize": 1,
      "xyCoordRange": [0, 1], "zCoordRange": [0, 1],
      "systemProbability": 0, "constellationProbability": 0,
      "constellationLineCountRange": [0, 0], "constellationMaxTries": 0,
      "maximumConstellationLineLength": 0, "minimumConstellationLineLength": 0,
      "minimumConstellationMagnitude": 0, "minimumConstellationLineCloseness": 0,
      "systemTypes": {}, "systemTypePerlin": {"type": "perlin"}, "systemTypeBins": [],
      "planetaryTypes": {}, "satelliteTypes": {}, "commitInterval": 60
    })");
    auto celestial = File::relativeTo(source.path(), "celestial");
    File::makeDirectory(celestial);
    File::writeFile(String(R"({
      "planetarySuffixes": [], "satelliteSuffixes": [],
      "systemPrefixNames": [], "systemNames": [], "systemSuffixNames": []
    })"), File::relativeTo(celestial, "names.config"));
    source.write("worldserver.config", R"({
      "scriptContexts": {"fixture": ["/world.lua"]},
      "luaGcPause": 1.5, "luaGcStepMultiplier": 1.0,
      "fallingBlocksImmediateUpwardPropogateProbability": 0,
      "tileEntityBreakCheckInterval": 1,
      "spawnDungeonRetries": 1,
      "playerActiveRegionPad": [0, 0],
      "playerStartInitialGenRadius": 8,
      "playerStartRegionSize": [2, 4],
      "playerStartRegionMaximumTries": 1,
      "playerStartRegionMaximumVerticalSearch": 4,
      "playerSpaceStartRegionSize": [2, 4],
      "playerSpaceStartDistanceIncrement": 4,
      "playerSpaceStartMaximumTries": 2,
      "worldEdgeForceRegionHeight": 1, "worldEdgeForceRegionForce": 1, "worldEdgeForceRegionVelocity": 1,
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
    source.write("spawning.config", R"({
      "spawnGroups": {}, "defaultActive": false, "spawnCellSize": 32,
      "spawnCellMinimumEmptyTiles": 1, "spawnCellMinimumLiquidTiles": 1,
      "spawnCellMinimumNearSurfaceTiles": 1, "spawnCellMinimumNearCeilingTiles": 1,
      "spawnCellMinimumAirTiles": 1, "spawnCellMinimumExposedTiles": 1,
      "spawnCellNearSurfaceDistance": 1, "spawnCellNearCeilingDistance": 1,
      "minimumDayLevel": 0, "minimumLiquidLevel": 0, "spawnCheckResolution": 1,
      "spawnSurfaceCheckDistance": 1, "spawnCeilingCheckDistance": 1,
      "spawnProhibitedCheckPadding": 1, "spawnCellLifetime": 10, "windowActivationBorder": 0
    })");
    source.write("liquids.config", R"({
      "backgroundDrain": 0,
      "liquidEngineParameters": {
        "lateralMoveFactor": 0, "spreadOverfillUpFactor": 0, "spreadOverfillLateralFactor": 0,
        "spreadOverfillDownFactor": 0, "pressureEqualizeFactor": 0, "pressureMoveFactor": 0,
        "maximumPressureLevelImbalance": 0, "minimumLivenPressureChange": 0,
        "minimumLivenLevelChange": 0, "minimumLiquidLevel": 0, "interactTransformationLevel": 0
      }
    })");
    source.write("lighting.config", R"({"intensity": {
      "spreadPasses": 1, "spreadMaxAir": 1, "spreadMaxObstacle": 1,
      "pointMaxAir": 1, "pointMaxObstacle": 1, "pointObstacleBoost": 1
    }})");
    source.write("codex.config", "{}");
    source.write("universeflags.config", "{}");
    source.write("sky.config", R"({"stars": {"frames": 1, "list": [], "hyperlist": []}, "dayTransitionTime": 1})");
    source.write("world_template.config", R"({
      "playerStartSearchYRange": 1, "playerStartSearchTries": 1,
      "playerStartFreeBlocksRadius": 1, "playerStartFreeBlocksHeight": 1,
      "biomeTransitionThreshold": 0.75, "defaultGravity": 80,
      "customTerrainBlendSize": 1, "customTerrainBlendWeight": 1,
      "blockCacheSize": 1024
    })");
    source.write("weather.config", R"({"weatherCooldownTime": 1, "weatherWarmupTime": 1})");
    // A floating dungeon world with one empty room that covers several sectors.
    source.write("dungeon_worlds.config", R"({"fixture": {
      "worldSize": [512, 256], "gravity": 80, "dungeonBaseHeight": 64, "primaryDungeon": "fixture",
      "ambientLightLevel": [0, 0, 0], "worldEdgeForceRegions": "None"
    }})");
    source.write("fixture.dungeon", R"({
      "metadata": {"name": "fixture", "species": "", "anchor": ["room"], "gravity": 0},
      "tiles": [{"value": [255, 255, 255, 255], "brush": [["clear"]]}],
      "parts": [{"name": "room", "rules": [], "def": ["image", "room.png"]}]
    })");
    Image::filled({96, 64}, Vec4B::filled(255)).writePng(
        File::open(File::relativeTo(source.path(), "room.png"), IOMode::Write | IOMode::Truncate));
    source.write("world.lua", worldScript());
    source.write("fixture.stagehand", R"({"type": "fixture", "scripts": ["/stagehand.lua"], "scriptDelta": 1})");
    source.write("stagehand.lua", stagehandScript());
  }

  // A stuck thread cannot be recovered. End the process so the suite reports a
  // failure instead of hanging.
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
};

}
