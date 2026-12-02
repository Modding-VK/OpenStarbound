#pragma once

#include <cstdint>

#include "StarByteArray.hpp"
#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"
#include "StarVector.hpp"
#include "StarWorldGenerationBaseTiles.hpp"
#include "StarWorldGenerationPlacementQueue.hpp"

namespace Star {

// CPU-02 / MD-01: versioned prepared products, typed Terrain/Delta payloads,
// payload views, and a WorldStorage path staging ledger that never installs
// into the live world (writesWorldStorage stays false in this slice).

using WorldGenerationPreparedProductId = uint64_t;

enum class WorldGenerationPreparedProductKind : uint8_t {
  Empty = 0,
  OrderedCandidates,
  BaseTilesPrivate,
  TerrainFields,
  StepDelta
};

struct WorldGenerationPreparedProductIdentity {
  Vec2I sector;
  uint64_t templateRevision = 0;
  uint64_t distributionRevision = 0;
  uint64_t placementEpoch = 0;

  bool operator==(WorldGenerationPreparedProductIdentity const& other) const;
};

struct WorldGenerationMicroDungeonCandidate {
  WorldGenerationPlacementId placementId = 0;
  String dungeonName;
  Vec2I position;
  uint64_t seed = 0;
};

struct WorldGenerationPreparedBaseTilesRef {
  WorldGenerationBaseTilesIdentity ticket;
  size_t retainedBytes = 0;
  // Shadow products never authorize install into WorldStorage by default.
  bool installAuthorized = false;
};

// Typed TerrainFields payload: fingerprint + dimensions, not live tiles.
// Optional sampleBody is cloud-safe synthetic/opaque bytes for FakeStorage
// round-trip; never a live WorldStorage tile buffer.
struct WorldGenerationPreparedTerrainFieldsPayload {
  uint64_t fieldRevision = 0;
  uint32_t width = 0;
  uint32_t height = 0;
  uint64_t biomeToken = 0;
  uint64_t terrainToken = 0;
  size_t sampleBytes = 0;
  ByteArray sampleBody;

  bool valid() const;
  uint64_t contentToken() const;
};

// Typed StepDelta payload: read/write set tokens + semantic version.
// stageCode is an opaque discriminator (not a live TaskStage bind).
struct WorldGenerationPreparedStepDeltaPayload {
  uint8_t stageCode = 0;
  uint64_t readSetToken = 0;
  uint64_t writeSetToken = 0;
  uint64_t semanticVersion = 0;
  size_t deltaBytes = 0;

  bool valid() const;
  uint64_t contentToken() const;
};

// Opaque immutable payload descriptor for H2 decode/promotion. Not a live
// pointer into WorldStorage or a worker buffer.
struct WorldGenerationPreparedPayloadView {
  WorldGenerationPreparedProductId productId = 0;
  WorldGenerationPreparedProductKind kind = WorldGenerationPreparedProductKind::Empty;
  WorldGenerationPreparedProductIdentity identity;
  size_t payloadBytes = 0;
  uint64_t contentToken = 0;
  bool installAuthorized = false;
};

// Logical WorldStorage path key. Sector + epoch + product id; no filesystem
// path and no mutation of WorldStorage.
struct WorldGenerationPreparedWorldStoragePath {
  uint64_t worldEpoch = 0;
  Vec2I sector;
  WorldGenerationPreparedProductId productId = 0;
  WorldGenerationPreparedProductKind kind = WorldGenerationPreparedProductKind::Empty;

  bool operator==(WorldGenerationPreparedWorldStoragePath const& other) const;
  bool operator<(WorldGenerationPreparedWorldStoragePath const& other) const;
};

enum class WorldGenerationPreparedHandoffOutcome : uint8_t {
  Ready = 0,
  MissingProduct,
  StaleIdentity,
  NotAuthorized,
  EmptyPayload
};

struct WorldGenerationPreparedHandoff {
  WorldGenerationPreparedHandoffOutcome outcome = WorldGenerationPreparedHandoffOutcome::MissingProduct;
  WorldGenerationPreparedWorldStoragePath path;
  WorldGenerationPreparedPayloadView payload;
  // True only when Ready; still does not write WorldStorage in this slice.
  bool writesWorldStorage = false;
};

enum class WorldGenerationPreparedStageState : uint8_t {
  Unstaged = 0,
  Staged,
  Revalidated,
  Discarded
};

// Staged slot beyond probe: bound to a path key, never writes WorldStorage.
struct WorldGenerationPreparedStagedEntry {
  WorldGenerationPreparedWorldStoragePath path;
  WorldGenerationPreparedProductId productId = 0;
  WorldGenerationPreparedStageState state = WorldGenerationPreparedStageState::Unstaged;
  WorldGenerationPreparedPayloadView payload;
  bool writesWorldStorage = false;
};

struct WorldGenerationPreparedSectorProduct {
  WorldGenerationPreparedProductIdentity identity;
  WorldGenerationPreparedProductKind kind = WorldGenerationPreparedProductKind::Empty;
  List<WorldGenerationMicroDungeonCandidate> candidates;
  Maybe<WorldGenerationPreparedBaseTilesRef> baseTiles;
  Maybe<WorldGenerationPreparedTerrainFieldsPayload> terrainFields;
  Maybe<WorldGenerationPreparedStepDeltaPayload> stepDelta;
  // Fallback opaque token/bytes when typed payload is absent (legacy shadow).
  uint64_t opaqueContentToken = 0;
  size_t opaquePayloadBytes = 0;
  // LiveDeferred sandbox authorize (any kind); never writes WorldStorage alone.
  bool liveInstallAuthorized = false;

  bool matches(WorldGenerationPreparedProductIdentity const& expected) const;
  // Preparing never mutates a persisted world level in this shadow store.
  bool mutatesPersistedLevel() const;
  bool canInstall() const;
};

class WorldGenerationPreparedSectorStore {
public:
  WorldGenerationPreparedProductId put(WorldGenerationPreparedSectorProduct product);
  Maybe<WorldGenerationPreparedSectorProduct> get(WorldGenerationPreparedProductId id) const;
  bool contains(WorldGenerationPreparedProductId id) const;
  bool erase(WorldGenerationPreparedProductId id);
  size_t size() const;

  // Share an existing product when identity and kind match; otherwise insert.
  WorldGenerationPreparedProductId shareOrPut(WorldGenerationPreparedSectorProduct product);

  // Drop products whose identity no longer matches the live revisions.
  size_t invalidateStale(WorldGenerationPreparedProductIdentity const& live);

  // Payload / WorldStorage path APIs for H2. Probe never installs.
  Maybe<WorldGenerationPreparedPayloadView> payloadView(WorldGenerationPreparedProductId id) const;
  WorldGenerationPreparedWorldStoragePath worldStoragePath(uint64_t worldEpoch,
      WorldGenerationPreparedProductId id) const;
  WorldGenerationPreparedHandoff probeHandoff(uint64_t worldEpoch, WorldGenerationPreparedProductId id,
      WorldGenerationPreparedProductIdentity const& liveIdentity) const;

  // Beyond probe: authorize BaseTiles install flag without writing WorldStorage.
  bool authorizeBaseTilesInstall(WorldGenerationPreparedProductId id);
  // Authorize LiveDeferred sandbox install for any staged product kind.
  // BaseTiles also flips installAuthorized; never writes WorldStorage.
  bool authorizeLiveInstall(WorldGenerationPreparedProductId id);

  // Stage a Ready handoff into the path ledger. Still never writes WorldStorage.
  WorldGenerationPreparedHandoff stageHandoff(uint64_t worldEpoch, WorldGenerationPreparedProductId id,
      WorldGenerationPreparedProductIdentity const& liveIdentity);
  Maybe<WorldGenerationPreparedStagedEntry> staged(
      WorldGenerationPreparedWorldStoragePath const& path) const;
  // Re-run identity/payload checks against a staged slot; updates state.
  WorldGenerationPreparedHandoff revalidateStaged(WorldGenerationPreparedWorldStoragePath const& path,
      WorldGenerationPreparedProductIdentity const& liveIdentity);
  bool discardStaged(WorldGenerationPreparedWorldStoragePath const& path);
  size_t discardStagedForSector(Vec2I const& sector);
  size_t stagedCount() const;

  // MD-01: ordered candidates from a private template fingerprint + catalog.
  // No halo tiles; placementEpoch in identity gates staleness.
  static List<WorldGenerationMicroDungeonCandidate> selectOrderedCandidates(
      WorldGenerationPreparedProductIdentity const& identity,
      uint64_t templateContentToken,
      List<String> const& dungeonCatalog,
      uint64_t selectionSeed,
      size_t maxCandidates);
  static bool placementEpochStale(WorldGenerationPreparedSectorProduct const& product,
      uint64_t livePlacementEpoch);

  static WorldGenerationPreparedSectorProduct makeEmpty(WorldGenerationPreparedProductIdentity identity);
  static WorldGenerationPreparedSectorProduct makeOrderedCandidates(
      WorldGenerationPreparedProductIdentity identity,
      List<WorldGenerationMicroDungeonCandidate> candidates);
  static WorldGenerationPreparedSectorProduct makeBaseTilesPrivate(
      WorldGenerationPreparedProductIdentity identity,
      WorldGenerationBaseTilesIdentity ticket,
      size_t retainedBytes);
  static WorldGenerationPreparedSectorProduct makeTerrainFields(
      WorldGenerationPreparedProductIdentity identity,
      WorldGenerationPreparedTerrainFieldsPayload payload);
  // Opaque fallback kept for H2/INT consumers of the first shadow slice.
  static WorldGenerationPreparedSectorProduct makeTerrainFields(
      WorldGenerationPreparedProductIdentity identity, uint64_t contentToken, size_t payloadBytes);
  static WorldGenerationPreparedSectorProduct makeStepDelta(
      WorldGenerationPreparedProductIdentity identity,
      WorldGenerationPreparedStepDeltaPayload payload);
  static WorldGenerationPreparedSectorProduct makeStepDelta(
      WorldGenerationPreparedProductIdentity identity, uint64_t contentToken, size_t payloadBytes);

private:
  static uint64_t hashIdentity(WorldGenerationPreparedProductIdentity const& identity);
  static WorldGenerationPreparedPayloadView buildPayloadView(WorldGenerationPreparedProductId id,
      WorldGenerationPreparedSectorProduct const& product);

  WorldGenerationPreparedProductId m_nextId = 1;
  Map<WorldGenerationPreparedProductId, WorldGenerationPreparedSectorProduct> m_products;
  Map<WorldGenerationPreparedWorldStoragePath, WorldGenerationPreparedStagedEntry> m_staged;
};

}
