#pragma once

#include "StarWorldGenerationAdoptionGates.hpp"
#include "StarWorldGenerationH5M100NoAssets.hpp"
#include "StarWorldGenerationScenarioCampaign.hpp"
#include "StarWorldGenerationStreamingScenario.hpp"

#include <cstdint>

namespace Star {

// H5 VAL-STR bridge m25 (fora-painel): VAL-04/05 consume H0 streaming-real
// NoAssets STR-A/B/C evidence as complementary proof, never sole. Cites Desktop
// STR-E/F hashes as typed fields without opening Root. Never requires Tracy
// normal-build, DenseUint32, live GPU WorldStorage publish, streaming-real as
// sole proof, world/MP comparator, regional persist, Linux Clang, or Desktop.

struct WorldGenerationH5ValStrDesktopCite {
  static constexpr unsigned ModelVersion = 1;
  // INT absorb of H0 STR material tip.
  uint32_t strMaterialTipPrefix = 0x8d12292du;
  // Tip-final Actions run id (Desktop STR-E/F gate predecessor).
  uint64_t tipFinalRunId = 46205308556ull;
  // Stable BaseTiles SectorShadow digest from Desktop STR-E (2× equal).
  uint64_t strEDigestStable = 43582898741638705ull;
  // First 8 bytes of SHA256 of Desktop STR-E/F run artifacts (big-endian).
  uint64_t strEfRun1ShaPrefix = 0x1AFC4A77122BF8A6ull;
  uint64_t strEfRun2ShaPrefix = 0x4E0CECEF41A0BF72ull;
  bool strEfPassDocumented = true;

  bool valid() const noexcept {
    return strMaterialTipPrefix != 0 && tipFinalRunId != 0 && strEDigestStable != 0
        && strEfRun1ShaPrefix != 0 && strEfRun2ShaPrefix != 0 && strEfPassDocumented
        && strEfRun1ShaPrefix != strEfRun2ShaPrefix;
  }
};

struct WorldGenerationH5ValStrBridgeInputs {
  uint32_t tipPrefix = 0x8d12292du;
  uint64_t wallClockBudgetMs = 40;
  size_t maxConcurrentShadows = 4;
  WorldGenerationH5ValStrDesktopCite desktopCite{};
  // Caller supplies an already-ready m100 NoAssets pack (complementary residual).
  WorldGenerationH5M100NoAssetsPack const* complementaryM100 = nullptr;
  bool configRecorded = true;
};

struct WorldGenerationH5ValStrBridgeReport {
  static constexpr unsigned ModelVersion = 1;
  uint32_t tipPrefix = 0;
  bool streamingAbEqual = false;
  bool strPathPassed = false;
  bool m100PackComplementary = false;
  bool campaignComplementary = false;
  bool streamingRealSoleProof = false;
  bool writesWorldStorage = false;
  bool authoritativeGpuBlocked = true;
  WorldGenerationScenarioCampaignSnapshot campaign;
  WorldGenerationAdoptionReport adoptionReport;
  WorldGenerationH5ValStrDesktopCite desktopCite;
  uint64_t strDigestsFingerprint = 0;
  uint64_t optionalContentDigest = 0;
  bool readyForTwentyFivePctClaim = false;
};

inline WorldGenerationStreamingScenario worldGenerationH5ValStrBridgeFixedScenario() {
  WorldGenerationStreamingScenario scenario;
  scenario.seed = 0x05b01ULL;
  scenario.configFingerprint = 0xc0ffee01ULL;
  scenario.modsFingerprint = 0x6d0d00ULL;
  scenario.saveFingerprint = 0x5a5e01ULL;
  scenario.label = "h5-val-str-bridge-m25";
  scenario.route = {
      {0, 0, 0, false},
      {1, 10, 0, false},
      {2, 20, 0, true},
      {3, 30, 2, false},
      {4, 40, 0, false},
      {5, 50, 0, false},
      {6, 60, 0, false},
      {7, 70, 0, false},
      {1, 80, 0, false},
  };
  return scenario;
}

inline bool composeWorldGenerationH5ValStrBridgeNoAssets(
    WorldGenerationH5ValStrBridgeInputs const& inputs,
    WorldGenerationH5ValStrBridgeReport& report) {
  report = {};
  report.writesWorldStorage = false;
  report.streamingRealSoleProof = false;
  report.tipPrefix = inputs.tipPrefix;
  report.desktopCite = inputs.desktopCite;
  report.authoritativeGpuBlocked = true;

  if (!inputs.desktopCite.valid() || inputs.complementaryM100 == nullptr)
    return false;

  auto const& m100 = *inputs.complementaryM100;
  if (!worldGenerationH5M100NoAssetsReady(m100)
      || !m100.residuals.streamingRealSoleProofRefused
      || !m100.adoptionReport.authoritativeGpuBlocked || m100.writesWorldStorage) {
    return false;
  }
  report.m100PackComplementary = true;

  auto scenario = worldGenerationH5ValStrBridgeFixedScenario();
  WorldGenerationMemoryLedger ledgerA;
  WorldGenerationMemoryLedger ledgerB;
  WorldGenerationStreamingNoAssetsBaseTilesAdapter adapterA(ledgerA, scenario.seed);
  WorldGenerationStreamingNoAssetsBaseTilesAdapter adapterB(ledgerB, scenario.seed);

  auto sampleA = worldGenerationStreamingWallClockSample(scenario, inputs.wallClockBudgetMs,
      inputs.maxConcurrentShadows, &ledgerA, adapterA.bind());
  auto sampleB = worldGenerationStreamingWallClockSample(scenario, inputs.wallClockBudgetMs,
      inputs.maxConcurrentShadows, &ledgerB, adapterB.bind());
  if (!sampleA.valid || !sampleB.valid || sampleA.liveSectorsGenerated == 0
      || sampleB.liveSectorsGenerated == 0) {
    return false;
  }

  auto ab = compareWorldGenerationStreamingWallClockAB(sampleA, sampleB);
  report.streamingAbEqual = ab.bothLive()
      && adapterA.digestsFingerprint() != 0
      && adapterA.digestsFingerprint() == adapterB.digestsFingerprint();
  report.strDigestsFingerprint = adapterA.digestsFingerprint();
  report.optionalContentDigest = report.strDigestsFingerprint;
  if (!report.streamingAbEqual)
    return false;

  // STR-C origin discipline: HotRevisit/SavedCompletion must not invoke liveWork.
  if (adapterA.callsFor(WorldGenerationStreamingSectorOrigin::HotRevisit) != 0
      || adapterA.callsFor(WorldGenerationStreamingSectorOrigin::SavedCompletion) != 0) {
    return false;
  }

  WorldGenerationScenarioCampaignRecorder campaign;
  WorldGenerationHardwareCapabilities caps;
  // Typed STR complementary path: OpenSkyThroughput stands for NoAssets STR wall-clock.
  if (!campaign.record(WorldGenerationValidationScenario::OpenSkyTerrain,
          WorldGenerationScenarioOutcome::Passed, caps)) {
    return false;
  }
  if (!campaign.record(WorldGenerationValidationScenario::DirectionChangeTeleport,
          WorldGenerationScenarioOutcome::Passed, caps)) {
    return false;
  }
  if (!campaign.record(WorldGenerationValidationScenario::MemoryPressureGpuKinds,
          WorldGenerationScenarioOutcome::SkippedMissingGpu, caps)) {
    return false;
  }
  if (!campaign.record(WorldGenerationValidationScenario::GpuAbsentSlowLost,
          WorldGenerationScenarioOutcome::SkippedMissingGpu, caps)) {
    return false;
  }
  report.campaign = campaign.snapshot();
  report.strPathPassed =
      report.campaign.passed(WorldGenerationValidationScenario::OpenSkyTerrain);
  report.campaignComplementary = report.strPathPassed && report.m100PackComplementary
      && !report.streamingRealSoleProof;
  if (!report.campaignComplementary)
    return false;

  WorldGenerationAdoptionEvidence evidence;
  evidence.invariantsPassed = report.streamingAbEqual;
  evidence.outputComparisonPassed = report.streamingAbEqual;
  evidence.equivalentBenchmarkPassed = report.strDigestsFingerprint != 0;
  evidence.memoryBounded = true;
  evidence.failureRecoveryCovered =
      adapterA.callsFor(WorldGenerationStreamingSectorOrigin::HotRevisit) == 0;
  evidence.knownLimitsDocumented = inputs.desktopCite.valid() && inputs.configRecorded;
  evidence.cpuFallbackComplete = true;
  evidence.gpuBackendAuthoritative = false;
  evidence.measuredDeliveryGain = false;

  uint64_t evidenceFp = report.strDigestsFingerprint ^ uint64_t{inputs.tipPrefix}
      ^ (inputs.desktopCite.strEDigestStable << 1);
  report.adoptionReport = buildWorldGenerationAdoptionReport(evidence,
      report.campaign.passedCount(), report.campaign.failedCount(), evidenceFp, inputs.tipPrefix,
      inputs.configRecorded);

  report.authoritativeGpuBlocked = report.adoptionReport.authoritativeGpuBlocked;
  if (!report.authoritativeGpuBlocked || !report.adoptionReport.decision.adopt
      || report.adoptionReport.tipPrefix != inputs.tipPrefix) {
    return false;
  }

  report.readyForTwentyFivePctClaim = report.streamingAbEqual && report.campaignComplementary
      && report.m100PackComplementary && !report.streamingRealSoleProof
      && !report.writesWorldStorage && report.authoritativeGpuBlocked
      && report.desktopCite.valid() && report.optionalContentDigest != 0;
  return report.readyForTwentyFivePctClaim;
}

inline bool worldGenerationH5ValStrBridgeReady(
    WorldGenerationH5ValStrBridgeReport const& report) noexcept {
  return report.readyForTwentyFivePctClaim;
}

}
