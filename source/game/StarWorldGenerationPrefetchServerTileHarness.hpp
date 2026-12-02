#pragma once

#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarVector.hpp"
#include "StarWorldGenerationComputePublish.hpp"
#include "StarWorldGenerationComputeServerTileMaterialize.hpp"
#include "StarWorldGenerationPrefetchWsVivoHarness.hpp"
#include "StarWorldGenerationStreamingPrefetch.hpp"

#include <cstdint>
#include <set>

namespace Star {

// H0 ST-B/C: PrefetchPlan/Scenario → ServerTile private materialize (FakeHost).
// Cloud-safe: no WorldStorage write, no install-to-live, no DenseUint32 invent,
// no Desktop ST-D/E. DenseUint32 off · ZERO mouse · Programs intocado.

class WorldGenerationPrefetchServerTileFlags {
public:
  static constexpr bool RequiresGui = false;
  static constexpr bool DenseUint32 = false;
  static constexpr bool WritesWorldStorage = false;
  static constexpr bool InstallToLive = false;
  static constexpr bool OpensPrograms = false;
  static constexpr bool TouchesStorageInstalaveis = false;
};

struct WorldGenerationPrefetchServerTileOffer {
  Vec2U sector{};
  WorldGenerationStreamSectorKind kind = WorldGenerationStreamSectorKind::NewTerrain;
  bool planOnly = true;
};

struct WorldGenerationPrefetchServerTileSectorLess {
  bool operator()(Vec2U const& a, Vec2U const& b) const {
    return a[0] < b[0] || (a[0] == b[0] && a[1] < b[1]);
  }
};

using WorldGenerationPrefetchServerTileSectorSet =
    std::set<Vec2U, WorldGenerationPrefetchServerTileSectorLess>;

struct WorldGenerationPrefetchServerTileResult {
  uint64_t offered = 0;
  uint64_t materializedPrivate = 0;
  uint64_t skippedSaved = 0;
  uint64_t skippedHot = 0;
  uint64_t refusedInstallToLive = 0;
  uint64_t refusedOther = 0;
  bool writesWorldStorage = false;
  bool installToLive = false;
  bool denseUint32 = false;

  bool stbPlanOffersOk(uint64_t expectedOffers) const {
    return offered == expectedOffers && !writesWorldStorage && !installToLive && !denseUint32
        && refusedInstallToLive == 0;
  }

  bool stcPrivateMaterializeOk(uint64_t expectedMaterialized) const {
    return materializedPrivate == expectedMaterialized && offered >= expectedMaterialized
        && !writesWorldStorage && !installToLive && !denseUint32;
  }
};

class WorldGenerationPrefetchServerTileDriver {
public:
  static WorldGenerationComputeLivePublication makeFakeBiomePublication(
      uint64_t sequence, uint32_t biomeWord = 3u) {
    WorldGenerationComputeLivePublication pub;
    pub.ticket.id = sequence;
    pub.identity.worldEpoch = 7;
    pub.identity.sequence = sequence;
    pub.identity.kernelVersion = 1;
    pub.identity.kernel = WorldGenerationComputeKernel::BiomeIdBucket;
    size_t const n = WorldGenerationComputeServerTileMaterialize::sectorTileCount();
    pub.values.clear();
    for (size_t i = 0; i < n; ++i)
      pub.values.append(biomeWord);
    return pub;
  }

  static List<WorldGenerationPrefetchServerTileOffer> offersFromSteps(
      List<WorldGenerationPrefetchWsVivoStep> const& steps,
      WorldGenerationPrefetchServerTileSectorSet const& alreadyMaterialized =
          WorldGenerationPrefetchServerTileSectorSet()) {
    List<WorldGenerationPrefetchServerTileOffer> offers;
    for (auto const& step : steps) {
      if (step.kind == WorldGenerationStreamSectorKind::SavedCompletion)
        continue;
      if (step.kind != WorldGenerationStreamSectorKind::NewTerrain
          && step.kind != WorldGenerationStreamSectorKind::StartupWarmup
          && step.kind != WorldGenerationStreamSectorKind::HotRevisit)
        continue;
      if (alreadyMaterialized.count(step.sector))
        continue;
      offers.append({step.sector, step.kind, true});
    }
    return offers;
  }

  static WorldGenerationPrefetchServerTileResult planOffersOnly(
      List<WorldGenerationPrefetchWsVivoStep> const& steps,
      WorldGenerationPrefetchServerTileSectorSet const& alreadyMaterialized =
          WorldGenerationPrefetchServerTileSectorSet()) {
    WorldGenerationPrefetchServerTileResult result;
    result.writesWorldStorage = WorldGenerationPrefetchServerTileFlags::WritesWorldStorage;
    result.installToLive = WorldGenerationPrefetchServerTileFlags::InstallToLive;
    result.denseUint32 = WorldGenerationPrefetchServerTileFlags::DenseUint32;

    for (auto const& step : steps) {
      if (step.kind == WorldGenerationStreamSectorKind::SavedCompletion) {
        ++result.skippedSaved;
        continue;
      }
      if ((step.kind == WorldGenerationStreamSectorKind::HotRevisit
              || step.kind == WorldGenerationStreamSectorKind::NewTerrain
              || step.kind == WorldGenerationStreamSectorKind::StartupWarmup)
          && alreadyMaterialized.count(step.sector)) {
        if (step.kind == WorldGenerationStreamSectorKind::HotRevisit)
          ++result.skippedHot;
        continue;
      }
    }

    auto offers = offersFromSteps(steps, alreadyMaterialized);
    result.offered = (uint64_t)offers.size();
    return result;
  }

  static WorldGenerationPrefetchServerTileResult runFakeMaterialize(
      WorldGenerationComputeServerTileMaterialize& mat,
      List<WorldGenerationPrefetchWsVivoStep> const& steps,
      WorldGenerationComputeLivePublication const& publication,
      WorldGenerationPrefetchServerTileSectorSet* materializedOut = nullptr,
      bool forceInstallToLive = false) {
    WorldGenerationPrefetchServerTileResult result;
    result.writesWorldStorage = false;
    result.installToLive = forceInstallToLive;
    result.denseUint32 = false;

    WorldGenerationPrefetchServerTileSectorSet already;
    if (materializedOut)
      already = *materializedOut;

    for (auto const& step : steps) {
      if (step.kind == WorldGenerationStreamSectorKind::SavedCompletion) {
        ++result.skippedSaved;
        continue;
      }
      if (step.kind != WorldGenerationStreamSectorKind::NewTerrain
          && step.kind != WorldGenerationStreamSectorKind::StartupWarmup
          && step.kind != WorldGenerationStreamSectorKind::HotRevisit)
        continue;
      if (already.count(step.sector)) {
        if (step.kind == WorldGenerationStreamSectorKind::HotRevisit)
          ++result.skippedHot;
        continue;
      }

      ++result.offered;

      WorldGenerationComputeServerTileMaterializeOffer offer;
      offer.publication = &publication;
      offer.baseMode = WorldGenerationComputeServerTileBaseMode::DefaultConstruct;
      offer.requestInstallToLive = forceInstallToLive;
      offer.requestInventFromTerrainField = false;

      auto rec = mat.materialize(offer);
      if (rec.verdict
          == WorldGenerationComputeServerTileMaterializeVerdict::RefusedInstallToLive) {
        ++result.refusedInstallToLive;
        continue;
      }
      if (rec.verdict
          != WorldGenerationComputeServerTileMaterializeVerdict::MaterializedPrivateServerTileSector) {
        ++result.refusedOther;
        continue;
      }
      if (!rec.privateServerTileArray || rec.installedToLive) {
        ++result.refusedOther;
        continue;
      }
      ++result.materializedPrivate;
      already.insert(step.sector);
    }

    if (materializedOut)
      *materializedOut = std::move(already);
    return result;
  }
};

}
