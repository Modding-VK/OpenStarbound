#pragma once

#include "StarByteArray.hpp"
#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarWorldRegionRuntime.hpp"

namespace Star {

// Residual §2 persist-config: m25 knobs + m50 FakeStorage sector-set remount.
// Round-trip ByteArray only — never WorldStorage / SQLite / .world.
// Never renames performanceMode or activates regional from a mode string.

enum class WorldRegionPersistedConfigResult : uint8_t {
  Ok = 0,
  Empty,
  Corrupt,
  CheckpointReloadRequired,
  RejectedUnstableFrontier,
  RejectedMidCommand,
  GeometryMismatch,
  SealedCannotRemount,
  Invalid
};

struct WorldRegionPersistedConfigSnapshot {
  uint64_t worldEpoch = 0;
  unsigned partitionWidth = 0;
  unsigned partitionHeight = 0;
  unsigned sectorsPerRegion = WorldRegionPartition::SectorsPerRegion;
  bool regionalMode = false;
  bool requireInstalledSectors = false;
  bool adoptionDecided = false;
  bool adoptionRegionalEnabled = false;
  uint64_t adoptionDecisionCount = 0;
  uint64_t adoptionLastDecisionClock = 0;
  uint64_t committedCheckpoint = 0;
  bool fakeStorageSealed = false;
  uint64_t fakeStorageInstalledCount = 0;
  List<Vec2U> fakeStorageInstalledSectors;

  bool operator==(WorldRegionPersistedConfigSnapshot const& rhs) const;
  bool operator!=(WorldRegionPersistedConfigSnapshot const& rhs) const;
};

class WorldRegionPersistedConfigShadow {
public:
  static constexpr bool WritesWorldStorage = false;
  static constexpr bool OpensSqlite = false;
  static constexpr bool RenamesPerformanceMode = false;
  static constexpr bool ActivatesFromPerformanceModeString = false;

  void clear();
  bool empty() const;
  Maybe<WorldRegionPersistedConfigSnapshot> held() const;

  WorldRegionPersistedConfigResult capture(WorldRegionRuntimeCoordinator const& runtime,
      WorldGeometry const& geometry);

  ByteArray serialize() const;
  WorldRegionPersistedConfigResult loadSerialized(ByteArray const& bytes);

  // Restores knobs + remounts FakeStorage sectors (before seal). Re-enabling
  // regionalMode requires checkpointBoundaryReady; Runtime still rejects
  // unstable frontier / mid-command.
  WorldRegionPersistedConfigResult restore(WorldRegionRuntimeCoordinator& runtime,
      WorldGeometry const& geometry, bool checkpointBoundaryReady);

private:
  static uint64_t fingerprint(unsigned width, unsigned height, unsigned sectorsPerRegion);
  static ByteArray encode(WorldRegionPersistedConfigSnapshot const& snap);
  static Maybe<WorldRegionPersistedConfigSnapshot> decode(ByteArray const& bytes);

  Maybe<WorldRegionPersistedConfigSnapshot> m_held;
};

}
