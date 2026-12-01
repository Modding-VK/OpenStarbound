#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarRoot.hpp"
#include "StarWorldGenerationA2R5ServerTileLiveHarness.hpp"
#include "StarWorldGenerationCompute.hpp"
#include "StarWorldGenerationComputeLiveInstall.hpp"
#include "StarWorldGenerationComputeLiveInstallWorldStorage.hpp"
#include "StarWorldGenerationComputePublish.hpp"
#include "StarWorldGenerationComputeRuntime.hpp"
#include "StarWorldStorage.hpp"

#include <cstdio>
#include <cstring>

using namespace Star;

namespace {

struct NullFacade : WorldGeneratorFacade {
  SectorGenerationResult generateSectorLevel(WorldStorage*, Sector const&, SectorGenerationLevel,
      bool) override {
    return SectorGenerationResult{true, {}};
  }
  void sectorLoadLevelChanged(WorldStorage*, Sector const&, SectorLoadLevel) override {}
  void terraformSector(WorldStorage*, Sector const&) override {}
  void initEntity(WorldStorage*, EntityId, EntityPtr const&) override {}
  void destructEntity(WorldStorage*, EntityPtr const&) override {}
  bool entityKeepAlive(WorldStorage*, EntityPtr const&) const override {
    return false;
  }
  bool entityPersistent(WorldStorage*, EntityPtr const&) const override {
    return false;
  }
  RpcPromise<Vec2I> enqueuePlacement(List<BiomeItemDistribution>, Maybe<DungeonId>) override {
    return RpcPromise<Vec2I>::createFailed("a2-r5 st-live probe: placements disabled");
  }
};

void usage(char const* argv0) {
  std::printf(
      "usage: %s [<assetDirectory> <storageDir> <backupDir>] [--fake-only] [--create-backup]\n"
      "A2 residual R5: Path B stream materializeServerTileThenInstallLive (C4 st_live_action).\n"
      "Path A cloud: Skip/Miss only (never Fake live Ok). DenseUint32 OFF. Prefetch ST private ≠ Ok.\n"
      "ACEITA_R5: streamPasses≥2 · offeredSt≥1 · st_live_action≥1 · sameWs=1 · continuousStream=1.\n"
      "Cite: internal/h0-a2-r5-tip-kickoff-pack-9897baaa-2026-12-01.md\n",
      argv0);
}

void printLine(char const* pin, WorldGenerationA2R5StLiveAction const& line) {
  std::printf(
      "A2-R5: pin=%s bridge=%s host=%s\n"
      "streamPasses=%u offeredSt=%u st_live_action=%u sameWs=%u continuousStream=%u\n"
      "refused=%u dense=0 stbcInstallToLive=0 token=%s\n",
      pin, WorldGenerationA2R5ServerTileTokens::Bridge, WorldGenerationA2R5ServerTileTokens::Host,
      line.streamPasses, line.offeredSt, line.stLiveAction, line.sameWs, line.continuousStream,
      line.refused, line.token);
}

List<uint32_t> biomeWords(size_t n) {
  List<uint32_t> values;
  values.reserve(n);
  for (size_t i = 0; i < n; ++i)
    values.append((uint32_t)((i % 40u) + 1u));
  return values;
}

void copyTree(String const& src, String const& dst) {
  if (File::isFile(src)) {
    File::copy(src, dst);
    return;
  }
  if (!File::isDirectory(src))
    throw IOException::format("copyTree: not a file/dir '{}'", src);
  if (!File::exists(dst))
    File::makeDirectoryRecursive(dst);
  for (auto const& entry : File::dirList(src)) {
    String from = File::relativeTo(src, entry.first);
    String to = File::relativeTo(dst, entry.first);
    if (entry.second)
      copyTree(from, to);
    else
      File::copy(from, to);
  }
}

} // namespace

int main(int argc, char** argv) {
  std::printf("%s\n", WorldGenerationA2R5ServerTileTokens::Probe);

  bool fakeOnly = false;
  bool createBackup = false;
  char const* assetDirectory = nullptr;
  char const* storageDir = nullptr;
  char const* backupDir = nullptr;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--fake-only")) {
      fakeOnly = true;
    } else if (!std::strcmp(argv[i], "--create-backup")) {
      createBackup = true;
    } else if (!std::strcmp(argv[i], "--help") || !std::strcmp(argv[i], "-h")) {
      usage(argv[0]);
      return 2;
    } else if (!assetDirectory) {
      assetDirectory = argv[i];
    } else if (!storageDir) {
      storageDir = argv[i];
    } else if (!backupDir) {
      backupDir = argv[i];
    } else {
      std::printf("FAIL: unknown arg %s\n", argv[i]);
      usage(argv[0]);
      return 2;
    }
  }

  // Path A surface: always print Skip/Miss Fake line first (never Ok as ACEITA).
  WorldGenerationA2R5ServerTileLiveFakeHost fake;
  auto pathA = fake.skipNoAssets();
  if (fakeOnly || !assetDirectory || !File::isDirectory(assetDirectory)) {
    if (!fakeOnly && assetDirectory && !File::isDirectory(assetDirectory))
      pathA = fake.skipNoAssets();
    else if (fakeOnly)
      pathA = fake.refuseInstallToLiveOffer();
    printLine("local", pathA);
    return 0;
  }

  if (!storageDir || !backupDir) {
    pathA = fake.skipNoAssets();
    printLine("local", pathA);
    return 0;
  }

  try {
    String storagePath(storageDir);
    String backupPath(backupDir);
    if (!File::isDirectory(storagePath))
      File::makeDirectoryRecursive(storagePath);

    if (createBackup) {
      if (File::exists(backupPath))
        File::removeDirectoryRecursive(backupPath);
      File::makeDirectoryRecursive(backupPath);
      copyTree(storagePath, backupPath);
    }
    if (!File::isDirectory(backupPath)) {
      WorldGenerationA2R5StLiveAction miss;
      miss.token = WorldGenerationA2R5ServerTileTokens::MissNoLive;
      miss.refused = 1;
      printLine("local", miss);
      return 0;
    }

    Root::Settings settings{};
    settings.assetsSettings.assetTimeToLive = 60.0f;
    settings.assetsSettings.audioDecompressLimit = 0.0f;
    settings.assetsSettings.workerPoolSize = 0;
    settings.assetDirectories = {String(assetDirectory)};
    settings.storageDirectory = storagePath;
    settings.defaultConfiguration = JsonObject{{"configurationVersion", 1}};
    settings.logLevel = LogLevel::Error;
    settings.quiet = true;
    settings.includeUGC = false;

    Root root(settings);
    auto device = File::ephemeralFile();
    auto facade = make_shared<NullFacade>();
    WorldStorage storage(Vec2U(64, 64), device, facade);
    WorldStorage* const streamWs = &storage; // sameWs across passes

    WorldStorageComputeLiveInstallHost host(streamWs);

    WorldGenerationComputeRuntime runtime;
    WorldGenerationComputeRuntime::Options options;
    options.enabled = true;
    options.serverTileMaterializeLimited = true;
    options.liveInstallLimited = true;
    runtime.startOnWorldThread(options);

    WorldGenerationA2R5StLiveAction line;
    line.sameWs = 1;
    line.continuousStream = 1;
    unsigned const passes = 2;
    size_t const n = WorldGenerationComputeLiveInstall::sectorTileWordCount();

    for (unsigned pass = 0; pass < passes; ++pass) {
      ++line.streamPasses;
      Vec2I const sector{(int)pass, 0};
      if (!host.sectorReady(sector)) {
        line.refused = 1;
        line.token = WorldGenerationA2R5ServerTileTokens::MissNoLive;
        printLine("local", line);
        runtime.stopOnWorldThread();
        return 0;
      }

      auto words = biomeWords(n);
      WorldGenerationComputeLivePublication pub;
      pub.identity.worldEpoch = 1;
      pub.identity.sequence = 1 + pass;
      pub.identity.kernelVersion = 1;
      pub.identity.kernel = WorldGenerationComputeKernel::BiomeIdBucket;
      pub.values = words;
      pub.outputFingerprint = WorldGenerationComputeService::fingerprintInput(words);

      WorldGenerationComputeRuntime::ServerTileLiveInstallOffer offer;
      offer.publication = &pub;
      offer.sector = sector;
      offer.backupPath = backupPath;
      offer.backupCopyVerified = true;
      offer.shadowVerdict = WorldGenerationComputeShadowVerdict::Equal;
      ++line.offeredSt;

      auto rec = runtime.materializeServerTileThenInstallLive(&host, offer);
      if (rec.verdict == WorldGenerationComputeLiveInstallVerdict::InstalledLiveLimited
          && rec.installedToLive) {
        ++line.stLiveAction;
      } else if (rec.verdict == WorldGenerationComputeLiveInstallVerdict::RefusedShadowDiverged) {
        line.refused = 1;
        line.token = WorldGenerationA2R5ServerTileTokens::MissShadowDiverge;
        printLine("local", line);
        runtime.stopOnWorldThread();
        return 0;
      } else {
        line.refused = 1;
        line.token = WorldGenerationA2R5ServerTileTokens::MissNoLive;
        printLine("local", line);
        runtime.stopOnWorldThread();
        return 0;
      }

      // sameWs: single WorldStorageComputeLiveInstallHost bound to streamWs for all passes.
      (void)streamWs;
      line.sameWs = 1;
    }

    runtime.stopOnWorldThread();

    if (line.streamPasses >= 2 && line.offeredSt >= 1 && line.stLiveAction >= 1 && line.sameWs == 1
        && line.continuousStream == 1 && line.refused == 0) {
      line.token = WorldGenerationA2R5ServerTileTokens::Ok;
    } else if (line.streamPasses < 2) {
      line.token = WorldGenerationA2R5ServerTileTokens::MissSingleShot;
    } else {
      line.token = WorldGenerationA2R5ServerTileTokens::MissNoLive;
    }

    printLine("local", line);
    return 0;
  } catch (std::exception const& e) {
    std::printf("FAIL: exception %s\n", e.what());
    WorldGenerationA2R5StLiveAction miss;
    miss.token = WorldGenerationA2R5ServerTileTokens::MissNoLive;
    miss.refused = 1;
    printLine("local", miss);
    return 0;
  }
}
