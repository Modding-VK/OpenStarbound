#include "StarWorldGenerationA2R5ServerTileLiveHarness.hpp"

#include "gtest/gtest.h"

using namespace Star;

TEST(WorldGenerationA2R5ServerTileLiveTest, Flags_DenseOff_StbcOff_BanFakeLiveOk) {
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::StbcInstallToLive);
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::AllowsPrefetchPrivateAsOk);
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::AllowsA1L5AloneAsOk);
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::AllowsFakeLiveOk);
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::OpensPrograms);
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::RequiresGui);
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::TouchesStorageInstalaveis);
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::Probe, "world_generation_a2_r5_servertile_live_probe");
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::Bridge, "materializeServerTileThenInstallLive");
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::Host, "WorldStorage");
}

TEST(WorldGenerationA2R5ServerTileLiveTest, TokensStable) {
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::Ok, "HARNESS_OK");
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::MissNoLive, "HARNESS_MISS_NO_LIVE");
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::MissPrivateOnly, "HARNESS_MISS_PRIVATE_ONLY");
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::MissNoSameWs, "HARNESS_MISS_NO_SAME_WS");
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::MissSingleShot, "HARNESS_MISS_SINGLE_SHOT");
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::MissShadowDiverge, "HARNESS_MISS_SHADOW_DIVERGE");
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::SkipNoAssets, "HARNESS_SKIP_NO_ASSETS");
}

TEST(WorldGenerationA2R5ServerTileLiveTest, PrefetchPrivateInstallToLive_NeverCountsAsStLiveAction) {
  WorldGenerationA2R5ServerTileLiveFakeHost fake;
  auto line = fake.refuseInstallToLiveOffer();
  EXPECT_EQ(1u, line.privateOnlyProxy);
  EXPECT_EQ(0u, line.stLiveAction);
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::MissPrivateOnly, line.token);
  EXPECT_FALSE(line.aceitaOk());
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::AllowsPrefetchPrivateAsOk);
}

TEST(WorldGenerationA2R5ServerTileLiveTest, FakeLiveOk_Forbidden) {
  WorldGenerationA2R5ServerTileLiveFakeHost fake;
  auto line = fake.forbiddenFakeLiveOkClaim();
  EXPECT_EQ(1u, line.stLiveAction);
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::Ok, line.token);
  // Path A contract: AllowsFakeLiveOk stays false — Fake never authorizes ACEITA_R5
  // even when counters look Desktop-shaped. ACEITA_R5 = Path B Desktop only (ORDER).
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::AllowsFakeLiveOk);
}

TEST(WorldGenerationA2R5ServerTileLiveTest, SingleShot_NeverAceita) {
  WorldGenerationA2R5ServerTileLiveFakeHost fake;
  auto line = fake.markSingleShot();
  EXPECT_EQ(1u, line.streamPasses);
  EXPECT_EQ(0u, line.continuousStream);
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::MissSingleShot, line.token);
  EXPECT_FALSE(line.aceitaOk());
}

TEST(WorldGenerationA2R5ServerTileLiveTest, A1L5Alone_NeverAceita) {
  WorldGenerationA2R5ServerTileLiveFakeHost fake;
  auto line = fake.a1L5AloneProxy();
  EXPECT_EQ(1u, line.a1AloneProxy);
  EXPECT_EQ(0u, line.offeredSt);
  EXPECT_EQ(0u, line.stLiveAction);
  EXPECT_FALSE(line.aceitaOk());
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::AllowsA1L5AloneAsOk);
}

TEST(WorldGenerationA2R5ServerTileLiveTest, NoSameWs_NeverAceita) {
  WorldGenerationA2R5ServerTileLiveFakeHost fake;
  auto line = fake.markNoSameWs();
  EXPECT_EQ(0u, line.sameWs);
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::MissNoSameWs, line.token);
  EXPECT_FALSE(line.aceitaOk());
}

TEST(WorldGenerationA2R5ServerTileLiveTest, ShadowDiverge_NeverAceita) {
  WorldGenerationA2R5ServerTileLiveFakeHost fake;
  auto line = fake.markShadowDiverge();
  EXPECT_EQ(1u, line.refused);
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::MissShadowDiverge, line.token);
  EXPECT_FALSE(line.aceitaOk());
}

TEST(WorldGenerationA2R5ServerTileLiveTest, SkipNoAssets_NeverAceita) {
  WorldGenerationA2R5ServerTileLiveFakeHost fake;
  auto line = fake.skipNoAssets();
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::SkipNoAssets, line.token);
  EXPECT_FALSE(line.aceitaOk());
}

TEST(WorldGenerationA2R5ServerTileLiveTest, AceitaOk_RequiresStreamAndSameWs) {
  auto ok = WorldGenerationA2R5ServerTileLiveFakeHost::syntheticDesktopAceitaShape();
  EXPECT_TRUE(ok.aceitaOk());

  auto missingPass = ok;
  missingPass.streamPasses = 1;
  EXPECT_FALSE(missingPass.aceitaOk());

  auto missingSame = ok;
  missingSame.sameWs = 0;
  EXPECT_FALSE(missingSame.aceitaOk());

  auto missingSt = ok;
  missingSt.stLiveAction = 0;
  missingSt.token = WorldGenerationA2R5ServerTileTokens::MissNoLive;
  EXPECT_FALSE(missingSt.aceitaOk());
}

TEST(WorldGenerationA2R5ServerTileLiveTest, StreamPassesTwo_SameWs_ShapeOk) {
  // Gap: explicit ≥2 streamPasses · sameWs · stLiveAction · continuous
  // syntheticDesktopAceitaShape = predicate unit only · ≠ Path A cloud ACEITA
  auto ok = WorldGenerationA2R5ServerTileLiveFakeHost::syntheticDesktopAceitaShape();
  EXPECT_GE(ok.streamPasses, 2u);
  EXPECT_EQ(1u, ok.offeredSt);
  EXPECT_GE(ok.stLiveAction, 1u);
  EXPECT_EQ(1u, ok.sameWs);
  EXPECT_EQ(1u, ok.continuousStream);
  EXPECT_EQ(0u, ok.privateOnlyProxy);
  EXPECT_EQ(0u, ok.a1AloneProxy);
  EXPECT_EQ(0u, ok.refused);
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::Ok, ok.token);
  EXPECT_TRUE(ok.aceitaOk());
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::AllowsFakeLiveOk);
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::StbcInstallToLive);

  // Path A contract: Forbidden Fake claim stays AllowsFakeLiveOk=false
  // (ACEITA_R5 = Path B Desktop ORDER only — not cloud Fake authorize)
  WorldGenerationA2R5ServerTileLiveFakeHost fake;
  auto forbidden = fake.forbiddenFakeLiveOkClaim();
  EXPECT_GE(forbidden.stLiveAction, 1u);
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::Ok, forbidden.token);
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::AllowsFakeLiveOk);
}

TEST(WorldGenerationA2R5ServerTileLiveTest, ProbePathB_MissWithoutAssets) {
  // Gap: probe/bridge token parity · SkipNoAssets ¬aceitaOk · cloud exit 0
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::Probe,
               "world_generation_a2_r5_servertile_live_probe");
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::Bridge,
               "materializeServerTileThenInstallLive");
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::Host, "WorldStorage");
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::SkipNoAssets,
               "HARNESS_SKIP_NO_ASSETS");
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::AllowsPrefetchPrivateAsOk);
  EXPECT_FALSE(WorldGenerationA2R5ServerTileFlags::AllowsA1L5AloneAsOk);

  WorldGenerationA2R5ServerTileLiveFakeHost fake;
  auto skip = fake.skipNoAssets();
  EXPECT_STREQ(WorldGenerationA2R5ServerTileTokens::SkipNoAssets, skip.token);
  EXPECT_FALSE(skip.aceitaOk());
  EXPECT_EQ(0u, skip.stLiveAction);
  EXPECT_EQ(0u, skip.streamPasses);
}
