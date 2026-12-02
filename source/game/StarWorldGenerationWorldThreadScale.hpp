#pragma once

#include "StarWorldGenerationComputeRuntime.hpp"
#include "StarWorldGenerationDeliveryMetrics.hpp"
#include "StarWorldGenerationHardwareSelection.hpp"
#include "StarWorldGenerationScaleMetrics.hpp"

#include <cstdint>

namespace Star {

// H5 / GPU-05 after INT tip 1ecb6c6b (H4 SelectionQuery 2c7cbea8):
// Observe WorldThread pumps, attach provenanced Desktop gain, and consume
// WorldGenerationComputeSelectionQuery / queryBackendSelection for routing.
// No DenseUint32 invent. Rehearsal never counts as measured gain.

struct WorldGenerationWorldThreadPumpObservation {
  bool runtimeActive = false;
  bool rehearsal = false;
  size_t lastPumpCompletions = 0;
  // Optional calibrated costs from a non-rehearsal Desktop gain_pipeline run.
  bool deliveryCostsCalibrated = false;
  WorldGenerationDeliveryCost cpuCost;
  WorldGenerationDeliveryCost gpuCost;
};

// Provenanced Desktop gain_pipeline sample. Callers must not invent timings:
// only attested harness walls (tip/vendor/passes) may populate costs.
struct WorldGenerationCalibratedGainSample {
  static constexpr unsigned ModelVersion = 1;
  uint32_t sourceTipPrefix = 0;
  uint32_t passes = 0;
  uint32_t inputElements = 0;
  bool gpuFaster = false;
  bool equalShadow = false;
  WorldGenerationDeliveryCost cpuCost;
  WorldGenerationDeliveryCost gpuCost;

  bool valid() const noexcept {
    return sourceTipPrefix != 0 && passes != 0 && inputElements != 0
        && cpuCost.valid() && gpuCost.valid()
        && cpuCost.totalMs() > 0 && gpuCost.totalMs() > 0;
  }

  bool measuredGain() const noexcept {
    return valid() && gpuFaster && equalShadow
        && gpuCost.totalMs() < cpuCost.totalMs();
  }
};

// Desktop NVIDIA RTX 3050 gain_pipeline tip 509aaed0 (passes=32, n=851968):
// cpu_us=965212 gpu_pipeline_us=55554 ratio≈17.374 gpu_faster=1 equal=1.
// Source: doc/sector-runtime-h4-gpu-m50-gain-pipeline-2026-11-28.md + store
// internal/h4-desktop-gl-probe-gain-pipeline-2026-11-28.md. Not invented.
inline WorldGenerationCalibratedGainSample worldGenerationDesktopGainPipelineSampleNvidia509aaed0() noexcept {
  WorldGenerationCalibratedGainSample sample;
  sample.sourceTipPrefix = 0x509aaed0u;
  sample.passes = 32;
  sample.inputElements = 851968;
  sample.gpuFaster = true;
  sample.equalShadow = true;
  sample.cpuCost = {965.212, 0, 0, 0};
  sample.gpuCost = {55.554, 0, 0, 0};
  return sample;
}

inline bool attachCalibratedGainSample(
    WorldGenerationWorldThreadPumpObservation& observation,
    WorldGenerationCalibratedGainSample const& sample) noexcept {
  if (!sample.measuredGain())
    return false;
  // Calibrated delivery gain only attaches to live (non-rehearsal) active pumps.
  if (!observation.runtimeActive || observation.rehearsal)
    return false;
  observation.deliveryCostsCalibrated = true;
  observation.cpuCost = sample.cpuCost;
  observation.gpuCost = sample.gpuCost;
  return true;
}

// Map attested Desktop delivery walls (ms) into H4 transport sample (us).
inline WorldGenerationComputeTransportCostSample transportSampleFromCalibratedGain(
    WorldGenerationCalibratedGainSample const& gain) noexcept {
  WorldGenerationComputeTransportCostSample sample;
  if (!gain.measuredGain())
    return sample;
  sample.wordCount = gain.inputElements;
  sample.uploadBytes = gain.inputElements * WorldGenerationComputeTransportCostModel::BytesPerWord;
  sample.downloadBytes = sample.uploadBytes;
  auto msToUs = [](double ms) noexcept -> uint64_t {
    if (!(ms > 0))
      return 0;
    return static_cast<uint64_t>(ms * 1000.0 + 0.5);
  };
  sample.cpuUs = msToUs(gain.cpuCost.totalMs());
  // Pipeline wall already amortizes upload/dispatch/fence/readback.
  sample.dispatchUs = msToUs(gain.gpuCost.totalMs());
  sample.measured = true;
  return sample;
}

inline bool worldGenerationSelectionReasonIsLowLatency(
    WorldGenerationComputeSelectionRecord const& record) noexcept {
  char const* reason = record.decision.reason;
  if (!reason)
    return false;
  char const* expected = "cpu_low_latency";
  while (*expected && *reason && *expected == *reason) {
    ++expected;
    ++reason;
  }
  return *expected == '\0' && *reason == '\0';
}

inline WorldGenerationHardwareSelection hardwareSelectionFromComputeSelection(
    WorldGenerationComputeSelectionRecord const& record) noexcept {
  WorldGenerationHardwareSelection choice;
  choice.selectedCostMs = static_cast<double>(record.decision.costScore) / 1000.0;
  if (record.refusedInvalidOffer) {
    choice.backend = WorldGenerationHardwareRoutingBackend::Cpu;
    choice.reason = WorldGenerationHardwareSelectionReason::CpuOnlyCapability;
    return choice;
  }
  if (record.decision.backend == WorldGenerationComputeBackend::GpuOpenGlCompute) {
    choice.backend = WorldGenerationHardwareRoutingBackend::Gpu;
    choice.reason = WorldGenerationHardwareSelectionReason::LowerDeliveryCost;
    return choice;
  }
  choice.backend = WorldGenerationHardwareRoutingBackend::Cpu;
  choice.reason = worldGenerationSelectionReasonIsLowLatency(record)
      ? WorldGenerationHardwareSelectionReason::DeadlinePrefersCpu
      : WorldGenerationHardwareSelectionReason::CpuOnlyCapability;
  return choice;
}

// GPU-05 primary path: H4 SelectionQuery with provenanced Desktop sample.
// Uses Runtime queryBackendSelection when active; otherwise evaluate().
inline WorldGenerationComputeSelectionRecord queryGpu05BackendSelection(
    WorldGenerationCalibratedGainSample const& gain,
    WorldGenerationComputeRuntime* runtime = nullptr,
    bool preferLowLatency = false) noexcept {
  WorldGenerationComputeSelectionRecord refused;
  refused.refusedInvalidOffer = true;
  refused.decision.reason = "refused_calibrated_gain_invalid";
  refused.decision.backend = WorldGenerationComputeBackend::CpuReference;
  if (!gain.measuredGain())
    return refused;

  auto transport = transportSampleFromCalibratedGain(gain);
  WorldGenerationComputeSelectionOffer offer;
  offer.wordCount = gain.inputElements;
  offer.preferLowLatency = preferLowLatency;
  offer.measuredSample = &transport;
  offer.capabilities.cpuReference = true;
  offer.capabilities.gpuOpenGlCompute = true;
  if (runtime && runtime->active()) {
    offer.gpuFenceRehearsal = runtime->rehearsal();
    offer.capabilities = {}; // Runtime fills from service when empty.
    return runtime->queryBackendSelection(offer);
  }
  return WorldGenerationComputeSelectionQuery::evaluate(offer);
}

struct WorldGenerationWorldThreadScaleSnapshot {
  static constexpr unsigned ModelVersion = 1;
  uint32_t pumpTicks = 0;
  uint32_t completionSum = 0;
  uint32_t rehearsalTicks = 0;
  uint32_t livePumpTicks = 0; // active && !rehearsal
  uint32_t calibratedSamples = 0;
  bool sawActiveRuntime = false;
  bool worldThreadSignalsReady = false;
  bool measuredGainFromLivePump = false;
};

inline bool worldGenerationWorldThreadPumpObservationValid(
    WorldGenerationWorldThreadPumpObservation const& observation) noexcept {
  if (observation.deliveryCostsCalibrated) {
    if (!observation.cpuCost.valid() || !observation.gpuCost.valid())
      return false;
  }
  return true;
}

// Map live ComputeRuntime pump getters into the H5 observation contract.
// Does not invent delivery costs; calibrated samples must be attached separately.
inline WorldGenerationWorldThreadPumpObservation observeWorldGenerationComputeRuntime(
    WorldGenerationComputeRuntime const& runtime) noexcept {
  WorldGenerationWorldThreadPumpObservation observation;
  observation.runtimeActive = runtime.active();
  observation.rehearsal = runtime.rehearsal();
  observation.lastPumpCompletions = runtime.lastPumpCompletions();
  return observation;
}

inline WorldGenerationWorldThreadPumpObservation observeWorldGenerationComputeRuntime(
    WorldGenerationComputeRuntime const& runtime,
    WorldGenerationDeliveryCost cpuCost,
    WorldGenerationDeliveryCost gpuCost) noexcept {
  auto observation = observeWorldGenerationComputeRuntime(runtime);
  observation.deliveryCostsCalibrated = true;
  observation.cpuCost = cpuCost;
  observation.gpuCost = gpuCost;
  return observation;
}

class WorldGenerationWorldThreadScaleRecorder {
public:
  WorldGenerationWorldThreadScaleSnapshot const& snapshot() const noexcept {
    return m_snapshot;
  }

  bool recordPump(WorldGenerationWorldThreadPumpObservation observation) noexcept {
    if (!worldGenerationWorldThreadPumpObservationValid(observation))
      return false;

    m_snapshot.pumpTicks += 1;
    m_snapshot.completionSum += static_cast<uint32_t>(observation.lastPumpCompletions);
    if (observation.runtimeActive)
      m_snapshot.sawActiveRuntime = true;
    if (observation.runtimeActive && observation.rehearsal)
      m_snapshot.rehearsalTicks += 1;
    if (observation.runtimeActive && !observation.rehearsal)
      m_snapshot.livePumpTicks += 1;

    // Cloud-safe rehearsal proves the pump path, not delivery gain.
    if (observation.deliveryCostsCalibrated && observation.runtimeActive
        && !observation.rehearsal) {
      m_snapshot.calibratedSamples += 1;
      m_lastLiveCosts = observation;
      m_hasLiveCosts = true;
      if (observation.gpuCost.totalMs() > 0
          && observation.gpuCost.totalMs() < observation.cpuCost.totalMs())
        m_snapshot.measuredGainFromLivePump = true;
    }

    m_snapshot.worldThreadSignalsReady = m_snapshot.sawActiveRuntime
        && m_snapshot.completionSum > 0;
    return true;
  }

  // Build selector inputs only from non-rehearsal calibrated pump samples.
  WorldGenerationScaleRoutingSample tryRoutingSample() const noexcept {
    WorldGenerationScaleRoutingSample sample;
    if (!m_hasLiveCosts || !m_snapshot.measuredGainFromLivePump)
      return sample;
    sample.capabilities.gpuComputeAvailable = true;
    sample.cpuCost = m_lastLiveCosts.cpuCost;
    sample.gpuCost = m_lastLiveCosts.gpuCost;
    sample.ready = sample.cpuCost.valid() && sample.gpuCost.valid();
    sample.measuredDeliveryGain = sample.ready
        && sample.gpuCost.totalMs() < sample.cpuCost.totalMs();
    return sample;
  }

  // Rehearsal-only path: claim probe capabilities for ScaleMetrics bridge tests
  // without marking measured gain.
  bool fillRehearsalCapabilities(WorldGenerationScaleMetricsRecorder& scale) const noexcept {
    if (!m_snapshot.worldThreadSignalsReady)
      return false;
    scale.claimCapabilities({
        /*gpuComputeAvailable=*/false,
        /*glContextCreated=*/false,
        /*worldgenGlComputeProbePass=*/false});
    return true;
  }

  // Live calibrated path: claim GPU probe capabilities only after measured gain.
  // Does not invent DenseUint32 shadow batches — costs stay on the WT sample.
  bool claimLiveGainCapabilities(WorldGenerationScaleMetricsRecorder& scale) const noexcept {
    if (!m_snapshot.measuredGainFromLivePump || !m_hasLiveCosts)
      return false;
    scale.claimCapabilities({
        /*gpuComputeAvailable=*/true,
        /*glContextCreated=*/true,
        /*worldgenGlComputeProbePass=*/true});
    return true;
  }

private:
  WorldGenerationWorldThreadScaleSnapshot m_snapshot;
  WorldGenerationWorldThreadPumpObservation m_lastLiveCosts;
  bool m_hasLiveCosts = false;
};

inline WorldGenerationHardwareSelection selectFromWorldThreadScale(
    WorldGenerationHardwareSelector& selector,
    WorldGenerationWorldThreadScaleRecorder const& recorder,
    WorldGenerationPerformanceMode mode,
    WorldGenerationHardwareSelectionLimits const& limits = {}) noexcept {
  auto sample = recorder.tryRoutingSample();
  if (!sample.ready) {
    WorldGenerationHardwareCapabilities cpuOnly;
    WorldGenerationDeliveryCost cpu{1, 0, 0, 0};
    WorldGenerationDeliveryCost gpu{1, 0, 0, 0};
    return selector.select(cpuOnly, mode, cpu, gpu, limits);
  }
  return selector.select(sample.capabilities, mode, sample.cpuCost, sample.gpuCost, limits);
}

// Prefer H4 SelectionQuery when calibrated Desktop gain is available (GPU-05).
inline WorldGenerationHardwareSelection selectFromCalibratedGainViaSelectionQuery(
    WorldGenerationCalibratedGainSample const& gain,
    WorldGenerationComputeRuntime* runtime = nullptr,
    bool preferLowLatency = false) noexcept {
  return hardwareSelectionFromComputeSelection(
      queryGpu05BackendSelection(gain, runtime, preferLowLatency));
}

// Policy markers for m75 negative scenarios (docs + gtest). Not runtime enforcement
// of networking — only stable contract strings for cloud evidence.
inline char const* worldGenerationGpu05MultiplayerPolicyMarker() noexcept {
  return "gpu05_selection_not_remote_authoritative";
}

inline char const* worldGenerationGpu05SavesPolicyMarker() noexcept {
  return "gpu05_selection_does_not_write_worldstorage";
}

inline char const* worldGenerationGpu05SharePolicyMarker() noexcept {
  return "gpu05_selection_never_activates_share";
}

inline char const* worldGenerationGpu05DenseUint32PolicyMarker() noexcept {
  return "gpu05_selection_refuses_denseuint32_invent";
}

// m100: selection/hardware adoption decision may flip gatesAdopt when VAL-05
// coverage is complete; live WorldStorage GPU publish remains blocked.
inline char const* worldGenerationGpu05M100AdoptionPolicyMarker() noexcept {
  return "gpu05_m100_selection_adopt_without_live_worldstorage_publish";
}

}

