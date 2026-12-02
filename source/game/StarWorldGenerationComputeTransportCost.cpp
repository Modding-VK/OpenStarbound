#include "StarWorldGenerationComputeTransportCost.hpp"

namespace Star {

WorldGenerationComputeTransportCostSample WorldGenerationComputeTransportCostModel::estimate(
    size_t wordCount) noexcept {
  WorldGenerationComputeTransportCostSample s;
  s.wordCount = wordCount;
  s.uploadBytes = (uint64_t)wordCount * BytesPerWord;
  s.downloadBytes = (uint64_t)wordCount * BytesPerWord;
  s.uploadUs = (uint64_t)wordCount * UploadUsPerWord;
  s.readbackUs = (uint64_t)wordCount * ReadbackUsPerWord;
  s.dispatchUs = DispatchBaseUs;
  s.fenceUs = FenceBaseUs;
  s.cpuUs = (uint64_t)wordCount * CpuUsPerWord;
  s.measured = false;
  return s;
}

void WorldGenerationComputeTransportCostModel::recordSample(
    WorldGenerationComputeTransportCostSample sample) noexcept {
  m_last = sample;
}

size_t WorldGenerationComputeTransportCostModel::clear() noexcept {
  m_last = {};
  return 1;
}

WorldGenerationComputeTransportCostDecision WorldGenerationComputeTransportCostModel::chooseBackend(
    WorldGenerationComputeCapabilities const& capabilities, size_t wordCount,
    bool preferLowLatency, bool gpuFenceRehearsal) const noexcept {
  WorldGenerationComputeTransportCostDecision d;
  auto est = estimate(wordCount);
  d.predictedCpuUs = est.cpuUs;

  bool useMeasured = m_last.measured && m_last.wordCount == wordCount;
  if (useMeasured) {
    d.predictedGpuUs =
        m_last.uploadUs + m_last.dispatchUs + m_last.fenceUs + m_last.readbackUs;
    if (m_last.cpuUs != 0)
      d.predictedCpuUs = m_last.cpuUs;
    d.usedMeasuredSample = true;
  } else {
    d.predictedGpuUs = est.uploadUs + est.dispatchUs + est.fenceUs + est.readbackUs;
    d.usedMeasuredSample = false;
  }

  if (!capabilities.cpuReference && !capabilities.gpuOpenGlCompute) {
    d.backend = WorldGenerationComputeBackend::CpuReference;
    d.costScore = d.predictedCpuUs;
    d.reason = "no_backend";
    return d;
  }

  if (preferLowLatency && capabilities.cpuReference) {
    d.backend = WorldGenerationComputeBackend::CpuReference;
    d.costScore = d.predictedCpuUs;
    d.reason = "cpu_low_latency";
    return d;
  }

  bool gpuCapable = capabilities.gpuOpenGlCompute
      || (gpuFenceRehearsal && capabilities.cpuReference);
  if (!gpuCapable) {
    d.backend = WorldGenerationComputeBackend::CpuReference;
    d.costScore = d.predictedCpuUs;
    d.reason = "cpu_fallback";
    return d;
  }

  // Prefer GPU when transport-inclusive GPU cost beats CPU with hysteresis.
  // predictedGpuUs * Den < predictedCpuUs * Num  ⇒ GPU wins.
  bool gpuWins = d.predictedGpuUs * HysteresisDen < d.predictedCpuUs * HysteresisNum;
  if (gpuWins) {
    d.backend = WorldGenerationComputeBackend::GpuOpenGlCompute;
    d.costScore = d.predictedGpuUs;
    d.reason = d.usedMeasuredSample ? "gpu_measured_transport" : "gpu_estimated_transport";
    return d;
  }

  d.backend = WorldGenerationComputeBackend::CpuReference;
  d.costScore = d.predictedCpuUs;
  d.reason = d.usedMeasuredSample ? "cpu_measured_transport" : "cpu_estimated_transport";
  return d;
}

char const* WorldGenerationComputeTransportCostModel::decisionReason(
    WorldGenerationComputeTransportCostDecision const& d) noexcept {
  return d.reason ? d.reason : "";
}

}
