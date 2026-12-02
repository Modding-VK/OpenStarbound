#include "StarWorldGenerationPrefetchPlan.hpp"
#include "StarWorldGenerationProductRevisionCache.hpp"
#include "StarMaybeCompatTest.hpp"

#include "gtest/gtest.h"

using namespace Star;

TEST(WorldGenerationPrefetchPlanTest, EmptyInputsProduceNoSectors) {
  auto plan = planWorldGenerationPrefetch({0, 0}, {1, 0}, 0, 4, 3, 100);
  EXPECT_TRUE(plan.sectors.empty());
  plan = planWorldGenerationPrefetch({0, 0}, {1, 0}, 4, 4, 3, 0);
  EXPECT_TRUE(plan.sectors.empty());
}

TEST(WorldGenerationPrefetchPlanTest, DirectionalHorizonPrefersForwardSectors) {
  auto plan = planWorldGenerationPrefetch({2, 2}, {1, 0}, 8, 8, 3, 300, 100);
  ASSERT_FALSE(plan.sectors.empty());
  EXPECT_EQ(Vec2U(3, 2), plan.sectors[0]);
  for (auto const& sector : plan.sectors)
    EXPECT_GE(sector[0], 2u);
}

TEST(WorldGenerationPrefetchPlanTest, WrapsXAndRespectsBudget) {
  auto plan = planWorldGenerationPrefetch({7, 1}, {1, 0}, 8, 4, 4, 200, 100);
  ASSERT_EQ(2u, plan.sectors.size());
  EXPECT_EQ(Vec2U(0, 1), plan.sectors[0]);
}

TEST(WorldGenerationPrefetchPlanTest, StationaryExpandsNeighborhood) {
  auto plan = planWorldGenerationPrefetch({4, 4}, {0, 0}, 10, 10, 2, 1000, 1);
  ASSERT_GE(plan.sectors.size(), 1u);
  EXPECT_EQ(Vec2U(4, 4), plan.sectors[0]);
  EXPECT_GE(plan.sectors.size(), 5u);
}

TEST(WorldGenerationPrefetchPlanTest, SpeculativeInsertsFeedResidentCache) {
  auto plan = planWorldGenerationPrefetch({1, 1}, {0, 1}, 6, 6, 2, 300, 100);
  WorldGenerationProductRevisionCache cache(8);
  size_t inserted = 0;
  for (auto const& sector : plan.sectors) {
    WorldGenerationProductRevisionKey key{
        WorldGenerationResidentProductKind::PrivateBaseTiles, sector, 1, 1, 1};
    if (cache.insert(key, plan.estimatedBytesPerSector, WorldGenerationMemoryDemand::Speculative, 0))
      ++inserted;
  }
  EXPECT_EQ(plan.sectors.size(), inserted);
  EXPECT_EQ(plan.sectors.size() * plan.estimatedBytesPerSector, cache.retainedBytes());
}

TEST(WorldGenerationPrefetchPlanTest, RouteChangeDropsStaleAndSeedsPayloads) {
  auto forward = planWorldGenerationPrefetch({2, 2}, {1, 0}, 8, 8, 3, 300, 100);
  auto reverse = planWorldGenerationPrefetch({2, 2}, {-1, 0}, 8, 8, 3, 300, 100);
  auto stale = staleWorldGenerationPrefetchSectors(forward, reverse);
  EXPECT_FALSE(stale.empty());

  WorldGenerationProductRevisionCache cache(16);
  EXPECT_EQ(forward.sectors.size(), seedPrefetchPayloads(forward, cache, 1, 1, 7));
  EXPECT_EQ(stale.size(), dropStalePrefetchFromCache(cache, stale, 1, 1, 1, 7));
  for (auto const& sector : stale) {
    WorldGenerationProductRevisionKey key{WorldGenerationResidentProductKind::PrivateBaseTiles, sector, 1, 1, 1,
        7};
    EXPECT_FALSE(cache.contains(key));
  }
  EXPECT_EQ(reverse.sectors.size(), seedPrefetchPayloads(reverse, cache, 1, 1, 7));
  auto first = cache.payload({WorldGenerationResidentProductKind::PrivateBaseTiles, reverse.sectors[0], 1, 1, 1, 7});
  ASSERT_TRUE(wgHasValue(first));
  EXPECT_EQ(100u, first->size());
}

TEST(WorldGenerationPrefetchPlanTest, Plan_NoTtl_NeverExpired) {
  WorldGenerationPrefetchPlan plan;
  plan.sectors.append(Vec2U(1, 1));
  plan.ttlMs = 0;
  plan.expiresAtMs = 0;
  EXPECT_FALSE(prefetchPlanExpired(plan, 0));
  EXPECT_FALSE(prefetchPlanExpired(plan, 1ull << 40));
}

TEST(WorldGenerationPrefetchPlanTest, Plan_ExpiresAt_BeforeAndOnDeadline) {
  WorldGenerationPrefetchPlan plan;
  plan.expiresAtMs = 1000;
  EXPECT_FALSE(prefetchPlanExpired(plan, 999));
  EXPECT_TRUE(prefetchPlanExpired(plan, 1000));
  EXPECT_TRUE(prefetchPlanExpired(plan, 1001));
}

TEST(WorldGenerationPrefetchPlanTest, Seed_ThenExpire_DropBaseTiles) {
  auto plan = planWorldGenerationPrefetch({2, 2}, {1, 0}, 8, 8, 2, 300, 100);
  plan.expiresAtMs = 1000;
  WorldGenerationProductRevisionCache cache(16);
  EXPECT_EQ(plan.sectors.size(), seedPrefetchPayloads(plan, cache, 1, 1, 3, 1, 500));
  EXPECT_EQ(0u, dropExpiredPrefetchFromCache(plan, cache, 999, 1, 1, 3, 1));
  EXPECT_EQ(plan.sectors.size(), dropExpiredPrefetchFromCache(plan, cache, 1000, 1, 1, 3, 1));
  for (auto const& sector : plan.sectors) {
    WorldGenerationProductRevisionKey key{WorldGenerationResidentProductKind::PrivateBaseTiles, sector, 1, 1, 1, 3};
    EXPECT_FALSE(cache.contains(key));
  }
  EXPECT_EQ(0u, seedPrefetchPayloads(plan, cache, 1, 1, 3, 1, 1000));
}
