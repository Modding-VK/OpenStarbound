#pragma once

#include "StarWorldGenerationDeliveryMetrics.hpp"
#include "StarWorldGenerationEquivalenceVersion.hpp"
#include "StarWorldGenerationHardwareSelection.hpp"
#include "StarWorldGenerationScaleMetrics.hpp"
#include "StarWorldGenerationScenarioCampaign.hpp"
#include "StarWorldGenerationScenarioMatrix.hpp"
#include "StarWorldGenerationWorldThreadScale.hpp"

#include <cstdint>

namespace Star {

// First H5 / VAL-05 cut: adoption gate checklist over known evidence. A green
// local test suite alone never flips adopt=true. Missing evidence stays false.
// Second cut: map ScaleMetrics shadow campaigns into evidence fields without
// claiming authoritative GPU adoption or a full equivalent benchmark.

enum class WorldGenerationAdoptionGate : uint8_t {
  Invariants = 0,
  OutputComparison,
  EquivalentBenchmark,
  MemoryBounded,
  FailureRecovery,
  KnownLimitsDocumented,
  CpuFallbackComplete,
  Count
};

struct WorldGenerationAdoptionEvidence {
  bool invariantsPassed = false;
  bool outputComparisonPassed = false;
  bool equivalentBenchmarkPassed = false;
  bool memoryBounded = false;
  bool failureRecoveryCovered = false;
  bool knownLimitsDocumented = false;
  bool cpuFallbackComplete = false;
  bool gpuBackendAuthoritative = false;
  bool measuredDeliveryGain = false;
};

struct WorldGenerationAdoptionDecision {
  uint32_t satisfiedMask = 0;
  uint32_t requiredMask = 0;
  bool adopt = false;
  bool coverageComplete = false;

  bool has(WorldGenerationAdoptionGate gate) const noexcept {
    auto bit = static_cast<uint32_t>(gate);
    return (satisfiedMask & (1u << bit)) != 0;
  }
};

inline WorldGenerationAdoptionDecision evaluateWorldGenerationAdoption(
    WorldGenerationAdoptionEvidence const& evidence) noexcept {
  WorldGenerationAdoptionDecision decision;
  auto require = [&](WorldGenerationAdoptionGate gate, bool ok) {
    auto bit = 1u << static_cast<uint32_t>(gate);
    decision.requiredMask |= bit;
    if (ok)
      decision.satisfiedMask |= bit;
  };

  require(WorldGenerationAdoptionGate::Invariants, evidence.invariantsPassed);
  require(WorldGenerationAdoptionGate::OutputComparison, evidence.outputComparisonPassed);
  require(WorldGenerationAdoptionGate::EquivalentBenchmark, evidence.equivalentBenchmarkPassed);
  require(WorldGenerationAdoptionGate::MemoryBounded, evidence.memoryBounded);
  require(WorldGenerationAdoptionGate::FailureRecovery, evidence.failureRecoveryCovered);
  require(WorldGenerationAdoptionGate::KnownLimitsDocumented, evidence.knownLimitsDocumented);
  require(WorldGenerationAdoptionGate::CpuFallbackComplete, evidence.cpuFallbackComplete);

  decision.coverageComplete = decision.satisfiedMask == decision.requiredMask;
  // Authoritative GPU adoption additionally needs backend + measured gain, but
  // those are not substitutes for the required CPU-complete gates above.
  decision.adopt = decision.coverageComplete
      && (!evidence.gpuBackendAuthoritative || evidence.measuredDeliveryGain);
  return decision;
}

inline WorldGenerationAdoptionEvidence worldGenerationAdoptionFromPartialH5(
    WorldGenerationDeliveryMetricsSnapshot const& metrics,
    WorldGenerationHardwareCapabilities const& capabilities,
    bool reportDocumented) noexcept {
  WorldGenerationAdoptionEvidence evidence;
  evidence.knownLimitsDocumented = reportDocumented;
  evidence.cpuFallbackComplete = !capabilities.gpuComputeAvailable
      || metrics.has(WorldGenerationDeliveryMilestone::Resources);
  // Partial H5 instrumentation is never enough for the remaining gates.
  evidence.invariantsPassed = false;
  evidence.outputComparisonPassed = false;
  evidence.equivalentBenchmarkPassed = false;
  evidence.memoryBounded = metrics.has(WorldGenerationDeliveryMilestone::Resources)
      && metrics.resources.coverageComplete;
  evidence.failureRecoveryCovered = false;
  evidence.gpuBackendAuthoritative = false;
  evidence.measuredDeliveryGain = false;
  return evidence;
}

// Map an H4-shaped shadow campaign into VAL-05 evidence. Equal batches covering
// the tip Half* kernels may mark outputComparison + measuredDeliveryGain; they
// never set gpuBackendAuthoritative, equivalentBenchmark, invariants, or
// failureRecovery by themselves.
inline WorldGenerationAdoptionEvidence worldGenerationAdoptionFromScaleMetrics(
    WorldGenerationScaleMetricsSnapshot const& scale,
    WorldGenerationDeliveryMetricsSnapshot const& metrics,
    bool reportDocumented) noexcept {
  WorldGenerationAdoptionEvidence evidence;
  evidence.knownLimitsDocumented = reportDocumented;
  bool const shadowHealthy = scale.batchesRecorded > 0
      && scale.equalBatches > 0
      && scale.divergedBatches == 0
      && scale.coversH4TipHalfPredicates();
  evidence.outputComparisonPassed = shadowHealthy;
  evidence.measuredDeliveryGain = shadowHealthy && scale.measuredDeliveryGain();
  evidence.memoryBounded = metrics.has(WorldGenerationDeliveryMilestone::Resources)
      && metrics.resources.coverageComplete;
  evidence.cpuFallbackComplete = !scale.capabilities.gpuComputeAvailable
      || evidence.memoryBounded;
  evidence.invariantsPassed = false;
  evidence.equivalentBenchmarkPassed = false;
  evidence.failureRecoveryCovered = false;
  evidence.gpuBackendAuthoritative = false;
  return evidence;
}

// Map live WorldThread calibrated gain (Desktop gain_pipeline provenance) into
// VAL-05 evidence without DenseUint32 shadow batches. Never authorizes GPU publish.
inline WorldGenerationAdoptionEvidence worldGenerationAdoptionFromWorldThreadScale(
    WorldGenerationWorldThreadScaleSnapshot const& worldThread,
    WorldGenerationCalibratedGainSample const& sample,
    WorldGenerationDeliveryMetricsSnapshot const& metrics,
    bool reportDocumented) noexcept {
  WorldGenerationAdoptionEvidence evidence;
  evidence.knownLimitsDocumented = reportDocumented;
  bool const liveGain = worldThread.measuredGainFromLivePump
      && worldThread.calibratedSamples > 0
      && sample.measuredGain();
  evidence.outputComparisonPassed = liveGain && sample.equalShadow;
  evidence.measuredDeliveryGain = liveGain;
  evidence.memoryBounded = metrics.has(WorldGenerationDeliveryMilestone::Resources)
      && metrics.resources.coverageComplete;
  evidence.cpuFallbackComplete = evidence.memoryBounded || !liveGain;
  evidence.invariantsPassed = false;
  evidence.equivalentBenchmarkPassed = false;
  evidence.failureRecoveryCovered = false;
  evidence.gpuBackendAuthoritative = false;
  return evidence;
}

// GPU-05 m100 / VAL-05: complete the remaining gates for a documented *selection*
// adoption decision. Still never sets gpuBackendAuthoritative (no live WorldStorage
// GPU publish). DenseUint32 shadow batches are not required or accepted here.
struct WorldGenerationGpu05M100AdoptionInputs {
  bool selectionInvariantsCovered = false;
  bool equivalentBenchmarkDocumented = false;
  bool failureRecoveryCovered = false;
  bool independentReviewRecorded = false;
};

inline WorldGenerationAdoptionEvidence worldGenerationAdoptionFromGpu05SelectionM100(
    WorldGenerationWorldThreadScaleSnapshot const& worldThread,
    WorldGenerationCalibratedGainSample const& sample,
    WorldGenerationDeliveryMetricsSnapshot const& metrics,
    bool reportDocumented,
    WorldGenerationGpu05M100AdoptionInputs const& m100) noexcept {
  auto evidence = worldGenerationAdoptionFromWorldThreadScale(
      worldThread, sample, metrics, reportDocumented);
  // Remaining VAL-05 gates for selection maturity (not DenseUint32, not share-on).
  evidence.invariantsPassed = m100.selectionInvariantsCovered
      && evidence.outputComparisonPassed;
  evidence.equivalentBenchmarkPassed = m100.equivalentBenchmarkDocumented
      && sample.measuredGain() && sample.equalShadow && sample.sourceTipPrefix != 0;
  evidence.failureRecoveryCovered = m100.failureRecoveryCovered;
  evidence.knownLimitsDocumented = reportDocumented && m100.independentReviewRecorded;
  evidence.gpuBackendAuthoritative = false;
  return evidence;
}

// H5 / VAL-05 m50: NoAssets delivery+campaign+equivalence suite. Never sets
// gpuBackendAuthoritative (live GPU publish stays blocked).
inline WorldGenerationAdoptionEvidence worldGenerationAdoptionFromNoAssetsH5M50(
    WorldGenerationDeliveryCoverageReport const& delivery,
    WorldGenerationScenarioCampaignSnapshot const& campaign,
    WorldGenerationEquivalenceDecision const& equivalence,
    bool reportDocumented) noexcept {
  WorldGenerationAdoptionEvidence evidence;
  bool const deliveryOk = delivery.windowComplete && delivery.observedCostReady;
  bool const campaignOk = noAssetsFixtureMatrixCovered(campaign) && campaign.failedCount() == 0;
  bool const equivOk = equivalence.equivalent && equivalence.versionCompatible;
  evidence.invariantsPassed = deliveryOk && campaignOk;
  evidence.outputComparisonPassed = equivOk;
  evidence.equivalentBenchmarkPassed = deliveryOk && delivery.inclusivePreparationMs > 0;
  evidence.memoryBounded = deliveryOk;
  evidence.failureRecoveryCovered = campaignOk;
  evidence.knownLimitsDocumented = reportDocumented;
  evidence.cpuFallbackComplete = deliveryOk;
  evidence.gpuBackendAuthoritative = false;
  evidence.measuredDeliveryGain = delivery.observedCostReady;
  return evidence;
}

struct WorldGenerationAdoptionReport {
  static constexpr unsigned ModelVersion = 1;
  uint32_t tipPrefix = 0;
  bool configRecorded = false;
  uint64_t evidenceFingerprint = 0;
  uint32_t scenariosPassed = 0;
  uint32_t scenariosFailed = 0;
  WorldGenerationAdoptionDecision decision;
  bool authoritativeGpuBlocked = true;
};

inline WorldGenerationAdoptionReport buildWorldGenerationAdoptionReport(
    WorldGenerationAdoptionEvidence const& evidence,
    uint32_t scenariosPassed,
    uint32_t scenariosFailed,
    uint64_t evidenceFingerprint,
    uint32_t tipPrefix,
    bool configRecorded) noexcept {
  WorldGenerationAdoptionReport report;
  report.tipPrefix = tipPrefix;
  report.configRecorded = configRecorded;
  report.evidenceFingerprint = evidenceFingerprint;
  report.scenariosPassed = scenariosPassed;
  report.scenariosFailed = scenariosFailed;
  report.decision = evaluateWorldGenerationAdoption(evidence);
  report.authoritativeGpuBlocked = !evidence.gpuBackendAuthoritative;
  return report;
}

struct WorldGenerationScaleGateSummary {
  static constexpr unsigned ModelVersion = 1;
  uint32_t requiredMask = 0;
  uint32_t satisfiedMask = 0;
  bool adopt = false;
  bool coverageComplete = false;
  bool shadowOutputComparison = false;
  bool measuredDeliveryGain = false;
  bool authoritativeGpuBlocked = true;
};

inline WorldGenerationScaleGateSummary summarizeWorldGenerationScaleGates(
    WorldGenerationAdoptionEvidence const& evidence) noexcept {
  auto decision = evaluateWorldGenerationAdoption(evidence);
  WorldGenerationScaleGateSummary summary;
  summary.requiredMask = decision.requiredMask;
  summary.satisfiedMask = decision.satisfiedMask;
  summary.adopt = decision.adopt;
  summary.coverageComplete = decision.coverageComplete;
  summary.shadowOutputComparison = evidence.outputComparisonPassed;
  summary.measuredDeliveryGain = evidence.measuredDeliveryGain;
  // H5 scale campaigns never authoritatively publish GPU results.
  summary.authoritativeGpuBlocked = !evidence.gpuBackendAuthoritative;
  return summary;
}

inline uint32_t worldGenerationRunnableCpuScenarioCount() noexcept {
  uint32_t count = 0;
  for (uint32_t i = 0; i < worldGenerationScenarioCount(); ++i) {
    auto scenario = static_cast<WorldGenerationValidationScenario>(i);
    if (worldGenerationScenarioRunnableWithoutGpu(scenario))
      ++count;
  }
  return count;
}

}
