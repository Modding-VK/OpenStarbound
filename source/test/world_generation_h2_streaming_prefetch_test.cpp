#include <gtest/gtest.h>

#include "StarWorldGenerationFakeStorage.hpp"
#include "StarWorldGenerationStreamingPrefetch.hpp"

using namespace Star;

TEST(WorldGenerationH2StreamingPrefetchTest, OriginsAlignWithVal01Numeric) {
  EXPECT_EQ(0, (int)WorldGenerationStreamSectorKind::StartupWarmup);
  EXPECT_EQ(1, (int)WorldGenerationStreamSectorKind::NewTerrain);
  EXPECT_EQ(2, (int)WorldGenerationStreamSectorKind::SavedCompletion);
  EXPECT_EQ(3, (int)WorldGenerationStreamSectorKind::HotRevisit);
}

TEST(WorldGenerationH2StreamingPrefetchTest, NewTerrainSeedsSavedSkipsHotConsumes) {
  WorldGenerationProductRevisionCache cache(16);
  ByteArray payload(20, 'S');
  List<WorldGenerationStreamPrefetchStep> steps = {
      {{1, 1}, WorldGenerationStreamSectorKind::NewTerrain},
      {{2, 2}, WorldGenerationStreamSectorKind::SavedCompletion},
      {{1, 1}, WorldGenerationStreamSectorKind::HotRevisit},
      {{9, 9}, WorldGenerationStreamSectorKind::HotRevisit},
  };
  auto m = applyStreamPrefetchRoute(cache, steps, payload, 1, 1, /*world*/ 4);
  EXPECT_EQ(1u, m.seeded);
  EXPECT_EQ(1u, m.skippedSaved);
  EXPECT_EQ(1u, m.hotHits);
  EXPECT_EQ(1u, m.hotMisses);
  EXPECT_TRUE(cache.contains(
      {WorldGenerationResidentProductKind::PrivateBaseTiles, {1, 1}, 1, 1, 1, 4}));
  EXPECT_FALSE(WorldGenerationFakeStorage::WritesWorldStorage);
}

TEST(WorldGenerationH2StreamingPrefetchTest, HorizonPlanSeedsAsNewTerrain) {
  WorldGenerationProductRevisionCache cache(32);
  auto plan = planWorldGenerationPrefetch({3, 3}, {1, 0}, 12, 12, 2, 150, 40);
  ASSERT_FALSE(plan.sectors.empty());
  auto m = seedStreamHorizonAsNewTerrain(cache, plan, ByteArray(8, 'H'), 1, 1, 2);
  EXPECT_EQ(plan.sectors.size(), m.seeded);
  EXPECT_EQ(0u, m.skippedSaved);
}

TEST(WorldGenerationH2StreamingPrefetchTest, SoftPressureRefusesNewTerrainSeeds) {
  WorldGenerationProductRetentionLimits limits{true, /*resume*/ 10, /*soft*/ 20, /*hard*/ 100};
  WorldGenerationProductRevisionCache cache(16, limits);
  ASSERT_TRUE(cache.insertPayload({WorldGenerationResidentProductKind::PrivateBaseTiles, {0, 0}, 1, 1, 1, 1},
      ByteArray(25, 'V'), WorldGenerationMemoryDemand::Visible, 10));
  EXPECT_TRUE(cache.softPressureLatched());
  List<WorldGenerationStreamPrefetchStep> steps = {{{5, 5}, WorldGenerationStreamSectorKind::NewTerrain}};
  auto m = applyStreamPrefetchRoute(cache, steps, ByteArray(8, 'n'), 1, 1, 1);
  EXPECT_EQ(0u, m.seeded);
  EXPECT_GE(m.refusedSeeds, 1u);
}
