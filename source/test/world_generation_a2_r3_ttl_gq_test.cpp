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

TEST(WorldGenerationA2R3TtlGqTest, CumulativeTicks_ReachExpireExactly) {
  // Gap: several tickQueueTtl sum to drop · mirrors product remainingTTL -= dt loop
  WorldGenerationA2R3TtlGqFakeHost host;
  ASSERT_TRUE(host.enqueue({3, 3}, 1.0f));
  EXPECT_EQ(0u, host.tickQueueTtl(0.4f));
  EXPECT_TRUE(host.contains({3, 3}));
  EXPECT_EQ(0u, host.tickQueueTtl(0.4f));
  EXPECT_TRUE(host.contains({3, 3}));
  EXPECT_EQ(1u, host.tickQueueTtl(0.3f));  // cumulative 1.1 ≥ TTL 1.0
  EXPECT_FALSE(host.contains({3, 3}));
  EXPECT_EQ(0u, host.queueSize());
  EXPECT_EQ(1u, host.expiredEventCount());
  ASSERT_FALSE(host.events().empty());
  EXPECT_STREQ(WorldGenerationA2R3TtlGqTokens::ExpiredEvent, host.events().last().utf8Ptr());
}

TEST(WorldGenerationA2R3TtlGqTest, MultiSector_IndependentTtl) {
  // Gap: 2 sectors · only overdue drops · other stays queued
  WorldGenerationA2R3TtlGqFakeHost host;
  ASSERT_TRUE(host.enqueue({0, 0}, 1.0f));
  ASSERT_TRUE(host.enqueue({1, 1}, 5.0f));
  EXPECT_EQ(2u, host.queueSize());
  EXPECT_EQ(1u, host.tickQueueTtl(1.5f));  // only {0,0}
  EXPECT_FALSE(host.contains({0, 0}));
  EXPECT_TRUE(host.contains({1, 1}));
  EXPECT_EQ(1u, host.queueSize());
  EXPECT_EQ(1u, host.expiredEventCount());
  EXPECT_EQ(0u, host.tickQueueTtl(0.1f));  // {1,1} still far from TTL
  EXPECT_TRUE(host.contains({1, 1}));
}

TEST(WorldGenerationA2R3TtlGqTest, OverdueSnapshot_DoesNotExpireWithoutTick) {
  // Gap: observe overdue shape ≠ expire_action without tickQueueTtl
  WorldGenerationA2R3TtlGqFakeHost host;
  ASSERT_TRUE(host.enqueue({4, 4}, 0.1f));
  WorldGenerationA2R3ExpireAction line;
  line.ttlStamped = host.ttlStampedCount();
  line.overdue = 1;           // snapshot claim
  line.expireAction = 0;      // no tick → no drop
  line.expiredEvents = 0;
  line.previewOnly = 0;
  line.token = WorldGenerationA2R3TtlGqTokens::MissNoExpire;
  EXPECT_GE(line.ttlStamped, 1u);
  EXPECT_TRUE(host.contains({4, 4}));
  EXPECT_EQ(1u, host.queueSize());
  EXPECT_EQ(0u, host.expiredEventCount());
  EXPECT_FALSE(line.aceitaOk());
  // still can expire after real tick
  EXPECT_EQ(1u, host.tickQueueTtl(0.2f));
  EXPECT_FALSE(host.contains({4, 4}));
}

TEST(WorldGenerationA2R3TtlGqTest, ProbeTokens_MatchHarnessOkShape) {
  // Gap: probe/Fake token parity · MissNoAssets ¬aceitaOk
  EXPECT_STREQ(WorldGenerationA2R3TtlGqTokens::Probe, "world_generation_a2_r3_ttl_gq_probe");
  EXPECT_STREQ(WorldGenerationA2R3TtlGqTokens::Ok, "HARNESS_OK");
  EXPECT_STREQ(WorldGenerationA2R3TtlGqTokens::ExpiredEvent, "expired");
  EXPECT_STREQ(WorldGenerationA2R3TtlGqTokens::MissNoAssets, "HARNESS_MISS_NO_ASSETS");
  EXPECT_FALSE(WorldGenerationA2R3TtlGqFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationA2R3TtlGqFlags::AllowsExpiryRiskPreviewAsOk);
  EXPECT_FALSE(WorldGenerationA2R3TtlGqFlags::AllowsPrefetchPlanTtlAsOk);

  WorldGenerationA2R3TtlGqFakeHost host;
  auto ok = host.runExpireScenario(1.0f, 1.5f);
  EXPECT_TRUE(ok.aceitaOk());
  EXPECT_STREQ(WorldGenerationA2R3TtlGqTokens::Ok, ok.token);

  WorldGenerationA2R3ExpireAction missAssets;
  missAssets.token = WorldGenerationA2R3TtlGqTokens::MissNoAssets;
  EXPECT_FALSE(missAssets.aceitaOk());
}
