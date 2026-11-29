#pragma once

#include <cstdint>

#include "StarMap.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"
#include "StarWorldGenerationLivePublishBridge.hpp"

namespace Star {

// H1 G-LIVE T1+T2+T3: AuthorizedSandbox intent → host WorldStorage marker apply
// with mandatory backup gate + rollback snapshot. FakeHost is cloud-safe;
// Desktop uses WorldGenerationLivePublishWsOsHost +
// world_generation_live_publish_ws_install_probe (All-DevOnly). Never
// DenseUint32. FakeStorage path remains separate (physical writes=false).

enum class WorldGenerationLivePublishWsVerdict : uint8_t {
  InstalledLive = 0,
  RolledBack = 1,
  RefusedUnauthorized = 2,
  RefusedNoBackupPath = 3,
  RefusedBackupNotVerified = 4,
  RefusedNoHost = 5,
  RefusedApplyFailed = 6,
  RefusedRollbackFailed = 7,
  RefusedNoSnapshot = 8
};

struct WorldGenerationLivePublishWsOffer {
  // Caller-verified backup of the isolated save (Desktop) or opaque token path
  // for FakeHost tests (non-empty string required).
  String backupPath;
  bool backupCopyVerified = false;
  bool requestRollback = false;
};

struct WorldGenerationLivePublishWsRecord {
  WorldGenerationPreparedWorldStoragePath path;
  String backupPath;
  uint64_t markerApplied = 0;
  uint64_t markerSnapshot = 0;
  bool installedToLive = false;
  bool rolledBack = false;
  // true when InstalledLive on a host (FakeHost counts as logical WS stand-in).
  bool writesWorldStorage = false;
  WorldGenerationLivePublishWsVerdict verdict =
      WorldGenerationLivePublishWsVerdict::RefusedUnauthorized;
};

// Narrow host: FakeHost in gtests; WsOsHost (scratch .world) on Desktop T3 probe.
class WorldGenerationLivePublishWsHost {
public:
  virtual ~WorldGenerationLivePublishWsHost() = default;
  virtual bool sectorReady(Vec2I const& sector) = 0;
  virtual bool snapshotSectorMarker(Vec2I const& sector, uint64_t& outMarker) = 0;
  virtual bool applySectorMarker(Vec2I const& sector, uint64_t marker) = 0;
  virtual bool restoreSectorMarker(Vec2I const& sector, uint64_t snapshot) = 0;
};

// In-memory stand-in; never touches OS WorldStorage / .world files.
class WorldGenerationLivePublishWsFakeHost : public WorldGenerationLivePublishWsHost {
public:
  bool sectorReady(Vec2I const& sector) override;
  bool snapshotSectorMarker(Vec2I const& sector, uint64_t& outMarker) override;
  bool applySectorMarker(Vec2I const& sector, uint64_t marker) override;
  bool restoreSectorMarker(Vec2I const& sector, uint64_t snapshot) override;

  Maybe<uint64_t> markerAt(Vec2I const& sector) const;
  void seedMarker(Vec2I const& sector, uint64_t marker);

private:
  Map<Vec2I, uint64_t> m_markers;
};

class WorldGenerationLivePublishWsInstall {
public:
  // Apply AuthorizedSandbox intent to host when backup gate passes.
  // On success journals AppliedAuthorizedSandbox on bridge when non-null.
  WorldGenerationLivePublishWsRecord apply(WorldGenerationLivePublishBridge* bridge,
      WorldGenerationLivePublishWsHost* host, WorldGenerationLivePublishIntent intent,
      WorldGenerationLivePublishWsOffer const& offer);

  WorldGenerationLivePublishWsRecord rollback(WorldGenerationLivePublishWsHost* host);

  bool hasSnapshot() const noexcept {
    return m_hasSnapshot;
  }
  WorldGenerationLivePublishWsRecord const& lastRecord() const noexcept {
    return m_last;
  }

  static char const* verdictName(WorldGenerationLivePublishWsVerdict verdict) noexcept;

private:
  bool m_hasSnapshot = false;
  Vec2I m_snapshotSector{0, 0};
  uint64_t m_snapshotMarker = 0;
  WorldGenerationLivePublishWsRecord m_last;
};

}
