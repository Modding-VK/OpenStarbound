#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarRoot.hpp"
#include "StarWorldGenerationPrefetchPlan.hpp"
#include "StarWorldGenerationPrefetchWsVivoWorldStorageHost.hpp"
#include "StarWorldGenerationStreamingScenario.hpp"

#include <cstdio>
#include <cstring>

using namespace Star;

namespace {

WorldGenerationStreamingScenario makeFixedScenario() {
  WorldGenerationStreamingScenario scenario;
  scenario.seed = 0x05b01ULL;
  scenario.configFingerprint = 0xc0ffee01ULL;
  scenario.modsFingerprint = 0x6d0d00ULL;
  scenario.saveFingerprint = 0x5a5e01ULL;
  scenario.label = "val01-route-save-cloud";
  scenario.route = {
      {0, 0, 0, false},
      {1, 10, 0, false},
      {2, 20, 0, true},
      {3, 30, 2, false},
      {4, 40, 0, false},
      {5, 50, 0, false},
      {6, 60, 0, false},
      {7, 70, 0, false},
      {1, 80, 0, false},
  };
  return scenario;
}

void usage(char const* argv0) {
  std::printf(
      "usage: %s <assetDirectory> <storageDir>\n"
      "Desktop Prefetch/WS vivo: PrefetchPlan/Scenario → queueSectorPrefetch →\n"
      "generateQueue → BaseTiles on scratch .world under storageDir.\n"
      "Zero mouse. Programs intocado. DenseUint32 off.\n"
      "Sandbox only (never storage-instalaveis / Programs).\n",
      argv0);
}

}

int main(int argc, char** argv) {
  std::printf("world_generation_prefetch_ws_vivo_probe\n");
  if (argc < 3) {
    usage(argv[0]);
    return 2;
  }

  String assetDirectory(argv[1]);
  String storageDir(argv[2]);

  try {
    if (!File::isDirectory(storageDir))
      File::makeDirectoryRecursive(storageDir);

    Root::Settings settings{};
    settings.assetsSettings.assetTimeToLive = 60.0f;
    settings.assetsSettings.audioDecompressLimit = 0.0f;
    settings.assetsSettings.workerPoolSize = 0;
    settings.assetDirectories = {assetDirectory};
    settings.storageDirectory = storageDir;
    settings.defaultConfiguration = JsonObject{{"configurationVersion", 1}};
    settings.logLevel = LogLevel::Error;
    settings.quiet = true;
    settings.includeUGC = false;

    Root root(settings);

    String scratchPath = File::relativeTo(storageDir, "scratch-prefetch-ws.world");
    WorldGenerationPrefetchWsVivoLiveHost liveHost(Vec2U(256, 128));

    auto scenario = makeFixedScenario();
    WorldGenerationPrefetchWsVivoRequest req;
    req.scratchPath = scratchPath;
    req.steps = WorldGenerationPrefetchWsVivoDriver::stepsFromScenario(scenario);
    req.generateTimeLimitSeconds = 5.0;
    req.wipeAfter = true;

    // First pass: NewTerrain/Startup → BaseTiles. Seed Hot path needs a second
    // open with levels preserved — Live host wipe resets; for Hot skip we open
    // once, install seedable, leave Hot for second drain after levels set.
    if (!liveHost.openScratch(scratchPath)) {
      std::printf("FAIL: openScratch\n");
      return 1;
    }

    uint64_t queued = 0;
    uint64_t skippedSaved = 0;
    uint64_t seedable = 0;
    for (auto const& step : req.steps) {
      if (step.kind == WorldGenerationStreamSectorKind::SavedCompletion) {
        ++skippedSaved;
        continue;
      }
      if (step.kind == WorldGenerationStreamSectorKind::HotRevisit)
        continue;
      if (step.kind == WorldGenerationStreamSectorKind::NewTerrain
          || step.kind == WorldGenerationStreamSectorKind::StartupWarmup)
        ++seedable;
      if (liveHost.queuePrefetch(step.sector))
        ++queued;
    }

    if (!liveHost.drainGenerateQueue(req.generateTimeLimitSeconds)) {
      std::printf("FAIL: drainGenerateQueue\n");
      liveHost.wipeScratch();
      return 1;
    }

    uint64_t basetiles = 0;
    for (auto const& step : req.steps) {
      if (step.kind != WorldGenerationStreamSectorKind::NewTerrain
          && step.kind != WorldGenerationStreamSectorKind::StartupWarmup)
        continue;
      auto level = liveHost.generationLevel(step.sector);
      if (level && *level >= WorldGenerationPrefetchWsSectorLevel::BaseTiles)
        ++basetiles;
    }

    uint64_t skippedHot = 0;
    for (auto const& step : req.steps) {
      if (step.kind != WorldGenerationStreamSectorKind::HotRevisit)
        continue;
      auto level = liveHost.generationLevel(step.sector);
      if (level && *level >= WorldGenerationPrefetchWsSectorLevel::BaseTiles) {
        ++skippedHot;
        if (liveHost.queuePrefetch(step.sector)) {
          std::printf("FAIL: HotRevisit re-queued after BaseTiles\n");
          liveHost.wipeScratch();
          return 1;
        }
      }
    }

    liveHost.closeScratch();
    bool wiped = liveHost.wipeScratch();

    std::printf("PASS PrefetchWsVivo surface=LiveWorldStorage queued=%llu basetiles=%llu "
                "seedable=%llu skippedSaved=%llu skippedHot=%llu wiped=%d\n",
        (unsigned long long)queued, (unsigned long long)basetiles, (unsigned long long)seedable,
        (unsigned long long)skippedSaved, (unsigned long long)skippedHot, wiped ? 1 : 0);

    if (basetiles != seedable || seedable == 0 || skippedSaved == 0) {
      std::printf("FAIL: basetiles/seedable/saved mismatch\n");
      return 1;
    }
    return 0;
  } catch (std::exception const& e) {
    std::printf("FAIL exception: %s\n", e.what());
    return 1;
  }
}
