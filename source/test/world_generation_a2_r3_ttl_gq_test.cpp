#include "StarWorldGenerationA2R3TtlGqHarness.hpp"

#include "gtest/gtest.h"

using namespace Star;

TEST(WorldGenerationA2R3TtlGqTest, Flags_NoGui_NoDense_NoPrograms_BanPreviewAsOk) {
  EXPECT_FALSE(WorldGenerationA2R3TtlGqFlags::RequiresGui);
  EXPECT_FALSE(WorldGenerationA2R3TtlGqFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationA2R3TtlGqFlags::OpensPrograms);
  EXPECT_FALSE(WorldGenerationA2R3TtlGqFlags::TouchesStorageInstalaveis);
  EXPECT_FALSE(WorldGenerationA2R3TtlGqFlags::AllowsExpiryRiskPreviewAsOk);
  EXPECT_FALSE(WorldGenerationA2R3TtlGqFlags::AllowsPrefetchPlanTtlAsOk);
  EXPECT_FALSE(WorldGenerationA2R3TtlGqFlags::AllowsS1PreviewOnlyAsOk);
  EXPECT_STREQ(WorldGenerationA2R3TtlGqTokens::Probe, "world_generation_a2_r3_ttl_gq_probe");
  EXPECT_STREQ(WorldGenerationA2R3TtlGqTokens::ExpiredEvent, "expired");
}

TEST(WorldGenerationA2R3TtlGqTest, TokensStable) {
  EXPECT_STREQ(WorldGenerationA2R3TtlGqTokens::Ok, "HARNESS_OK");
  EXPECT_STREQ(WorldGenerationA2R3TtlGqTokens::MissNoExpire, "HARNESS_MISS_NO_EXPIRE");
  EXPECT_STREQ(WorldGenerationA2R3TtlGqTokens::MissPreviewOnly, "HARNESS_MISS_PREVIEW_ONLY");
  EXPECT_STREQ(WorldGenerationA2R3TtlGqTokens::MissNoTtl, "HARNESS_MISS_NO_TTL");
}

TEST(WorldGenerationA2R3TtlGqTest, Enqueue_TickPastTtl_ExpireActionRemoves) {
  WorldGenerationA2R3TtlGqFakeHost host;
  auto line = host.runExpireScenario(/*ttlSeconds=*/1.0f, /*tickDt=*/1.5f);
  EXPECT_GE(line.ttlStamped, 1u);
  EXPECT_EQ(1u, line.expireAction);
  EXPECT_EQ(1u, line.expiredEvents);
  EXPECT_EQ(0u, line.previewOnly);
  EXPECT_FALSE(host.contains({0, 0}));
  EXPECT_EQ(0u, host.queueSize());
  ASSERT_FALSE(host.events().empty());
  EXPECT_STREQ(WorldGenerationA2R3TtlGqTokens::ExpiredEvent, host.events().last().utf8Ptr());
  EXPECT_STREQ(WorldGenerationA2R3TtlGqTokens::Ok, line.token);
  EXPECT_TRUE(line.aceitaOk());
}

TEST(WorldGenerationA2R3TtlGqTest, TickShortOfTtl_NoExpire) {
  WorldGenerationA2R3TtlGqFakeHost host;
  ASSERT_TRUE(host.enqueue({1, 1}, 2.0f));
  EXPECT_EQ(0u, host.tickQueueTtl(0.5f));
  EXPECT_TRUE(host.contains({1, 1}));
  EXPECT_EQ(0u, host.expiredEventCount());
}

TEST(WorldGenerationA2R3TtlGqTest, ExpiryRiskPreview_NeverCountsAsExpireAction) {
  WorldGenerationA2R3TtlGqFakeHost host;
  ASSERT_TRUE(host.enqueue({2, 2}, 5.0f));
  host.recordExpiryRiskPreviewPromote({2, 2});
  EXPECT_EQ(1u, host.previewPromoteCount());
  EXPECT_TRUE(host.contains({2, 2}));
  EXPECT_EQ(0u, host.expiredEventCount());

  WorldGenerationA2R3ExpireAction line;
  line.ttlStamped = host.ttlStampedCount();
  line.expireAction = 0;
  line.expiredEvents = 0;
  line.previewOnly = 1;
  line.token = WorldGenerationA2R3TtlGqTokens::MissPreviewOnly;
  EXPECT_FALSE(line.aceitaOk());
}

TEST(WorldGenerationA2R3TtlGqTest, EmptyLiveNeverClaimsOk) {
  WorldGenerationA2R3ExpireAction line;
  line.token = WorldGenerationA2R3TtlGqTokens::MissNoLiveWork;
  EXPECT_FALSE(line.aceitaOk());
}
