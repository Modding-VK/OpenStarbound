#include "StarWorldGenerationScaleEvidence.hpp"
#include "StarWorldGenerationDeliveryMetrics.hpp"
#include "StarWorldGenerationWorldThreadScale.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {
WorldGenerationShadowBatchObservation equalHalf(WorldGenerationShadowKernelFamily kernel) {
  WorldGenerationShadowBatchObservation o;
  o.kernel = kernel;
  o.verdict = WorldGenerationShadowCompareVerdict::Equal;
  o.compared = 8;
  o.cpuExecutionMs = 4;
  o.gpuExecutionMs = 1.5;
  o.transferMs = 0.3;
  o.fenceMs = 0.1;
  o.materializeMs = 0.1;
  return o;
}

void fillCpuOnlyCampaign(WorldGenerationScenarioCampaignRecorder& campaign) {
  WorldGenerationHardwareCapabilities caps{false};
  for (uint32_t i = 0; i < worldGenerationScenarioCount(); ++i) {
    auto scenario = static_cast<WorldGenerationValidationScenario>(i);
    auto entry = worldGenerationScenarioEntry(scenario);
    if (entry.requiresGpu) {
      campaign.record(scenario, WorldGenerationScenarioOutcome::SkippedMissingGpu, caps);
    } else if (entry.requiresAssets) {
      campaign.record(scenario, WorldGenerationScenarioOutcome::SkippedMissingAssets, caps);
    } else if (entry.requiresMultiplayer) {
      campaign.record(scenario, WorldGenerationScenarioOutcome::SkippedMissingMultiplayer, caps);
    } else {
      campaign.record(scenario, WorldGenerationScenarioOutcome::Passed, caps);
    }
  }
}
}

TEST(WorldGenerationScaleEvidenceTest, RejectsZeroGenerationEpoch) {
  WorldGenerationScaleMetricsRecorder scale;
  WorldGenerationScenarioCampaignRecorder campaign;
  fillCpuOnlyCampaign(campaign);
  WorldGenerationDeliveryMetricsRecorder delivery;
  auto equivalence = worldGenerationScaleEvidenceEquivalence(0, 1, 1);
  auto bundle = buildWorldGenerationScaleEvidenceFromRecorders(
      scale, campaign, delivery.snapshot(), true, equivalence);
  EXPECT_FALSE(bundle.readyForIntegratorReview);
}

TEST(WorldGenerationScaleEvidenceTest, ReadyWhenCpuCampaignAndGatesBlockGpuAdopt) {
  WorldGenerationScaleMetricsRecorder scale;
  WorldGenerationScenarioCampaignRecorder campaign;
  fillCpuOnlyCampaign(campaign);
  WorldGenerationDeliveryMetricsRecorder delivery;
  auto equivalence = worldGenerationScaleEvidenceEquivalence(1, 1, 1);
  auto bundle = buildWorldGenerationScaleEvidenceFromRecorders(
      scale, campaign, delivery.snapshot(), true, equivalence);
  EXPECT_TRUE(bundle.campaignCpuOnlyCovered);
  EXPECT_TRUE(bundle.gatesAuthoritativeGpuBlocked);
  EXPECT_FALSE(bundle.gatesAdopt);
  EXPECT_TRUE(bundle.readyForIntegratorReview);
  EXPECT_EQ(bundle.platformStatus, WorldGenerationCompatStatus::Supported);
  EXPECT_EQ(bundle.hardwareComputeStatus, WorldGenerationCompatStatus::Optional);
}

TEST(WorldGenerationScaleEvidenceTest, ShadowComparisonAlsoUnlocksReview) {
  WorldGenerationScaleMetricsRecorder scale;
  scale.claimCapabilities({true, true, true});
  EXPECT_TRUE(scale.recordShadowBatch(equalHalf(WorldGenerationShadowKernelFamily::DenseUint32HalfSignMask)));
  EXPECT_TRUE(scale.recordShadowBatch(equalHalf(WorldGenerationShadowKernelFamily::DenseUint32HalfIsZero)));
  EXPECT_TRUE(scale.recordShadowBatch(equalHalf(WorldGenerationShadowKernelFamily::DenseUint32HalfIsNonzero)));

  WorldGenerationScenarioCampaignRecorder campaign;
  EXPECT_TRUE(campaign.recordGpuScenariosFromScale(scale.snapshot()));

  WorldGenerationDeliveryMetricsRecorder delivery;
  ASSERT_TRUE(scale.fillDeliveryRecorder(delivery));
  auto equivalence = worldGenerationScaleEvidenceEquivalence(2, 1, 1);
  auto bundle = buildWorldGenerationScaleEvidenceFromRecorders(
      scale, campaign, delivery.snapshot(), true, equivalence);
  EXPECT_TRUE(bundle.shadowOutputComparison);
  EXPECT_TRUE(bundle.scaleMeasuredGain);
  EXPECT_FALSE(bundle.gatesAdopt);
  EXPECT_TRUE(bundle.readyForIntegratorReview);
}

TEST(WorldGenerationScaleEvidenceTest, CampaignFailureBlocksReview) {
  WorldGenerationScaleMetricsRecorder scale;
  WorldGenerationScenarioCampaignRecorder campaign;
  WorldGenerationHardwareCapabilities caps{false};
  EXPECT_TRUE(campaign.record(WorldGenerationValidationScenario::OpenSkyTerrain,
      WorldGenerationScenarioOutcome::Failed, caps));
  WorldGenerationDeliveryMetricsRecorder delivery;
  auto equivalence = worldGenerationScaleEvidenceEquivalence(1, 1, 1);
  auto bundle = buildWorldGenerationScaleEvidenceFromRecorders(
      scale, campaign, delivery.snapshot(), true, equivalence);
  EXPECT_TRUE(bundle.campaignHasFailures);
  EXPECT_FALSE(bundle.readyForIntegratorReview);
}

TEST(WorldGenerationScaleEvidenceTest, ProfileAdviceNeverSilentRename) {
  WorldGenerationScaleMetricsRecorder scale;
  WorldGenerationScenarioCampaignRecorder campaign;
  fillCpuOnlyCampaign(campaign);
  WorldGenerationDeliveryMetricsRecorder delivery;
  auto equivalence = worldGenerationScaleEvidenceEquivalence(1, 1, 1);
  auto bundle = buildWorldGenerationScaleEvidenceFromRecorders(
      scale, campaign, delivery.snapshot(), true, equivalence);

  auto legacy = recommendWorldGenerationProfileFromScaleEvidence(
      bundle, WorldGenerationPerformanceMode::Legacy);
  EXPECT_EQ(legacy.advice, WorldGenerationScaleProfileAdvice::KeepExisting);
  EXPECT_TRUE(legacy.requiresExplicitUserOptIn);
  EXPECT_FALSE(legacy.allowsGpuSelection);

  auto unknown = recommendWorldGenerationProfileFromScaleEvidence(
      bundle, WorldGenerationPerformanceMode::Unknown);
  EXPECT_EQ(unknown.advice, WorldGenerationScaleProfileAdvice::RejectUnknown);

  auto aggressive = recommendWorldGenerationProfileFromScaleEvidence(
      bundle, WorldGenerationPerformanceMode::Aggressive);
  EXPECT_EQ(aggressive.advice, WorldGenerationScaleProfileAdvice::PreferHighThroughput);
  EXPECT_EQ(aggressive.suggested, WorldGenerationExecutionProfile::HighThroughput);
  EXPECT_TRUE(aggressive.requiresExplicitUserOptIn);
}

TEST(WorldGenerationScaleEvidenceTest, FingerprintStableAndSensitive) {
  WorldGenerationScaleMetricsRecorder scale;
  WorldGenerationScenarioCampaignRecorder campaign;
  fillCpuOnlyCampaign(campaign);
  WorldGenerationDeliveryMetricsRecorder delivery;
  auto equivalence = worldGenerationScaleEvidenceEquivalence(1, 1, 1);
  auto bundle = buildWorldGenerationScaleEvidenceFromRecorders(
      scale, campaign, delivery.snapshot(), true, equivalence);
  auto again = buildWorldGenerationScaleEvidenceFromRecorders(
      scale, campaign, delivery.snapshot(), true, equivalence);
  EXPECT_EQ(fingerprintWorldGenerationScaleEvidence(bundle),
      fingerprintWorldGenerationScaleEvidence(again));

  auto otherEpoch = worldGenerationScaleEvidenceEquivalence(2, 1, 1);
  auto changed = buildWorldGenerationScaleEvidenceFromRecorders(
      scale, campaign, delivery.snapshot(), true, otherEpoch);
  EXPECT_NE(fingerprintWorldGenerationScaleEvidence(bundle),
      fingerprintWorldGenerationScaleEvidence(changed));

  auto manifest = manifestWorldGenerationScaleEvidence(bundle);
  EXPECT_EQ(manifest.fingerprint, fingerprintWorldGenerationScaleEvidence(bundle));
  EXPECT_TRUE(manifest.readyForIntegratorReview);
  EXPECT_EQ(manifest.generationEpoch, 1u);
}

TEST(WorldGenerationScaleEvidenceTest, TipPrefixParsesEightHexDigits) {
  EXPECT_EQ(worldGenerationTipPrefixFromHex8("da430a98"), 0xda430a98u);
  EXPECT_EQ(worldGenerationTipPrefixFromHex8("DA430A98"), 0xda430a98u);
  EXPECT_EQ(worldGenerationTipPrefixFromHex8("short"), 0u);
  EXPECT_EQ(worldGenerationTipPrefixFromHex8(nullptr), 0u);
}

TEST(WorldGenerationScaleEvidenceTest, DesktopAttestationGatesReviewWhenRecorded) {
  WorldGenerationScaleMetricsRecorder scale;
  WorldGenerationScenarioCampaignRecorder campaign;
  fillCpuOnlyCampaign(campaign);
  WorldGenerationDeliveryMetricsRecorder delivery;
  auto equivalence = worldGenerationScaleEvidenceEquivalence(1, 1, 1);
  auto bundle = buildWorldGenerationScaleEvidenceFromRecorders(
      scale, campaign, delivery.snapshot(), true, equivalence);
  EXPECT_TRUE(bundle.readyForIntegratorReview);
  EXPECT_FALSE(bundle.desktopAttested);

  uint32_t tip = worldGenerationTipPrefixFromHex8("da430a98");
  WorldGenerationDesktopProbeAttestation bad;
  bad.recorded = true;
  bad.tipPrefix = tip;
  bad.testsPassed = 45;
  bad.testsExpected = 46;
  EXPECT_FALSE(applyWorldGenerationDesktopAttestation(bundle, bad, tip));
  EXPECT_FALSE(bundle.readyForIntegratorReview);

  bundle = buildWorldGenerationScaleEvidenceFromRecorders(
      scale, campaign, delivery.snapshot(), true, equivalence);
  WorldGenerationDesktopProbeAttestation ok;
  ok.recorded = true;
  ok.tipPrefix = tip;
  ok.testsPassed = 46;
  ok.testsExpected = 46;
  ok.whatIfBootstrapOk = true;
  EXPECT_TRUE(applyWorldGenerationDesktopAttestation(bundle, ok, tip));
  EXPECT_TRUE(bundle.desktopAttested);
  EXPECT_TRUE(bundle.readyForIntegratorReview);
}

TEST(WorldGenerationScaleEvidenceTest, MeasuredGainPrefersDynamicBias) {
  WorldGenerationScaleMetricsRecorder scale;
  scale.claimCapabilities({true, true, true});
  EXPECT_TRUE(scale.recordShadowBatch(equalHalf(WorldGenerationShadowKernelFamily::DenseUint32HalfSignMask)));
  EXPECT_TRUE(scale.recordShadowBatch(equalHalf(WorldGenerationShadowKernelFamily::DenseUint32HalfIsZero)));
  EXPECT_TRUE(scale.recordShadowBatch(equalHalf(WorldGenerationShadowKernelFamily::DenseUint32HalfIsNonzero)));
  WorldGenerationScenarioCampaignRecorder campaign;
  EXPECT_TRUE(campaign.recordGpuScenariosFromScale(scale.snapshot()));
  WorldGenerationDeliveryMetricsRecorder delivery;
  ASSERT_TRUE(scale.fillDeliveryRecorder(delivery));
  auto equivalence = worldGenerationScaleEvidenceEquivalence(2, 1, 1);
  auto bundle = buildWorldGenerationScaleEvidenceFromRecorders(
      scale, campaign, delivery.snapshot(), true, equivalence);

  auto rec = recommendWorldGenerationProfileFromScaleEvidence(
      bundle, WorldGenerationPerformanceMode::Adaptive);
  EXPECT_EQ(rec.advice, WorldGenerationScaleProfileAdvice::PreferDynamicBias);
  EXPECT_EQ(rec.suggested, WorldGenerationExecutionProfile::DynamicBias);
  EXPECT_TRUE(rec.allowsGpuSelection);
  EXPECT_TRUE(rec.requiresExplicitUserOptIn);
}

TEST(WorldGenerationScaleEvidenceTest, WorldThreadCalibratedGainBundleWithoutDenseUint32) {
  // GPU-05 50% path: live WT pump + attested Desktop sample → evidence pack.
  WorldGenerationWorldThreadScaleRecorder worldThread;
  WorldGenerationWorldThreadPumpObservation live;
  live.runtimeActive = true;
  live.rehearsal = false;
  live.lastPumpCompletions = 1;
  auto sample = worldGenerationDesktopGainPipelineSampleNvidia509aaed0();
  ASSERT_TRUE(attachCalibratedGainSample(live, sample));
  EXPECT_TRUE(worldThread.recordPump(live));
  EXPECT_TRUE(worldThread.snapshot().measuredGainFromLivePump);

  WorldGenerationScenarioCampaignRecorder campaign;
  fillCpuOnlyCampaign(campaign);
  WorldGenerationDeliveryMetricsRecorder delivery;
  WorldGenerationResourceMetric resources;
  resources.usefulCpuMs = sample.cpuCost.executionMs;
  resources.gpuWaitMs = 0;
  resources.transferBytes = sample.inputElements * sizeof(uint32_t);
  resources.transferMs = 0;
  resources.transferTimingCalibrated = true;
  resources.coverageComplete = true;
  delivery.recordResources(resources);

  auto equivalence = worldGenerationScaleEvidenceEquivalence(3, 1, 1);
  auto bundle = buildWorldGenerationScaleEvidenceFromWorldThread(
      worldThread, sample, campaign, delivery.snapshot(), true, equivalence);

  EXPECT_TRUE(bundle.worldThreadSignalsReady);
  EXPECT_TRUE(bundle.worldThreadCalibratedGain);
  EXPECT_EQ(bundle.calibratedGainTipPrefix, 0x509aaed0u);
  EXPECT_TRUE(bundle.scaleMeasuredGain);
  EXPECT_TRUE(bundle.shadowOutputComparison);
  EXPECT_TRUE(bundle.gatesAuthoritativeGpuBlocked);
  EXPECT_FALSE(bundle.gatesAdopt);
  EXPECT_TRUE(bundle.readyForIntegratorReview);

  auto rec = recommendWorldGenerationProfileFromScaleEvidence(
      bundle, WorldGenerationPerformanceMode::Adaptive);
  EXPECT_EQ(rec.advice, WorldGenerationScaleProfileAdvice::PreferDynamicBias);
  EXPECT_TRUE(rec.allowsGpuSelection);

  auto fp = fingerprintWorldGenerationScaleEvidence(bundle);
  EXPECT_NE(fp, 0u);
  auto manifest = manifestWorldGenerationScaleEvidence(bundle);
  EXPECT_EQ(manifest.fingerprint, fp);
}
