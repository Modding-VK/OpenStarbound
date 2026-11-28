#include "StarWorldGenerationH5M100NoAssets.hpp"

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

WorldGenerationH5M100NoAssetsInputs makeReadyInputs() {
  WorldGenerationH5M100NoAssetsInputs inputs;
  inputs.m75.delivery = makeCompletePipelineFixture();
  inputs.m75.capabilities = {};
  inputs.m75.leftDigests.present.include(WorldGenerationEquivalenceDomain::Tiles);
  inputs.m75.rightDigests.present = inputs.m75.leftDigests.present;
  inputs.m75.leftDigests.digests[0] = inputs.m75.rightDigests.digests[0] = 0x42;
  inputs.m75.rehearsal.explicitOptIn = true;
  inputs.m75.tipPrefix = 0x39f6112du;
  inputs.m75.reportDocumented = true;
  inputs.m75.injectDeliveryTruncationThenRecover = true;
  inputs.m75.injectCampaignFailureThenRecover = true;
  inputs.independentReviewRecorded = true;
  inputs.adoptionDecisionDocumented = true;
  inputs.revalidateM75Pack = true;
  return inputs;
}

}

TEST(WorldGenerationH5M100ContractsTest, Val03_DeliveryAdoptedWithTracyRefused) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5M100NoAssetsPack pack;
  ASSERT_TRUE(composeWorldGenerationH5M100NoAssetsPack(inputs, pack));
  EXPECT_TRUE(worldGenerationH5M100Val03DeliveryAdopted(pack));
  EXPECT_FALSE(pack.tracyInNormalBuild);
  EXPECT_TRUE(pack.residuals.liveWorldThreadGateRefused);
}

TEST(WorldGenerationH5M100ContractsTest, Val04_CampaignAdoptedWithoutStreamingSole) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5M100NoAssetsPack pack;
  ASSERT_TRUE(composeWorldGenerationH5M100NoAssetsPack(inputs, pack));
  EXPECT_TRUE(worldGenerationH5M100Val04CampaignAdopted(pack));
  EXPECT_TRUE(pack.residuals.streamingRealSoleProofRefused);
}

TEST(WorldGenerationH5M100ContractsTest, Val05_AdoptionWithIndependentReview) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5M100NoAssetsPack pack;
  ASSERT_TRUE(composeWorldGenerationH5M100NoAssetsPack(inputs, pack));
  EXPECT_TRUE(worldGenerationH5M100Val05GatesAdopted(pack));
  EXPECT_TRUE(pack.independentReviewRecorded);
  EXPECT_TRUE(pack.adoptionDecisionDocumented);
  EXPECT_TRUE(pack.adoptionReport.authoritativeGpuBlocked);
  EXPECT_EQ(pack.tipPrefix, 0x39f6112du);

  inputs.independentReviewRecorded = false;
  WorldGenerationH5M100NoAssetsPack blocked;
  EXPECT_FALSE(composeWorldGenerationH5M100NoAssetsPack(inputs, blocked));
}

TEST(WorldGenerationH5M100ContractsTest, Mod02_EquivalenceWithWorldMpRefused) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5M100NoAssetsPack pack;
  ASSERT_TRUE(composeWorldGenerationH5M100NoAssetsPack(inputs, pack));
  EXPECT_TRUE(worldGenerationH5M100Mod02EquivalenceAdopted(pack));
  EXPECT_TRUE(pack.residuals.worldMpComparatorRefused);
  EXPECT_TRUE(pack.m75.equivalenceComplete);
}

TEST(WorldGenerationH5M100ContractsTest, Mod03_ProfilesWithPersistRefused) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5M100NoAssetsPack pack;
  ASSERT_TRUE(composeWorldGenerationH5M100NoAssetsPack(inputs, pack));
  EXPECT_TRUE(worldGenerationH5M100Mod03ProfilesAdopted(pack));
  EXPECT_FALSE(pack.m75.rehearsal.persistedConfigMutated);
  EXPECT_TRUE(pack.residuals.regionalPersistRefused);
}

TEST(WorldGenerationH5M100ContractsTest, Mod04_PlatformsWithClangDeferred) {
  auto inputs = makeReadyInputs();
  WorldGenerationH5M100NoAssetsPack pack;
  ASSERT_TRUE(composeWorldGenerationH5M100NoAssetsPack(inputs, pack));
  EXPECT_TRUE(worldGenerationH5M100Mod04PlatformsAdopted(pack));
  EXPECT_TRUE(pack.m75.platforms.linuxClangDeferred);
  EXPECT_TRUE(worldGenerationH5M100NoAssetsReady(pack));
}
