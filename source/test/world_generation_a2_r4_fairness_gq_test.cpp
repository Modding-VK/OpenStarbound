#include "StarWorldGenerationA2R4FairnessGqHarness.hpp"

#include "gtest/gtest.h"

using namespace Star;

TEST(WorldGenerationA2R4FairnessGqTest, Flags_DenseOff_Bans) {
  EXPECT_FALSE(WorldGenerationA2R4FairnessGqFlags::RequiresGui);
  EXPECT_FALSE(WorldGenerationA2R4FairnessGqFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationA2R4FairnessGqFlags::OpensPrograms);
  EXPECT_FALSE(WorldGenerationA2R4FairnessGqFlags::TouchesStorageInstalaveis);
  EXPECT_FALSE(WorldGenerationA2R4FairnessGqFlags::AllowsS1FairnessOkAloneAsOk);
  EXPECT_FALSE(WorldGenerationA2R4FairnessGqFlags::AllowsExpiryRiskAsFairness);
  EXPECT_FALSE(WorldGenerationA2R4FairnessGqFlags::AllowsTtlExpireAsFairness);
  EXPECT_FALSE(WorldGenerationA2R4FairnessGqFlags::AllowsPrefetchCacheFairnessAsOk);
  EXPECT_STREQ(WorldGenerationA2R4FairnessTokens::Probe, "world_generation_a2_r4_fairness_gq_probe");
  EXPECT_STREQ(WorldGenerationA2R4FairnessTokens::FairnessPromotedEvent, "fairnessPromoted");
}

TEST(WorldGenerationA2R4FairnessGqTest, TokensStable) {
  EXPECT_STREQ(WorldGenerationA2R4FairnessTokens::Ok, "HARNESS_OK");
  EXPECT_STREQ(WorldGenerationA2R4FairnessTokens::MissNoPromote, "HARNESS_MISS_NO_PROMOTE");
  EXPECT_STREQ(WorldGenerationA2R4FairnessTokens::MissPreviewOnly, "HARNESS_MISS_PREVIEW_ONLY");
  EXPECT_STREQ(WorldGenerationA2R4FairnessTokens::MissNoMultiWorld, "HARNESS_MISS_NO_MULTIWORLD");
}

TEST(WorldGenerationA2R4FairnessGqTest, StarveOldest_IntervalPasses_FairnessActionPromotes) {
  WorldGenerationA2R4FairnessGqFakeHost host;
  host.setFairnessIntervalPasses(1);
  ASSERT_TRUE(host.enqueue({1, 0}, /*sequenceAge=*/10, /*cohortId=*/1));
  ASSERT_TRUE(host.enqueue({0, 0}, /*sequenceAge=*/1, /*cohortId=*/1));
  host.setProximityHead({1, 0});
  ASSERT_TRUE(host.head());
  EXPECT_EQ((Vec2I{1, 0}), *host.head());
  EXPECT_EQ(1u, host.tickFairnessPasses(1));
  ASSERT_TRUE(host.head());
  EXPECT_EQ((Vec2I{0, 0}), *host.head());
  EXPECT_EQ(1u, host.fairnessPromotedCount());
  EXPECT_STREQ(WorldGenerationA2R4FairnessTokens::FairnessPromotedEvent, host.lastPromotedEvent());
}

TEST(WorldGenerationA2R4FairnessGqTest, MultiCohort_StarveVictim_PromotesAcrossCohorts) {
  WorldGenerationA2R4FairnessGqFakeHost host;
  auto line = host.runMultiCohortFairnessScenario();
  EXPECT_GE(line.queuedCompeting, 2u);
  EXPECT_EQ(1u, line.fairnessAction);
  EXPECT_EQ(1u, line.multiCohort);
  EXPECT_EQ(0u, line.previewOnly);
  EXPECT_EQ(0u, line.bannedProxy);
  EXPECT_STREQ(WorldGenerationA2R4FairnessTokens::Ok, line.token);
  EXPECT_TRUE(line.aceitaOk());
  ASSERT_TRUE(host.lastPromotedCohort());
  EXPECT_EQ(2u, *host.lastPromotedCohort());
  EXPECT_GE(host.distinctCohortCount(), 2u);
}

TEST(WorldGenerationA2R4FairnessGqTest, S1FairnessOkAlone_NeverCountsAsFairnessAction) {
  WorldGenerationA2R4FairnessGqFakeHost host;
  auto line = host.runPreviewOnlyScenario();
  EXPECT_EQ(1u, line.previewOnly);
  EXPECT_EQ(0u, line.fairnessAction);
  EXPECT_STREQ(WorldGenerationA2R4FairnessTokens::MissPreviewOnly, line.token);
  EXPECT_FALSE(line.aceitaOk());
}

TEST(WorldGenerationA2R4FairnessGqTest, ExpiryRiskOrTtlExpire_NeverCountsAsFairnessAction) {
  WorldGenerationA2R4FairnessGqFakeHost host;
  host.setFairnessIntervalPasses(1);
  ASSERT_TRUE(host.enqueue({0, 0}, 1, 1));
  ASSERT_TRUE(host.enqueue({1, 0}, 2, 2));
  host.recordExpiryRiskPreviewPromote({1, 0});
  host.recordTtlExpireProxy({0, 0});
  EXPECT_EQ(2u, host.bannedProxyCount());
  EXPECT_EQ(0u, host.fairnessPromotedCount());

  WorldGenerationA2R4FairnessAction line;
  line.queuedCompeting = 2;
  line.fairnessAction = 0;
  line.multiCohort = 1;
  line.bannedProxy = host.bannedProxyCount();
  line.token = WorldGenerationA2R4FairnessTokens::MissNoPromote;
  EXPECT_FALSE(line.aceitaOk());
}

TEST(WorldGenerationA2R4FairnessGqTest, PrefetchCacheMultiWorld_NeverCountsAsFairnessAction) {
  WorldGenerationA2R4FairnessGqFakeHost host;
  host.recordPrefetchCacheMultiWorldProxy();
  EXPECT_EQ(1u, host.bannedProxyCount());
  EXPECT_EQ(0u, host.fairnessPromotedCount());

  WorldGenerationA2R4FairnessAction line;
  line.queuedCompeting = 2;
  line.fairnessAction = 0;
  line.multiCohort = 1;
  line.bannedProxy = 1;
  line.token = WorldGenerationA2R4FairnessTokens::MissNoPromote;
  EXPECT_FALSE(line.aceitaOk());
  EXPECT_FALSE(WorldGenerationA2R4FairnessGqFlags::AllowsPrefetchCacheFairnessAsOk);
}

TEST(WorldGenerationA2R4FairnessGqTest, IncompleteInterval_NoPromote) {
  WorldGenerationA2R4FairnessGqFakeHost host;
  host.setFairnessIntervalPasses(4);
  ASSERT_TRUE(host.enqueue({1, 0}, 10, 1));
  ASSERT_TRUE(host.enqueue({0, 0}, 1, 2));
  host.setProximityHead({1, 0});
  EXPECT_EQ(0u, host.tickFairnessPasses(3));
  EXPECT_EQ(0u, host.fairnessPromotedCount());
  ASSERT_TRUE(host.head());
  EXPECT_EQ((Vec2I{1, 0}), *host.head());
}

TEST(WorldGenerationA2R4FairnessGqTest, IntervalExactlyOnBoundary_PromotesOnce) {
  // Gap: cumulative passes == interval → exactly 1 promote · oldest toFront
  WorldGenerationA2R4FairnessGqFakeHost host;
  host.setFairnessIntervalPasses(3);
  ASSERT_TRUE(host.enqueue({1, 0}, /*sequenceAge=*/10, /*cohortId=*/1));
  ASSERT_TRUE(host.enqueue({0, 0}, /*sequenceAge=*/1, /*cohortId=*/2));
  host.setProximityHead({1, 0});
  ASSERT_TRUE(host.head());
  EXPECT_EQ((Vec2I{1, 0}), *host.head());
  EXPECT_EQ(0u, host.tickFairnessPasses(2));
  EXPECT_EQ(0u, host.fairnessPromotedCount());
  EXPECT_EQ(1u, host.tickFairnessPasses(1));  // passes 3 % 3 == 0
  EXPECT_EQ(1u, host.fairnessPromotedCount());
  ASSERT_TRUE(host.head());
  EXPECT_EQ((Vec2I{0, 0}), *host.head());
  EXPECT_STREQ(WorldGenerationA2R4FairnessTokens::FairnessPromotedEvent,
               host.lastPromotedEvent());
  ASSERT_TRUE(host.lastPromotedCohort());
  EXPECT_EQ(2u, *host.lastPromotedCohort());
}

TEST(WorldGenerationA2R4FairnessGqTest, SingleSector_NeverPromotes) {
  // Gap: <2 queued → head==oldest · tick may reserve but fairness_action=0
  WorldGenerationA2R4FairnessGqFakeHost host;
  host.setFairnessIntervalPasses(1);
  ASSERT_TRUE(host.enqueue({0, 0}, 1, 1));
  EXPECT_EQ(1u, host.queueSize());
  EXPECT_EQ(0u, host.tickFairnessPasses(1));
  EXPECT_EQ(0u, host.fairnessPromotedCount());
  EXPECT_TRUE(host.contains({0, 0}));

  WorldGenerationA2R4FairnessAction line;
  line.queuedCompeting = 1;
  line.fairnessAction = 0;
  line.multiCohort = 0;
  line.previewOnly = 0;
  line.bannedProxy = 0;
  line.token = WorldGenerationA2R4FairnessTokens::MissNoPromote;
  EXPECT_FALSE(line.aceitaOk());
}

TEST(WorldGenerationA2R4FairnessGqTest, ProbeLive_MissNoAssets_ExitZero) {
  // Gap: probe/token parity · MissNoAssets ¬aceitaOk · bans intact
  EXPECT_STREQ(WorldGenerationA2R4FairnessTokens::Probe,
               "world_generation_a2_r4_fairness_gq_probe");
  EXPECT_STREQ(WorldGenerationA2R4FairnessTokens::FairnessPromotedEvent,
               "fairnessPromoted");
  EXPECT_STREQ(WorldGenerationA2R4FairnessTokens::MissNoAssets,
               "HARNESS_MISS_NO_ASSETS");
  EXPECT_FALSE(WorldGenerationA2R4FairnessGqFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationA2R4FairnessGqFlags::AllowsS1FairnessOkAloneAsOk);
  EXPECT_FALSE(WorldGenerationA2R4FairnessGqFlags::AllowsTtlExpireAsFairness);
  EXPECT_FALSE(WorldGenerationA2R4FairnessGqFlags::AllowsPrefetchCacheFairnessAsOk);

  WorldGenerationA2R4FairnessGqFakeHost host;
  auto ok = host.runMultiCohortFairnessScenario();
  EXPECT_TRUE(ok.aceitaOk());
  EXPECT_STREQ(WorldGenerationA2R4FairnessTokens::Ok, ok.token);

  WorldGenerationA2R4FairnessAction miss;
  miss.token = WorldGenerationA2R4FairnessTokens::MissNoAssets;
  EXPECT_FALSE(miss.aceitaOk());
}
