#include "StarWorldGenerationLivePublishWorldStorage.hpp"

namespace Star {

char const* WorldGenerationLivePublishWsInstall::verdictName(
    WorldGenerationLivePublishWsVerdict verdict) noexcept {
  switch (verdict) {
    case WorldGenerationLivePublishWsVerdict::InstalledLive:
      return "InstalledLive";
    case WorldGenerationLivePublishWsVerdict::RolledBack:
      return "RolledBack";
    case WorldGenerationLivePublishWsVerdict::RefusedUnauthorized:
      return "RefusedUnauthorized";
    case WorldGenerationLivePublishWsVerdict::RefusedNoBackupPath:
      return "RefusedNoBackupPath";
    case WorldGenerationLivePublishWsVerdict::RefusedBackupNotVerified:
      return "RefusedBackupNotVerified";
    case WorldGenerationLivePublishWsVerdict::RefusedNoHost:
      return "RefusedNoHost";
    case WorldGenerationLivePublishWsVerdict::RefusedApplyFailed:
      return "RefusedApplyFailed";
    case WorldGenerationLivePublishWsVerdict::RefusedRollbackFailed:
      return "RefusedRollbackFailed";
    case WorldGenerationLivePublishWsVerdict::RefusedNoSnapshot:
      return "RefusedNoSnapshot";
  }
  return "Unknown";
}

bool WorldGenerationLivePublishWsFakeHost::sectorReady(Vec2I const&) {
  return true;
}

bool WorldGenerationLivePublishWsFakeHost::snapshotSectorMarker(
    Vec2I const& sector, uint64_t& outMarker) {
  auto it = m_markers.find(sector);
  outMarker = it == m_markers.end() ? 0 : it->second;
  return true;
}

bool WorldGenerationLivePublishWsFakeHost::applySectorMarker(
    Vec2I const& sector, uint64_t marker) {
  m_markers[sector] = marker;
  return true;
}

bool WorldGenerationLivePublishWsFakeHost::restoreSectorMarker(
    Vec2I const& sector, uint64_t snapshot) {
  m_markers[sector] = snapshot;
  return true;
}

Maybe<uint64_t> WorldGenerationLivePublishWsFakeHost::markerAt(Vec2I const& sector) const {
  auto it = m_markers.find(sector);
  if (it == m_markers.end())
    return {};
  return it->second;
}

void WorldGenerationLivePublishWsFakeHost::seedMarker(Vec2I const& sector, uint64_t marker) {
  m_markers[sector] = marker;
}

WorldGenerationLivePublishWsRecord WorldGenerationLivePublishWsInstall::apply(
    WorldGenerationLivePublishBridge* bridge, WorldGenerationLivePublishWsHost* host,
    WorldGenerationLivePublishIntent intent, WorldGenerationLivePublishWsOffer const& offer) {
  WorldGenerationLivePublishWsRecord rec;
  rec.path = intent.path;
  rec.backupPath = offer.backupPath;
  m_last = rec;

  if (!host) {
    rec.verdict = WorldGenerationLivePublishWsVerdict::RefusedNoHost;
    m_last = rec;
    return rec;
  }

  if (offer.requestRollback)
    return rollback(host);

  if (intent.mode != WorldGenerationLivePublishMode::LiveDeferred
      || (intent.outcome != WorldGenerationLivePublishOutcome::AuthorizedSandbox
          && intent.outcome != WorldGenerationLivePublishOutcome::AppliedAuthorizedSandbox)
      || !intent.writesWorldStorage || !intent.payload.installAuthorized) {
    rec.verdict = WorldGenerationLivePublishWsVerdict::RefusedUnauthorized;
    m_last = rec;
    return rec;
  }

  if (offer.backupPath.empty()) {
    rec.verdict = WorldGenerationLivePublishWsVerdict::RefusedNoBackupPath;
    m_last = rec;
    return rec;
  }
  if (!offer.backupCopyVerified) {
    rec.verdict = WorldGenerationLivePublishWsVerdict::RefusedBackupNotVerified;
    m_last = rec;
    return rec;
  }

  if (!host->sectorReady(intent.path.sector)) {
    rec.verdict = WorldGenerationLivePublishWsVerdict::RefusedApplyFailed;
    m_last = rec;
    return rec;
  }

  uint64_t snapshot = 0;
  if (!host->snapshotSectorMarker(intent.path.sector, snapshot)) {
    rec.verdict = WorldGenerationLivePublishWsVerdict::RefusedApplyFailed;
    m_last = rec;
    return rec;
  }

  uint64_t marker = intent.payload.contentToken ? intent.payload.contentToken : intent.publishToken;
  if (!marker)
    marker = 1;
  if (!host->applySectorMarker(intent.path.sector, marker)) {
    rec.verdict = WorldGenerationLivePublishWsVerdict::RefusedApplyFailed;
    m_last = rec;
    return rec;
  }

  m_hasSnapshot = true;
  m_snapshotSector = intent.path.sector;
  m_snapshotMarker = snapshot;

  rec.markerSnapshot = snapshot;
  rec.markerApplied = marker;
  rec.installedToLive = true;
  rec.writesWorldStorage = true;
  rec.verdict = WorldGenerationLivePublishWsVerdict::InstalledLive;

  if (bridge)
    bridge->recordAuthorizedSandbox(intent);

  m_last = rec;
  return rec;
}

WorldGenerationLivePublishWsRecord WorldGenerationLivePublishWsInstall::rollback(
    WorldGenerationLivePublishWsHost* host) {
  WorldGenerationLivePublishWsRecord rec = m_last;
  rec.installedToLive = false;
  rec.rolledBack = false;
  rec.writesWorldStorage = false;

  if (!host) {
    rec.verdict = WorldGenerationLivePublishWsVerdict::RefusedNoHost;
    m_last = rec;
    return rec;
  }
  if (!m_hasSnapshot) {
    rec.verdict = WorldGenerationLivePublishWsVerdict::RefusedNoSnapshot;
    m_last = rec;
    return rec;
  }
  if (!host->restoreSectorMarker(m_snapshotSector, m_snapshotMarker)) {
    rec.verdict = WorldGenerationLivePublishWsVerdict::RefusedRollbackFailed;
    m_last = rec;
    return rec;
  }

  rec.path.sector = m_snapshotSector;
  rec.markerApplied = m_snapshotMarker;
  rec.markerSnapshot = m_snapshotMarker;
  rec.rolledBack = true;
  rec.verdict = WorldGenerationLivePublishWsVerdict::RolledBack;
  m_hasSnapshot = false;
  m_last = rec;
  return rec;
}

}
