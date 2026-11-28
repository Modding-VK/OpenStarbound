#include "StarWorldGenerationAdoptionGates.hpp"
#include "StarWorldGenerationDeliveryMetrics.hpp"
#include "StarWorldGenerationEquivalenceVersion.hpp"
#include "StarWorldGenerationPlatformMatrix.hpp"
#include "StarWorldGenerationScaleEvidence.hpp"
#include "StarWorldGenerationScenarioCampaign.hpp"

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

}

TEST(WorldGenerationH5M50ContractsTest, Val03_NoAssetsPipelineCoverage) {
  WorldGenerationDeliveryMetricsRecorder recorder;
  auto fixture = makeCompletePipelineFixture();
  ASSERT_TRUE(recordNoAssetsDeliveryPipeline(recorder, fixture));
  auto coverage = summarizeWorldGenerationDeliveryCoverage(recorder.snapshot(), false);
  EXPECT_TRUE(coverage.allMilestonesRecorded);
  EXPECT_TRUE(coverage.windowComplete);
  EXPECT_FALSE(coverage.truncatedOrLostEvents);
  EXPECT_DOUBLE_EQ(coverage.inclusivePreparationMs, 15.0);
  EXPECT_DOUBLE_EQ(coverage.exclusivePublicationMs, 1.5);
  EXPECT_TRUE(coverage.observedCostReady);

  fixture.truncatedOrLostEvents = true;
  WorldGenerationDeliveryMetricsRecorder bad;
  EXPECT_FALSE(recordNoAssetsDeliveryPipeline(bad, fixture));
}

TEST(WorldGenerationH5M50ContractsTest, Val04_NoAssetsFixtureMatrix) {
  WorldGenerationScenarioCampaignRecorder campaign;
  WorldGenerationHardwareCapabilities caps{false};
  ASSERT_TRUE(recordNoAssetsFixtureCampaign(campaign, caps));
  auto snap = campaign.snapshot();
  EXPECT_TRUE(noAssetsFixtureMatrixCovered(snap));
  EXPECT_EQ(snap.failedCount(), 0u);
  EXPECT_TRUE(worldGenerationScenarioRunnableNoAssets(
      WorldGenerationValidationScenario::OpenSkyTerrain));
  EXPECT_FALSE(worldGenerationScenarioRunnableNoAssets(
      WorldGenerationValidationScenario::TmxColdAndWarm));
  EXPECT_TRUE(snap.passed(WorldGenerationValidationScenario::OpenSkyTerrain));
  EXPECT_FALSE(snap.passed(WorldGenerationValidationScenario::MemoryPressureGpuKinds));
}

TEST(WorldGenerationH5M50ContractsTest, Mod02_NoAssetsDomainDigests) {
  WorldGenerationEquivalenceVersion ver{3, 1, 1};
  WorldGenerationEquivalenceDomainDigest left;
  WorldGenerationEquivalenceDomainDigest right;
  left.present.include(WorldGenerationEquivalenceDomain::Tiles);
  left.present.include(WorldGenerationEquivalenceDomain::Identities);
  right.present = left.present;
  left.digests[static_cast<uint32_t>(WorldGenerationEquivalenceDomain::Tiles)] = 0x11;
  right.digests[static_cast<uint32_t>(WorldGenerationEquivalenceDomain::Tiles)] = 0x11;
  left.digests[static_cast<uint32_t>(WorldGenerationEquivalenceDomain::Identities)] = 0x22;
  right.digests[static_cast<uint32_t>(WorldGenerationEquivalenceDomain::Identities)] = 0x22;
  WorldGenerationEquivalenceFieldMask none;
  auto equal = compareWorldGenerationEquivalenceDigests(ver, ver, left, right, none);
  EXPECT_TRUE(equal.equivalent);

  right.digests[static_cast<uint32_t>(WorldGenerationEquivalenceDomain::Tiles)] = 0x99;
  auto silent = compareWorldGenerationEquivalenceDigests(ver, ver, left, right, none);
  EXPECT_FALSE(silent.equivalent);

  WorldGenerationEquivalenceFieldMask allowIdent;
  allowIdent.include(WorldGenerationEquivalenceDomain::Identities);
  right.digests[static_cast<uint32_t>(WorldGenerationEquivalenceDomain::Tiles)] = 0x11;
  right.digests[static_cast<uint32_t>(WorldGenerationEquivalenceDomain::Identities)] = 0x33;
  auto normalized = compareWorldGenerationEquivalenceDigests(ver, ver, left, right, allowIdent);
  EXPECT_TRUE(normalized.equivalent);
  EXPECT_TRUE(normalized.normalizationDeclared);

  EXPECT_TRUE(worldGenerationRequiresGenerationEpochBump(true, false));
}

TEST(WorldGenerationH5M50ContractsTest, Val05_NoAssetsGateReport) {
  WorldGenerationDeliveryMetricsRecorder delivery;
  ASSERT_TRUE(recordNoAssetsDeliveryPipeline(delivery, makeCompletePipelineFixture()));
  auto coverage = summarizeWorldGenerationDeliveryCoverage(delivery.snapshot(), false);

  WorldGenerationScenarioCampaignRecorder campaign;
  ASSERT_TRUE(recordNoAssetsFixtureCampaign(campaign, WorldGenerationHardwareCapabilities{false}));

  WorldGenerationEquivalenceVersion ver{3, 1, 1};
  WorldGenerationEquivalenceDomainDigest left;
  WorldGenerationEquivalenceDomainDigest right;
  left.present.include(WorldGenerationEquivalenceDomain::Tiles);
  right.present = left.present;
  left.digests[0] = right.digests[0] = 7;
  WorldGenerationEquivalenceFieldMask none;
  auto equiv = compareWorldGenerationEquivalenceDigests(ver, ver, left, right, none);

  auto partial = worldGenerationAdoptionFromNoAssetsH5M50(
      coverage, campaign.snapshot(), equiv, false);
  EXPECT_FALSE(evaluateWorldGenerationAdoption(partial).adopt);

  auto evidence = worldGenerationAdoptionFromNoAssetsH5M50(
      coverage, campaign.snapshot(), equiv, true);
  EXPECT_FALSE(evidence.gpuBackendAuthoritative);
  auto decision = evaluateWorldGenerationAdoption(evidence);
  EXPECT_TRUE(decision.coverageComplete);
  EXPECT_TRUE(decision.adopt);

  auto report = buildWorldGenerationAdoptionReport(
      evidence, campaign.snapshot().passedCount(), campaign.snapshot().failedCount(),
      0xabcull, 0xf149d4c0u, true);
  EXPECT_TRUE(report.decision.adopt);
  EXPECT_TRUE(report.authoritativeGpuBlocked);
  EXPECT_EQ(report.tipPrefix, 0xf149d4c0u);
}

TEST(WorldGenerationH5M50ContractsTest, Mod03_OptInRehearsalNoPersist) {
  WorldGenerationScaleEvidenceBundle bundle;
  bundle.readyForIntegratorReview = true;
  bundle.scaleMeasuredGain = true;
  bundle.shadowOutputComparison = true;
  bundle.gatesAuthoritativeGpuBlocked = true;
  bundle.campaignHasFailures = false;

  WorldGenerationProfileRehearsalRequest noOptIn;
  auto denied = rehearseWorldGenerationProfileFromScaleEvidence(
      bundle, WorldGenerationPerformanceMode::Adaptive, noOptIn);
  EXPECT_FALSE(denied.applied);
  EXPECT_FALSE(denied.renamedExistingMode);
  EXPECT_FALSE(denied.persistedConfigMutated);

  WorldGenerationProfileRehearsalRequest regional;
  regional.explicitOptIn = true;
  regional.requestRegionalOwners = true;
  regional.checkpointBoundaryReady = false;
  auto blocked = rehearseWorldGenerationProfileFromScaleEvidence(
      bundle, WorldGenerationPerformanceMode::Adaptive, regional);
  EXPECT_FALSE(blocked.applied);
  EXPECT_EQ(blocked.fallback, WorldGenerationFallbackKind::CheckpointReloadRequired);
  EXPECT_FALSE(blocked.persistedConfigMutated);

  WorldGenerationProfileRehearsalRequest ok;
  ok.explicitOptIn = true;
  auto applied = rehearseWorldGenerationProfileFromScaleEvidence(
      bundle, WorldGenerationPerformanceMode::Adaptive, ok);
  EXPECT_TRUE(applied.applied);
  EXPECT_FALSE(applied.renamedExistingMode);
  EXPECT_FALSE(applied.persistedConfigMutated);
  EXPECT_TRUE(applied.recommendation.requiresExplicitUserOptIn);
}

TEST(WorldGenerationH5M50ContractsTest, Mod04_CloudSafeMatrixNoClang) {
  auto coverage = summarizeWorldGenerationPlatformMatrixCoverage();
  EXPECT_TRUE(coverage.linuxClangDeferred);
  EXPECT_TRUE(coverage.hardwareComputeOptionalWithCpuFallback);
  EXPECT_TRUE(coverage.normalBuildDistinctFromDiagnostic);
  EXPECT_TRUE(coverage.cloudSafeComplete);
  EXPECT_EQ(worldGenerationSupportedPlatformCount(), 4u);

  auto normal = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Normal);
  auto diagnostic = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Diagnostic);
  EXPECT_FALSE(normal.tracyAllowed);
  EXPECT_TRUE(diagnostic.tracyAllowed);
}
