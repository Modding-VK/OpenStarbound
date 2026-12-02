#include "StarWorldGenerationCompute.hpp"
#include "StarWorldGenerationComputeLiveInstall.hpp"
#include "StarWorldGenerationComputeLiveInstallWorldStorage.hpp"
#include "StarWorldGenerationComputePublish.hpp"
#include "StarWorldGenerationComputeRuntime.hpp"
#include "StarWorldStorage.hpp"
#include "StarExplorationProfile.hpp"
#include "StarRoot.hpp"
#include "StarFile.hpp"
#include "StarJson.hpp"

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
  bool entityKeepAlive(WorldStorage*, EntityPtr const&) const override { return false; }
  bool entityPersistent(WorldStorage*, EntityPtr const&) const override { return false; }
  RpcPromise<Vec2I> enqueuePlacement(List<BiomeItemDistribution>, Maybe<DungeonId>) override {
    return RpcPromise<Vec2I>::createFailed("l5 ws probe: placements disabled");
  }
};

void usage(char const* argv0) {
  std::printf(
      "usage: %s <assetDirectory> <storageDir> <backupDir>\n"
      "       [--create-backup] [--rollback] [--wipe]\n"
      "       [--refuse-no-backup] [--refuse-diverge] [--refuse-dense]\n"
      "       [--write-exploration-profile]\n"
      "H4 L5→WS: materializeServerTileThenInstallLive + WorldStorageComputeLiveInstallHost\n"
      "Zero mouse. Programs intocado. DenseUint32 refused. Bridge only (not BaseTiles LiveInstall).\n"
      "TD-06: --write-exploration-profile opt-in writes ExplorationProfile JSONL under storageDir\n"
      "(same CLI session as Tracy Z1; correlation ≠ sole-proof VAL/L5).\n",
      argv0);
}

uint64_t countJsonlFiles(String const& directory) {
  if (!File::isDirectory(directory))
    return 0;
  uint64_t count = 0;
  for (auto const& entry : File::dirList(directory)) {
    String path = File::relativeTo(directory, entry.first);
    if (entry.second)
      count += countJsonlFiles(path);
    else if (entry.first.endsWith(".jsonl"))
      ++count;
  }
  return count;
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

List<uint32_t> biomeWords(size_t n) {
  List<uint32_t> values;
  values.reserve(n);
  for (size_t i = 0; i < n; ++i)
    values.append((uint32_t)((i % 40u) + 1u));
  return values;
}

bool readTile0(WorldGenerationComputeLiveInstallHost& host, Vec2I const& sector, BiomeIndex& block0,
    BiomeIndex& env0) {
  List<BiomeIndex> block;
  List<BiomeIndex> env;
  if (!host.snapshotBlockBiomes(sector, block) || block.empty())
    return false;
  if (!host.snapshotEnvironmentBiomes(sector, env) || env.empty())
    return false;
  block0 = block[0];
  env0 = env[0];
  return true;
}

}

// Desktop: H4 L5 ServerTile → WorldStorage LiveInstall probe (G6 harness).
int main(int argc, char** argv) {
  std::printf("world_generation_l5_ws_live_install_probe\n");
  std::printf(
      "l5_ws_probe: bridge=materializeServerTileThenInstallLive host=WorldStorage\n");
  if (argc < 4) {
    usage(argv[0]);
    return 2;
  }

  String assetDirectory(argv[1]);
  String storageDir(argv[2]);
  String backupDir(argv[3]);
  bool createBackup = false;
  bool doRollback = false;
  bool wipe = false;
  bool refuseNoBackup = false;
  bool refuseDiverge = false;
  bool refuseDense = false;
  bool writeExplorationProfile = false;
  for (int i = 4; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--create-backup"))
      createBackup = true;
    else if (!std::strcmp(argv[i], "--rollback"))
      doRollback = true;
    else if (!std::strcmp(argv[i], "--wipe"))
      wipe = true;
    else if (!std::strcmp(argv[i], "--refuse-no-backup"))
      refuseNoBackup = true;
    else if (!std::strcmp(argv[i], "--refuse-diverge"))
      refuseDiverge = true;
    else if (!std::strcmp(argv[i], "--refuse-dense"))
      refuseDense = true;
    else if (!std::strcmp(argv[i], "--write-exploration-profile"))
      writeExplorationProfile = true;
    else {
      std::printf("FAIL: unknown flag %s\n", argv[i]);
      usage(argv[0]);
      return 2;
    }
  }

  try {
    if (!File::isDirectory(storageDir))
      File::makeDirectoryRecursive(storageDir);

    if (createBackup) {
      if (File::exists(backupDir))
        File::removeDirectoryRecursive(backupDir);
      File::makeDirectoryRecursive(backupDir);
      copyTree(storageDir, backupDir);
      std::printf("l5_ws_probe: created backup copy -> '%s'\n", backupDir.utf8Ptr());
    }

    bool const installPath = !refuseNoBackup && !refuseDiverge && !refuseDense;
    if (installPath && !File::isDirectory(backupDir)) {
      std::printf("FAIL: backupDir is not a directory (pass --create-backup first)\n");
      return 1;
    }
    if (refuseNoBackup && !File::isDirectory(backupDir) && !createBackup) {
      // Allow missing backupDir for no-backup refuse; create empty placeholder path string only.
      File::makeDirectoryRecursive(backupDir);
    }

    Root::Settings settings{};
    settings.assetsSettings.assetTimeToLive = 60.0f;
    settings.assetsSettings.audioDecompressLimit = 0.0f;
    settings.assetsSettings.workerPoolSize = 0;
    settings.assetDirectories = {assetDirectory};
    settings.storageDirectory = storageDir;
    JsonObject defaultConfiguration{{"configurationVersion", 1}};
    if (writeExplorationProfile) {
      // Opt-in TD-06 same-session EP fixture (Desktop zero-mouse). Default off
      // preserves H4/WA probe semantics. DenseUint32 remains refused.
      defaultConfiguration.set("explorationProfiling", JsonObject{
          {"enabled", true},
          {"intervalSeconds", 1},
          {"slowOperationMilliseconds", 50},
          {"entityDetailLimit", 12},
          {"npcDetails", false},
          {"regionalDetails", false},
          {"writeReportsToFiles", true},
          {"reportFileMaxBytes", 8388608},
          {"reportFileBackups", 3}});
    }
    settings.defaultConfiguration = std::move(defaultConfiguration);
    settings.logLevel = writeExplorationProfile ? LogLevel::Info : LogLevel::Error;
    settings.quiet = true;
    settings.includeUGC = false;

    Root root(settings);
    auto device = File::ephemeralFile();
    auto facade = make_shared<NullFacade>();
    WorldStorage storage(Vec2U(64, 64), device, facade);

    ExplorationProfilePtr explorationProfile;
    String epReportDir;
    if (writeExplorationProfile) {
      explorationProfile = ExplorationProfile::create("server", "l5-ws-probe");
      if (!explorationProfile) {
        std::printf("FAIL: explorationProfile create returned null (enabled config missing)\n");
        return 1;
      }
      storage.setExplorationProfile(explorationProfile);
      epReportDir = Root::singleton().toStoragePath("logs/exploration");
      std::printf("ep_enabled=1\n");
      std::printf("ep_report_dir=%s\n", epReportDir.utf8Ptr());
      std::printf("ep_correlation_not_sole_proof=1\n");
    }

    WorldStorageComputeLiveInstallHost host(&storage);

    Vec2I const sector{0, 0};
    if (!host.sectorReady(sector)) {
      std::printf("FAIL: sectorReady\n");
      return 1;
    }

    BiomeIndex preBlock = 0;
    BiomeIndex preEnv = 0;
    if (!readTile0(host, sector, preBlock, preEnv)) {
      std::printf("FAIL: snapshot pre\n");
      return 1;
    }

    size_t const n = WorldGenerationComputeLiveInstall::sectorTileWordCount();
    auto words = biomeWords(n);
    WorldGenerationComputeLivePublication pub;
    pub.identity.worldEpoch = 1;
    pub.identity.sequence = 1;
    pub.identity.kernelVersion = 1;
    pub.identity.kernel = refuseDense ? WorldGenerationComputeKernel::DenseUint32Xor
                                      : WorldGenerationComputeKernel::BiomeIdBucket;
    pub.values = words;
    pub.outputFingerprint = WorldGenerationComputeService::fingerprintInput(words);

    WorldGenerationComputeRuntime runtime;
    WorldGenerationComputeRuntime::Options options;
    options.enabled = true;
    options.serverTileMaterializeLimited = true;
    options.liveInstallLimited = true;
    runtime.startOnWorldThread(options);

    WorldGenerationComputeRuntime::ServerTileLiveInstallOffer offer;
    offer.publication = &pub;
    offer.sector = sector;
    offer.backupPath = backupDir;
    offer.backupCopyVerified = !refuseNoBackup;
    offer.shadowVerdict = refuseDiverge ? WorldGenerationComputeShadowVerdict::Diverged
                                        : WorldGenerationComputeShadowVerdict::Equal;

    WorldGenerationComputeLiveInstallRecord rec;
    {
      // Outer boundary Scope — ExplorationProfile::report must not run inside.
      ExplorationProfile::Scope epScope(explorationProfile.get(),
          "l5.materializeServerTileThenInstallLive");
      rec = runtime.materializeServerTileThenInstallLive(&host, offer);
      epScope.stop();
    }
    BiomeIndex postBlock = preBlock;
    BiomeIndex postEnv = preEnv;
    readTile0(host, sector, postBlock, postEnv);

    std::printf(
        "l5_ws_probe: verdict=%s tilesMutated=%zu installed=%d block0=%u env0=%u "
        "pre_block0=%u pre_env0=%u\n",
        WorldGenerationComputeLiveInstall::liveInstallVerdictName(rec.verdict), rec.tilesMutated,
        rec.installedToLive ? 1 : 0, (unsigned)postBlock, (unsigned)postEnv, (unsigned)preBlock,
        (unsigned)preEnv);

    auto finish = [&](int code) {
      if (explorationProfile) {
        // Final report at outer boundary (never inside timed Scope).
        explorationProfile->report(true);
        uint64_t jsonlCount = countJsonlFiles(epReportDir);
        std::printf("ep_jsonl_count=%llu\n", (unsigned long long)jsonlCount);
        if (writeExplorationProfile && jsonlCount == 0) {
          std::printf("FAIL: --write-exploration-profile produced zero JSONL under ep_report_dir\n");
          code = 1;
        }
      }
      if (wipe) {
        // Deterministic cleanup of ephemeral scratch marker under storageDir.
        String marker = File::relativeTo(storageDir, "l5-ws-probe-wipe.marker");
        if (File::exists(marker))
          File::remove(marker);
        try {
          File::writeFile("wiped", marker);
          File::remove(marker);
        } catch (...) {
        }
        std::printf("l5_ws_probe: wipe cleanup done\n");
      }
      runtime.stopOnWorldThread();
      return code;
    };

    if (refuseNoBackup) {
      if (rec.verdict != WorldGenerationComputeLiveInstallVerdict::RefusedBackupNotVerified
          && rec.verdict != WorldGenerationComputeLiveInstallVerdict::RefusedNoBackupPath) {
        std::printf("FAIL: expected backup refuse (verdict=%s)\n",
            WorldGenerationComputeLiveInstall::liveInstallVerdictName(rec.verdict));
        return finish(1);
      }
      if (postBlock != preBlock || postEnv != preEnv || rec.installedToLive) {
        std::printf("FAIL: scratch mutated on refuse-no-backup\n");
        return finish(1);
      }
      std::printf("PASS: L5-WS-A refuse-no-backup (scratch intact)\n");
      return finish(0);
    }

    if (refuseDiverge) {
      if (rec.verdict != WorldGenerationComputeLiveInstallVerdict::RefusedShadowDiverged) {
        std::printf("FAIL: expected RefusedShadowDiverged\n");
        return finish(1);
      }
      if (postBlock != preBlock || postEnv != preEnv || rec.installedToLive) {
        std::printf("FAIL: scratch mutated on refuse-diverge\n");
        return finish(1);
      }
      std::printf("PASS: L5-WS-D refuse-diverge (scratch intact)\n");
      return finish(0);
    }

    if (refuseDense) {
      if (rec.verdict != WorldGenerationComputeLiveInstallVerdict::RefusedKernel) {
        std::printf("FAIL: expected RefusedKernel for DenseUint32\n");
        return finish(1);
      }
      if (postBlock != preBlock || postEnv != preEnv || rec.installedToLive) {
        std::printf("FAIL: scratch mutated on refuse-dense\n");
        return finish(1);
      }
      std::printf("PASS: L5-WS-D refuse-dense (scratch intact)\n");
      return finish(0);
    }

    if (rec.verdict != WorldGenerationComputeLiveInstallVerdict::InstalledLiveLimited
        || !rec.installedToLive || rec.tilesMutated != n) {
      std::printf("FAIL: install\n");
      return finish(1);
    }
    if (postBlock == preBlock && postEnv == preEnv) {
      std::printf("FAIL: no observable Block+Env mutation\n");
      return finish(1);
    }

    if (doRollback) {
      auto rb = runtime.rollbackLiveInstall(&host);
      BiomeIndex rbBlock = postBlock;
      BiomeIndex rbEnv = postEnv;
      readTile0(host, sector, rbBlock, rbEnv);
      std::printf("l5_ws_probe: rollback verdict=%s block0=%u env0=%u\n",
          WorldGenerationComputeLiveInstall::liveInstallVerdictName(rb.verdict), (unsigned)rbBlock,
          (unsigned)rbEnv);
      if (rb.verdict != WorldGenerationComputeLiveInstallVerdict::RolledBack) {
        std::printf("FAIL: expected RolledBack\n");
        return finish(1);
      }
      if (rbBlock != preBlock || rbEnv != preEnv) {
        std::printf("FAIL: rollback did not restore snapshot\n");
        return finish(1);
      }
      std::printf("PASS: L5-WS-B/C install+rollback (Block+Env observable)\n");
      return finish(0);
    }

    std::printf("PASS: L5-WS-B install (Block+Env observable; backup gated)\n");
    return finish(0);
  } catch (std::exception const& e) {
    std::printf("FAIL: exception %s\n", e.what());
    return 1;
  }
}
