#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarRoot.hpp"
#include "StarWorldRegionBr05VivoWorldServerHost.hpp"
#include "StarWorldRegionBr05VivoWorldStorageHost.hpp"

#include <cstdio>
#include <cstring>

using namespace Star;

namespace {

WorldRegionPartition partition() {
  return WorldRegionPartition(WorldGeometry(64, 64));
}

List<WorldRegionInterestRequest> tilesBatch(Vec2U origin, Vec2U size) {
  List<WorldRegionInterestRequest> out;
  for (unsigned y = 0; y < size[1]; ++y) {
    for (unsigned x = 0; x < size[0]; ++x)
      out.append(WorldRegionInterestRequest{{origin[0] + x, origin[1] + y}, WorldRegionMemberLevel::Tiles});
  }
  return out;
}

void usage(char const* argv0) {
  std::printf(
      "usage: %s <assetDirectory> <storageDir> [--v1-only|--v2-only]\n"
      "Desktop BR-05 vivo: V1 scratch .world capture+consume; V2 WST headless ticks.\n"
      "V3 MP OUT. Zero mouse. Programs intocado. DenseUint32 off.\n"
      "Sandbox only under storageDir (never storage-instalaveis / Programs).\n",
      argv0);
}

}

// Desktop: Root scans assetDirectories for packed.pak + opensb.pak.
int main(int argc, char** argv) {
  std::printf("world_region_br05_vivo_probe\n");
  if (argc < 3) {
    usage(argv[0]);
    return 2;
  }

  String assetDirectory(argv[1]);
  String storageDir(argv[2]);
  bool v1Only = false;
  bool v2Only = false;
  for (int i = 3; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--v1-only"))
      v1Only = true;
    else if (!std::strcmp(argv[i], "--v2-only"))
      v2Only = true;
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

    bool v1Pass = v2Only;
    bool v2Pass = v1Only;

    if (!v2Only) {
      String scratchPath = File::relativeTo(storageDir, "scratch-br05-v1.world");
      WorldRegionLiveScratchWorldStorageHost liveHost;
      WorldRegionFakeScratchWorldHost consumeHost(42, partition(), true);

      // Live capture via WorldStorage; consume/dona via R1 shadow+runtime.
      if (!liveHost.openScratch(scratchPath)) {
        std::printf("FAIL V1: openScratch\n");
        return 1;
      }
      List<Vec2U> sectors{{0, 0}, {1, 0}, {0, 1}, {1, 1}};
      uint64_t ready = 0;
      for (auto const& sector : sectors) {
        if (!liveHost.ensureSectorLoaded(sector))
          continue;
        ++ready;
        consumeHost.runtime().fakeStorage().installSector(sector);
        consumeHost.loadShadow().promoteTo(sector, WorldRegionSectorLoadLevel::Tiles);
        consumeHost.runtime().noteInterest(sector, WorldRegionMemberLevel::Tiles);
      }
      auto frame = liveHost.captureRegionalSnapshots(/*step*/ 1);
      uint64_t stored = 0;
      uint64_t consumed = 0;
      if (frame) {
        for (auto const& snap : *frame) {
          auto version = consumeHost.snapshots().storeVersioned(42, snap);
          if (!version)
            continue;
          ++stored;
          if (auto owner = consumeHost.runtime().activeOwner(snap.region)) {
            if (consumeHost.snapshots().consumeReadOnly(*owner, *version))
              ++consumed;
          }
        }
      }
      liveHost.closeScratch();
      liveHost.wipeScratch();
      v1Pass = ready >= 4 && frame && frame->size() >= 1 && stored >= 1 && consumed >= 1;
      std::printf("V1: ready=%llu captured=%zu stored=%llu consumed=%llu pass=%d",
          (unsigned long long)ready, frame ? frame->size() : 0, (unsigned long long)stored,
          (unsigned long long)consumed, v1Pass ? 1 : 0);
      if (!liveHost.lastError().empty())
        std::printf(" err=%s", liveHost.lastError().utf8Ptr());
      std::printf("\n");
    }

    if (!v1Only) {
      String scratchPath = File::relativeTo(storageDir, "scratch-br05-v2.world");
      // Floating-dungeon ctor (outpost) — blank WorldTemplate(size) throws on Desktop.
      WorldRegionLiveHeadlessWstHost host(42, partition(), WorldRegionLiveHeadlessWstHost::DefaultDungeonWorld,
          true);
      if (!host.openScratch(scratchPath)) {
        std::printf("FAIL V2: openScratch WorldServer err=%s\n", host.lastError().utf8Ptr());
        return 1;
      }

      WorldRegionBr05VivoV2Request req;
      req.interest = tilesBatch({0, 0}, {2, 2});
      req.promoteLevel = WorldRegionSectorLoadLevel::Tiles;
      req.ticks = 2;
      req.dt = 1.f / 60.f;
      req.captureSnapshots = true;
      req.consumeByActiveOwner = true;

      auto result = WorldRegionBr05VivoV2Driver::run(host, req);
      host.closeScratch();
      host.wipeScratch();

      v2Pass = result.ran && result.ticksRan == 2 && result.liveUpdates >= 1 && result.noted >= 4
          && result.promoted >= 4 && result.consumed >= 1;
      std::printf(
          "V2: ticks=%u liveUpdates=%llu noted=%llu promoted=%llu consumed=%llu pass=%d\n",
          result.ticksRan, (unsigned long long)result.liveUpdates, (unsigned long long)result.noted,
          (unsigned long long)result.promoted, (unsigned long long)result.consumed, v2Pass ? 1 : 0);
    }

    std::printf("br05_vivo: V3=OUT v1=%s v2=%s verdict=%s\n", v1Pass ? "PASS" : "FAIL",
        v2Pass ? "PASS" : "FAIL", (v1Pass && v2Pass) ? "PASS" : "FAIL");
    return (v1Pass && v2Pass) ? 0 : 1;
  } catch (std::exception const& e) {
    std::printf("FAIL exception: %s\n", e.what());
    return 1;
  }
}
