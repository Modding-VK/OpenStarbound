#pragma once

#include "StarWorldGenerationBaseTiles.hpp"
#include "StarWorldGenerationComputeBaseTilesMaterialize.hpp"
#include "StarWorldGenerationComputePublish.hpp"
#include "StarString.hpp"
#include "StarVector.hpp"
#include "StarWorldLayout.hpp"

namespace Star {

// GPU-02 / m50 live WorldStorage install (limited, gated):
// Owner-authorized: only when a save backup copy is verified.
// Installs BiomeIdBucket → blockBiomeIndex; optional environmentBiomeIndex when
// environmentBiomeChannel is provided. Snapshots for rollback.
// Never DenseUint32. Never full ServerTile invent from TerrainField.
// Default disabled. No 50% claim.

enum class WorldGenerationComputeLiveInstallVerdict : uint8_t {
  InstalledLiveLimited = 0,
  RolledBack = 1,
  RefusedDisabled = 2,
  RefusedNoBackupPath = 3,
  RefusedBackupNotVerified = 4,
  RefusedNoHost = 5,
  RefusedNoChannel = 6,
  RefusedKernel = 7,
  RefusedShapeMismatch = 8,
  RefusedApplyFailed = 9,
  RefusedRollbackFailed = 10,
  // GPU live m25: never install when shadow compare diverged.
  RefusedShadowDiverged = 11,
  // Publication values cannot bridge to a BlockBiome channel (empty/shape).
  RefusedBridge = 12
};

struct WorldGenerationComputeLiveInstallOffer {
  // Required BlockBiome channel; publication used only for kernel check.
  List<BiomeIndex> const* blockBiomeChannel = nullptr;
  // Optional EnvironmentBiome channel (same size as block when present).
  List<BiomeIndex> const* environmentBiomeChannel = nullptr;
  WorldGenerationComputeLivePublication const* publication = nullptr;
  Vec2I sector{0, 0};
  // Absolute/relative path to the backup copy of the save (must exist on Desktop).
  String backupPath;
  // Caller asserts backup directory was copied before install.
  bool backupCopyVerified = false;
  bool requestRollback = false;
};

struct WorldGenerationComputeLiveInstallRecord {
  Vec2I sector{0, 0};
  String backupPath;
  size_t tilesMutated = 0;
  uint32_t appliedBaseTileFields = 0; // WorldGenerationBaseTileField bits
  bool installedToLive = false;
  bool rolledBack = false;
  WorldGenerationComputeLiveInstallVerdict verdict =
      WorldGenerationComputeLiveInstallVerdict::RefusedDisabled;
};

// Narrow host: FakeHost in tests; WorldStorage host on Desktop.
class WorldGenerationComputeLiveInstallHost {
public:
  virtual ~WorldGenerationComputeLiveInstallHost() = default;
  virtual bool sectorReady(Vec2I const& sector) = 0;
  virtual bool snapshotBlockBiomes(Vec2I const& sector, List<BiomeIndex>& out) = 0;
  virtual bool applyBlockBiomes(Vec2I const& sector, List<BiomeIndex> const& channel) = 0;
  virtual bool restoreBlockBiomes(Vec2I const& sector, List<BiomeIndex> const& snapshot) = 0;
  virtual bool snapshotEnvironmentBiomes(Vec2I const& sector, List<BiomeIndex>& out) = 0;
  virtual bool applyEnvironmentBiomes(Vec2I const& sector, List<BiomeIndex> const& channel) = 0;
  virtual bool restoreEnvironmentBiomes(Vec2I const& sector, List<BiomeIndex> const& snapshot) = 0;
};

class WorldGenerationComputeLiveInstall {
public:
  WorldGenerationComputeLiveInstall() = default;

  void setEnabled(bool enabled) noexcept { m_enabled = enabled; }
  bool enabled() const noexcept { return m_enabled; }

  WorldGenerationComputeLiveInstallRecord install(
      WorldGenerationComputeLiveInstallHost* host,
      WorldGenerationComputeLiveInstallOffer const& offer);

  WorldGenerationComputeLiveInstallRecord rollback(
      WorldGenerationComputeLiveInstallHost* host);

  bool hasSnapshot() const noexcept { return !m_snapshotBlock.empty(); }
  WorldGenerationComputeLiveInstallRecord const& lastRecord() const noexcept {
    return m_last;
  }
  size_t clear() noexcept;

  static char const* liveInstallVerdictName(
      WorldGenerationComputeLiveInstallVerdict verdict) noexcept;
  static size_t sectorTileWordCount() noexcept;

  // BiomeIdBucket publication values → BlockBiome channel (32²). DenseUint32 refused
  // by caller via publication.identity.kernel before install. Returns false on
  // empty/shape mismatch (caller maps to RefusedBridge).
  static bool bridgeBlockBiomeChannelFromPublication(
      WorldGenerationComputeLivePublication const& publication, List<BiomeIndex>& out);

private:
  bool m_enabled = false;
  Vec2I m_snapshotSector{0, 0};
  List<BiomeIndex> m_snapshotBlock;
  List<BiomeIndex> m_snapshotEnvironment;
  bool m_snapshotIncludesEnvironment = false;
  WorldGenerationComputeLiveInstallRecord m_last{};
};

}
