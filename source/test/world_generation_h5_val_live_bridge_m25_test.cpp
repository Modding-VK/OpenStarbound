#include "StarWorldGenerationH5ValLiveBridgeNoAssets.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldGenerationDeliveryPipelineFixture makeCompletePipelineFixture() {
  WorldGenerationDeliveryPipelineFixture fixture;
  fixture.interest = {1, 2, 3, 1.0, 1, false};
  fixture.preparation = {9, 10.0, 25.0, WorldGenerationHardwareRoutingBackend::Cpu, 128, 1, false};
  fixture.eligibility = {0, 26.0, false};
  fixture.publication = {true, 1.5, 2, 1, false};
  fixture.delivery = {27.0, 28.0, 29.0, 30.0, false};
  fixture.passExit = {WorldGenerationPassExitReason::Worker, 31.0, false};
  fixture.resources.usefulCpuMs = 15.0;
  fixture.resources.uniqueRamBytes = 4096;
  fixture.resources.coverageComplete = true;
  fixture.resources.transferTimingCalibrated = true;
  fixture.resources.transferMs = 0.5;
  fixture.resources.materializeTimingCalibrated = true;
  fixture.resources.materializeMs = 0.25;
  fixture.truncatedOrLostEvents = false;
  return fixture;
}

WorldGenerationH5M100NoAssetsPack makeComplementaryM100() {
  WorldGenerationH5M100NoAssetsInputs inputs;
  inputs.m75.delivery = makeCompletePipelineFixture();
  inputs.m75.capabilities = {};
  inputs.m75.leftDigests.present.include(WorldGenerationEquivalenceDomain::Tiles);
  inputs.m75.rightDigests.present = inputs.m75.leftDigests.present;
  inputs.m75.leftDigests.digests[0] = inputs.m75.rightDigests.digests[0] = 0x42;
  inputs.m75.rehearsal.explicitOptIn = true;
  inputs.m75.tipPrefix = 0x09dbcfe3u;
  inputs.m75.reportDocumented = true;
  inputs.m75.injectDeliveryTruncationThenRecover = true;
  inputs.m75.injectCampaignFailureThenRecover = true;
  inputs.independentReviewRecorded = true;
  inputs.adoptionDecisionDocumented = true;
  inputs.revalidateM75Pack = true;
  WorldGenerationH5M100NoAssetsPack pack;
  EXPECT_TRUE(composeWorldGenerationH5M100NoAssetsPack(inputs, pack));
  return pack;
}

WorldGenerationH5ValLiveBridgeInputs makeReadyInputs(
    WorldGenerationH5M100NoAssetsPack const& m100) {
  WorldGenerationH5ValLiveBridgeInputs inputs;
  inputs.tipPrefix = 0x09dbcfe3u;
  inputs.complementaryM100 = &m100;
  inputs.l01a = {};
  inputs.l01b = {};
  inputs.l01cAuthoritativeGpuBlocked = true;
  inputs.configRecorded = true;
  return inputs;
}

}

TEST(WorldGenerationH5ValLiveBridgeM25Test, ValLiveBridge_LivePumpContrast) {
  auto m100 = makeComplementaryM100();
  auto inputs = makeReadyInputs(m100);
  WorldGenerationH5ValLiveBridgeReport report;
  ASSERT_TRUE(composeWorldGenerationH5ValLiveBridgeNoAssets(inputs, report));
  EXPECT_TRUE(report.livePumpContrastOk);
  EXPECT_TRUE(report.measuredGainFromLivePump);
  EXPECT_TRUE(report.rehearsalYieldsNoGain);
}

TEST(WorldGenerationH5ValLiveBridgeM25Test, ValLiveBridge_DesktopL01aCite) {
  auto m100 = makeComplementaryM100();
  auto inputs = makeReadyInputs(m100);
  WorldGenerationH5ValLiveBridgeReport report;
  ASSERT_TRUE(composeWorldGenerationH5ValLiveBridgeNoAssets(inputs, report));
  EXPECT_TRUE(report.l01a.valid());
  EXPECT_EQ(report.l01a.instalaveisTipPrefix, 0x09dbcfe3u);
  EXPECT_EQ(report.l01a.suitePassed, 7u);
  EXPECT_EQ(report.l01a.suiteTotal, 7u);
  EXPECT_EQ(report.l01a.artifactShaPrefix, 0x4AF4C8D4F229E209ull);
  EXPECT_TRUE(report.l01a.passDocumented);

  inputs.l01a.passDocumented = false;
  WorldGenerationH5ValLiveBridgeReport blocked;
  EXPECT_FALSE(composeWorldGenerationH5ValLiveBridgeNoAssets(inputs, blocked));
}

TEST(WorldGenerationH5ValLiveBridgeM25Test, ValLiveBridge_DesktopL01bCite) {
  auto m100 = makeComplementaryM100();
  auto inputs = makeReadyInputs(m100);
  WorldGenerationH5ValLiveBridgeReport report;
  ASSERT_TRUE(composeWorldGenerationH5ValLiveBridgeNoAssets(inputs, report));
  EXPECT_TRUE(report.l01b.valid());
  EXPECT_EQ(report.l01b.throughputRun1ShaPrefix, 0x0801DFB5FF7B1BA0ull);
  EXPECT_EQ(report.l01b.throughputRun2ShaPrefix, 0xAE06D5A866CF0149ull);
  EXPECT_EQ(report.l01b.wallClockRun1ShaPrefix, 0xFD8BDC4CBFBB07AFull);
  EXPECT_EQ(report.l01b.wallClockRun2ShaPrefix, 0x1B97A9CA168F9493ull);
  EXPECT_TRUE(report.l01b.bothLiveDocumented);
  EXPECT_TRUE(report.l01b.assetRootAsciiDocumented);

  inputs.l01b.bothLiveDocumented = false;
  WorldGenerationH5ValLiveBridgeReport blocked;
  EXPECT_FALSE(composeWorldGenerationH5ValLiveBridgeNoAssets(inputs, blocked));
}

TEST(WorldGenerationH5ValLiveBridgeM25Test, ValLiveBridge_AdoptBlockedGpu) {
  auto m100 = makeComplementaryM100();
  auto inputs = makeReadyInputs(m100);
  WorldGenerationH5ValLiveBridgeReport report;
  ASSERT_TRUE(composeWorldGenerationH5ValLiveBridgeNoAssets(inputs, report));
  EXPECT_EQ(report.adoptionReport.tipPrefix, 0x09dbcfe3u);
  EXPECT_TRUE(report.adoptionReport.authoritativeGpuBlocked);
  EXPECT_TRUE(report.authoritativeGpuBlocked);
  EXPECT_TRUE(report.adoptionReport.decision.adopt);
  EXPECT_NE(report.optionalContentDigest, 0u);

  inputs.l01cAuthoritativeGpuBlocked = false;
  WorldGenerationH5ValLiveBridgeReport blocked;
  EXPECT_FALSE(composeWorldGenerationH5ValLiveBridgeNoAssets(inputs, blocked));
}

TEST(WorldGenerationH5ValLiveBridgeM25Test, ValLiveBridge_OutFlags) {
  auto m100 = makeComplementaryM100();
  auto inputs = makeReadyInputs(m100);
  WorldGenerationH5ValLiveBridgeReport report;
  ASSERT_TRUE(composeWorldGenerationH5ValLiveBridgeNoAssets(inputs, report));
  EXPECT_FALSE(report.tracyInNormalBuild);
  EXPECT_FALSE(report.writesWorldStorage);
  EXPECT_FALSE(report.streamingRealSoleProof);
  EXPECT_TRUE(report.readyForValLiveClaim);
  EXPECT_TRUE(worldGenerationH5ValLiveBridgeReady(report));
  EXPECT_TRUE(m100.residuals.tracyNormalBuildRefused);
}
