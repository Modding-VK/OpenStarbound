#include "StarWorldGenerationPlanetSnapshot.hpp"

#include <algorithm>

#include "gtest/gtest.h"

using namespace Star;

namespace {
using Field = WorldGenerationPlanetField;
uint32_t mask(Field field) { return static_cast<uint32_t>(field); }
constexpr unsigned kWorldSectorSize = 32; // StarGameTypes::WorldSectorSize
constexpr unsigned kSectorsPerRegion = 2; // WorldRegionPartition::SectorsPerRegion

WorldGenerationPlanetIdentityFields makeFields(Vec2U sector, Vec2U worldSize, uint64_t sequence = 1) {
  WorldGenerationPlanetIdentityFields fields;
  fields.worldEpoch = 1;
  fields.sequence = sequence;
  fields.sector = sector;
  fields.region = Vec2U(sector[0] / kSectorsPerRegion, sector[1] / kSectorsPerRegion);
  fields.stage = 0; // BaseTiles
  fields.tileRevision = 1;
  fields.templateRevision = 7;
  fields.worldSize = worldSize;
  int const x = int(sector[0] * kWorldSectorSize);
  int const y = int(sector[1] * kWorldSectorSize);
  fields.tileMinX = x;
  fields.tileMinY = y;
  fields.tileMaxX = int(std::min<unsigned>(x + kWorldSectorSize, worldSize[0]));
  fields.tileMaxY = int(std::min<unsigned>(y + kWorldSectorSize, worldSize[1]));
  fields.productVersion = 1;
  fields.liquidVersion = 1;
  return fields;
}

WorldGenerationPlanetSnapshot makePlanet(Vec2U worldSize = {128, 128}) {
  WorldGenerationPlanetSnapshot snapshot;
  snapshot.seed = 0x70a4e7ULL;
  snapshot.worldSize = worldSize;
  snapshot.templateRevision = 7;
  snapshot.configFingerprint = 0xc0ffee42ULL;
  snapshot.modsFingerprint = 0; // NoAssets: no mods
  snapshot.label = "val02-planet-noassets";
  auto grid = worldGenerationPlanetSectorGrid(worldSize, 4);
  snapshot.sectors.reserve(grid.size());
  uint64_t sequence = 1;
  for (auto const& sector : grid) {
    auto fields = makeFields(sector, worldSize, sequence++);
    snapshot.sectors.push_back(
        worldGenerationPlanetSectorSample(fields, /*blockDigest=*/0x1000 + sector[0] + 16 * sector[1]));
  }
  return snapshot;
}
}

TEST(WorldGenerationPlanetSnapshotTest, SectorGridCoversBeyondFourSectorShadow) {
  auto grid = worldGenerationPlanetSectorGrid({128, 128}, 4);
  ASSERT_EQ(grid.size(), 16u); // 4×4 beyond first 2×2 / four-sector matrix
  EXPECT_EQ(grid.front(), Vec2U(0, 0));
  EXPECT_EQ(grid.back(), Vec2U(3, 3));
  auto clipped = worldGenerationPlanetSectorGrid({64, 64}, 4);
  EXPECT_EQ(clipped.size(), 4u); // 2×2 world sectors
  EXPECT_TRUE(worldGenerationPlanetSectorGrid({0, 128}, 4).empty());
}

TEST(WorldGenerationPlanetSnapshotTest, ValidNoAssetsSnapshotFingerprintIsStable) {
  auto snapshot = makePlanet();
  ASSERT_TRUE(snapshot.valid());
  auto first = worldGenerationPlanetSnapshotFingerprint(snapshot);
  auto second = worldGenerationPlanetSnapshotFingerprint(snapshot);
  EXPECT_EQ(first, second);
  snapshot.seed ^= 1;
  EXPECT_NE(first, worldGenerationPlanetSnapshotFingerprint(snapshot));
}

TEST(WorldGenerationPlanetSnapshotTest, EqualSnapshotsMatch) {
  auto a = makePlanet();
  auto b = a;
  auto result = compareWorldGenerationPlanetSnapshots(a, b);
  EXPECT_TRUE(result.valid);
  EXPECT_TRUE(result.equal());
  EXPECT_EQ(result.comparedSectors, 16u);
  EXPECT_EQ(result.differentSectors, 0u);
  EXPECT_EQ(result.differentFields, 0u);
  EXPECT_FALSE(result.hasFirstDifference);
}

TEST(WorldGenerationPlanetSnapshotTest, HeaderFieldDiffsAreIsolated) {
  auto base = makePlanet();
  {
    auto left = base;
    auto right = base;
    right.seed ^= 1;
    EXPECT_EQ(compareWorldGenerationPlanetSnapshots(left, right).differentFields, mask(Field::Seed));
  }
  {
    auto left = base;
    auto right = base;
    right.worldSize = {96, 128};
    EXPECT_EQ(compareWorldGenerationPlanetSnapshots(left, right).differentFields, mask(Field::WorldSize));
  }
  {
    auto left = base;
    auto right = base;
    right.templateRevision ^= 1;
    EXPECT_EQ(compareWorldGenerationPlanetSnapshots(left, right).differentFields, mask(Field::TemplateRevision));
  }
  {
    auto left = base;
    auto right = base;
    right.configFingerprint ^= 1;
    EXPECT_EQ(compareWorldGenerationPlanetSnapshots(left, right).differentFields, mask(Field::ConfigFingerprint));
  }
  {
    auto left = base;
    auto right = base;
    right.modsFingerprint = 0x6d0dULL;
    EXPECT_EQ(compareWorldGenerationPlanetSnapshots(left, right).differentFields, mask(Field::ModsFingerprint));
  }
}

TEST(WorldGenerationPlanetSnapshotTest, SectorCountAndDigestDiffsAreIsolated) {
  auto left = makePlanet();
  auto right = left;
  right.sectors.pop_back();
  auto length = compareWorldGenerationPlanetSnapshots(left, right);
  EXPECT_FALSE(length.equal());
  EXPECT_EQ(length.comparedSectors, 15u);
  EXPECT_EQ(length.differentFields, mask(Field::SectorCount));
  ASSERT_TRUE(length.hasFirstDifference);
  EXPECT_EQ(length.firstDifference, 15u);

  right = left;
  right.sectors[5].identityDigest ^= 1;
  auto idDiff = compareWorldGenerationPlanetSnapshots(left, right);
  EXPECT_EQ(idDiff.differentSectors, 1u);
  EXPECT_EQ(idDiff.differentFields, mask(Field::IdentityDigest));
  ASSERT_TRUE(idDiff.hasFirstDifference);
  EXPECT_EQ(idDiff.firstDifference, 5u);

  right = left;
  right.sectors[3].blockDigest ^= 1;
  auto blockDiff = compareWorldGenerationPlanetSnapshots(left, right);
  EXPECT_EQ(blockDiff.differentFields, mask(Field::BlockDigest));
  ASSERT_TRUE(blockDiff.hasFirstDifference);
  EXPECT_EQ(blockDiff.firstDifference, 3u);

  right = left;
  right.sectors[1].sector = {9, 9};
  auto coordDiff = compareWorldGenerationPlanetSnapshots(left, right);
  EXPECT_EQ(coordDiff.differentFields, mask(Field::SectorCoord));
}

TEST(WorldGenerationPlanetSnapshotTest, SortOrdersSectorsByCoord) {
  std::vector<WorldGenerationPlanetSectorSample> sectors{
      {{2, 0}, 1, 0},
      {{0, 1}, 2, 0},
      {{0, 0}, 3, 0},
      {{1, 0}, 4, 0},
  };
  sortWorldGenerationPlanetSectors(sectors);
  EXPECT_EQ(sectors[0].sector, Vec2U(0, 0));
  EXPECT_EQ(sectors[1].sector, Vec2U(0, 1));
  EXPECT_EQ(sectors[2].sector, Vec2U(1, 0));
  EXPECT_EQ(sectors[3].sector, Vec2U(2, 0));
}

TEST(WorldGenerationPlanetSnapshotTest, DuplicateOrOutOfBoundsSectorsAreInvalid) {
  auto snapshot = makePlanet({64, 64});
  ASSERT_TRUE(snapshot.valid());
  snapshot.sectors.push_back(snapshot.sectors.front());
  EXPECT_FALSE(snapshot.valid());

  snapshot = makePlanet({64, 64});
  snapshot.sectors[0].sector = {8, 0};
  EXPECT_FALSE(snapshot.valid());
}

TEST(WorldGenerationPlanetSnapshotTest, IdentityDigestChangesWithSector) {
  auto a = makeFields({0, 0}, {128, 128}, 1);
  auto b = makeFields({1, 0}, {128, 128}, 1);
  EXPECT_NE(worldGenerationPlanetIdentityDigest(a), worldGenerationPlanetIdentityDigest(b));
  auto sample = worldGenerationPlanetSectorSample(a, 99);
  EXPECT_EQ(sample.sector, Vec2U(0, 0));
  EXPECT_EQ(sample.blockDigest, 99u);
  EXPECT_EQ(sample.identityDigest, worldGenerationPlanetIdentityDigest(a));
}
