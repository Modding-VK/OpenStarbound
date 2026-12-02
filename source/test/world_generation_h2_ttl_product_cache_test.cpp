#include "StarWorldGenerationProductRevisionCache.hpp"
#include "StarMaybeCompatTest.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {
WorldGenerationProductRevisionKey baseTiles(Vec2U sector, uint64_t templateRevision = 1) {
  return {WorldGenerationResidentProductKind::PrivateBaseTiles, sector, templateRevision, 1, 1, 0};
}
}

TEST(WorldGenerationH2TtlProductCacheTest, Offer_NoExpiry_Survives) {
  WorldGenerationProductRevisionCache cache(4);
  auto key = baseTiles({0, 0});
  ASSERT_TRUE(cache.insert(key, 32, WorldGenerationMemoryDemand::Speculative, 0, 0));
  auto hit = cache.find(key, 1ull << 40);
  ASSERT_TRUE(wgHasValue(hit));
  EXPECT_EQ(32u, hit->retainedBytes);
  EXPECT_TRUE(cache.contains(key));
}

TEST(WorldGenerationH2TtlProductCacheTest, Offer_BeforeDeadline_Hit) {
  WorldGenerationProductRevisionCache cache(4);
  auto key = baseTiles({1, 0});
  ASSERT_TRUE(cache.insert(key, 16, WorldGenerationMemoryDemand::Speculative, 0, 1000));
  auto hit = cache.find(key, 999);
  ASSERT_TRUE(wgHasValue(hit));
  EXPECT_EQ(1000u, hit->expiresAtMs);
  EXPECT_TRUE(cache.contains(key));
}

TEST(WorldGenerationH2TtlProductCacheTest, Offer_OnOrAfter_MissPurge) {
  WorldGenerationProductRevisionCache cache(4);
  auto key = baseTiles({2, 0});
  ASSERT_TRUE(cache.insert(key, 24, WorldGenerationMemoryDemand::Speculative, 0, 1000));
  EXPECT_FALSE(wgHasValue(cache.find(key, 1000)));
  EXPECT_FALSE(cache.contains(key));
  EXPECT_EQ(0u, cache.size());
  ASSERT_TRUE(cache.insert(key, 24, WorldGenerationMemoryDemand::Speculative, 0, 1000));
  EXPECT_FALSE(wgHasValue(cache.find(key, 1001)));
  EXPECT_FALSE(cache.contains(key));
}

TEST(WorldGenerationH2TtlProductCacheTest, DrainExpired_CountsSpeculative) {
  WorldGenerationProductRevisionCache cache(8);
  auto expiredA = baseTiles({0, 0});
  auto expiredB = baseTiles({1, 0});
  auto fresh = baseTiles({2, 0});
  ASSERT_TRUE(cache.insert(expiredA, 10, WorldGenerationMemoryDemand::Speculative, 0, 500));
  ASSERT_TRUE(cache.insert(expiredB, 10, WorldGenerationMemoryDemand::Speculative, 0, 500));
  ASSERT_TRUE(cache.insert(fresh, 10, WorldGenerationMemoryDemand::Speculative, 0, 2000));
  EXPECT_EQ(2u, cache.drainExpiredOffers(1000));
  EXPECT_FALSE(cache.contains(expiredA));
  EXPECT_FALSE(cache.contains(expiredB));
  EXPECT_TRUE(cache.contains(fresh));
  EXPECT_EQ(1u, cache.size());
}
