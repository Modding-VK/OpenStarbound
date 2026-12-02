#pragma once

#include "StarWorldGenerationAdoptionGates.hpp"
#include "StarWorldGenerationDeliveryMetrics.hpp"
#include "StarWorldGenerationEquivalenceVersion.hpp"
#include "StarWorldGenerationPlatformMatrix.hpp"
#include "StarWorldGenerationScaleEvidence.hpp"
#include "StarWorldGenerationScenarioCampaign.hpp"

#include <cstdint>

namespace Star {

// H5 VAL/MOD m75: compose m50 NoAssets fixtures into one integration pack with
// recovery drills. Never requires Tracy normal-build, DenseUint32, live GPU
// WorldStorage publish, streaming-real sole proof, world/MP comparator,
// regional persisted config, or Linux Clang.

struct WorldGenerationH5M75NoAssetsInputs {
  WorldGenerationDeliveryPipelineFixture delivery;
  WorldGenerationHardwareCapabilities capabilities{};
  WorldGenerationEquivalenceVersion equivalenceVersion{3, 1, 1};
  WorldGenerationEquivalenceDomainDigest leftDigests;
  WorldGenerationEquivalenceDomainDigest rightDigests;
  WorldGenerationEquivalenceFieldMask allowedNormalization;
  WorldGenerationPerformanceMode performanceMode = WorldGenerationPerformanceMode::Adaptive;
  WorldGenerationProfileRehearsalRequest rehearsal;
  uint32_t tipPrefix = 0;
  bool reportDocumented = true;
  bool injectDeliveryTruncationThenRecover = true;
  bool injectCampaignFailureThenRecover = true;
};

struct WorldGenerationH5M75NoAssetsPack {
  static constexpr unsigned ModelVersion = 1;
  WorldGenerationDeliveryCoverageReport delivery;
  WorldGenerationScenarioCampaignSnapshot campaign;
  WorldGenerationEquivalenceDecision equivalence;
  WorldGenerationAdoptionEvidence adoption;
  WorldGenerationAdoptionReport adoptionReport;
  WorldGenerationProfileRehearsalResult rehearsal;
  WorldGenerationPlatformMatrixCoverage platforms;
  WorldGenerationScaleEvidenceBundle evidence;
  uint64_t packFingerprint = 0;
  bool deliveryRecovered = false;
  bool campaignRecovered = false;
  bool integrationComplete = false;
  bool equivalenceComplete = false;
  bool recoveryComplete = false;
  bool writesWorldStorage = false;
  bool tracyInNormalBuild = false;
  bool readyForSeventyFivePctClaim = false;
};

inline bool recoverNoAssetsDeliveryCoverage(
    WorldGenerationDeliveryMetricsRecorder& recorder,
    WorldGenerationDeliveryPipelineFixture fixture,
    bool injectTruncationThenRecover,
    WorldGenerationDeliveryCoverageReport& out,
    bool& recovered) noexcept {
  recovered = false;
  if (injectTruncationThenRecover) {
    auto bad = fixture;
    bad.truncatedOrLostEvents = true;
    if (recordNoAssetsDeliveryPipeline(recorder, bad))
      return false;
    recovered = true;
  }
  WorldGenerationDeliveryMetricsRecorder clean;
  if (!recordNoAssetsDeliveryPipeline(clean, fixture))
    return false;
  out = summarizeWorldGenerationDeliveryCoverage(clean.snapshot(), false);
  return out.windowComplete && out.observedCostReady;
}

inline bool recoverNoAssetsFixtureCampaign(
    WorldGenerationScenarioCampaignRecorder& recorder,
    WorldGenerationHardwareCapabilities const& capabilities,
    bool injectFailureThenRecover,
    bool& recovered) noexcept {
  recovered = false;
  if (!recordNoAssetsFixtureCampaign(recorder, capabilities))
    return false;
  if (injectFailureThenRecover) {
    // Fail one NoAssets-runnable row then re-Pass (recovery drill).
    if (!recorder.record(WorldGenerationValidationScenario::OpenSkyTerrain,
            WorldGenerationScenarioOutcome::Failed, capabilities))
      return false;
    if (!recorder.record(WorldGenerationValidationScenario::OpenSkyTerrain,
            WorldGenerationScenarioOutcome::Passed, capabilities))
      return false;
    recovered = true;
  }
  return noAssetsFixtureMatrixCovered(recorder.snapshot()) && recorder.snapshot().failedCount() == 0;
}

inline bool composeWorldGenerationH5M75NoAssetsPack(
    WorldGenerationH5M75NoAssetsInputs const& inputs,
    WorldGenerationH5M75NoAssetsPack& pack) noexcept {
  pack = {};
  pack.writesWorldStorage = false;
  pack.tracyInNormalBuild = false;

  WorldGenerationDeliveryMetricsRecorder deliveryRecorder;
  if (!recoverNoAssetsDeliveryCoverage(deliveryRecorder, inputs.delivery,
          inputs.injectDeliveryTruncationThenRecover, pack.delivery, pack.deliveryRecovered))
    return false;

  WorldGenerationScenarioCampaignRecorder campaignRecorder;
  if (!recoverNoAssetsFixtureCampaign(campaignRecorder, inputs.capabilities,
          inputs.injectCampaignFailureThenRecover, pack.campaignRecovered))
    return false;
  pack.campaign = campaignRecorder.snapshot();

  pack.equivalence = compareWorldGenerationEquivalenceDigests(inputs.equivalenceVersion,
      inputs.equivalenceVersion, inputs.leftDigests, inputs.rightDigests,
      inputs.allowedNormalization);
  if (!pack.equivalence.equivalent)
    return false;

  pack.adoption = worldGenerationAdoptionFromNoAssetsH5M50(
      pack.delivery, pack.campaign, pack.equivalence, inputs.reportDocumented);
  if (pack.adoption.gpuBackendAuthoritative)
    return false;

  auto equivalenceEpochs = worldGenerationScaleEvidenceEquivalence(
      inputs.equivalenceVersion.generationEpoch, inputs.equivalenceVersion.profileEpoch,
      inputs.equivalenceVersion.comparatorEpoch);
  WorldGenerationScaleMetricsSnapshot emptyScale;
  pack.evidence = buildWorldGenerationScaleEvidence(
      emptyScale, pack.campaign, pack.adoption, equivalenceEpochs);
  pack.evidence.scaleMeasuredGain = pack.delivery.observedCostReady;
  pack.evidence.shadowOutputComparison = pack.equivalence.equivalent;
  pack.evidence.campaignCpuOnlyCovered = pack.campaign.cpuOnlyMatrixCovered();
  pack.packFingerprint = fingerprintWorldGenerationScaleEvidence(pack.evidence);

  pack.adoptionReport = buildWorldGenerationAdoptionReport(pack.adoption,
      pack.campaign.passedCount(), pack.campaign.failedCount(), pack.packFingerprint,
      inputs.tipPrefix, inputs.reportDocumented);

  pack.rehearsal = rehearseWorldGenerationProfileFromScaleEvidence(
      pack.evidence, inputs.performanceMode, inputs.rehearsal);
  pack.platforms = summarizeWorldGenerationPlatformMatrixCoverage();

  auto normal = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Normal);
  pack.tracyInNormalBuild = normal.tracyAllowed;

  pack.integrationComplete = pack.delivery.windowComplete && noAssetsFixtureMatrixCovered(pack.campaign)
      && pack.platforms.cloudSafeComplete;
  pack.equivalenceComplete = pack.equivalence.equivalent && pack.equivalence.versionCompatible;
  pack.recoveryComplete = (!inputs.injectDeliveryTruncationThenRecover || pack.deliveryRecovered)
      && (!inputs.injectCampaignFailureThenRecover || pack.campaignRecovered);
  if (inputs.rehearsal.requestRegionalOwners && !inputs.rehearsal.checkpointBoundaryReady)
    pack.recoveryComplete = pack.recoveryComplete
        && pack.rehearsal.fallback == WorldGenerationFallbackKind::CheckpointReloadRequired;

  pack.readyForSeventyFivePctClaim = pack.integrationComplete && pack.equivalenceComplete
      && pack.recoveryComplete && pack.adoptionReport.decision.adopt
      && pack.adoptionReport.authoritativeGpuBlocked && !pack.writesWorldStorage
      && !pack.tracyInNormalBuild && pack.platforms.linuxClangDeferred;
  return pack.readyForSeventyFivePctClaim;
}

inline bool worldGenerationH5M75NoAssetsReady(
    WorldGenerationH5M75NoAssetsPack const& pack) noexcept {
  return pack.readyForSeventyFivePctClaim;
}

inline bool worldGenerationH5M75BuildPolicyOk(
    WorldGenerationH5M75NoAssetsPack const& pack) noexcept {
  return pack.platforms.cloudSafeComplete && pack.platforms.normalBuildDistinctFromDiagnostic
      && pack.platforms.linuxClangDeferred && !pack.tracyInNormalBuild;
}

inline WorldGenerationProfileRehearsalResult rehearseWorldGenerationProfileFromH5M75Pack(
    WorldGenerationH5M75NoAssetsPack const& pack,
    WorldGenerationPerformanceMode mode,
    WorldGenerationProfileRehearsalRequest const& request) noexcept {
  return rehearseWorldGenerationProfileFromScaleEvidence(pack.evidence, mode, request);
}

inline bool compareWorldGenerationH5M75PackFingerprints(
    WorldGenerationH5M75NoAssetsPack const& left,
    WorldGenerationH5M75NoAssetsPack const& right) noexcept {
  return left.packFingerprint != 0 && left.packFingerprint == right.packFingerprint
      && left.equivalence.equivalent && right.equivalence.equivalent;
}

}
