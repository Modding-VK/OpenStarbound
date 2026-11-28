#pragma once

#include <cstdint>

#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarMaybe.hpp"
#include "StarWorldGenerationPreparedSector.hpp"

namespace Star {

// H1 cloud-safe bridge: PreparedSector staged path → install/publish commit-prep.
// Shadow mode never mutates WorldStorage. LiveDeferred is reserved and refused
// until a Desktop/live install path is authorized (not this slice).

enum class WorldGenerationLivePublishMode : uint8_t {
  Shadow = 0,
  LiveDeferred
};

enum class WorldGenerationLivePublishOutcome : uint8_t {
  Prepared = 0,
  AppliedShadow,
  MissingStaged,
  StaleIdentity,
  NotAuthorized,
  EmptyPayload,
  LiveRefused
};

struct WorldGenerationLivePublishIntent {
  WorldGenerationPreparedWorldStoragePath path;
  WorldGenerationPreparedPayloadView payload;
  WorldGenerationLivePublishMode mode = WorldGenerationLivePublishMode::Shadow;
  WorldGenerationLivePublishOutcome outcome = WorldGenerationLivePublishOutcome::MissingStaged;
  uint64_t publishToken = 0;
  // Always false for Shadow / LiveRefused in this slice.
  bool writesWorldStorage = false;
};

struct WorldGenerationLivePublishJournalEntry {
  WorldGenerationLivePublishIntent intent;
  bool appliedShadow = false;
};

// Commit-prep ledger over staged PreparedSector products. H3 PublicationPass
// can later consume Prepared intents; this bridge does not edit H3 types.
class WorldGenerationLivePublishBridge {
public:
  // Build commit-prep from a staged path. Shadow always succeeds without write.
  // LiveDeferred returns LiveRefused and never writes.
  WorldGenerationLivePublishIntent prepareFromStaged(WorldGenerationPreparedSectorStore const& store,
      WorldGenerationPreparedWorldStoragePath const& path,
      WorldGenerationPreparedProductIdentity const& liveIdentity,
      WorldGenerationLivePublishMode mode = WorldGenerationLivePublishMode::Shadow);

  // Record a Prepared Shadow intent as applied in the shadow journal only.
  bool applyShadow(WorldGenerationLivePublishIntent intent);

  Maybe<WorldGenerationLivePublishJournalEntry> journalEntry(
      WorldGenerationPreparedWorldStoragePath const& path) const;
  size_t journalCount() const;
  size_t discardJournalForSector(Vec2I const& sector);
  bool discardJournal(WorldGenerationPreparedWorldStoragePath const& path);

  // Convenience: stage (via store) then prepare Shadow intent in one call.
  WorldGenerationLivePublishIntent stageAndPrepare(WorldGenerationPreparedSectorStore& store,
      uint64_t worldEpoch, WorldGenerationPreparedProductId id,
      WorldGenerationPreparedProductIdentity const& liveIdentity);

private:
  static uint64_t nextToken(WorldGenerationPreparedWorldStoragePath const& path,
      WorldGenerationPreparedPayloadView const& payload);

  Map<WorldGenerationPreparedWorldStoragePath, WorldGenerationLivePublishJournalEntry> m_journal;
};

}
