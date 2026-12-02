#pragma once

#include <cstdint>

#include "StarMaybe.hpp"
#include "StarWorldGenerationDependency.hpp"
#include "StarWorldGenerationExecutiveMailbox.hpp"
#include "StarWorldGenerationExecutiveScheduler.hpp"
#include "StarWorldGenerationExecutiveShadow.hpp"
#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationMemory.hpp"
#include "StarWorldGenerationPreparedSector.hpp"
#include "StarWorldGenerationPrivateComputeContext.hpp"
#include "StarWorldGenerationResourceGovernor.hpp"

namespace Star {

// H1 m100 cloud-safe: documenta decisão de adoção do pipeline executivo em
// sombra. Nunca escreve WorldStorage; LiveDeferred permanece recusado.

enum class WorldGenerationH1AdoptionDecision : uint8_t {
  AdoptedShadow = 0,
  RejectedLiveDeferred,
  RejectedStale,
  RejectedNotAuthorized,
  RejectedMissing,
  RejectedWritesWorldStorage
};

struct WorldGenerationH1AdoptionRecord {
  WorldGenerationLivePublishIntent intent;
  WorldGenerationH1AdoptionDecision decision = WorldGenerationH1AdoptionDecision::RejectedMissing;
  uint64_t adoptionToken = 0;
  bool writesWorldStorage = false;
};

struct WorldGenerationH1AdoptionMetrics {
  size_t sectorsAttempted = 0;
  size_t sectorsAdopted = 0;
  size_t rejects = 0;
  size_t cancelsRecovered = 0;
  uint64_t abstractTicks = 0;
  bool allWritesWorldStorageFalse = true;
};

// Owner-thread harness composing H1 75% APIs into an adoption path.
class WorldGenerationH1ShadowAdoptionHarness {
public:
  WorldGenerationH1ShadowAdoptionHarness();

  WorldGenerationPreparedSectorStore& store() { return m_store; }
  WorldGenerationLivePublishBridge& bridge() { return m_bridge; }
  WorldGenerationExecutiveShadowGraph& shadow() { return m_shadow; }
  WorldGenerationH1AdoptionMetrics const& metrics() const { return m_metrics; }
  size_t adoptionCount() const { return m_adoptions.size(); }

  Maybe<WorldGenerationH1AdoptionRecord> adoptionFor(
      WorldGenerationPreparedWorldStoragePath const& path) const;

  // PrivateCompute → BaseTilesPrivate → authorize → stage → Shadow → adopt.
  WorldGenerationH1AdoptionRecord adoptPrivateBaseTiles(uint64_t worldEpoch, Vec2I sector,
      uint64_t templateRevision, uint64_t assetGeneration);

  // TerrainFields stageAndPrepare → adopt (or refuse LiveDeferred).
  WorldGenerationH1AdoptionRecord adoptTerrainShadow(uint64_t worldEpoch,
      WorldGenerationPreparedProductIdentity identity,
      WorldGenerationPreparedTerrainFieldsPayload payload,
      WorldGenerationLivePublishMode mode = WorldGenerationLivePublishMode::Shadow);

  // Cancel/invalidate executing node, confirm stop, restage adopt.
  bool cancelRecoverAndReadopt(WorldGenerationDependencyNode const& node,
      WorldGenerationExecutiveConsumerId const& consumer, uint64_t worldEpoch,
      WorldGenerationPreparedProductIdentity identity,
      WorldGenerationPreparedTerrainFieldsPayload payload);

  // Dual-epoch isolation: adopt A and B; discard A; B remains.
  bool dualEpochIsolationOk();

  bool allRecordsRefuseWorldStorageWrite() const;

private:
  WorldGenerationH1AdoptionRecord decide(WorldGenerationLivePublishIntent intent);
  static uint64_t hashAdoption(WorldGenerationLivePublishIntent const& intent);

  WorldGenerationMemoryLedger m_ledger;
  WorldGenerationPreparedSectorStore m_store;
  WorldGenerationLivePublishBridge m_bridge;
  WorldGenerationExecutiveShadowGraph m_shadow;
  WorldGenerationExecutiveMailbox m_mailbox;
  WorldGenerationExecutiveScheduler m_scheduler;
  WorldGenerationResourceGovernor m_governor;
  Map<WorldGenerationPreparedWorldStoragePath, WorldGenerationH1AdoptionRecord> m_adoptions;
  WorldGenerationH1AdoptionMetrics m_metrics;
};

}
