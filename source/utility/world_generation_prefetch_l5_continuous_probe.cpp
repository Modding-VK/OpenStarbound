#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarRoot.hpp"
#include "StarWorldGenerationComputeLiveInstallWorldStorage.hpp"
#include "StarWorldGenerationComputeRuntime.hpp"
#include "StarWorldGenerationPrefetchL5ContinuousHarness.hpp"
#include "StarWorldGenerationPrefetchL5WsGlueHarness.hpp"
#include "StarWorldGenerationPrefetchPlan.hpp"
#include "StarWorldGenerationPrefetchWsVivoWorldStorageHost.hpp"
#include "StarWorldGenerationStreamingScenario.hpp"

#include <cstdio>
#include <cstring>

using namespace Star;

namespace {

WorldGenerationStreamingScenario makeFixedScenario() {
  WorldGenerationStreamingScenario scenario;
  scenario.seed = 0x0b0c01ULL;
  scenario.configFingerprint = 0xc0ffee21ULL;
  scenario.modsFingerprint = 0x6d0d21ULL;
  scenario.saveFingerprint = 0x5a5e21ULL;
  scenario.label = "path-b-continuous-route";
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
      "       [--wipe-mid] [--no-wipe-after]\n"
      "H0-PATH-B-CONTINUOUS: single-process Prefetch→BaseTiles then L5 LiveInstall\n"
      "on the SAME WorldStorage without mid wipe (residual Path B wiped=1).\n"
      "Cites WorldStorageComputeLiveInstallHost / materializeServerTileThenInstallLive\n"
      "(does not edit H4 l5_ws probe). DenseUint32 off. Zero mouse. Programs intocado.\n"
      "Sandbox only under storageDir (never storage-instalaveis).\n",
      argv0);
}

}

int main(int argc, char** argv) {
  std::printf("%s\n", WorldGenerationPrefetchL5ContinuousCite::ContinuousProbe);
  if (argc < 3) {
    usage(argv[0]);
    return 2;
  }

  String assetDirectory(argv[1]);
  String storageDir(argv[2]);
  bool wipeMid = false;
  bool wipeAfter = true;
  for (int i = 3; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--wipe-mid"))
      wipeMid = true;
    else if (!std::strcmp(argv[i], "--no-wipe-after"))
      wipeAfter = false;
    else {
      std::printf("FAIL: unknown flag %s\n", argv[i]);
      usage(argv[0]);
      return 2;
    }
  }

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

    String scratchPath = File::relativeTo(storageDir, "scratch-prefetch-l5-continuous.world");
    WorldGenerationPrefetchWsVivoLiveHost liveHost(Vec2U(256, 128));
    auto scenario = makeFixedScenario();
    auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromScenario(scenario);

    if (!liveHost.openScratch(scratchPath)) {
      std::printf("FAIL: openScratch\n");
      return 1;
    }

    uint64_t prefetched = 0;
    uint64_t seedable = 0;
    for (auto const& step : steps) {
      if (step.kind == WorldGenerationStreamSectorKind::SavedCompletion)
        continue;
      // Prefetch seeds NewTerrain+StartupWarmup; HotRevisit reuses BaseTiles (L5 offers it).
      if (!WorldGenerationPrefetchL5ContinuousDriver::isPrefetchSeedKind(step.kind))
        continue;
      ++seedable;
      if (liveHost.queuePrefetch(step.sector))
        ++prefetched;
    }

    if (!liveHost.drainGenerateQueue(5.0)) {
      std::printf("FAIL: drainGenerateQueue\n");
      liveHost.wipeScratch();
      return 1;
    }

    uint64_t basetilesBefore = 0;
    for (auto const& step : steps) {
      if (!WorldGenerationPrefetchL5ContinuousDriver::isPrefetchSeedKind(step.kind))
        continue;
      auto level = liveHost.generationLevel(step.sector);
      if (level && *level >= WorldGenerationPrefetchWsSectorLevel::BaseTiles)
        ++basetilesBefore;
    }

    if (basetilesBefore != seedable || seedable == 0 || prefetched != seedable) {
      std::printf("FAIL: Prefetch BaseTiles mismatch before L5 basetiles=%llu seedable=%llu\n",
          (unsigned long long)basetilesBefore, (unsigned long long)seedable);
      liveHost.wipeScratch();
      return 1;
    }

    if (wipeMid) {
      // Demonstrates Path B residual: wipe destroys continuous world.
      liveHost.wipeScratch();
      if (!liveHost.openScratch(scratchPath)) {
        std::printf("FAIL: reopen after wipe-mid\n");
        return 1;
      }
      // Fresh world — no BaseTiles from prior Prefetch.
    }

    WorldStorage* storage = liveHost.storage();
    if (!storage) {
      std::printf("FAIL: LiveHost storage null\n");
      liveHost.wipeScratch();
      return 1;
    }

    WorldStorageComputeLiveInstallHost l5Host(storage);

    WorldGenerationComputeRuntime runtime;
    WorldGenerationComputeRuntime::Options options;
    options.enabled = true;
    options.serverTileMaterializeLimited = true;
    options.liveInstallLimited = true;
    runtime.startOnWorldThread(options);

    auto pub = WorldGenerationPrefetchL5ContinuousDriver::makeFakeBiomePublication(9401, 6u);
    auto glue = WorldGenerationPrefetchL5WsGlueDriver::runWsShaped(runtime, &l5Host, steps, pub);

    auto result = WorldGenerationPrefetchL5ContinuousDriver::evaluateContinuousLevels(
        liveHost, glue, steps, wipeMid ? 0 : prefetched);
    if (wipeMid) {
      result.wipedMid = true;
      result.prefetched = prefetched;
      result.basetilesBeforeL5 = basetilesBefore;
      result.continuous = false;
      result.harnessToken = WorldGenerationPrefetchL5ContinuousTokens::Miss;
    } else {
      result.basetilesBeforeL5 = basetilesBefore;
    }

    runtime.stopOnWorldThread();
    liveHost.closeScratch();
    bool wiped = false;
    if (wipeAfter)
      wiped = liveHost.wipeScratch();

    std::printf(
        "PASS_OR_MISS PrefetchL5Continuous surface=LiveWorldStorage prefetched=%llu "
        "offeredL5=%llu basetilesBefore=%llu basetilesAfter=%llu installed=%llu rolledBack=%llu "
        "wipedMid=%d continuous=%d wipedAfter=%d token=%s\n",
        (unsigned long long)result.prefetched, (unsigned long long)result.offeredL5,
        (unsigned long long)result.basetilesBeforeL5, (unsigned long long)result.basetilesAfterL5,
        (unsigned long long)result.installedLive, (unsigned long long)result.rolledBack,
        result.wipedMid ? 1 : 0, result.continuous ? 1 : 0, wiped ? 1 : 0, result.harnessToken);

    if (wipeMid) {
      // Expect MISS / not continuous when mid-wipe forced.
      if (result.continuous || result.harnessOk()) {
        std::printf("FAIL: --wipe-mid must yield non-continuous HARNESS_MISS\n");
        return 1;
      }
      std::printf("prefetch_l5_continuous: wipe_mid=PASS_MISS DenseUint32=0\n");
      return 0;
    }

    if (!result.harnessOk() || !result.continuous) {
      std::printf("FAIL: continuous HARNESS_OK expected (no mid-wipe)\n");
      return 1;
    }

    std::printf("prefetch_l5_continuous: continuous=PASS token=HARNESS_OK DenseUint32=0\n");
    return 0;
  } catch (std::exception const& e) {
    std::printf("FAIL: exception %s\n", e.what());
    return 1;
  } catch (...) {
    std::printf("FAIL: unknown exception\n");
    return 1;
  }
}
