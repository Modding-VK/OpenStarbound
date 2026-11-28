#pragma once

#include "StarVector.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Star {

// VAL-02 planet-level diagnostic snapshot. Cloud-safe NoAssets: no Root,
// Steam assets, terrestrial builder, live WorldServer, or wall-clock A/B.
// Compares fixed seed/size/config fingerprints plus a sector matrix of digests
// beyond the first four-sector shadow — not a complete planet with mods.

struct WorldGenerationPlanetSectorSample {
  static constexpr unsigned ModelVersion = 1;
  Vec2U sector{};
  // Mix of identity fields (or a fixture stand-in). Not a content key.
  uint64_t identityDigest = 0;
  // Optional sampled content digest (BlockInfo/BaseTiles). 0 = unused/absent.
  uint64_t blockDigest = 0;
};

// Flat identity fields for NoAssets digests. Mirrors BaseTilesIdentity without
// pulling ServerTile / WorldTiles into the planet comparator TU.
struct WorldGenerationPlanetIdentityFields {
  static constexpr unsigned ModelVersion = 1;
  uint64_t worldEpoch = 0;
  uint64_t sequence = 0;
  Vec2U sector{};
  Vec2U region{};
  uint8_t stage = 0; // WorldGenerationTaskStage underlying value
  uint64_t tileRevision = 0;
  uint64_t templateRevision = 0;
  Vec2U worldSize{};
  int tileMinX = 0;
  int tileMinY = 0;
  int tileMaxX = 0;
  int tileMaxY = 0;
  unsigned productVersion = 1;
  unsigned liquidVersion = 1;
};

enum class WorldGenerationPlanetField : uint32_t {
  Seed = 1u << 0,
  WorldSize = 1u << 1,
  TemplateRevision = 1u << 2,
  ConfigFingerprint = 1u << 3,
  ModsFingerprint = 1u << 4,
  SectorCount = 1u << 5,
  SectorCoord = 1u << 6,
  IdentityDigest = 1u << 7,
  BlockDigest = 1u << 8
};

struct WorldGenerationPlanetComparison {
  static constexpr unsigned ModelVersion = 1;
  bool valid = false;
  size_t comparedSectors = 0;
  size_t differentSectors = 0;
  uint32_t differentFields = 0;
  // Avoid StarMaybe here so NoAssets planet tests link without Exception/String.
  bool hasFirstDifference = false;
  size_t firstDifference = 0;
  bool equal() const { return valid && differentSectors == 0 && differentFields == 0; }
};

struct WorldGenerationPlanetSnapshot {
  static constexpr unsigned ModelVersion = 1;
  uint64_t seed = 0;
  Vec2U worldSize{};
  uint64_t templateRevision = 0;
  uint64_t configFingerprint = 0;
  // 0 = no mods declared for this NoAssets fixture.
  uint64_t modsFingerprint = 0;
  char const* label = nullptr;
  std::vector<WorldGenerationPlanetSectorSample> sectors;

  // Non-empty unique sector coords inside ceil(worldSize / WorldSectorSize).
  bool valid() const;
};

// Stable sector matrix from the origin. Caps each axis so a 128×128 world
// (4×4 sectors) fits when maxSectorsPerAxis >= 4 — beyond the first 2×2 shadow.
std::vector<Vec2U> worldGenerationPlanetSectorGrid(Vec2U worldSize, unsigned maxSectorsPerAxis = 4);

// Identity-only mix. Never hashes live tile pointers or padding.
uint64_t worldGenerationPlanetIdentityDigest(WorldGenerationPlanetIdentityFields const& fields);

WorldGenerationPlanetSectorSample worldGenerationPlanetSectorSample(
    WorldGenerationPlanetIdentityFields const& fields, uint64_t blockDigest = 0);

// Ascending (x, y). Equal coords keep relative order (stable_sort).
void sortWorldGenerationPlanetSectors(std::vector<WorldGenerationPlanetSectorSample>& sectors);

// Stable mix of snapshot header + ordered sector digests. Not wall-clock.
uint64_t worldGenerationPlanetSnapshotFingerprint(WorldGenerationPlanetSnapshot const& snapshot);

// Bit-exact field compare in the given sector order. Never memcmp the structs:
// padding is not state. Callers that need stable grids must sort first.
WorldGenerationPlanetComparison compareWorldGenerationPlanetSnapshots(
    WorldGenerationPlanetSnapshot const& a, WorldGenerationPlanetSnapshot const& b);

}
