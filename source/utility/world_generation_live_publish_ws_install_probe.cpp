#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarRoot.hpp"
#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationLivePublishWsOsHost.hpp"
#include "StarWorldGenerationLivePublishWorldStorage.hpp"
#include "StarWorldGenerationPreparedSector.hpp"

#include <cstdio>
#include <cstring>

using namespace Star;

namespace {

void usage(char const* argv0) {
  std::printf(
      "usage: %s <assetDirectory> <storageDir> <backupDir>\n"
      "       [--create-backup] [--unauthorized] [--rollback] [--wipe]\n"
      "H1 G-LIVE T3: authorizeLiveInstall → LiveDeferred → PreparedSector→WS\n"
      "real scratch (loadHarnessSector) with backup gate + optional rollback.\n"
      "Zero mouse. Programs intocado. DenseUint32 off. Sandbox only.\n",
      argv0);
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

WorldGenerationPreparedProductIdentity sampleIdentity() {
  // Sector must be in-bounds for scratch worldSize 64x64 (WorldSectorSize=32
  // → valid sectors [0,1]×[0,1]). {2,3} caused Desktop G2 RefusedApplyFailed
  // with empty err @82d3b3e7; H3 vivo uses {1,1} and PASSes.
  return WorldGenerationPreparedProductIdentity{{1, 1}, 11, 12, 13};
}

}

// Desktop: world_generation_live_publish_ws_install_probe
int main(int argc, char** argv) {
  std::printf("world_generation_live_publish_ws_install_probe\n");
  if (argc < 4) {
    usage(argv[0]);
    return 2;
  }

  String assetDirectory(argv[1]);
  String storageDir(argv[2]);
  String backupDir(argv[3]);
  bool createBackup = false;
  bool unauthorized = false;
  bool doRollback = false;
  bool wipe = false;
  for (int i = 4; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--create-backup"))
      createBackup = true;
    else if (!std::strcmp(argv[i], "--unauthorized"))
      unauthorized = true;
    else if (!std::strcmp(argv[i], "--rollback"))
      doRollback = true;
    else if (!std::strcmp(argv[i], "--wipe"))
      wipe = true;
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
      std::printf("glive_ws: created backup copy -> '%s'\n", backupDir.utf8Ptr());
    }
    if (!File::isDirectory(backupDir)) {
      std::printf("FAIL: backupDir is not a directory (pass --create-backup first)\n");
      return 1;
    }

    Root::Settings settings{};
    settings.assetsSettings.assetTimeToLive = 60.0f;
    settings.assetsSettings.audioDecompressLimit = 0.0f;
    settings.assetsSettings.workerPoolSize = 0;
    settings.assetDirectories = {assetDirectory};
    settings.storageDirectory = storageDir;
    settings.defaultConfiguration =
        JsonObject{{"configurationVersion", 1}, {"worldThreading", JsonObject{}}};
    settings.logLevel = LogLevel::Error;
    settings.quiet = true;
    settings.includeUGC = false;

    Root root(settings);

    String scratchPath = File::relativeTo(storageDir, "scratch-h1-glive-ws.world");
    WorldGenerationLivePublishWsOsHost host;
    if (!host.openScratch(scratchPath)) {
      std::printf("FAIL: openScratch (%s)\n", host.lastError().utf8Ptr());
      return 1;
    }

    WorldGenerationPreparedSectorStore store;
    WorldGenerationLivePublishBridge bridge;
    WorldGenerationLivePublishWsInstall install;
    auto identity = sampleIdentity();
    auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, 0x45u, 96));

    WorldGenerationLivePublishIntent intent;
    if (unauthorized) {
      auto staged = store.stageHandoff(7, id, identity);
      intent = bridge.prepareFromStaged(
          store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
      if (intent.outcome != WorldGenerationLivePublishOutcome::LiveRefused) {
        std::printf("FAIL: expected LiveRefused without authorize (outcome=%u)\n",
            (unsigned)intent.outcome);
        return 1;
      }
    } else {
      if (!store.authorizeLiveInstall(id)) {
        std::printf("FAIL: authorizeLiveInstall\n");
        return 1;
      }
      auto staged = store.stageHandoff(7, id, identity);
      if (staged.outcome != WorldGenerationPreparedHandoffOutcome::Ready) {
        std::printf("FAIL: stageHandoff\n");
        return 1;
      }
      intent = bridge.prepareFromStaged(
          store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
      if (intent.outcome != WorldGenerationLivePublishOutcome::AuthorizedSandbox
          || !intent.writesWorldStorage) {
        std::printf("FAIL: prepare AuthorizedSandbox (outcome=%u writes=%d)\n",
            (unsigned)intent.outcome, (int)intent.writesWorldStorage);
        return 1;
      }
    }

    WorldGenerationLivePublishWsOffer offer;
    offer.backupPath = backupDir;
    offer.backupCopyVerified = true;
    auto rec = install.apply(&bridge, &host, intent, offer);

    if (unauthorized) {
      if (rec.verdict != WorldGenerationLivePublishWsVerdict::RefusedUnauthorized
          || rec.installedToLive || rec.writesWorldStorage) {
        std::printf("FAIL: G0 expected RefusedUnauthorized (verdict=%s installed=%d writes=%d)\n",
            WorldGenerationLivePublishWsInstall::verdictName(rec.verdict),
            (int)rec.installedToLive, (int)rec.writesWorldStorage);
        return 1;
      }
      std::printf(
          "PASS: G0 unauthorized LiveDeferred refused (verdict=%s writesWorldStorage=0)\n",
          WorldGenerationLivePublishWsInstall::verdictName(rec.verdict));
      if (wipe)
        host.wipeScratch();
      else
        host.closeScratch();
      return 0;
    }

    if (rec.verdict != WorldGenerationLivePublishWsVerdict::InstalledLive || !rec.installedToLive
        || !rec.writesWorldStorage) {
      std::printf("FAIL: G2 install (verdict=%s installed=%d writes=%d err=%s)\n",
          WorldGenerationLivePublishWsInstall::verdictName(rec.verdict), (int)rec.installedToLive,
          (int)rec.writesWorldStorage, host.lastError().utf8Ptr());
      return 1;
    }
    if (!host.tilesMutatedObservable(intent.path.sector)) {
      std::printf("FAIL: G2 no observable WorldStorage tile mutation\n");
      return 1;
    }
    auto after = host.markerAt(intent.path.sector);
    if (!after || *after == 0) {
      std::printf("FAIL: G2 marker missing in worldMetadata after install\n");
      return 1;
    }

    std::printf(
        "PASS: G1/G2 InstalledLive sector=(%d,%d) marker=%llu snapshot=%llu "
        "writesWorldStorage=1 tilesMutated=1\n",
        intent.path.sector[0], intent.path.sector[1], (unsigned long long)*after,
        (unsigned long long)rec.markerSnapshot);

    if (doRollback) {
      auto rolled = install.rollback(&host);
      if (rolled.verdict != WorldGenerationLivePublishWsVerdict::RolledBack || !rolled.rolledBack) {
        std::printf("FAIL: G3 rollback (verdict=%s)\n",
            WorldGenerationLivePublishWsInstall::verdictName(rolled.verdict));
        return 1;
      }
      auto restored = host.markerAt(intent.path.sector);
      if (!restored || *restored != rec.markerSnapshot) {
        std::printf("FAIL: G3 marker not restored (got=%llu want=%llu)\n",
            restored ? (unsigned long long)*restored : 0ull,
            (unsigned long long)rec.markerSnapshot);
        return 1;
      }
      std::printf("PASS: G3 rollback restored marker=%llu\n",
          (unsigned long long)rec.markerSnapshot);
    }

    if (wipe)
      host.wipeScratch();
    else
      host.closeScratch();
    return 0;
  } catch (std::exception const& e) {
    std::printf("FAIL: exception %s\n", e.what());
    return 1;
  }
}
