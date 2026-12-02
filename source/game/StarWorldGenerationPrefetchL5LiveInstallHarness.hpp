#pragma once

#include "StarList.hpp"
#include "StarString.hpp"
#include "StarVector.hpp"
#include "StarWorldGenerationCompute.hpp"
#include "StarWorldGenerationComputeLiveInstall.hpp"
#include "StarWorldGenerationComputePublish.hpp"
#include "StarWorldGenerationComputeRuntime.hpp"
#include "StarWorldGenerationComputeServerTileMaterialize.hpp"
#include "StarWorldGenerationPrefetchServerTileHarness.hpp"
#include "StarWorldGenerationPrefetchWsVivoHarness.hpp"

#include <cstdint>
#include <cstring>

namespace Star {

// H0 E5 glue: PrefetchServerTile offers → L5 FakeHost LiveInstall + rollback.
// Cloud-safe. DenseUint32 off · ZERO mouse · Programs intocado · no WorldStorage.
// Greppable Integrator tokens: HARNESS_OK | HARNESS_MISS
// Cites H4 L5 APIs (materializeServerTileThenInstallLive / rollbackLiveInstall /
// bridgeChannelsForLiveInstall) — does not edit H4 packs.

class WorldGenerationPrefetchL5LiveInstallFlags {
public:
  static constexpr bool RequiresGui = false;
  static constexpr bool DenseUint32 = false;
  static constexpr bool WritesWorldStorage = false;
  static constexpr bool OpensPrograms = false;
  static constexpr bool TouchesStorageInstalaveis = false;
  // ST-B/C path remains InstallToLive=false; live only via L5 Runtime bridge.
  static constexpr bool StbcInstallToLive = false;
};

class WorldGenerationPrefetchL5LiveInstallHarnessTokens {
public:
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* Miss = "HARNESS_MISS";
};

struct WorldGenerationPrefetchL5LiveInstallFakeHost
    : WorldGenerationComputeLiveInstallHost {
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

struct WorldGenerationPrefetchL5LiveInstallResult {
  uint64_t offered = 0;
  uint64_t installedLive = 0;
  uint64_t rolledBack = 0;
  uint64_t skippedSaved = 0;
  uint64_t refused = 0;
  bool denseUint32 = false;
  bool writesWorldStorage = false;
  bool requiresGui = false;
  char const* harnessToken = WorldGenerationPrefetchL5LiveInstallHarnessTokens::Miss;

  bool harnessOk() const {
    return harnessToken
        && std::strcmp(harnessToken, WorldGenerationPrefetchL5LiveInstallHarnessTokens::Ok)
            == 0;
  }
};

class WorldGenerationPrefetchL5LiveInstallDriver {
public:
  static WorldGenerationComputeLivePublication makeFakeBiomePublication(
      uint64_t sequence, uint32_t biomeWord = 3u) {
    auto pub = WorldGenerationPrefetchServerTileDriver::makeFakeBiomePublication(
        sequence, biomeWord);
    pub.backend = WorldGenerationComputeBackend::CpuReference;
    pub.outputFingerprint = WorldGenerationComputeService::fingerprintInput(pub.values);
    return pub;
  }

  // Prefetch steps → L5 materializeServerTileThenInstallLive (+ rollback) FakeHost.
  // Runtime must already be started with serverTileMaterializeLimited + liveInstallLimited
  // for HARNESS_OK; otherwise tokens Miss (gates off / refuse).
  static WorldGenerationPrefetchL5LiveInstallResult runFake(
      WorldGenerationComputeRuntime& runtime,
      WorldGenerationComputeLiveInstallHost* host,
      List<WorldGenerationPrefetchWsVivoStep> const& steps,
      WorldGenerationComputeLivePublication const& publication,
      WorldGenerationComputeShadowVerdict shadowVerdict =
          WorldGenerationComputeShadowVerdict::Equal) {
    WorldGenerationPrefetchL5LiveInstallResult result;
    result.denseUint32 = WorldGenerationPrefetchL5LiveInstallFlags::DenseUint32;
    result.writesWorldStorage = WorldGenerationPrefetchL5LiveInstallFlags::WritesWorldStorage;
    result.requiresGui = WorldGenerationPrefetchL5LiveInstallFlags::RequiresGui;
    result.harnessToken = WorldGenerationPrefetchL5LiveInstallHarnessTokens::Miss;

    if (publication.identity.kernel == WorldGenerationComputeKernel::DenseUint32Xor) {
      result.denseUint32 = true;
      ++result.refused;
      return result;
    }

    for (auto const& step : steps) {
      if (step.kind == WorldGenerationStreamSectorKind::SavedCompletion) {
        ++result.skippedSaved;
        continue;
      }
      if (step.kind != WorldGenerationStreamSectorKind::NewTerrain
          && step.kind != WorldGenerationStreamSectorKind::StartupWarmup
          && step.kind != WorldGenerationStreamSectorKind::HotRevisit)
        continue;

      ++result.offered;

      WorldGenerationComputeRuntime::ServerTileLiveInstallOffer offer;
      offer.publication = &publication;
      offer.sector = Vec2I{(int)step.sector[0], (int)step.sector[1]};
      offer.backupPath = String("M:/fake/backup-e5-prefetch-l5");
      offer.backupCopyVerified = true;
      offer.shadowVerdict = shadowVerdict;
      offer.baseMode = WorldGenerationComputeServerTileBaseMode::DefaultConstruct;

      auto installed = runtime.materializeServerTileThenInstallLive(host, offer);
      if (installed.verdict
          != WorldGenerationComputeLiveInstallVerdict::InstalledLiveLimited
          || !installed.installedToLive) {
        ++result.refused;
        continue;
      }
      ++result.installedLive;

      auto rb = runtime.rollbackLiveInstall(host);
      if (rb.verdict != WorldGenerationComputeLiveInstallVerdict::RolledBack) {
        ++result.refused;
        continue;
      }
      ++result.rolledBack;
    }

    if (result.offered > 0 && result.installedLive == result.offered
        && result.rolledBack == result.offered && result.refused == 0
        && !result.denseUint32 && !result.writesWorldStorage && !result.requiresGui
        && WorldGenerationPrefetchL5LiveInstallFlags::StbcInstallToLive == false) {
      result.harnessToken = WorldGenerationPrefetchL5LiveInstallHarnessTokens::Ok;
    }
    return result;
  }
};

}
