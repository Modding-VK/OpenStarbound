#pragma once

#include <cstdint>

#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarMaybe.hpp"
#include "StarWorldGenerationPreparedSector.hpp"

namespace Star {

// H1 cloud-safe bridge: PreparedSector staged path → install/publish commit-prep.
// Shadow never mutates WorldStorage. LiveDeferred without authorize stays
// LiveRefused. Authorized LiveDeferred → AuthorizedSandbox with
// writesWorldStorage=true (sandbox intent; apply via FakeStorage helper).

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
  LiveRefused,
  AuthorizedSandbox,
  AppliedAuthorizedSandbox
};

struct WorldGenerationLivePublishIntent {
  WorldGenerationPreparedWorldStoragePath path;
  WorldGenerationPreparedPayloadView payload;
  WorldGenerationLivePublishMode mode = WorldGenerationLivePublishMode::Shadow;
  WorldGenerationLivePublishOutcome outcome = WorldGenerationLivePublishOutcome::MissingStaged;
  uint64_t publishToken = 0;
  // true only for AuthorizedSandbox / AppliedAuthorizedSandbox (sandbox intent).
  bool writesWorldStorage = false;
};

struct WorldGenerationLivePublishJournalEntry {
  WorldGenerationLivePublishIntent intent;
  bool appliedShadow = false;
  bool appliedAuthorizedSandbox = false;
};

class WorldGenerationLivePublishBridge {
public:
  // Shadow: commit-prep without write. LiveDeferred: LiveRefused unless the
  // staged product is live-install authorized → AuthorizedSandbox.
  WorldGenerationLivePublishIntent prepareFromStaged(WorldGenerationPreparedSectorStore const& store,
      WorldGenerationPreparedWorldStoragePath const& path,
      WorldGenerationPreparedProductIdentity const& liveIdentity,
      WorldGenerationLivePublishMode mode = WorldGenerationLivePublishMode::Shadow);

  bool applyShadow(WorldGenerationLivePublishIntent intent);

  // Journal an AuthorizedSandbox intent after FakeStorage sandbox apply.
  bool recordAuthorizedSandbox(WorldGenerationLivePublishIntent intent);

  Maybe<WorldGenerationLivePublishJournalEntry> journalEntry(
      WorldGenerationPreparedWorldStoragePath const& path) const;
  size_t journalCount() const;
  size_t discardJournalForSector(Vec2I const& sector);
  bool discardJournal(WorldGenerationPreparedWorldStoragePath const& path);

  WorldGenerationLivePublishIntent stageAndPrepare(WorldGenerationPreparedSectorStore& store,
      uint64_t worldEpoch, WorldGenerationPreparedProductId id,
      WorldGenerationPreparedProductIdentity const& liveIdentity);

private:
  static uint64_t nextToken(WorldGenerationPreparedWorldStoragePath const& path,
      WorldGenerationPreparedPayloadView const& payload);

  Map<WorldGenerationPreparedWorldStoragePath, WorldGenerationLivePublishJournalEntry> m_journal;
};

}
