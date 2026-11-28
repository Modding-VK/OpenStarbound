#pragma once

#include "StarWorldGenerationComputePublish.hpp"
#include "StarVector.hpp"

namespace Star {

// GPU-02 / m50 WorldStorage sector adopt (limited):
// Bind a Terrain/Biome live publication to a sector coordinate on a storage host.
// Does NOT write ServerTile arrays / entities / generateQueue from uint32 fields
// (semantic mismatch). Records an adoption receipt for observation only.
// Default disabled. Desktop validates with real WorldStorage + Instalaveis assets.

enum class WorldGenerationComputeSectorAdoptVerdict : uint8_t {
  AdoptedSectorLimited = 0,
  RefusedDisabled = 1,
  RefusedNoPublication = 2,
  RefusedNoStorage = 3,
  RefusedInvalidSector = 4,
  RefusedKernel = 5,
  RefusedFingerprint = 6
};

struct WorldGenerationComputeSectorAdoptRecord {
  Vec2I sector{0, 0};
  WorldGenerationComputeTicket ticket{};
  WorldGenerationComputeInputIdentity identity{};
  WorldGenerationComputeBackend backend = WorldGenerationComputeBackend::CpuReference;
  uint64_t inputFingerprint = 0;
  uint64_t outputFingerprint = 0;
  size_t valueCount = 0;
  bool tilesMutated = false; // always false in this tip
  WorldGenerationComputeSectorAdoptVerdict verdict =
      WorldGenerationComputeSectorAdoptVerdict::RefusedDisabled;
};

// Narrow host so contract tests need not construct WorldStorage / Root.
class WorldGenerationComputeSectorAdoptHost {
public:
  virtual ~WorldGenerationComputeSectorAdoptHost() = default;
  virtual bool sectorValid(Vec2I const& sector) const = 0;
};

class WorldGenerationComputeSectorAdopt {
public:
  WorldGenerationComputeSectorAdopt() = default;

  void setEnabled(bool enabled) noexcept { m_enabled = enabled; }
  bool enabled() const noexcept { return m_enabled; }

  WorldGenerationComputeSectorAdoptRecord adopt(
      WorldGenerationComputeSectorAdoptHost* host, Vec2I const& sector,
      WorldGenerationComputeLivePublication const& publication);

  bool hasAdopted(Vec2I const& sector) const;
  WorldGenerationComputeSectorAdoptRecord const* find(Vec2I const& sector) const;
  size_t adoptedCount() const noexcept { return m_records.size(); }
  size_t clear() noexcept;

  static char const* adoptVerdictName(WorldGenerationComputeSectorAdoptVerdict verdict) noexcept;

private:
  bool m_enabled = false;
  List<WorldGenerationComputeSectorAdoptRecord> m_records;
};

}
