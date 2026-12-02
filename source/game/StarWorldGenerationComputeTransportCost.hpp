#pragma once

#include "StarWorldGenerationCompute.hpp"

namespace Star {

// GPU-05 / m50 transport cost (limited, cloud-safe):
// Estimate or record upload/dispatch/fence/readback costs for backend choice.
// DenseUint32 not admitted here (preparation path only via Admission).
// H4 m50 claimed; SelectionQuery wraps this model for H5 consumers.
// Not GPU-05 acceptance and not H4 75%.

struct WorldGenerationComputeTransportCostSample {
  size_t wordCount = 0;
  uint64_t uploadBytes = 0;
  uint64_t downloadBytes = 0;
  uint64_t uploadUs = 0;
  uint64_t dispatchUs = 0;
  uint64_t fenceUs = 0;
  uint64_t readbackUs = 0;
  uint64_t cpuUs = 0;
  // true when timings came from a probe/runtime observation (not pure model).
  bool measured = false;
};

struct WorldGenerationComputeTransportCostDecision {
  WorldGenerationComputeBackend backend = WorldGenerationComputeBackend::CpuReference;
  uint64_t costScore = 0; // predicted GPU wall us (transport+dispatch) or CPU us
  uint64_t predictedCpuUs = 0;
  uint64_t predictedGpuUs = 0;
  char const* reason = "uninitialized";
  bool usedMeasuredSample = false;
};

class WorldGenerationComputeTransportCostModel {
public:
  // Model coefficients (us per word / fixed us). Tunable; not production calibration.
  static constexpr uint64_t CpuUsPerWord = 2ull;
  static constexpr uint64_t UploadUsPerWord = 1ull;
  static constexpr uint64_t ReadbackUsPerWord = 1ull;
  static constexpr uint64_t DispatchBaseUs = 40ull;
  static constexpr uint64_t FenceBaseUs = 10ull;
  static constexpr size_t BytesPerWord = sizeof(uint32_t);

  WorldGenerationComputeTransportCostModel() = default;

  static WorldGenerationComputeTransportCostSample estimate(size_t wordCount) noexcept;

  // Prefer GPU when predictedGpuUs * hysteresis < predictedCpuUs (or measured).
  static constexpr uint64_t HysteresisNum = 5ull; // GPU must be < 5/4 of CPU
  static constexpr uint64_t HysteresisDen = 4ull;

  void recordSample(WorldGenerationComputeTransportCostSample sample) noexcept;
  WorldGenerationComputeTransportCostSample const& lastSample() const noexcept {
    return m_last;
  }
  bool hasMeasuredSample() const noexcept { return m_last.measured; }
  size_t clear() noexcept;

  WorldGenerationComputeTransportCostDecision chooseBackend(
      WorldGenerationComputeCapabilities const& capabilities, size_t wordCount,
      bool preferLowLatency, bool gpuFenceRehearsal) const noexcept;

  static char const* decisionReason(WorldGenerationComputeTransportCostDecision const& d) noexcept;

private:
  WorldGenerationComputeTransportCostSample m_last{};
};

}
