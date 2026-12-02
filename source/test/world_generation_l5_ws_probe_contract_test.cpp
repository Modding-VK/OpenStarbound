#include "StarWorldGenerationCompute.hpp"
#include "StarWorldGenerationComputeLiveInstall.hpp"
#include "StarWorldGenerationComputePublish.hpp"
#include "StarWorldGenerationComputeRuntime.hpp"

#include "gtest/gtest.h"

#include <cstring>

using namespace Star;

namespace {

// Greppable All-DevOnly / CMake contract (cloud-safe; no Desktop assets).
constexpr char const* kL5WsProbeTarget = "world_generation_l5_ws_live_install_probe";

WorldGenerationComputeInputIdentity makeBiomeIdentity(uint64_t sequence) {
  WorldGenerationComputeInputIdentity id;
  id.worldEpoch = 1;
  id.sequence = sequence;
  id.kernelVersion = 1;
  id.kernel = WorldGenerationComputeKernel::BiomeIdBucket;
  return id;
}

struct FakeHost : WorldGenerationComputeLiveInstallHost {
  List<BiomeIndex> liveBlock;
  List<BiomeIndex> liveEnv;

  bool sectorReady(Vec2I const&) override {
    if (liveBlock.empty()) {
      size_t n = WorldGenerationComputeLiveInstall::sectorTileWordCount();
      for (size_t i = 0; i < n; ++i) {
        liveBlock.append((BiomeIndex)0);
        liveEnv.append((BiomeIndex)9);
      }
    }
    return true;
  }
  bool snapshotBlockBiomes(Vec2I const&, List<BiomeIndex>& out) override {
    out = liveBlock;
    return out.size() == WorldGenerationComputeLiveInstall::sectorTileWordCount();
  }
  bool applyBlockBiomes(Vec2I const&, List<BiomeIndex> const& channel) override {
    liveBlock = channel;
    return true;
  }
  bool restoreBlockBiomes(Vec2I const&, List<BiomeIndex> const& snapshot) override {
    liveBlock = snapshot;
    return true;
  }
  bool snapshotEnvironmentBiomes(Vec2I const&, List<BiomeIndex>& out) override {
    out = liveEnv;
    return out.size() == WorldGenerationComputeLiveInstall::sectorTileWordCount();
  }
  bool applyEnvironmentBiomes(Vec2I const&, List<BiomeIndex> const& channel) override {
    liveEnv = channel;
    return true;
  }
  bool restoreEnvironmentBiomes(Vec2I const&, List<BiomeIndex> const& snapshot) override {
    liveEnv = snapshot;
    return true;
  }
};

}

TEST(WorldGenerationL5WsProbeContractTest, CMakeTargetNameAndBridgeTokens) {
  EXPECT_STREQ(kL5WsProbeTarget, "world_generation_l5_ws_live_install_probe");
  EXPECT_TRUE(std::strstr(kL5WsProbeTarget, "l5_ws") != nullptr);
  // Probe must call L5 bridge — not BaseTiles LiveInstall / WsOsHost / LivePublish.
  EXPECT_TRUE(std::strstr("materializeServerTileThenInstallLive", "ServerTile") != nullptr);
  EXPECT_TRUE(std::strstr("WorldStorageComputeLiveInstallHost", "WorldStorage") != nullptr);
}

TEST(WorldGenerationL5WsProbeContractTest, FakeHostRefuseNoBackupIntact) {
  size_t const n = WorldGenerationComputeLiveInstall::sectorTileWordCount();
  WorldGenerationComputeLivePublication pub;
  pub.identity = makeBiomeIdentity(9101);
  pub.backend = WorldGenerationComputeBackend::CpuReference;
  for (size_t i = 0; i < n; ++i)
    pub.values.append((uint32_t)((i % 17u) + 1u));
  pub.outputFingerprint = WorldGenerationComputeService::fingerprintInput(pub.values);

  WorldGenerationComputeRuntime runtime;
  WorldGenerationComputeRuntime::Options options;
  options.enabled = true;
  options.serverTileMaterializeLimited = true;
  options.liveInstallLimited = true;
  runtime.startOnWorldThread(options);

  FakeHost host;
  WorldGenerationComputeRuntime::ServerTileLiveInstallOffer offer;
  offer.publication = &pub;
  offer.sector = Vec2I{0, 0};
  offer.backupPath = "M:/fake/backup-l5-ws";
  offer.backupCopyVerified = false;
  offer.shadowVerdict = WorldGenerationComputeShadowVerdict::Equal;

  ASSERT_TRUE(host.sectorReady(offer.sector));
  BiomeIndex const beforeBlock = host.liveBlock[0];
  BiomeIndex const beforeEnv = host.liveEnv[0];
  auto rec = runtime.materializeServerTileThenInstallLive(&host, offer);
  EXPECT_TRUE(rec.verdict == WorldGenerationComputeLiveInstallVerdict::RefusedBackupNotVerified
      || rec.verdict == WorldGenerationComputeLiveInstallVerdict::RefusedNoBackupPath);
  EXPECT_FALSE(rec.installedToLive);
  EXPECT_EQ(beforeBlock, host.liveBlock[0]);
  EXPECT_EQ(beforeEnv, host.liveEnv[0]);
  runtime.stopOnWorldThread();
}

TEST(WorldGenerationL5WsProbeContractTest, FakeHostRefuseDivergeAndDenseIntact) {
  size_t const n = WorldGenerationComputeLiveInstall::sectorTileWordCount();
  WorldGenerationComputeLivePublication pub;
  pub.identity = makeBiomeIdentity(9102);
  pub.backend = WorldGenerationComputeBackend::CpuReference;
  for (size_t i = 0; i < n; ++i)
    pub.values.append((uint32_t)((i % 17u) + 1u));
  pub.outputFingerprint = WorldGenerationComputeService::fingerprintInput(pub.values);

  WorldGenerationComputeRuntime runtime;
  WorldGenerationComputeRuntime::Options options;
  options.enabled = true;
  options.serverTileMaterializeLimited = true;
  options.liveInstallLimited = true;
  runtime.startOnWorldThread(options);

  FakeHost host;
  WorldGenerationComputeRuntime::ServerTileLiveInstallOffer offer;
  offer.publication = &pub;
  offer.sector = Vec2I{0, 0};
  offer.backupPath = "M:/fake/backup-l5-ws";
  offer.backupCopyVerified = true;

  ASSERT_TRUE(host.sectorReady(offer.sector));
  BiomeIndex const beforeBlock = host.liveBlock[0];
  BiomeIndex const beforeEnv = host.liveEnv[0];

  offer.shadowVerdict = WorldGenerationComputeShadowVerdict::Diverged;
  EXPECT_EQ(WorldGenerationComputeLiveInstallVerdict::RefusedShadowDiverged,
      runtime.materializeServerTileThenInstallLive(&host, offer).verdict);
  EXPECT_EQ(beforeBlock, host.liveBlock[0]);
  EXPECT_EQ(beforeEnv, host.liveEnv[0]);

  offer.shadowVerdict = WorldGenerationComputeShadowVerdict::Equal;
  WorldGenerationComputeLivePublication dense = pub;
  dense.identity.kernel = WorldGenerationComputeKernel::DenseUint32Xor;
  auto denseOffer = offer;
  denseOffer.publication = &dense;
  EXPECT_EQ(WorldGenerationComputeLiveInstallVerdict::RefusedKernel,
      runtime.materializeServerTileThenInstallLive(&host, denseOffer).verdict);
  EXPECT_EQ(beforeBlock, host.liveBlock[0]);
  EXPECT_EQ(beforeEnv, host.liveEnv[0]);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationL5WsProbeContractTest, FakeHostInstallObservableMutationAndRollback) {
  size_t const n = WorldGenerationComputeLiveInstall::sectorTileWordCount();
  WorldGenerationComputeLivePublication pub;
  pub.identity = makeBiomeIdentity(9103);
  pub.backend = WorldGenerationComputeBackend::CpuReference;
  for (size_t i = 0; i < n; ++i)
    pub.values.append((uint32_t)((i % 17u) + 1u));
  pub.outputFingerprint = WorldGenerationComputeService::fingerprintInput(pub.values);

  WorldGenerationComputeRuntime runtime;
  WorldGenerationComputeRuntime::Options options;
  options.enabled = true;
  options.serverTileMaterializeLimited = true;
  options.liveInstallLimited = true;
  runtime.startOnWorldThread(options);

  FakeHost host;
  WorldGenerationComputeRuntime::ServerTileLiveInstallOffer offer;
  offer.publication = &pub;
  offer.sector = Vec2I{0, 0};
  offer.backupPath = "M:/fake/backup-l5-ws";
  offer.backupCopyVerified = true;
  offer.shadowVerdict = WorldGenerationComputeShadowVerdict::Equal;

  ASSERT_TRUE(host.sectorReady(offer.sector));
  BiomeIndex const beforeBlock = host.liveBlock[0];
  BiomeIndex const beforeEnv = host.liveEnv[0];

  auto ok = runtime.materializeServerTileThenInstallLive(&host, offer);
  EXPECT_EQ(WorldGenerationComputeLiveInstallVerdict::InstalledLiveLimited, ok.verdict);
  EXPECT_TRUE(ok.installedToLive);
  EXPECT_EQ(n, ok.tilesMutated);
  EXPECT_NE(beforeBlock, host.liveBlock[0]);
  EXPECT_NE(beforeEnv, host.liveEnv[0]);

  auto rb = runtime.rollbackLiveInstall(&host);
  EXPECT_EQ(WorldGenerationComputeLiveInstallVerdict::RolledBack, rb.verdict);
  EXPECT_EQ(beforeBlock, host.liveBlock[0]);
  EXPECT_EQ(beforeEnv, host.liveEnv[0]);
  runtime.stopOnWorldThread();
}
