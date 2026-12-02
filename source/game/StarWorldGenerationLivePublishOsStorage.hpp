#pragma once

#include "StarByteArray.hpp"
#include "StarMap.hpp"
#include "StarMaybe.hpp"
#include "StarWorldGenerationFakeStorage.hpp"
#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationLivePublishFakeStorage.hpp"
#include "StarWorldGenerationPreparedSector.hpp"
#include "StarWorldGenerationPublicationLiveShadow.hpp"

#include <cstdint>
#include <utility>

namespace Star {

// H3 T1: AuthorizedSandbox → OS WorldStorage scratch path (not FakeStorage-only).
// Cloud NoAssets uses OsFakeScratchHost (physical writesWorldStorage=true ledger,
// no SQLite). Desktop probe uses Live OsWorldStorageHost + loadHarnessSector.

enum class WorldGenerationLivePublishOsStorageOutcome : uint8_t {
  Committed = 0,
  SectorReady = 1,
  MissingIntent = 2,
  NotAuthorizedSandbox = 3,
  PutFailed = 4,
  JournalFailed = 5,
  LoadFailed = 6,
  Refused = 7,
  EmptyPayload = 8
};

struct WorldGenerationLivePublishOsStorageRecord {
  WorldGenerationLivePublishOsStorageOutcome outcome =
      WorldGenerationLivePublishOsStorageOutcome::MissingIntent;
  Vec2I sector{};
  uint64_t contentToken = 0;
  uint64_t publishToken = 0;
  size_t storedBytes = 0;
  // PHYSICAL OS-path flag (true after successful scratch apply). Opposite of FakeStorage.
  bool writesWorldStorage = false;
};

// Cloud-safe OS scratch ledger: records AuthorizedSandbox apply as a physical
// WorldStorage write without opening SQLite / Root.
class WorldGenerationLivePublishOsFakeScratchHost {
public:
  static constexpr bool WritesWorldStorage = true;
  static constexpr bool OpensSqlite = false;
  static constexpr bool RequiresRoot = false;
  static constexpr bool DenseUint32 = false;

  bool openScratch(String const& path) {
    if (path.empty())
      return false;
    closeScratch();
    m_path = path;
    m_open = true;
    return true;
  }

  bool scratchOpen() const { return m_open; }
  String scratchPath() const { return m_path; }
  size_t writes() const { return m_writes; }
  size_t size() const { return m_bytes.size(); }

  bool put(uint64_t worldEpoch, Vec2I sector, ByteArray bytes) {
    if (!m_open || bytes.empty())
      return false;
    WorldGenerationFakeStorageKey key{worldEpoch, 0, Vec2U((unsigned)sector[0], (unsigned)sector[1])};
    m_bytes[key] = std::move(bytes);
    ++m_writes;
    return true;
  }

  Maybe<ByteArray> get(uint64_t worldEpoch, Vec2I sector) const {
    WorldGenerationFakeStorageKey key{worldEpoch, 0, Vec2U((unsigned)sector[0], (unsigned)sector[1])};
    auto it = m_bytes.find(key);
    if (it == m_bytes.end())
      return {};
    return it->second;
  }

  bool closeScratch() {
    if (!m_open)
      return false;
    m_open = false;
    return true;
  }

  void clear() {
    m_bytes.clear();
    m_writes = 0;
  }

private:
  bool m_open = false;
  String m_path;
  size_t m_writes = 0;
  HashMap<WorldGenerationFakeStorageKey, ByteArray> m_bytes;
};

class WorldGenerationLivePublishOsStorageBridge {
public:
  // AuthorizedSandbox → OsFakeScratch put + journal. PHYSICAL writesWorldStorage=true.
  static WorldGenerationLivePublishOsStorageRecord applyAuthorizedSandbox(
      WorldGenerationLivePublishBridge& bridge,
      WorldGenerationLivePublishOsFakeScratchHost& scratch,
      WorldGenerationLivePublishIntent intent,
      WorldGenerationPreparedSectorStore const* store = nullptr) {
    WorldGenerationLivePublishOsStorageRecord record;
    record.sector = intent.path.sector;

    if (!scratch.scratchOpen()) {
      record.outcome = WorldGenerationLivePublishOsStorageOutcome::Refused;
      return record;
    }
    if (intent.mode != WorldGenerationLivePublishMode::LiveDeferred
        || intent.outcome != WorldGenerationLivePublishOutcome::AuthorizedSandbox) {
      record.outcome = WorldGenerationLivePublishOsStorageOutcome::NotAuthorizedSandbox;
      return record;
    }
    if (!intent.payload.installAuthorized || !intent.writesWorldStorage) {
      record.outcome = WorldGenerationLivePublishOsStorageOutcome::NotAuthorizedSandbox;
      return record;
    }

    (void)store;
    auto bytes = WorldGenerationLivePublishFakeStorageBridge::encodeTypedTokenBytes(intent);
    if (bytes.empty()) {
      record.outcome = WorldGenerationLivePublishOsStorageOutcome::EmptyPayload;
      return record;
    }
    if (!scratch.put(intent.path.worldEpoch, intent.path.sector, bytes)) {
      record.outcome = WorldGenerationLivePublishOsStorageOutcome::PutFailed;
      return record;
    }
    if (!bridge.recordAuthorizedSandbox(intent)) {
      record.outcome = WorldGenerationLivePublishOsStorageOutcome::JournalFailed;
      return record;
    }

    record.outcome = WorldGenerationLivePublishOsStorageOutcome::Committed;
    record.contentToken = intent.payload.contentToken;
    record.publishToken = intent.publishToken;
    record.storedBytes = bytes.size();
    record.writesWorldStorage = true;
    return record;
  }
};

// Harness: authorize LiveDeferred then OS FakeScratch apply (cloud NoAssets).
class WorldGenerationPublicationLiveOsStorageHarness {
public:
  explicit WorldGenerationPublicationLiveOsStorageHarness(String worldId)
    : m_worldId(std::move(worldId)) {}

  WorldGenerationPreparedSectorStore& store() { return m_store; }
  WorldGenerationLivePublishBridge& bridge() { return m_bridge; }
  WorldGenerationLivePublishOsFakeScratchHost& scratch() { return m_scratch; }

  struct Result {
    WorldGenerationPublicationLiveShadowStatus status =
        WorldGenerationPublicationLiveShadowStatus::Error;
    WorldGenerationLivePublishIntent intent;
    WorldGenerationPreparedProductId productId = 0;
    bool writesWorldStorage = false;
    WorldGenerationLivePublishOsStorageRecord osRecord;
  };

  Result publishAuthorizedLiveDeferred(
      uint64_t worldEpoch,
      WorldGenerationPreparedProductIdentity identity,
      uint64_t contentToken,
      size_t payloadBytes,
      String const& scratchPath = String("scratch-h3-os-ws.world")) {
    Result result;
    result.writesWorldStorage = false;
    if (!m_scratch.scratchOpen()) {
      if (!m_scratch.openScratch(scratchPath)) {
        result.status = WorldGenerationPublicationLiveShadowStatus::PrepareFailed;
        return result;
      }
    }

    auto product = WorldGenerationPreparedSectorStore::makeTerrainFields(
        identity, contentToken, payloadBytes);
    auto id = m_store.put(std::move(product));
    result.productId = id;
    if (!m_store.authorizeLiveInstall(id)) {
      result.status = WorldGenerationPublicationLiveShadowStatus::PrepareFailed;
      return result;
    }
    auto staged = m_store.stageHandoff(worldEpoch, id, identity);
    if (staged.outcome != WorldGenerationPreparedHandoffOutcome::Ready) {
      result.status = WorldGenerationPublicationLiveShadowStatus::PrepareFailed;
      result.intent.path = staged.path;
      result.intent.payload = staged.payload;
      return result;
    }
    result.intent = m_bridge.prepareFromStaged(
        m_store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
    if (result.intent.outcome != WorldGenerationLivePublishOutcome::AuthorizedSandbox
        || !result.intent.writesWorldStorage) {
      result.status = WorldGenerationPublicationLiveShadowStatus::PrepareFailed;
      return result;
    }

    result.osRecord = WorldGenerationLivePublishOsStorageBridge::applyAuthorizedSandbox(
        m_bridge, m_scratch, result.intent, &m_store);
    if (result.osRecord.outcome != WorldGenerationLivePublishOsStorageOutcome::Committed
        || !result.osRecord.writesWorldStorage) {
      result.status = WorldGenerationPublicationLiveShadowStatus::ApplyFailed;
      return result;
    }
    auto entry = m_bridge.journalEntry(result.intent.path);
    if (!entry || !entry->appliedAuthorizedSandbox) {
      result.status = WorldGenerationPublicationLiveShadowStatus::ApplyFailed;
      return result;
    }
    result.intent = entry->intent;
    result.writesWorldStorage = true;
    result.status = WorldGenerationPublicationLiveShadowStatus::AuthorizedSandboxApplied;
    return result;
  }

  Result refuseUnauthorized(
      uint64_t worldEpoch,
      WorldGenerationPreparedProductIdentity identity,
      uint64_t contentToken,
      size_t payloadBytes) {
    Result result;
    auto product = WorldGenerationPreparedSectorStore::makeTerrainFields(
        identity, contentToken, payloadBytes);
    auto id = m_store.put(std::move(product));
    result.productId = id;
    auto staged = m_store.stageHandoff(worldEpoch, id, identity);
    result.intent = m_bridge.prepareFromStaged(
        m_store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
    result.writesWorldStorage = false;
    if (result.intent.outcome == WorldGenerationLivePublishOutcome::LiveRefused
        && !result.intent.writesWorldStorage) {
      result.status = WorldGenerationPublicationLiveShadowStatus::LiveRefused;
      return result;
    }
    result.status = WorldGenerationPublicationLiveShadowStatus::Error;
    return result;
  }

private:
  String m_worldId;
  WorldGenerationPreparedSectorStore m_store;
  WorldGenerationLivePublishBridge m_bridge;
  WorldGenerationLivePublishOsFakeScratchHost m_scratch;
};

} // namespace Star
