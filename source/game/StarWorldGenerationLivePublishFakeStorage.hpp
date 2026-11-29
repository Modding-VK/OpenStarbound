#pragma once

#include <cstdint>

#include "StarByteArray.hpp"
#include "StarMaybe.hpp"
#include "StarWorldGenerationFakeStorage.hpp"
#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationPreparedSector.hpp"

namespace Star {

// H1 m25 cloud-safe: AppliedShadow LivePublish journal → FakeStorage typed
// token envelope (+ optional Terrain sampleBody trailer). Never mutates
// WorldStorage; FakeStorage::WritesWorldStorage remains false.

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
  CorruptEnvelope,
  BodyMismatch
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
  // Trailing sample bytes after the fixed token header (TerrainFields).
  ByteArray sampleBody;
};

struct WorldGenerationLivePublishFakeStorageRecord {
  WorldGenerationLivePublishFakeStorageOutcome outcome =
      WorldGenerationLivePublishFakeStorageOutcome::MissingJournal;
  uint64_t contentToken = 0;
  uint64_t publishToken = 0;
  size_t storedBytes = 0;
  size_t bodyBytes = 0;
  // Always false in this slice (shadow FakeStorage only).
  bool writesWorldStorage = false;
};

class WorldGenerationLivePublishFakeStorageBridge {
public:
  static constexpr char const* Magic = "H1LPFS01";
  static constexpr uint8_t EnvelopeVersion = 1;

  // Deterministic typed token envelope from an AppliedShadow / Prepared intent.
  // Optional sampleBody is appended after the fixed header (FakeStorage bytes).
  static ByteArray encodeTypedTokenBytes(WorldGenerationLivePublishIntent const& intent,
      ByteArray const& sampleBody = ByteArray());
  static Maybe<WorldGenerationLivePublishFakeStorageEnvelope> decodeTypedTokenBytes(
      ByteArray const& bytes);

  // Commit one AppliedShadow journal entry into FakeStorage (put).
  // When store is set, TerrainFields.sampleBody is appended if present.
  static WorldGenerationLivePublishFakeStorageRecord commitJournalEntry(
      WorldGenerationFakeStorage& storage, WorldGenerationLivePublishJournalEntry const& entry,
      WorldGenerationPreparedSectorStore const* store = nullptr);

  // applyShadow then commit; refuses LiveDeferred / writesWorldStorage.
  static WorldGenerationLivePublishFakeStorageRecord applyAndCommit(
      WorldGenerationLivePublishBridge& bridge, WorldGenerationFakeStorage& storage,
      WorldGenerationLivePublishIntent intent,
      WorldGenerationPreparedSectorStore const* store = nullptr);

  // LiveDeferred AuthorizedSandbox → FakeStorage put + journal.
  // Intent.writesWorldStorage may be true; FakeStorage never writes live WS.
  static WorldGenerationLivePublishFakeStorageRecord applyAuthorizedSandbox(
      WorldGenerationLivePublishBridge& bridge, WorldGenerationFakeStorage& storage,
      WorldGenerationLivePublishIntent intent,
      WorldGenerationPreparedSectorStore const* store = nullptr);

  // get + decode; verify contentToken / optional sampleBody when provided.
  static WorldGenerationLivePublishFakeStorageRecord loadAndVerify(
      WorldGenerationFakeStorage const& storage, uint64_t worldEpoch, Vec2I sector,
      uint64_t expectedContentToken = 0, ByteArray const* expectedBody = nullptr);

  static Vec2U sectorKey(Vec2I sector);
};

}
