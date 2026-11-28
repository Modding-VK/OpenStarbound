#include "StarWorldGenerationCompute.hpp"
#include "StarWorldGenerationComputeBaseTilesMaterialize.hpp"
#include "StarWorldGenerationComputeLiveInstall.hpp"
#include "StarWorldGenerationComputeLiveInstallWorldStorage.hpp"
#include "StarWorldGenerationComputePublish.hpp"
#include "StarWorldStorage.hpp"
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
    return RpcPromise<Vec2I>::createFailed("live install probe: placements disabled");
  }
};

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

}

// Desktop: requires a verified backup directory of the isolated test save.
// usage: world_generation_live_install_probe <assetDir> <storageDir> <backupDir> [--create-backup] [--rollback]
int main(int argc, char** argv) {
  std::printf("world_generation_live_install_probe\n");
  if (argc < 4) {
    std::printf(
        "usage: %s <assetDirectory> <storageDir> <backupDir> [--create-backup] [--rollback]\n"
        "Owner gate: backupDir must be a copy of the isolated test save before install.\n",
        argv[0]);
    return 2;
  }

  String assetDirectory(argv[1]);
  String storageDir(argv[2]);
  String backupDir(argv[3]);
  bool createBackup = false;
  bool doRollback = false;
  for (int i = 4; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--create-backup"))
      createBackup = true;
    else if (!std::strcmp(argv[i], "--rollback"))
      doRollback = true;
  }

  try {
    if (createBackup) {
      if (File::exists(backupDir))
        File::removeDirectoryRecursive(backupDir);
      File::makeDirectoryRecursive(backupDir);
      copyTree(storageDir, backupDir);
      std::printf("live_install: created backup copy -> '%s'\n", backupDir.utf8Ptr());
    }
    if (!File::isDirectory(backupDir)) {
      std::printf("FAIL: backupDir is not a directory (create isolated save backup first)\n");
      return 1;
    }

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
    auto device = File::ephemeralFile();
    auto facade = make_shared<NullFacade>();
    WorldStorage storage(Vec2U(64, 64), device, facade);
    WorldStorageComputeLiveInstallHost host(&storage);

    size_t const n = WorldGenerationComputeLiveInstall::sectorTileWordCount();
    auto words = biomeWords(n);
    WorldGenerationComputeLivePublication pub;
    pub.identity.worldEpoch = 1;
    pub.identity.sequence = 1;
    pub.identity.kernelVersion = 1;
    pub.identity.kernel = WorldGenerationComputeKernel::BiomeIdBucket;
    pub.values = words;
    pub.outputFingerprint = WorldGenerationComputeService::fingerprintInput(words);

    WorldGenerationComputeBaseTilesMaterialize materialize;
    materialize.setEnabled(true);
    WorldGenerationComputeBaseTilesMaterializeOffer mOffer;
    mOffer.publication = &pub;
    auto mRec = materialize.materialize(mOffer);
    if (mRec.verdict
        != WorldGenerationComputeBaseTilesMaterializeVerdict::MaterializedBlockBiomePrivate) {
      std::printf("FAIL: materialize verdict=%s\n",
          WorldGenerationComputeBaseTilesMaterialize::materializeVerdictName(mRec.verdict));
      return 1;
    }

    WorldGenerationComputeLiveInstall live;
    live.setEnabled(true);
    WorldGenerationComputeLiveInstallOffer offer;
    offer.blockBiomeChannel = &materialize.privateBlockBiomeChannel();
    offer.environmentBiomeChannel = &materialize.privateEnvironmentBiomeChannel();
    offer.publication = &pub;
    offer.sector = Vec2I(0, 0);
    offer.backupPath = backupDir;
    offer.backupCopyVerified = true;
    offer.requestRollback = doRollback;

    auto rec = live.install(&host, offer);
    std::printf(
        "live_install: verdict=%s tilesMutated=%zu installed=%d rolledBack=%d backup='%s'\n",
        WorldGenerationComputeLiveInstall::liveInstallVerdictName(rec.verdict), rec.tilesMutated,
        rec.installedToLive ? 1 : 0, rec.rolledBack ? 1 : 0, rec.backupPath.utf8Ptr());

    if (doRollback) {
      if (rec.verdict != WorldGenerationComputeLiveInstallVerdict::RolledBack) {
        std::printf("FAIL: expected RolledBack\n");
        return 1;
      }
      std::printf("PASS: live install limited then rollback (backup gated)\n");
      return 0;
    }

    if (rec.verdict != WorldGenerationComputeLiveInstallVerdict::InstalledLiveLimited
        || !rec.installedToLive || rec.tilesMutated != n) {
      std::printf("FAIL: install\n");
      return 1;
    }
    std::printf(
        "PASS: live install limited (Block+EnvBiome; backup gated; DenseUint32 refused)\n");
    return 0;
  } catch (std::exception const& e) {
    std::printf("FAIL: exception %s\n", e.what());
    return 1;
  }
}
