#include "StarWorldGenerationComputeLiveInstall.hpp"
#include "StarGameTypes.hpp"

namespace Star {

size_t WorldGenerationComputeLiveInstall::sectorTileWordCount() noexcept {
  return WorldSectorSize * WorldSectorSize;
}

WorldGenerationComputeLiveInstallRecord WorldGenerationComputeLiveInstall::install(
    WorldGenerationComputeLiveInstallHost* host,
    WorldGenerationComputeLiveInstallOffer const& offer) {
  WorldGenerationComputeLiveInstallRecord record;
  record.sector = offer.sector;
  record.backupPath = offer.backupPath;
  record.tilesMutated = 0;
  record.installedToLive = false;
  record.rolledBack = false;

  if (!m_enabled) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedDisabled;
    m_last = record;
    return record;
  }
  if (offer.backupPath.empty()) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedNoBackupPath;
    m_last = record;
    return record;
  }
  if (!offer.backupCopyVerified) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedBackupNotVerified;
    m_last = record;
    return record;
  }
  if (!host) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedNoHost;
    m_last = record;
    return record;
  }
  if (!offer.blockBiomeChannel || offer.blockBiomeChannel->empty()) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedNoChannel;
    m_last = record;
    return record;
  }
  if (offer.publication
      && offer.publication->identity.kernel != WorldGenerationComputeKernel::BiomeIdBucket) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedKernel;
    m_last = record;
    return record;
  }
  if (offer.blockBiomeChannel->size() != sectorTileWordCount()) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedShapeMismatch;
    m_last = record;
    return record;
  }
  if (!host->sectorReady(offer.sector)) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedApplyFailed;
    m_last = record;
    return record;
  }

  List<BiomeIndex> snapshot;
  if (!host->snapshotBlockBiomes(offer.sector, snapshot)
      || snapshot.size() != sectorTileWordCount()) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedApplyFailed;
    m_last = record;
    return record;
  }
  if (!host->applyBlockBiomes(offer.sector, *offer.blockBiomeChannel)) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedApplyFailed;
    m_last = record;
    return record;
  }

  m_snapshotSector = offer.sector;
  m_snapshot = std::move(snapshot);
  record.tilesMutated = offer.blockBiomeChannel->size();
  record.installedToLive = true;
  record.verdict = WorldGenerationComputeLiveInstallVerdict::InstalledLiveLimited;
  m_last = record;

  if (offer.requestRollback)
    return rollback(host);
  return record;
}

WorldGenerationComputeLiveInstallRecord WorldGenerationComputeLiveInstall::rollback(
    WorldGenerationComputeLiveInstallHost* host) {
  WorldGenerationComputeLiveInstallRecord record = m_last;
  if (!host || m_snapshot.empty()) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedRollbackFailed;
    record.rolledBack = false;
    m_last = record;
    return record;
  }
  if (!host->restoreBlockBiomes(m_snapshotSector, m_snapshot)) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedRollbackFailed;
    record.rolledBack = false;
    m_last = record;
    return record;
  }
  record.rolledBack = true;
  record.installedToLive = false;
  record.tilesMutated = 0;
  record.verdict = WorldGenerationComputeLiveInstallVerdict::RolledBack;
  m_snapshot.clear();
  m_last = record;
  return record;
}

size_t WorldGenerationComputeLiveInstall::clear() noexcept {
  size_t n = m_snapshot.size();
  m_snapshot.clear();
  m_last = {};
  m_enabled = false;
  return n;
}

char const* WorldGenerationComputeLiveInstall::liveInstallVerdictName(
    WorldGenerationComputeLiveInstallVerdict verdict) noexcept {
  switch (verdict) {
    case WorldGenerationComputeLiveInstallVerdict::InstalledLiveLimited:
      return "InstalledLiveLimited";
    case WorldGenerationComputeLiveInstallVerdict::RolledBack: return "RolledBack";
    case WorldGenerationComputeLiveInstallVerdict::RefusedDisabled: return "RefusedDisabled";
    case WorldGenerationComputeLiveInstallVerdict::RefusedNoBackupPath:
      return "RefusedNoBackupPath";
    case WorldGenerationComputeLiveInstallVerdict::RefusedBackupNotVerified:
      return "RefusedBackupNotVerified";
    case WorldGenerationComputeLiveInstallVerdict::RefusedNoHost: return "RefusedNoHost";
    case WorldGenerationComputeLiveInstallVerdict::RefusedNoChannel: return "RefusedNoChannel";
    case WorldGenerationComputeLiveInstallVerdict::RefusedKernel: return "RefusedKernel";
    case WorldGenerationComputeLiveInstallVerdict::RefusedShapeMismatch:
      return "RefusedShapeMismatch";
    case WorldGenerationComputeLiveInstallVerdict::RefusedApplyFailed:
      return "RefusedApplyFailed";
    case WorldGenerationComputeLiveInstallVerdict::RefusedRollbackFailed:
      return "RefusedRollbackFailed";
  }
  return nullptr;
}

}
