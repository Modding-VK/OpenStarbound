#pragma once

#include <cstdint>
#include <optional>
#include <utility>

#include "StarMaybe.hpp"
#include "StarWorldGenerationBaseTiles.hpp"
#include "StarWorldGenerationPreparedSector.hpp"
#include "StarWorldGenerationSectorShadow.hpp"
#include "StarWorldGenerationSelectorContext.hpp"

namespace Star {

// H1 / CPU-01: worker-private compute context that applies remaining H0 gates
// before handoff into PreparedSector. Move-only; never retains a live
// WorldTemplate pointer; never installs into WorldStorage.

enum class WorldGenerationH0GateKind : uint8_t {
  IdentityAligned = 0,
  LiveRevisionFresh,
  AssetGenerationFresh,
  ShadowAdmitted
};

enum class WorldGenerationPrivateComputeOutcome : uint8_t {
  Ready = 0,
  GateRefused,
  StaleRevision,
  StaleAssetGeneration,
  ShadowInactive,
  MissingShadow
};

struct WorldGenerationH0GateSnapshot {
  uint64_t worldEpoch = 0;
  uint64_t templateRevision = 0;
  uint64_t assetGeneration = 0; // hotReload / loadMods clock
  bool identityAligned = false;
  bool shadowAdmitted = false;
  bool liveRevisionFresh = false;
  bool assetGenerationFresh = false;

  bool allPassed() const {
    return identityAligned && shadowAdmitted && liveRevisionFresh && assetGenerationFresh;
  }
};

class WorldGenerationPrivateComputeContext {
public:
  WorldGenerationPrivateComputeContext(WorldGenerationPrivateComputeContext const&) = delete;
  WorldGenerationPrivateComputeContext& operator=(WorldGenerationPrivateComputeContext const&) = delete;
  WorldGenerationPrivateComputeContext(WorldGenerationPrivateComputeContext&&) = default;
  WorldGenerationPrivateComputeContext& operator=(WorldGenerationPrivateComputeContext&&) = default;

  // Open from POD identities + H0 clocks. Refused gates allocate no shadow.
  static std::optional<WorldGenerationPrivateComputeContext> tryOpen(
      WorldGenerationMemoryLedger& ledger,
      WorldGenerationSelectorContextIdentity selectorIdentity,
      WorldGenerationBaseTilesIdentity baseTilesIdentity,
      uint64_t liveTemplateRevision,
      uint64_t assetGeneration,
      uint64_t expectedAssetGeneration);

  WorldGenerationH0GateSnapshot const& gates() const { return m_gates; }
  WorldGenerationBaseTilesIdentity const& baseTilesIdentity() const { return m_baseTiles; }
  WorldGenerationSelectorContextIdentity const& selectorIdentity() const { return m_selectors; }
  bool active() const { return m_shadow && m_shadow->active(); }

  // Private array never aliases live WorldTemplate / WorldStorage.
  bool reachesLiveTemplate() const { return false; }
  bool reachesLiveWorldStorage() const { return false; }

  // Affinity reuse: same world/revision/asset generation keeps the context.
  bool canReuse(uint64_t worldEpoch, uint64_t templateRevision, uint64_t assetGeneration) const;

  // Re-check live clocks; stale clears readiness without writing WorldStorage.
  WorldGenerationPrivateComputeOutcome revalidate(uint64_t liveTemplateRevision,
      uint64_t liveAssetGeneration);

  // Handoff BaseTilesPrivate into the prepared store (installAuthorized=false).
  Maybe<WorldGenerationPreparedProductId> handoffPrepared(
      WorldGenerationPreparedSectorStore& store,
      WorldGenerationPreparedProductIdentity productIdentity);

  void discard();

private:
  WorldGenerationPrivateComputeContext(WorldGenerationSelectorContextIdentity selectors,
      WorldGenerationBaseTilesIdentity baseTiles, WorldGenerationH0GateSnapshot gates,
      WorldGenerationSectorShadow shadow);

  static WorldGenerationH0GateSnapshot evaluateGates(
      WorldGenerationSelectorContextIdentity const& selectors,
      WorldGenerationBaseTilesIdentity const& baseTiles, uint64_t liveTemplateRevision,
      uint64_t assetGeneration, uint64_t expectedAssetGeneration, bool shadowAdmitted);

  WorldGenerationSelectorContextIdentity m_selectors;
  WorldGenerationBaseTilesIdentity m_baseTiles;
  WorldGenerationH0GateSnapshot m_gates;
  std::optional<WorldGenerationSectorShadow> m_shadow;
};

}
