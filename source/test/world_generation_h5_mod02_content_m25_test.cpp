#include "StarWorldGenerationContentComparatorNoAssets.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldGenerationSyntheticContentView makeView(
    uint32_t const* tiles, size_t tileCount,
    uint64_t const* identities = nullptr, size_t identityCount = 0) {
  WorldGenerationSyntheticContentView view;
  view.tiles = tiles;
  view.tileCount = tileCount;
  static uint32_t const liquids[] = {1, 2, 3};
  static uint32_t const collision[] = {9, 8, 7, 6};
  view.liquids = liquids;
  view.liquidCount = 3;
  view.collision = collision;
  view.collisionCount = 4;
  view.identities = identities;
  view.identityCount = identityCount;
  view.metadata = 0xabcdu;
  view.metadataPresent = true;
  return view;
}

}

TEST(WorldGenerationH5Mod02ContentM25Test, Mod02Content_DigestFromBuffers) {
  uint32_t const tiles[] = {10, 20, 30, 40};
  auto view = makeView(tiles, 4);
  WorldGenerationEquivalenceDomainDigest digest;
  ASSERT_TRUE(digestWorldGenerationSyntheticContent(view, digest));
  EXPECT_TRUE(digest.present.contains(WorldGenerationEquivalenceDomain::Tiles));
  EXPECT_TRUE(digest.present.contains(WorldGenerationEquivalenceDomain::Liquids));
  EXPECT_TRUE(digest.present.contains(WorldGenerationEquivalenceDomain::Collision));
  EXPECT_TRUE(digest.present.contains(WorldGenerationEquivalenceDomain::Metadata));
  EXPECT_NE(digest.digests[static_cast<uint32_t>(WorldGenerationEquivalenceDomain::Tiles)], 0u);
}

TEST(WorldGenerationH5Mod02ContentM25Test, Mod02Content_EqualBuffers) {
  uint32_t const tiles[] = {1, 2, 3};
  auto left = makeView(tiles, 3);
  auto right = makeView(tiles, 3);
  WorldGenerationEquivalenceVersion ver{3, 1, 1};
  WorldGenerationContentComparatorNoAssetsReport report;
  WorldGenerationEquivalenceFieldMask none;
  ASSERT_TRUE(compareWorldGenerationSyntheticContent(ver, ver, left, right, none, report));
  EXPECT_TRUE(report.decision.equivalent);
  EXPECT_TRUE(report.decision.versionCompatible);
  EXPECT_TRUE(report.readyForTwentyFivePctClaim);
}

TEST(WorldGenerationH5Mod02ContentM25Test, Mod02Content_SilentTileReject) {
  uint32_t const leftTiles[] = {1, 2, 3};
  uint32_t const rightTiles[] = {1, 2, 99};
  auto left = makeView(leftTiles, 3);
  auto right = makeView(rightTiles, 3);
  WorldGenerationEquivalenceVersion ver{3, 1, 1};
  WorldGenerationContentComparatorNoAssetsReport report;
  WorldGenerationEquivalenceFieldMask none;
  EXPECT_FALSE(compareWorldGenerationSyntheticContent(ver, ver, left, right, none, report));
  EXPECT_FALSE(report.decision.equivalent);
  EXPECT_TRUE(report.decision.diverged.contains(WorldGenerationEquivalenceDomain::Tiles));
}

TEST(WorldGenerationH5Mod02ContentM25Test, Mod02Content_DeclaredIdentitiesNormalize) {
  uint32_t const tiles[] = {5, 6, 7};
  uint64_t const leftIds[] = {100, 200};
  uint64_t const rightIds[] = {111, 222};
  auto left = makeView(tiles, 3, leftIds, 2);
  auto right = makeView(tiles, 3, rightIds, 2);
  WorldGenerationEquivalenceVersion ver{3, 1, 1};
  WorldGenerationEquivalenceFieldMask allow;
  allow.include(WorldGenerationEquivalenceDomain::Identities);
  WorldGenerationContentComparatorNoAssetsReport report;
  ASSERT_TRUE(compareWorldGenerationSyntheticContent(ver, ver, left, right, allow, report));
  EXPECT_TRUE(report.decision.equivalent);
  EXPECT_TRUE(report.decision.normalizationDeclared);
}

TEST(WorldGenerationH5Mod02ContentM25Test, Mod02Content_OutFlags) {
  uint32_t const tiles[] = {42};
  auto view = makeView(tiles, 1);
  WorldGenerationEquivalenceVersion ver{1, 1, 1};
  WorldGenerationContentComparatorNoAssetsReport report;
  WorldGenerationEquivalenceFieldMask none;
  ASSERT_TRUE(compareWorldGenerationSyntheticContent(ver, ver, view, view, none, report));
  EXPECT_FALSE(report.writesWorldStorage);
  EXPECT_TRUE(report.multiplayerComparatorRefused);
  EXPECT_TRUE(report.liveWorldRefused);
  EXPECT_TRUE(report.readyForTwentyFivePctClaim);
}
