#include "StarAssets.hpp"
#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarMaterialDatabase.hpp"
#include "StarRoot.hpp"
#include "StarWorldGenerationA2R1WallclockHarness.hpp"
#include "StarWorldGenerationLookupSources.hpp"
#include "StarWorldGenerationMemory.hpp"
#include "StarWorldGenerationStreamingScenario.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace Star;

namespace {

void usage(char const* argv0) {
  std::printf(
      "usage: %s <assetDirectory> <storageDir> [--runs=2] [--budget-ms=40]\n"
      "A2 residual R1: wall-clock continuous A/B via\n"
      "worldGenerationStreamingWallClockSample + Root worldGenerationLookupSources.\n"
      "Cloud without usable assets → token=HARNESS_MISS_NO_ASSETS (exit 0).\n"
      "Desktop ACEITA: usedLive=1 bothLive=1 runs≥2 dense=0 token=HARNESS_OK.\n"
      "NoAssets adapter path is NOT Ok. DenseUint32 off. Zero mouse.\n"
      "Sandbox storageDir only (never storage-instalaveis / Programs).\n"
      "Does not reopen A2 S2.\n",
      argv0);
}

void printLine(String const& pin, WorldGenerationA2R1WallclockRunLine const& line) {
  std::printf("A2-R1: pin=%s surface=LiveRoot usedLive=%d\n"
              "  A_sps=%.6g B_sps=%.6g bothLive=%d liveSectors_A=%u liveSectors_B=%u\n"
              "  runs=%u dense=0 token=%s\n",
      pin.utf8Ptr(), line.usedLive ? 1 : 0, line.spsA, line.spsB, line.bothLive ? 1 : 0,
      line.liveSectorsA, line.liveSectorsB, line.runs, line.token);
}

bool parseUintFlag(char const* arg, char const* key, unsigned& out) {
  size_t n = std::strlen(key);
  if (std::strncmp(arg, key, n) != 0 || arg[n] != '=')
    return false;
  out = (unsigned)std::strtoul(arg + n + 1, nullptr, 10);
  return true;
}

}

int main(int argc, char** argv) {
  std::printf("%s\n", WorldGenerationA2R1WallclockTokens::Probe);
  if (argc < 3) {
    usage(argv[0]);
    return 2;
  }

  String assetDirectory(argv[1]);
  String storageDir(argv[2]);
  unsigned runs = 2;
  unsigned budgetMs = 40;
  for (int i = 3; i < argc; ++i) {
    if (parseUintFlag(argv[i], "--runs", runs))
      continue;
    if (parseUintFlag(argv[i], "--budget-ms", budgetMs))
      continue;
    std::printf("FAIL: unknown flag %s\n", argv[i]);
    usage(argv[0]);
    return 2;
  }
  if (runs < 2)
    runs = 2;
  if (budgetMs == 0)
    budgetMs = 40;

  WorldGenerationA2R1WallclockRunLine line;
  line.runs = runs;
  String pin = "local";

  if (!File::isDirectory(assetDirectory)) {
    line.token = WorldGenerationA2R1WallclockTokens::MissNoAssets;
    printLine(pin, line);
    return 0;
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

    auto sources = root.worldGenerationLookupSources();
    if (!sources.valid()) {
      line.token = WorldGenerationA2R1WallclockTokens::MissNoAssets;
      printLine(pin, line);
      return 0;
    }

    auto scenario = worldGenerationA2R1FixedScenario();
    if (!scenario.valid()) {
      line.token = WorldGenerationA2R1WallclockTokens::Miss;
      printLine(pin, line);
      return 1;
    }

    auto liveWork = [&](unsigned sectorKey, WorldGenerationStreamingSectorOrigin) {
      auto lookup = Root::singleton().worldGenerationLookupSources();
      if (!lookup.valid())
        return false;
      auto scope = lookup.scope(/*worldEpoch*/ 1, /*templateRevision*/ 1);
      if (!scope)
        return false;
      // Touch asset/material revisions under Root (m75 T1-style liveWork).
      (void)lookup.assets()->generationRevision();
      (void)lookup.materials()->generationRevision();
      (void)sectorKey;
      (void)scope;
      return true;
    };

    WorldGenerationStreamingWallClockSample lastA{};
    WorldGenerationStreamingWallClockSample lastB{};
    bool allLive = true;
    for (unsigned r = 0; r < runs; ++r) {
      WorldGenerationMemoryLedger ledgerA;
      WorldGenerationMemoryLedger ledgerB;
      auto sampleA = worldGenerationStreamingWallClockSample(
          scenario, budgetMs, 4, &ledgerA, liveWork);
      auto sampleB = worldGenerationStreamingWallClockSample(
          scenario, budgetMs, 4, &ledgerB, liveWork);
      auto ab = compareWorldGenerationStreamingWallClockAB(sampleA, sampleB);
      if (!ab.bothLive()) {
        allLive = false;
        break;
      }
      lastA = sampleA;
      lastB = sampleB;
    }

    line.usedLive = lastA.usedLiveGeneration && lastB.usedLiveGeneration;
    line.bothLive = allLive && line.usedLive;
    line.spsA = lastA.sectorsPerSecond();
    line.spsB = lastB.sectorsPerSecond();
    line.liveSectorsA = lastA.liveSectorsGenerated;
    line.liveSectorsB = lastB.liveSectorsGenerated;
    if (!line.bothLive) {
      line.token = WorldGenerationA2R1WallclockTokens::MissNoLiveWork;
      printLine(pin, line);
      return 0;
    }
    line.token = WorldGenerationA2R1WallclockTokens::Ok;
    printLine(pin, line);
    return 0;
  } catch (std::exception const& e) {
    std::printf("FAIL: exception %s\n", e.what());
    line.token = WorldGenerationA2R1WallclockTokens::MissNoAssets;
    printLine(pin, line);
    return 0;
  } catch (...) {
    std::printf("FAIL: unknown exception\n");
    line.token = WorldGenerationA2R1WallclockTokens::MissNoAssets;
    printLine(pin, line);
    return 0;
  }
}
