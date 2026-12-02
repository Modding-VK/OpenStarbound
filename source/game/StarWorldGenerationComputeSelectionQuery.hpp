#pragma once

#include "StarWorldGenerationCompute.hpp"
#include "StarWorldGenerationComputeGl.hpp"
#include "StarWorldGenerationComputeTransportCost.hpp"

namespace Star {

// H4-owned selection surface for H5 GPU-05 (cloud-safe):
// Convert GL wall-clock transport timing into a cost sample and query
// CPU vs GPU with the existing transport-cost hysteresis model.
//
// Not GPU-05 acceptance. Not H4 75%. DenseUint32 not admitted here.
// Product share remains opt-in default-off (this API never activates share).

struct WorldGenerationComputeSelectionOffer {
  size_t wordCount = 0;
  bool preferLowLatency = false;
  bool gpuFenceRehearsal = false;
  WorldGenerationComputeCapabilities capabilities{};
  // When non-null, recorded into the model before chooseBackend.
  WorldGenerationComputeTransportCostSample const* measuredSample = nullptr;
  // When true and measuredSample is null, ingest GlDevice::lastTransportTiming()
  // if valid (same wordCount preferred; otherwise still records if valid).
  bool ingestLastGlTiming = false;
};

struct WorldGenerationComputeSelectionRecord {
  WorldGenerationComputeTransportCostDecision decision{};
  WorldGenerationComputeTransportCostSample sampleUsed{};
  bool ingestedGlTiming = false;
  bool usedMeasuredSample = false;
  bool refusedInvalidOffer = false;
  char const* surface = "h4_selection_query";
};

class WorldGenerationComputeSelectionQuery {
public:
  // Map Desktop/probe GL stage timings → transport cost sample (measured=true when valid).
  static WorldGenerationComputeTransportCostSample sampleFromGlTiming(
      WorldGenerationComputeGlTransportTiming const& timing) noexcept;

  // Record lastTransportTiming into model when timing.valid. Returns true if recorded.
  static bool ingestLastGlTiming(WorldGenerationComputeTransportCostModel& model) noexcept;

  // Ephemeral model: optional measuredSample / ingestLastGlTiming, then chooseBackend.
  static WorldGenerationComputeSelectionRecord evaluate(
      WorldGenerationComputeSelectionOffer const& offer) noexcept;

  // Mutating path for Runtime/Admission-backed models (records sample then decides).
  static WorldGenerationComputeSelectionRecord query(
      WorldGenerationComputeTransportCostModel& model,
      WorldGenerationComputeSelectionOffer const& offer) noexcept;

  static char const* contractMarker() noexcept {
    return "gpu05_h4_selection_query_surface";
  }
};

}
