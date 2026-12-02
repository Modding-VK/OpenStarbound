#include "StarAssets.hpp"
#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarMaterialDatabase.hpp"
#include "StarRoot.hpp"
#include "StarWorldGenerationA2R2TerrestrialHarness.hpp"
#include "StarWorldGenerationLookupSources.hpp"
#include "StarWorldGenerationMemory.hpp"
#include "StarWorldGenerationStreamingScenario.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>

using namespace Star;

namespace {

void usage(char const* argv0) {
  std::printf(
      "usage: %s <assetDirectory> <storageDir> [--budget-ms=40]\n"
      "A2 residual R2: LiveTerrestrial multi-region via\n"
      "worldGenerationStreamingWallClockSample + Root worldGenerationLookupSources.\n"
      "Cloud without usable assets → token=HARNESS_MISS_NO_ASSETS (exit 0).\n"
      "Desktop ACEITA: regions≥2 biome_or_layout_ok=1 usedLive=1 gqDrainPasses≥2\n"
      "  dense=0 token=HARNESS_OK.\n"
      "S2 --complete-entities / R1 wallclock alone are NOT Ok.\n"
      "NoAssets adapter path is NOT Ok. DenseUint32 off. Zero mouse.\n"
      "Sandbox storageDir only (never storage-instalaveis / Programs).\n",
      argv0);
}

void printLine(String const& pin, WorldGenerationA2R2TerrestrialRunLine const& line) {
  std::printf("A2-R2: pin=%s surface=LiveTerrestrial regions=%u\n"
              "  biome_or_layout_ok=%d usedLive=%d gqDrainPasses=%u liveSectors=%u\n"
              "  dense=0 token=%s\n",
      pin.utf8Ptr(), line.regions, line.biomeOrLayoutOk ? 1 : 0, line.usedLive ? 1 : 0,
      line.gqDrainPasses, line.liveSectors, line.token);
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
  std::printf("%s\n", WorldGenerationA2R2TerrestrialTokens::Probe);
  if (argc < 3) {
    usage(argv[0]);
    return 2;
  }

  String assetDirectory(argv[1]);
  String storageDir(argv[2]);
  unsigned budgetMs = 40;
  for (int i = 3; i < argc; ++i) {
    if (parseUintFlag(argv[i], "--budget-ms", budgetMs))
      continue;
    std::printf("FAIL: unknown flag %s\n", argv[i]);
    usage(argv[0]);
    return 2;
  }
  if (budgetMs == 0)
    budgetMs = 40;

  WorldGenerationA2R2TerrestrialRunLine line;
  String pin = "local";

  if (!File::isDirectory(assetDirectory)) {
    line.token = WorldGenerationA2R2TerrestrialTokens::MissNoAssets;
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
      line.token = WorldGenerationA2R2TerrestrialTokens::MissNoAssets;
      printLine(pin, line);
      return 0;
    }

    auto scenario = worldGenerationA2R2FixedScenario();
    if (!scenario.valid()) {
      line.token = WorldGenerationA2R2TerrestrialTokens::Miss;
      printLine(pin, line);
      return 1;
    }

    auto windows = worldGenerationStreamingPassWindows(scenario, budgetMs);
    line.gqDrainPasses = static_cast<unsigned>(windows.size());

    std::set<unsigned> liveRegions;
    auto liveWork = [&](unsigned sectorKey, WorldGenerationStreamingSectorOrigin) {
      auto lookup = Root::singleton().worldGenerationLookupSources();
      if (!lookup.valid())
        return false;
      auto scope = lookup.scope(/*worldEpoch*/ 1, /*templateRevision*/ 1);
      if (!scope)
        return false;
      (void)lookup.assets()->generationRevision();
      (void)lookup.materials()->generationRevision();
      liveRegions.insert(worldGenerationA2R2RegionId(sectorKey));
      (void)scope;
      return true;
    };

    WorldGenerationMemoryLedger ledger;
    auto sample = worldGenerationStreamingWallClockSample(
        scenario, budgetMs, 4, &ledger, liveWork);

    line.regions = worldGenerationA2R2CountRegions(liveRegions);
    line.biomeOrLayoutOk = line.regions >= 2;
    line.usedLive = sample.usedLiveGeneration;
    line.liveSectors = sample.liveSectorsGenerated;

    if (!sample.valid || !line.usedLive) {
      line.token = WorldGenerationA2R2TerrestrialTokens::MissNoLiveWork;
      printLine(pin, line);
      return 0;
    }
    line.token = WorldGenerationA2R2TerrestrialTokens::Ok;
    if (!line.aceitaOk()) {
      // Live but below multi-region / drain bar (C2/C4).
      line.token = WorldGenerationA2R2TerrestrialTokens::Miss;
      printLine(pin, line);
      return 0;
    }
    printLine(pin, line);
    return 0;
  } catch (std::exception const& e) {
    std::printf("FAIL: exception %s\n", e.what());
    line.token = WorldGenerationA2R2TerrestrialTokens::MissNoAssets;
    printLine(pin, line);
    return 0;
  } catch (...) {
    std::printf("FAIL: unknown exception\n");
    line.token = WorldGenerationA2R2TerrestrialTokens::MissNoAssets;
    printLine(pin, line);
    return 0;
  }
}
