#include "StarWorldGenerationA2Md01VivoHarness.hpp"

#include "gtest/gtest.h"

using namespace Star;

TEST(WorldGenerationA2Md01VivoTest, Flags_DenseOff_Bans) {
  EXPECT_FALSE(WorldGenerationA2Md01VivoFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationA2Md01VivoFlags::AllowsPreparedOnlyAsOk);
  EXPECT_FALSE(WorldGenerationA2Md01VivoFlags::AllowsPrefetchSkipMdAsOk);
  EXPECT_FALSE(WorldGenerationA2Md01VivoFlags::AllowsShadowM100AsOk);
  EXPECT_FALSE(WorldGenerationA2Md01VivoFlags::OpensPrograms);
  EXPECT_FALSE(WorldGenerationA2Md01VivoFlags::RequiresGui);
  EXPECT_STREQ(WorldGenerationA2Md01VivoTokens::Probe, "world_generation_a2_md01_vivo_probe");
}

TEST(WorldGenerationA2Md01VivoTest, TokensStable) {
  EXPECT_STREQ(WorldGenerationA2Md01VivoTokens::Ok, "HARNESS_OK");
  EXPECT_STREQ(WorldGenerationA2Md01VivoTokens::MissPreparedOnly, "HARNESS_MISS_MD01_PREPARED_ONLY");
  EXPECT_STREQ(WorldGenerationA2Md01VivoTokens::MissNoCandidates, "HARNESS_MISS_MD01_NO_CANDIDATES");
  EXPECT_STREQ(WorldGenerationA2Md01VivoTokens::MissNoMdLevel, "HARNESS_MISS_MD01_NO_MD_LEVEL");
  EXPECT_STREQ(WorldGenerationA2Md01VivoTokens::MissPrefetchSkip, "HARNESS_MISS_MD01_PREFETCH_SKIP");
  EXPECT_STREQ(WorldGenerationA2Md01VivoTokens::MissShadowProxy, "HARNESS_MISS_MD01_SHADOW_PROXY");
  EXPECT_STREQ(WorldGenerationA2Md01VivoTokens::SkipNoAssets, "HARNESS_SKIP_NO_ASSETS");
}

TEST(WorldGenerationA2Md01VivoTest, Fake_PreparedToMicroDungeons_VivoPath) {
  WorldGenerationA2Md01VivoFakeHost fake;
  auto line = fake.runPreparedToMicroDungeons();
  EXPECT_GE(line.preparedCandidates, 1u);
  EXPECT_EQ(1u, line.md01VivoPathAction);
  EXPECT_EQ(1u, line.microDungeonsLevel);
  EXPECT_EQ(1u, line.sameWs);
  EXPECT_EQ(0u, line.preparedOnlyProxy);
  EXPECT_EQ(0u, line.prefetchSkipProxy);
  EXPECT_EQ(0u, line.shadowProxy);
  EXPECT_GE(line.candidateSeedEvidence, 1u);
  EXPECT_STREQ(WorldGenerationA2Md01VivoTokens::Ok, line.token);
  EXPECT_TRUE(line.aceitaOk());
}

TEST(WorldGenerationA2Md01VivoTest, PreparedOnly_NeverAceita) {
  WorldGenerationA2Md01VivoFakeHost fake;
  auto line = fake.runPreparedOnly();
  EXPECT_GE(line.preparedCandidates, 1u);
  EXPECT_EQ(1u, line.preparedOnlyProxy);
  EXPECT_EQ(0u, line.md01VivoPathAction);
  EXPECT_STREQ(WorldGenerationA2Md01VivoTokens::MissPreparedOnly, line.token);
  EXPECT_FALSE(line.aceitaOk());
  EXPECT_FALSE(WorldGenerationA2Md01VivoFlags::AllowsPreparedOnlyAsOk);
}

TEST(WorldGenerationA2Md01VivoTest, PrefetchSkipMicroDungeons_NeverAceita) {
  WorldGenerationA2Md01VivoFakeHost fake;
  auto line = fake.runPrefetchSkipMicroDungeons();
  EXPECT_EQ(1u, line.prefetchSkipProxy);
  EXPECT_EQ(0u, line.microDungeonsLevel);
  EXPECT_STREQ(WorldGenerationA2Md01VivoTokens::MissPrefetchSkip, line.token);
  EXPECT_FALSE(line.aceitaOk());
  EXPECT_FALSE(WorldGenerationA2Md01VivoFlags::AllowsPrefetchSkipMdAsOk);
}

TEST(WorldGenerationA2Md01VivoTest, ShadowProxy_NeverAceita) {
  WorldGenerationA2Md01VivoFakeHost fake;
  auto line = fake.markShadowProxy();
  EXPECT_EQ(1u, line.shadowProxy);
  EXPECT_STREQ(WorldGenerationA2Md01VivoTokens::MissShadowProxy, line.token);
  EXPECT_FALSE(line.aceitaOk());
  EXPECT_FALSE(WorldGenerationA2Md01VivoFlags::AllowsShadowM100AsOk);
}

TEST(WorldGenerationA2Md01VivoTest, FakeHost_SeedMicroDungeonsLevel) {
  WorldGenerationPrefetchWsVivoFakeHost host;
  ASSERT_TRUE(host.openScratch("M:/fake/md01-level"));
  Vec2U sector{2, 1};
  host.seedBaseTiles(sector);
  host.seedMicroDungeons(sector);
  auto level = host.generationLevel(sector);
  ASSERT_TRUE(level);
  EXPECT_EQ(WorldGenerationPrefetchWsSectorLevel::MicroDungeons, *level);
  host.wipeScratch();
}
