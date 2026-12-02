#pragma once

#include "StarWorldGenerationH5M75NoAssets.hpp"

#include <cstdint>

namespace Star {

// H5 VAL/MOD m100: adopt the m75 NoAssets integration pack with documented
// independent review and explicit §2 residual refusals. Never requires Tracy
// normal-build, DenseUint32, live GPU WorldStorage publish, streaming-real as
// sole proof, world/MP comparator, regional persisted config, or Linux Clang.

struct WorldGenerationH5M100ResidualPolicy {
  bool tracyNormalBuildRefused = true;
  bool liveWorldThreadGateRefused = true;
  bool streamingRealSoleProofRefused = true;
  bool liveGpuPublishRefused = true;
  bool worldMpComparatorRefused = true;
  bool regionalPersistRefused = true;
  bool linuxClangDeferred = true;
};

struct WorldGenerationH5M100NoAssetsInputs {
  WorldGenerationH5M75NoAssetsInputs m75;
  WorldGenerationH5M100ResidualPolicy residuals{};
  bool independentReviewRecorded = true;
  bool adoptionDecisionDocumented = true;
  bool revalidateM75Pack = true;
};

struct WorldGenerationH5M100NoAssetsPack {
  static constexpr unsigned ModelVersion = 1;
  WorldGenerationH5M75NoAssetsPack m75;
  WorldGenerationH5M100ResidualPolicy residuals;
  WorldGenerationAdoptionReport adoptionReport;
  uint64_t packFingerprint = 0;
  uint32_t tipPrefix = 0;
  bool m75Revalidated = false;
  bool independentReviewRecorded = false;
  bool adoptionDecisionDocumented = false;
  bool residualsHonored = false;
  bool regressionClear = false;
  bool writesWorldStorage = false;
  bool tracyInNormalBuild = false;
  bool readyForOneHundredPctClaim = false;
};

inline bool worldGenerationH5M100ResidualsHonored(
    WorldGenerationH5M100ResidualPolicy const& residuals,
    WorldGenerationH5M75NoAssetsPack const& m75) noexcept {
  return residuals.tracyNormalBuildRefused && !m75.tracyInNormalBuild
      && residuals.liveWorldThreadGateRefused && residuals.streamingRealSoleProofRefused
      && residuals.liveGpuPublishRefused && m75.adoptionReport.authoritativeGpuBlocked
      && residuals.worldMpComparatorRefused && residuals.regionalPersistRefused
      && !m75.rehearsal.persistedConfigMutated && residuals.linuxClangDeferred
      && m75.platforms.linuxClangDeferred && !m75.writesWorldStorage;
}

inline bool composeWorldGenerationH5M100NoAssetsPack(
    WorldGenerationH5M100NoAssetsInputs const& inputs,
    WorldGenerationH5M100NoAssetsPack& pack) noexcept {
  pack = {};
  pack.writesWorldStorage = false;
  pack.tracyInNormalBuild = false;
  pack.tipPrefix = inputs.m75.tipPrefix;
  pack.residuals = inputs.residuals;
  pack.independentReviewRecorded = inputs.independentReviewRecorded;
  pack.adoptionDecisionDocumented = inputs.adoptionDecisionDocumented;

  if (!composeWorldGenerationH5M75NoAssetsPack(inputs.m75, pack.m75))
    return false;
  pack.m75Revalidated = inputs.revalidateM75Pack && worldGenerationH5M75NoAssetsReady(pack.m75);
  if (!pack.m75Revalidated)
    return false;

  pack.residualsHonored = worldGenerationH5M100ResidualsHonored(pack.residuals, pack.m75);
  if (!pack.residualsHonored)
    return false;

  pack.tracyInNormalBuild = pack.m75.tracyInNormalBuild;
  pack.writesWorldStorage = pack.m75.writesWorldStorage;
  pack.packFingerprint = pack.m75.packFingerprint
      ^ (uint64_t{0x4d313030} << 32) // "M100"
      ^ uint64_t{pack.tipPrefix};

  // m100 adoption = m75 adopt evidence + independent review / known limits.
  auto evidence = pack.m75.adoption;
  evidence.knownLimitsDocumented = pack.independentReviewRecorded
      && pack.adoptionDecisionDocumented && evidence.knownLimitsDocumented;
  evidence.failureRecoveryCovered = pack.m75.recoveryComplete && evidence.failureRecoveryCovered;
  evidence.gpuBackendAuthoritative = false;

  pack.adoptionReport = buildWorldGenerationAdoptionReport(evidence,
      pack.m75.campaign.passedCount(), pack.m75.campaign.failedCount(), pack.packFingerprint,
      pack.tipPrefix, pack.adoptionDecisionDocumented);

  pack.regressionClear = pack.m75.integrationComplete && pack.m75.equivalenceComplete
      && pack.m75.recoveryComplete && worldGenerationH5M75BuildPolicyOk(pack.m75);

  pack.readyForOneHundredPctClaim = pack.m75Revalidated && pack.residualsHonored
      && pack.independentReviewRecorded && pack.adoptionDecisionDocumented
      && pack.adoptionReport.decision.adopt && pack.adoptionReport.authoritativeGpuBlocked
      && pack.adoptionReport.decision.coverageComplete && pack.regressionClear
      && !pack.writesWorldStorage && !pack.tracyInNormalBuild;
  return pack.readyForOneHundredPctClaim;
}

inline bool worldGenerationH5M100NoAssetsReady(
    WorldGenerationH5M100NoAssetsPack const& pack) noexcept {
  return pack.readyForOneHundredPctClaim;
}

inline bool worldGenerationH5M100Val03DeliveryAdopted(
    WorldGenerationH5M100NoAssetsPack const& pack) noexcept {
  return pack.readyForOneHundredPctClaim && pack.m75.delivery.windowComplete
      && pack.m75.delivery.observedCostReady && pack.residuals.tracyNormalBuildRefused
      && pack.residuals.liveWorldThreadGateRefused;
}

inline bool worldGenerationH5M100Val04CampaignAdopted(
    WorldGenerationH5M100NoAssetsPack const& pack) noexcept {
  return pack.readyForOneHundredPctClaim && noAssetsFixtureMatrixCovered(pack.m75.campaign)
      && pack.residuals.streamingRealSoleProofRefused;
}

inline bool worldGenerationH5M100Val05GatesAdopted(
    WorldGenerationH5M100NoAssetsPack const& pack) noexcept {
  return pack.readyForOneHundredPctClaim && pack.adoptionReport.decision.adopt
      && pack.adoptionReport.authoritativeGpuBlocked
      && pack.residuals.liveGpuPublishRefused;
}

inline bool worldGenerationH5M100Mod02EquivalenceAdopted(
    WorldGenerationH5M100NoAssetsPack const& pack) noexcept {
  return pack.readyForOneHundredPctClaim && pack.m75.equivalenceComplete
      && pack.residuals.worldMpComparatorRefused;
}

inline bool worldGenerationH5M100Mod03ProfilesAdopted(
    WorldGenerationH5M100NoAssetsPack const& pack) noexcept {
  return pack.readyForOneHundredPctClaim && !pack.m75.rehearsal.persistedConfigMutated
      && pack.residuals.regionalPersistRefused;
}

inline bool worldGenerationH5M100Mod04PlatformsAdopted(
    WorldGenerationH5M100NoAssetsPack const& pack) noexcept {
  return pack.readyForOneHundredPctClaim && worldGenerationH5M75BuildPolicyOk(pack.m75)
      && pack.residuals.linuxClangDeferred && pack.m75.platforms.linuxClangDeferred;
}

}
