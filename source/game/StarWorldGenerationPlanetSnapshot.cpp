#include "StarWorldGenerationPlanetSnapshot.hpp"

#include <algorithm>
#include <limits>
#include <set>
#include <utility>

namespace Star {

namespace {
// Must match StarGameTypes::WorldSectorSize without pulling game Json/String deps.
constexpr unsigned kWorldSectorSize = 32;

uint64_t mix(uint64_t hash, uint64_t value) {
  hash ^= value + 0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2);
  return hash;
}

uint64_t mixI(uint64_t hash, int value) {
  return mix(hash, static_cast<uint64_t>(static_cast<uint32_t>(value)));
}

unsigned sectorCountAxis(unsigned worldExtent) {
  if (!worldExtent)
    return 0;
  return static_cast<unsigned>((static_cast<uint64_t>(worldExtent) + kWorldSectorSize - 1) / kWorldSectorSize);
}

uint32_t differentSectorFields(WorldGenerationPlanetSectorSample const& a,
    WorldGenerationPlanetSectorSample const& b) {
  uint32_t result = 0;
  auto check = [&](WorldGenerationPlanetField field, bool same) {
    if (!same)
      result |= static_cast<uint32_t>(field);
  };
  check(WorldGenerationPlanetField::SectorCoord, a.sector == b.sector);
  check(WorldGenerationPlanetField::IdentityDigest, a.identityDigest == b.identityDigest);
  check(WorldGenerationPlanetField::BlockDigest, a.blockDigest == b.blockDigest);
  check(WorldGenerationPlanetField::ShadowState, a.shadowState == b.shadowState);
  return result;
}

WorldGenerationPlanetShadowCoverage coverageFromSamples(WorldGenerationPlanetSnapshot const& snapshot) {
  WorldGenerationPlanetShadowCoverage coverage;
  coverage.planetFingerprint = worldGenerationPlanetSnapshotFingerprint(snapshot);
  coverage.modsFingerprint = snapshot.modsFingerprint;
  coverage.planetSectors = snapshot.sectors.size();
  for (auto const& sample : snapshot.sectors) {
    switch (sample.shadowState) {
      case WorldGenerationPlanetShadowState::None:
        break;
      case WorldGenerationPlanetShadowState::Admitted:
        ++coverage.shadowedSectors;
        ++coverage.admittedSectors;
        break;
      case WorldGenerationPlanetShadowState::ReusedHot:
        ++coverage.shadowedSectors;
        ++coverage.reusedSectors;
        break;
      case WorldGenerationPlanetShadowState::Refused:
        ++coverage.shadowedSectors;
        ++coverage.refusedSectors;
        break;
    }
  }
  return coverage;
}
}

bool WorldGenerationPlanetSnapshot::valid() const {
  if (!worldSize[0] || !worldSize[1] || sectors.empty())
    return false;
  if (worldSize[0] > unsigned(std::numeric_limits<int>::max())
      || worldSize[1] > unsigned(std::numeric_limits<int>::max()))
    return false;
  unsigned const sx = sectorCountAxis(worldSize[0]);
  unsigned const sy = sectorCountAxis(worldSize[1]);
  if (!sx || !sy)
    return false;
  std::set<std::pair<unsigned, unsigned>> seen;
  for (auto const& sample : sectors) {
    if (sample.sector[0] >= sx || sample.sector[1] >= sy)
      return false;
    if (!seen.insert({sample.sector[0], sample.sector[1]}).second)
      return false;
  }
  return true;
}

std::vector<Vec2U> worldGenerationPlanetSectorGrid(Vec2U worldSize, unsigned maxSectorsPerAxis) {
  std::vector<Vec2U> grid;
  if (!worldSize[0] || !worldSize[1] || !maxSectorsPerAxis)
    return grid;
  unsigned const sx = std::min(sectorCountAxis(worldSize[0]), maxSectorsPerAxis);
  unsigned const sy = std::min(sectorCountAxis(worldSize[1]), maxSectorsPerAxis);
  grid.reserve(static_cast<size_t>(sx) * sy);
  for (unsigned y = 0; y != sy; ++y) {
    for (unsigned x = 0; x != sx; ++x)
      grid.push_back(Vec2U(x, y));
  }
  return grid;
}

bool worldGenerationPlanetSectorKey(Vec2U sector, unsigned widthInSectors, unsigned& outKey) {
  if (!widthInSectors || sector[0] >= widthInSectors)
    return false;
  outKey = sector[0] + sector[1] * widthInSectors;
  return true;
}

bool worldGenerationPlanetSectorCoord(unsigned sectorKey, unsigned widthInSectors, Vec2U& outSector) {
  if (!widthInSectors)
    return false;
  outSector = Vec2U(sectorKey % widthInSectors, sectorKey / widthInSectors);
  return true;
}

uint64_t worldGenerationPlanetModsFingerprint(std::vector<uint64_t> const& orderedModKeys) {
  if (orderedModKeys.empty())
    return 0;
  uint64_t hash = mix(0, WorldGenerationPlanetSnapshot::ModelVersion);
  hash = mix(hash, orderedModKeys.size());
  for (auto key : orderedModKeys)
    hash = mix(hash, key);
  return hash;
}

WorldGenerationPlanetShadowState worldGenerationPlanetShadowStateFromFlags(
    bool admitted, bool reusedHot, bool refused) {
  if (reusedHot)
    return WorldGenerationPlanetShadowState::ReusedHot;
  if (refused)
    return WorldGenerationPlanetShadowState::Refused;
  if (admitted)
    return WorldGenerationPlanetShadowState::Admitted;
  return WorldGenerationPlanetShadowState::None;
}

uint64_t worldGenerationPlanetIdentityDigest(WorldGenerationPlanetIdentityFields const& fields) {
  uint64_t hash = mix(0, WorldGenerationPlanetIdentityFields::ModelVersion);
  hash = mix(hash, fields.worldEpoch);
  hash = mix(hash, fields.sequence);
  hash = mix(hash, fields.sector[0]);
  hash = mix(hash, fields.sector[1]);
  hash = mix(hash, fields.region[0]);
  hash = mix(hash, fields.region[1]);
  hash = mix(hash, fields.stage);
  hash = mix(hash, fields.tileRevision);
  hash = mix(hash, fields.templateRevision);
  hash = mix(hash, fields.worldSize[0]);
  hash = mix(hash, fields.worldSize[1]);
  hash = mixI(hash, fields.tileMinX);
  hash = mixI(hash, fields.tileMinY);
  hash = mixI(hash, fields.tileMaxX);
  hash = mixI(hash, fields.tileMaxY);
  hash = mix(hash, fields.productVersion);
  hash = mix(hash, fields.liquidVersion);
  return hash;
}

WorldGenerationPlanetSectorSample worldGenerationPlanetSectorSample(
    WorldGenerationPlanetIdentityFields const& fields, uint64_t blockDigest) {
  WorldGenerationPlanetSectorSample sample;
  sample.sector = fields.sector;
  sample.identityDigest = worldGenerationPlanetIdentityDigest(fields);
  sample.blockDigest = blockDigest;
  sample.shadowState = WorldGenerationPlanetShadowState::None;
  return sample;
}

void sortWorldGenerationPlanetSectors(std::vector<WorldGenerationPlanetSectorSample>& sectors) {
  std::stable_sort(sectors.begin(), sectors.end(),
      [](WorldGenerationPlanetSectorSample const& a, WorldGenerationPlanetSectorSample const& b) {
        if (a.sector[0] != b.sector[0])
          return a.sector[0] < b.sector[0];
        return a.sector[1] < b.sector[1];
      });
}

WorldGenerationPlanetShadowCoverage worldGenerationPlanetApplyShadowEvents(
    WorldGenerationPlanetSnapshot& snapshot, unsigned widthInSectors,
    std::vector<WorldGenerationPlanetShadowEvent> const& events) {
  size_t outside = 0;
  if (!widthInSectors) {
    outside = events.size();
  } else {
    for (auto const& event : events) {
      Vec2U coord;
      if (!worldGenerationPlanetSectorCoord(event.sectorKey, widthInSectors, coord)) {
        ++outside;
        continue;
      }
      auto it = std::find_if(snapshot.sectors.begin(), snapshot.sectors.end(),
          [&](WorldGenerationPlanetSectorSample const& sample) { return sample.sector == coord; });
      if (it == snapshot.sectors.end()) {
        ++outside;
        continue;
      }
      it->shadowState =
          worldGenerationPlanetShadowStateFromFlags(event.admitted, event.reusedHot, event.refused);
    }
  }
  auto coverage = coverageFromSamples(snapshot);
  coverage.eventsOutsidePlanet = outside;
  return coverage;
}

WorldGenerationPlanetShadowCoverage worldGenerationPlanetShadowCoverage(
    WorldGenerationPlanetSnapshot const& snapshot) {
  return coverageFromSamples(snapshot);
}

uint64_t worldGenerationPlanetSnapshotFingerprint(WorldGenerationPlanetSnapshot const& snapshot) {
  uint64_t hash = mix(0, WorldGenerationPlanetSnapshot::ModelVersion);
  hash = mix(hash, snapshot.seed);
  hash = mix(hash, snapshot.worldSize[0]);
  hash = mix(hash, snapshot.worldSize[1]);
  hash = mix(hash, snapshot.templateRevision);
  hash = mix(hash, snapshot.configFingerprint);
  hash = mix(hash, snapshot.modsFingerprint);
  hash = mix(hash, snapshot.sectors.size());
  for (auto const& sample : snapshot.sectors) {
    hash = mix(hash, sample.sector[0]);
    hash = mix(hash, sample.sector[1]);
    hash = mix(hash, sample.identityDigest);
    hash = mix(hash, sample.blockDigest);
    hash = mix(hash, static_cast<uint64_t>(sample.shadowState));
  }
  return hash;
}

WorldGenerationPlanetComparison compareWorldGenerationPlanetSnapshots(
    WorldGenerationPlanetSnapshot const& a, WorldGenerationPlanetSnapshot const& b) {
  WorldGenerationPlanetComparison result;
  result.valid = true;
  auto check = [&](WorldGenerationPlanetField field, bool same) {
    if (!same)
      result.differentFields |= static_cast<uint32_t>(field);
  };
  check(WorldGenerationPlanetField::Seed, a.seed == b.seed);
  check(WorldGenerationPlanetField::WorldSize, a.worldSize == b.worldSize);
  check(WorldGenerationPlanetField::TemplateRevision, a.templateRevision == b.templateRevision);
  check(WorldGenerationPlanetField::ConfigFingerprint, a.configFingerprint == b.configFingerprint);
  check(WorldGenerationPlanetField::ModsFingerprint, a.modsFingerprint == b.modsFingerprint);

  size_t const shared = std::min(a.sectors.size(), b.sectors.size());
  for (size_t i = 0; i != shared; ++i) {
    ++result.comparedSectors;
    auto fields = differentSectorFields(a.sectors[i], b.sectors[i]);
    result.differentFields |= fields;
    if (fields) {
      ++result.differentSectors;
      if (!result.hasFirstDifference) {
        result.hasFirstDifference = true;
        result.firstDifference = i;
      }
    }
  }
  if (a.sectors.size() != b.sectors.size()) {
    result.differentFields |= static_cast<uint32_t>(WorldGenerationPlanetField::SectorCount);
    if (!result.hasFirstDifference) {
      result.hasFirstDifference = true;
      result.firstDifference = shared;
    }
  }
  return result;
}

}
