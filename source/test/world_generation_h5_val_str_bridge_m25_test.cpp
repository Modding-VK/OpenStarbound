#include "StarWorldGenerationH5ValStrBridgeNoAssets.hpp"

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
  inputs.m75.tipPrefix = 0x8d12292du;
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

WorldGenerationH5ValStrBridgeInputs makeReadyInputs(
    WorldGenerationH5M100NoAssetsPack const& m100) {
  WorldGenerationH5ValStrBridgeInputs inputs;
  inputs.tipPrefix = 0x8d12292du;
  inputs.complementaryM100 = &m100;
  inputs.desktopCite = {};
  inputs.configRecorded = true;
  return inputs;
}

}

TEST(WorldGenerationH5ValStrBridgeM25Test, ValStrBridge_NoAssetsAbEqual) {
  auto m100 = makeComplementaryM100();
  auto inputs = makeReadyInputs(m100);
  WorldGenerationH5ValStrBridgeReport report;
  ASSERT_TRUE(composeWorldGenerationH5ValStrBridgeNoAssets(inputs, report));
  EXPECT_TRUE(report.streamingAbEqual);
  EXPECT_NE(report.strDigestsFingerprint, 0u);
  EXPECT_EQ(report.optionalContentDigest, report.strDigestsFingerprint);
}

TEST(WorldGenerationH5ValStrBridgeM25Test, ValStrBridge_CampaignComplementary) {
  auto m100 = makeComplementaryM100();
  auto inputs = makeReadyInputs(m100);
  WorldGenerationH5ValStrBridgeReport report;
  ASSERT_TRUE(composeWorldGenerationH5ValStrBridgeNoAssets(inputs, report));
  EXPECT_TRUE(report.strPathPassed);
  EXPECT_TRUE(report.m100PackComplementary);
  EXPECT_TRUE(report.campaignComplementary);
  EXPECT_TRUE(m100.residuals.streamingRealSoleProofRefused);
  EXPECT_FALSE(report.streamingRealSoleProof);
}

TEST(WorldGenerationH5ValStrBridgeM25Test, ValStrBridge_AdoptBlockedGpu) {
  auto m100 = makeComplementaryM100();
  auto inputs = makeReadyInputs(m100);
  WorldGenerationH5ValStrBridgeReport report;
  ASSERT_TRUE(composeWorldGenerationH5ValStrBridgeNoAssets(inputs, report));
  EXPECT_EQ(report.adoptionReport.tipPrefix, 0x8d12292du);
  EXPECT_TRUE(report.adoptionReport.authoritativeGpuBlocked);
  EXPECT_TRUE(report.authoritativeGpuBlocked);
  EXPECT_TRUE(report.adoptionReport.decision.adopt);
  EXPECT_NE(report.optionalContentDigest, 0u);
}

TEST(WorldGenerationH5ValStrBridgeM25Test, ValStrBridge_DesktopCiteFields) {
  auto m100 = makeComplementaryM100();
  auto inputs = makeReadyInputs(m100);
  WorldGenerationH5ValStrBridgeReport report;
  ASSERT_TRUE(composeWorldGenerationH5ValStrBridgeNoAssets(inputs, report));
  EXPECT_TRUE(report.desktopCite.valid());
  EXPECT_EQ(report.desktopCite.strMaterialTipPrefix, 0x8d12292du);
  EXPECT_EQ(report.desktopCite.tipFinalRunId, 46205308556ull);
  EXPECT_EQ(report.desktopCite.strEDigestStable, 43582898741638705ull);
  EXPECT_EQ(report.desktopCite.strEfRun1ShaPrefix, 0x1AFC4A77122BF8A6ull);
  EXPECT_EQ(report.desktopCite.strEfRun2ShaPrefix, 0x4E0CECEF41A0BF72ull);
  EXPECT_TRUE(report.desktopCite.strEfPassDocumented);

  inputs.desktopCite.strEfPassDocumented = false;
  WorldGenerationH5ValStrBridgeReport blocked;
  EXPECT_FALSE(composeWorldGenerationH5ValStrBridgeNoAssets(inputs, blocked));
}

TEST(WorldGenerationH5ValStrBridgeM25Test, ValStrBridge_OutFlags) {
  auto m100 = makeComplementaryM100();
  auto inputs = makeReadyInputs(m100);
  WorldGenerationH5ValStrBridgeReport report;
  ASSERT_TRUE(composeWorldGenerationH5ValStrBridgeNoAssets(inputs, report));
  EXPECT_FALSE(report.streamingRealSoleProof);
  EXPECT_FALSE(report.writesWorldStorage);
  EXPECT_TRUE(worldGenerationH5ValStrBridgeReady(report));
  EXPECT_TRUE(report.readyForTwentyFivePctClaim);
}
