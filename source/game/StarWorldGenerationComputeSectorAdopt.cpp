#include "StarWorldGenerationComputeSectorAdopt.hpp"

namespace Star {

WorldGenerationComputeSectorAdoptRecord WorldGenerationComputeSectorAdopt::adopt(
    WorldGenerationComputeSectorAdoptHost* host, Vec2I const& sector,
    WorldGenerationComputeLivePublication const& publication) {
  WorldGenerationComputeSectorAdoptRecord record;
  record.sector = sector;
  record.ticket = publication.ticket;
  record.identity = publication.identity;
  record.backend = publication.backend;
  record.inputFingerprint = publication.inputFingerprint;
  record.outputFingerprint = publication.outputFingerprint;
  record.valueCount = publication.values.size();
  record.tilesMutated = false;

  if (!m_enabled) {
    record.verdict = WorldGenerationComputeSectorAdoptVerdict::RefusedDisabled;
    return record;
  }
  if (!host) {
    record.verdict = WorldGenerationComputeSectorAdoptVerdict::RefusedNoStorage;
    return record;
  }
  if (publication.values.empty()) {
    record.verdict = WorldGenerationComputeSectorAdoptVerdict::RefusedNoPublication;
    return record;
  }
  if (!WorldGenerationComputePublishGate::isLivePublishKernel(publication.identity.kernel)) {
    record.verdict = WorldGenerationComputeSectorAdoptVerdict::RefusedKernel;
    return record;
  }
  if (publication.outputFingerprint
      != WorldGenerationComputeService::fingerprintInput(publication.values)) {
    record.verdict = WorldGenerationComputeSectorAdoptVerdict::RefusedFingerprint;
    return record;
  }
  if (!host->sectorValid(sector)) {
    record.verdict = WorldGenerationComputeSectorAdoptVerdict::RefusedInvalidSector;
    return record;
  }

  // Limited adopt: receipt only. Never mutates WorldStorage tiles/entities.
  record.verdict = WorldGenerationComputeSectorAdoptVerdict::AdoptedSectorLimited;
  // Replace existing receipt for the same sector.
  for (size_t i = 0; i < m_records.size(); ++i) {
    if (m_records[i].sector == sector) {
      m_records[i] = record;
      return record;
    }
  }
  m_records.append(record);
  return record;
}

bool WorldGenerationComputeSectorAdopt::hasAdopted(Vec2I const& sector) const {
  for (auto const& r : m_records) {
    if (r.sector == sector
        && r.verdict == WorldGenerationComputeSectorAdoptVerdict::AdoptedSectorLimited)
      return true;
  }
  return false;
}

WorldGenerationComputeSectorAdoptRecord const* WorldGenerationComputeSectorAdopt::find(
    Vec2I const& sector) const {
  for (auto const& r : m_records) {
    if (r.sector == sector)
      return &r;
  }
  return nullptr;
}

size_t WorldGenerationComputeSectorAdopt::clear() noexcept {
  size_t n = m_records.size();
  m_records.clear();
  return n;
}

char const* WorldGenerationComputeSectorAdopt::adoptVerdictName(
    WorldGenerationComputeSectorAdoptVerdict verdict) noexcept {
  switch (verdict) {
    case WorldGenerationComputeSectorAdoptVerdict::AdoptedSectorLimited:
      return "AdoptedSectorLimited";
    case WorldGenerationComputeSectorAdoptVerdict::RefusedDisabled: return "RefusedDisabled";
    case WorldGenerationComputeSectorAdoptVerdict::RefusedNoPublication:
      return "RefusedNoPublication";
    case WorldGenerationComputeSectorAdoptVerdict::RefusedNoStorage: return "RefusedNoStorage";
    case WorldGenerationComputeSectorAdoptVerdict::RefusedInvalidSector:
      return "RefusedInvalidSector";
    case WorldGenerationComputeSectorAdoptVerdict::RefusedKernel: return "RefusedKernel";
    case WorldGenerationComputeSectorAdoptVerdict::RefusedFingerprint:
      return "RefusedFingerprint";
  }
  return nullptr;
}

}
