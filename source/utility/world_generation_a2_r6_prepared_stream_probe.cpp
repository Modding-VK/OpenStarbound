#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarRoot.hpp"
#include "StarWorldGenerationA2R6PreparedStreamHarness.hpp"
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
      "usage: %s [<assetDirectory> <storageDir> <backupDir>] [--fake-only] [--create-backup]\n"
      "A2 residual R6: PreparedSectorStore→LivePublishBridge→WsInstall (C4 prepared_stream_action).\n"
      "Cloud: --fake-only / no-assets → Skip/Miss (Fake glue ok; ACEITA_R6 = Desktop Path B only).\n"
      "Desktop: same scratch · ≥1 Ready→authorize→WsInstall · sameWs=1 · DenseUint32 OFF.\n"
      "Cite: internal/h0-a2-r6-tip-kickoff-pack-9897baaa-2026-12-01.md\n",
      argv0);
}

void printLine(char const* pin, WorldGenerationA2R6PreparedStreamAction const& line) {
  std::printf(
      "A2-R6: pin=%s handoffReady=%u prepared_stream_action=%u sameWs=%u\n"
      "auth_flag_only=%u writesWorldStorage_ready=%u runtimeWire=%u dense=0 "
      "authorizeProxy=%u citeOnlyProxy=%u r5L5Proxy=%u stream_evidence=%u token=%s\n",
      pin, line.handoffReady, line.preparedStreamAction, line.sameWs, line.authFlagOnly,
      line.writesWorldStorageReady, line.runtimeWire, line.authorizeProxy, line.citeOnlyProxy,
      line.r5L5Proxy, line.streamEvidence, line.token);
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

// Sector in-bounds for scratch worldSize 64x64 (WorldSectorSize=32 → [0,1]×[0,1]).
WorldGenerationPreparedProductIdentity sampleIdentity(Vec2I sector, uint64_t sequence) {
  return WorldGenerationPreparedProductIdentity{sector, 11, sequence, 13};
}

} // namespace

int main(int argc, char** argv) {
  std::printf("%s\n", WorldGenerationA2R6PreparedTokens::Probe);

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

  WorldGenerationA2R6PreparedStreamFakeHost fake;
  // Path A: --fake-only / no-assets → SkipNoAssets (gtest proves Fake glue; ACEITA_R6 = Desktop only).
  if (fakeOnly || !assetDirectory || !File::isDirectory(assetDirectory)) {
    printLine("local", fake.skipNoAssets());
    return 0;
  }

  if (!storageDir || !backupDir) {
    printLine("local", fake.skipNoAssets());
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
      WorldGenerationA2R6PreparedStreamAction miss;
      miss.token = WorldGenerationA2R6PreparedTokens::MissNoLiveInstall;
      printLine("local", miss);
      return 0;
    }

    Root::Settings settings{};
    settings.assetsSettings.assetTimeToLive = 60.0f;
    settings.assetsSettings.audioDecompressLimit = 0.0f;
    settings.assetsSettings.workerPoolSize = 0;
    settings.assetDirectories = {String(assetDirectory)};
    settings.storageDirectory = storagePath;
    settings.defaultConfiguration =
        JsonObject{{"configurationVersion", 1}, {"worldThreading", JsonObject{}}};
    settings.logLevel = LogLevel::Error;
    settings.quiet = true;
    settings.includeUGC = false;

    Root root(settings);

    String scratchPath = File::relativeTo(storagePath, "scratch-a2-r6-prepared-stream.world");
    WorldGenerationLivePublishWsOsHost host;
    if (!host.openScratch(scratchPath)) {
      WorldGenerationA2R6PreparedStreamAction miss;
      miss.token = WorldGenerationA2R6PreparedTokens::MissNoLiveInstall;
      printLine("local", miss);
      return 0;
    }

    // sameWs: one OsHost / one scratch for the full Prepared→WsInstall stream.
    WorldGenerationPreparedSectorStore store;
    WorldGenerationLivePublishBridge bridge;
    WorldGenerationLivePublishWsInstall install;
    WorldGenerationA2R6PreparedStreamAction line;
    line.sameWs = 1;
    line.runtimeWire = WorldGenerationA2R6PreparedFlags::RuntimeWireDefaultOn ? 1u : 0u;

    unsigned const streamPasses = 2; // stream evidence (≥1); 2 ≠ G-LIVE one-shot alone
    for (unsigned pass = 0; pass < streamPasses; ++pass) {
      // Distinct in-bounds sectors keep sameWs stream independent of prior install.
      Vec2I const sector{1, (int)pass}; // {1,0} then {1,1}
      auto identity = sampleIdentity(sector, 12ull + pass);
      auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, 0x45u, 96));

      if (!store.authorizeLiveInstall(id)) {
        line.token = WorldGenerationA2R6PreparedTokens::MissNoHandoff;
        printLine("local", line);
        host.closeScratch();
        return 0;
      }
      line.authFlagOnly = 1;

      auto staged = store.stageHandoff(7, id, identity);
      if (staged.outcome != WorldGenerationPreparedHandoffOutcome::Ready) {
        line.token = WorldGenerationA2R6PreparedTokens::MissNoHandoff;
        printLine("local", line);
        host.closeScratch();
        return 0;
      }
      line.handoffReady = 1;
      line.writesWorldStorageReady = staged.writesWorldStorage ? 1u : 0u;
      ++line.streamEvidence;

      auto intent = bridge.prepareFromStaged(
          store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
      if (intent.outcome != WorldGenerationLivePublishOutcome::AuthorizedSandbox) {
        line.token = WorldGenerationA2R6PreparedTokens::MissNoLiveInstall;
        printLine("local", line);
        host.closeScratch();
        return 0;
      }

      WorldGenerationLivePublishWsOffer offer;
      offer.backupPath = backupPath;
      offer.backupCopyVerified = true;
      auto rec = install.apply(&bridge, &host, intent, offer);
      if (rec.verdict != WorldGenerationLivePublishWsVerdict::InstalledLive
          || !rec.installedToLive) {
        line.token = WorldGenerationA2R6PreparedTokens::MissNoLiveInstall;
        printLine("local", line);
        host.closeScratch();
        return 0;
      }
      line.preparedStreamAction = 1;
      line.sameWs = 1;
    }

    if (line.handoffReady >= 1 && line.preparedStreamAction >= 1 && line.sameWs == 1
        && line.authorizeProxy == 0 && line.citeOnlyProxy == 0 && line.r5L5Proxy == 0
        && line.runtimeWire == 0 && line.authFlagOnly >= 1 && line.writesWorldStorageReady == 0
        && line.streamEvidence >= 1 && !WorldGenerationA2R6PreparedFlags::DenseUint32) {
      line.token = WorldGenerationA2R6PreparedTokens::Ok;
    } else if (line.streamEvidence < 1) {
      line.token = WorldGenerationA2R6PreparedTokens::MissNoHandoff;
    } else {
      line.token = WorldGenerationA2R6PreparedTokens::MissNoLiveInstall;
    }

    printLine("local", line);
    host.closeScratch();
    return 0;
  } catch (std::exception const& e) {
    std::printf("FAIL: exception %s\n", e.what());
    WorldGenerationA2R6PreparedStreamAction miss;
    miss.token = WorldGenerationA2R6PreparedTokens::MissNoLiveInstall;
    printLine("local", miss);
    return 0;
  }
}
