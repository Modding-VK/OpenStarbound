#include "StarWorldGenerationA2R6PreparedStreamHarness.hpp"

#include "gtest/gtest.h"

using namespace Star;

TEST(WorldGenerationA2R6PreparedStreamTest, Flags_DenseOff_RuntimeWireOff_Bans) {
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::RuntimeWireDefaultOn);
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::AllowsAuthorizeAsInstall);
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::AllowsR2CiteAsOk);
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::AllowsR5L5AsPrepared);
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::OpensPrograms);
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::RequiresGui);
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::Probe, "world_generation_a2_r6_prepared_stream_probe");
}

TEST(WorldGenerationA2R6PreparedStreamTest, TokensStable) {
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::Ok, "HARNESS_OK");
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::MissNoHandoff, "HARNESS_MISS_NO_HANDOFF");
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::MissAuthorizeProxy, "HARNESS_MISS_AUTHORIZE_PROXY");
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::MissNoSameWs, "HARNESS_MISS_NO_SAME_WS");
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::MissCiteOnly, "HARNESS_MISS_CITE_ONLY");
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::MissNoLiveInstall, "HARNESS_MISS_NO_LIVE_INSTALL");
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::SkipNoAssets, "HARNESS_SKIP_NO_ASSETS");
}

TEST(WorldGenerationA2R6PreparedStreamTest, Fake_StageAuthorizeWsInstall_PreparedStreamAction) {
  WorldGenerationA2R6PreparedStreamFakeHost fake;
  auto line = fake.runStageAuthorizeWsInstall();
  EXPECT_EQ(1u, line.handoffReady);
  EXPECT_EQ(1u, line.preparedStreamAction);
  EXPECT_EQ(1u, line.sameWs);
  EXPECT_EQ(1u, line.authFlagOnly);
  EXPECT_EQ(0u, line.writesWorldStorageReady);
  EXPECT_EQ(0u, line.authorizeProxy);
  EXPECT_EQ(0u, line.runtimeWire);
  EXPECT_GE(line.streamEvidence, 1u);
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::Ok, line.token);
  EXPECT_TRUE(line.aceitaOk());
}

TEST(WorldGenerationA2R6PreparedStreamTest, ReadyHandoff_WritesWorldStorageFalse) {
  WorldGenerationA2R6PreparedStreamFakeHost fake;
  auto line = fake.readyHandoffWritesFalse();
  EXPECT_EQ(1u, line.handoffReady);
  EXPECT_EQ(0u, line.writesWorldStorageReady);
  EXPECT_EQ(0u, line.preparedStreamAction);
  EXPECT_FALSE(line.aceitaOk());
}

TEST(WorldGenerationA2R6PreparedStreamTest, AuthorizeAlone_NeverAceita) {
  WorldGenerationA2R6PreparedStreamFakeHost fake;
  auto line = fake.markAuthorizeProxy();
  EXPECT_EQ(1u, line.authorizeProxy);
  EXPECT_EQ(0u, line.preparedStreamAction);
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::MissAuthorizeProxy, line.token);
  EXPECT_FALSE(line.aceitaOk());
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::AllowsAuthorizeAsInstall);
}

TEST(WorldGenerationA2R6PreparedStreamTest, R2CiteOnly_NeverAceita) {
  WorldGenerationA2R6PreparedStreamFakeHost fake;
  auto line = fake.markCiteOnly();
  EXPECT_EQ(1u, line.citeOnlyProxy);
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::MissCiteOnly, line.token);
  EXPECT_FALSE(line.aceitaOk());
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::AllowsR2CiteAsOk);
}

TEST(WorldGenerationA2R6PreparedStreamTest, R5L5Bridge_NeverCountsAsPrepared) {
  WorldGenerationA2R6PreparedStreamFakeHost fake;
  auto line = fake.markR5L5Proxy();
  EXPECT_EQ(1u, line.r5L5Proxy);
  EXPECT_EQ(0u, line.preparedStreamAction);
  EXPECT_FALSE(line.aceitaOk());
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::AllowsR5L5AsPrepared);
}

TEST(WorldGenerationA2R6PreparedStreamTest, UnauthorizedOrNoBackup_Miss) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationLivePublishWsInstall install;
  WorldGenerationLivePublishWsFakeHost host;
  auto identity = WorldGenerationPreparedProductIdentity{{0, 0}, 1, 2, 3};
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, 0x45u, 64));
  // No authorize → LiveRefused / unauthorized install path.
  auto staged = store.stageHandoff(1, id, identity);
  auto intent = bridge.prepareFromStaged(
      store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::LiveRefused, intent.outcome);

  WorldGenerationLivePublishWsOffer offer;
  offer.backupPath = "M:/fake/a2-r6-backup";
  offer.backupCopyVerified = true;
  auto rec = install.apply(&bridge, &host, intent, offer);
  EXPECT_EQ(WorldGenerationLivePublishWsVerdict::RefusedUnauthorized, rec.verdict);
  EXPECT_FALSE(rec.installedToLive);

  WorldGenerationA2R6PreparedStreamAction line;
  line.token = WorldGenerationA2R6PreparedTokens::MissNoLiveInstall;
  EXPECT_FALSE(line.aceitaOk());
}

TEST(WorldGenerationA2R6PreparedStreamTest, NoSameWs_NeverAceita) {
  WorldGenerationA2R6PreparedStreamFakeHost fake;
  auto line = fake.markNoSameWs();
  EXPECT_EQ(0u, line.sameWs);
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::MissNoSameWs, line.token);
  EXPECT_FALSE(line.aceitaOk());
}

TEST(WorldGenerationA2R6PreparedStreamTest, UnifiedSameWs_StreamEvidence_Ge1) {
  // Gap: sameWs unify · streamEvidence≥1 · preparedStreamAction · bans off
  WorldGenerationA2R6PreparedStreamFakeHost fake;
  auto line = fake.runStageAuthorizeWsInstall();
  EXPECT_EQ(1u, line.handoffReady);
  EXPECT_EQ(1u, line.sameWs);
  EXPECT_GE(line.streamEvidence, 1u);
  EXPECT_GE(line.preparedStreamAction, 1u);
  EXPECT_EQ(1u, line.authFlagOnly);
  EXPECT_EQ(0u, line.writesWorldStorageReady);
  EXPECT_EQ(0u, line.authorizeProxy);
  EXPECT_EQ(0u, line.runtimeWire);
  EXPECT_EQ(0u, line.citeOnlyProxy);
  EXPECT_EQ(0u, line.r5L5Proxy);
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::Ok, line.token);
  EXPECT_TRUE(line.aceitaOk());
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::RuntimeWireDefaultOn);
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::AllowsAuthorizeAsInstall);
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::AllowsR2CiteAsOk);
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::AllowsR5L5AsPrepared);
}

TEST(WorldGenerationA2R6PreparedStreamTest, ProbeSkipNoAssets_ExitZero) {
  // Gap: probe token parity · SkipNoAssets ¬aceitaOk · RuntimeWire OFF
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::Probe,
               "world_generation_a2_r6_prepared_stream_probe");
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::SkipNoAssets,
               "HARNESS_SKIP_NO_ASSETS");
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::Ok, "HARNESS_OK");
  EXPECT_STREQ(WorldGenerationA2R6PreparedTokens::MissAuthorizeProxy,
               "HARNESS_MISS_AUTHORIZE_PROXY");

  WorldGenerationA2R6PreparedStreamAction miss;
  miss.token = WorldGenerationA2R6PreparedTokens::SkipNoAssets;
  EXPECT_FALSE(miss.aceitaOk());
  EXPECT_EQ(0u, miss.preparedStreamAction);
  EXPECT_EQ(0u, miss.streamEvidence);

  // cloud/no-assets: probe exit 0 · ¬ACEITA · RuntimeWire stays OFF
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::RuntimeWireDefaultOn);
  EXPECT_FALSE(WorldGenerationA2R6PreparedFlags::AllowsAuthorizeAsInstall);
}
