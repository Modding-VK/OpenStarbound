#pragma once

#include <cstdint>

#include "StarByteArray.hpp"
#include "StarMaybe.hpp"
#include "StarWorldGenerationFakeStorage.hpp"
#include "StarWorldGenerationLivePublishBridge.hpp"

namespace Star {

// H1 m25 cloud-safe: AppliedShadow LivePublish journal → FakeStorage typed
// token bytes. Never mutates WorldStorage; FakeStorage::WritesWorldStorage
// remains false. Decode/promotion consumers can round-trip contentToken.

enum class WorldGenerationLivePublishFakeStorageOutcome : uint8_t {
  Committed = 0,
  Verified,
  MissingJournal,
  NotAppliedShadow,
  EmptyPayload,
  RefusedLiveWrite,
  PutFailed,
  MissingBytes,
  TokenMismatch,
  CorruptEnvelope
};

struct WorldGenerationLivePublishFakeStorageEnvelope {
  uint8_t version = 0;
  WorldGenerationPreparedProductKind kind = WorldGenerationPreparedProductKind::Empty;
  bool installAuthorized = false;
  WorldGenerationPreparedProductId productId = 0;
  uint64_t contentToken = 0;
  uint64_t payloadBytes = 0;
  uint64_t publishToken = 0;
  uint64_t worldEpoch = 0;
  Vec2I sector;
  WorldGenerationPreparedProductIdentity identity;
};

struct WorldGenerationLivePublishFakeStorageRecord {
  WorldGenerationLivePublishFakeStorageOutcome outcome =
      WorldGenerationLivePublishFakeStorageOutcome::MissingJournal;
  uint64_t contentToken = 0;
  uint64_t publishToken = 0;
  size_t storedBytes = 0;
  // Always false in this slice (shadow FakeStorage only).
  bool writesWorldStorage = false;
};

class WorldGenerationLivePublishFakeStorageBridge {
public:
  static constexpr char const* Magic = "H1LPFS01";
  static constexpr uint8_t EnvelopeVersion = 1;

  // Deterministic typed token envelope from an AppliedShadow / Prepared intent.
  static ByteArray encodeTypedTokenBytes(WorldGenerationLivePublishIntent const& intent);
  static Maybe<WorldGenerationLivePublishFakeStorageEnvelope> decodeTypedTokenBytes(
      ByteArray const& bytes);

  // Commit one AppliedShadow journal entry into FakeStorage (put).
  static WorldGenerationLivePublishFakeStorageRecord commitJournalEntry(
      WorldGenerationFakeStorage& storage, WorldGenerationLivePublishJournalEntry const& entry);

  // applyShadow then commit; refuses LiveDeferred / writesWorldStorage.
  static WorldGenerationLivePublishFakeStorageRecord applyAndCommit(
      WorldGenerationLivePublishBridge& bridge, WorldGenerationFakeStorage& storage,
      WorldGenerationLivePublishIntent intent);

  // get + decode; verify contentToken when expectedContentToken != 0.
  static WorldGenerationLivePublishFakeStorageRecord loadAndVerify(
      WorldGenerationFakeStorage const& storage, uint64_t worldEpoch, Vec2I sector,
      uint64_t expectedContentToken = 0);

  static Vec2U sectorKey(Vec2I sector);
};

}
