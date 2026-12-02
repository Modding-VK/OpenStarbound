#include "StarWorldGenerationH5M75NoAssets.hpp"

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

WorldGenerationH5M75NoAssetsInputs makeReadyInputs() {
  WorldGenerationH5M75NoAssetsInputs inputs;
  inputs.delivery = makeCompletePipelineFixture();
  inputs.capabilities = {};
  inputs.leftDigests.present.include(WorldGenerationEquivalenceDomain::Tiles);
  inputs.rightDigests.present = inputs.leftDigests.present;
  inputs.leftDigests.digests[0] = inputs.rightDigests.digests[0] = 0x42;
  inputs.rehearsal.explicitOptIn = true;
  inputs.tipPrefix = 0x77f97c80u;
  inputs.reportDocumented = true;
  inputs.injectDeliveryTruncationThenRecover = true;
  inputs.injectCampaignFailureThenRecover = true;
  return inputs;
}

}

TEST(WorldGenerationH5M75ContractsTest, Val03_DeliveryRecoveryIntegrated) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5M75NoAssetsPack pack;
  ASSERT_TRUE(composeWorldGenerationH5M75NoAssetsPack(inputs, pack));
  EXPECT_TRUE(pack.deliveryRecovered);
  EXPECT_TRUE(pack.delivery.windowComplete);
  EXPECT_TRUE(pack.delivery.observedCostReady);
  EXPECT_FALSE(pack.tracyInNormalBuild);
}

TEST(WorldGenerationH5M75ContractsTest, Val04_CampaignRecoveryIntegrated) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5M75NoAssetsPack pack;
  ASSERT_TRUE(composeWorldGenerationH5M75NoAssetsPack(inputs, pack));
  EXPECT_TRUE(pack.campaignRecovered);
  EXPECT_TRUE(noAssetsFixtureMatrixCovered(pack.campaign));
  EXPECT_EQ(pack.campaign.failedCount(), 0u);
}

TEST(WorldGenerationH5M75ContractsTest, Val05_IntegratedGateReport) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5M75NoAssetsPack pack;
  ASSERT_TRUE(composeWorldGenerationH5M75NoAssetsPack(inputs, pack));
  EXPECT_TRUE(pack.adoptionReport.decision.adopt);
  EXPECT_TRUE(pack.adoptionReport.authoritativeGpuBlocked);
  EXPECT_FALSE(pack.adoption.gpuBackendAuthoritative);
  EXPECT_FALSE(pack.writesWorldStorage);
  EXPECT_EQ(pack.adoptionReport.tipPrefix, 0x77f97c80u);
}

TEST(WorldGenerationH5M75ContractsTest, Mod02_PackEquivalenceAndNormalize) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5M75NoAssetsPack left;
  WorldGenerationH5M75NoAssetsPack right;
  ASSERT_TRUE(composeWorldGenerationH5M75NoAssetsPack(inputs, left));
  ASSERT_TRUE(composeWorldGenerationH5M75NoAssetsPack(inputs, right));
  EXPECT_TRUE(compareWorldGenerationH5M75PackFingerprints(left, right));
  EXPECT_TRUE(left.equivalenceComplete);

  inputs.rightDigests.digests[0] = 0x99;
  WorldGenerationH5M75NoAssetsPack diverged;
  EXPECT_FALSE(composeWorldGenerationH5M75NoAssetsPack(inputs, diverged));
}

TEST(WorldGenerationH5M75ContractsTest, Mod03_PackRehearsalRecovery) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5M75NoAssetsPack pack;
  ASSERT_TRUE(composeWorldGenerationH5M75NoAssetsPack(inputs, pack));
  EXPECT_TRUE(pack.rehearsal.applied);
  EXPECT_FALSE(pack.rehearsal.persistedConfigMutated);
  EXPECT_FALSE(pack.rehearsal.renamedExistingMode);

  WorldGenerationProfileRehearsalRequest regional;
  regional.explicitOptIn = true;
  regional.requestRegionalOwners = true;
  regional.checkpointBoundaryReady = false;
  auto blocked = rehearseWorldGenerationProfileFromH5M75Pack(
      pack, WorldGenerationPerformanceMode::Adaptive, regional);
  EXPECT_FALSE(blocked.applied);
  EXPECT_EQ(blocked.fallback, WorldGenerationFallbackKind::CheckpointReloadRequired);
  EXPECT_FALSE(blocked.persistedConfigMutated);
}

TEST(WorldGenerationH5M75ContractsTest, Mod04_PackBuildPolicy) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5M75NoAssetsPack pack;
  ASSERT_TRUE(composeWorldGenerationH5M75NoAssetsPack(inputs, pack));
  EXPECT_TRUE(worldGenerationH5M75BuildPolicyOk(pack));
  EXPECT_TRUE(pack.platforms.linuxClangDeferred);
  EXPECT_TRUE(worldGenerationH5M75NoAssetsReady(pack));
}
