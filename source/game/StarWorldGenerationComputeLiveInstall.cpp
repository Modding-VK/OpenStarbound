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
  record.appliedBaseTileFields = 0;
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
  size_t const need = sectorTileWordCount();
  if (offer.blockBiomeChannel->size() != need) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedShapeMismatch;
    m_last = record;
    return record;
  }
  bool const withEnv = offer.environmentBiomeChannel != nullptr;
  if (withEnv && offer.environmentBiomeChannel->size() != need) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedShapeMismatch;
    m_last = record;
    return record;
  }
  if (!host->sectorReady(offer.sector)) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedApplyFailed;
    m_last = record;
    return record;
  }

  List<BiomeIndex> snapshotBlock;
  if (!host->snapshotBlockBiomes(offer.sector, snapshotBlock)
      || snapshotBlock.size() != need) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedApplyFailed;
    m_last = record;
    return record;
  }
  List<BiomeIndex> snapshotEnv;
  if (withEnv) {
    if (!host->snapshotEnvironmentBiomes(offer.sector, snapshotEnv)
        || snapshotEnv.size() != need) {
      record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedApplyFailed;
      m_last = record;
      return record;
    }
  }
  if (!host->applyBlockBiomes(offer.sector, *offer.blockBiomeChannel)) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedApplyFailed;
    m_last = record;
    return record;
  }
  if (withEnv && !host->applyEnvironmentBiomes(offer.sector, *offer.environmentBiomeChannel)) {
    // Best-effort restore block channel after env apply failure.
    (void)host->restoreBlockBiomes(offer.sector, snapshotBlock);
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedApplyFailed;
    m_last = record;
    return record;
  }

  m_snapshotSector = offer.sector;
  m_snapshotBlock = std::move(snapshotBlock);
  m_snapshotEnvironment = withEnv ? std::move(snapshotEnv) : List<BiomeIndex>{};
  m_snapshotIncludesEnvironment = withEnv;
  record.tilesMutated = offer.blockBiomeChannel->size();
  record.appliedBaseTileFields = (uint32_t)WorldGenerationBaseTileField::BlockBiome;
  if (withEnv)
    record.appliedBaseTileFields |= (uint32_t)WorldGenerationBaseTileField::EnvironmentBiome;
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
  if (!host || m_snapshotBlock.empty()) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedRollbackFailed;
    record.rolledBack = false;
    m_last = record;
    return record;
  }
  if (!host->restoreBlockBiomes(m_snapshotSector, m_snapshotBlock)) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedRollbackFailed;
    record.rolledBack = false;
    m_last = record;
    return record;
  }
  if (m_snapshotIncludesEnvironment
      && !host->restoreEnvironmentBiomes(m_snapshotSector, m_snapshotEnvironment)) {
    record.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedRollbackFailed;
    record.rolledBack = false;
    m_last = record;
    return record;
  }
  record.rolledBack = true;
  record.installedToLive = false;
  record.tilesMutated = 0;
  record.appliedBaseTileFields = 0;
  record.verdict = WorldGenerationComputeLiveInstallVerdict::RolledBack;
  m_snapshotBlock.clear();
  m_snapshotEnvironment.clear();
  m_snapshotIncludesEnvironment = false;
  m_last = record;
  return record;
}

size_t WorldGenerationComputeLiveInstall::clear() noexcept {
  size_t n = m_snapshotBlock.size();
  m_snapshotBlock.clear();
  m_snapshotEnvironment.clear();
  m_snapshotIncludesEnvironment = false;
  m_last = {};
  m_enabled = false;
  return n;
}

bool WorldGenerationComputeLiveInstall::bridgeBlockBiomeChannelFromPublication(
    WorldGenerationComputeLivePublication const& publication, List<BiomeIndex>& out) {
  out.clear();
  size_t const need = sectorTileWordCount();
  if (publication.values.empty() || publication.values.size() != need)
    return false;
  out.reserve(need);
  for (uint32_t word : publication.values)
    out.append((BiomeIndex)word);
  return out.size() == need;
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
    case WorldGenerationComputeLiveInstallVerdict::RefusedShadowDiverged:
      return "RefusedShadowDiverged";
    case WorldGenerationComputeLiveInstallVerdict::RefusedBridge: return "RefusedBridge";
  }
  return nullptr;
}

}
