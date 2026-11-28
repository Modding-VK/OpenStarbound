#pragma once

#include <cstddef>
#include <cstdint>

#include "StarWorldGenerationExecutiveScheduler.hpp"
#include "StarWorldGenerationExecutionProfile.hpp"
#include "StarWorldGenerationHardwareSelection.hpp"

namespace Star {

// CPU-05 shadow slice (H1+H5): capacity policy from executable demand / cost /
// render-GPU contention. Suggests park counts without resizing live pools or
// changing simulation dt.

enum class WorldGenerationResourceProfile : uint8_t {
  Balanced = 0,
  HighThroughput,
  Dynamic,
  Manual
};

struct WorldGenerationResourceObservation {
  size_t executableFrontier = 0;
  size_t mailboxDepth = 0;
  size_t retainedProducts = 0;
  uint64_t lastPassTicksSpent = 0;
  // 0 disables overrun-based shrinking.
  uint64_t targetPassTicks = 0;
  size_t renderBusyUnits = 0;
  size_t gpuBusyUnits = 0;
  size_t activeWorkers = 0;
  // Dynamic bias in [-100, 100]; positive prefers throughput.
  int32_t dynamicBias = 0;
  // Manual profile uses these as hard caps when non-zero.
  size_t manualMaxStarts = 0;
  size_t manualMaxDrain = 0;
};

struct WorldGenerationResourceSuggestion {
  WorldGenerationExecutivePassBudget budget;
  size_t parkWorkers = 0;
  bool preferDrain = false;
};

class WorldGenerationResourceGovernor {
public:
  explicit WorldGenerationResourceGovernor(WorldGenerationResourceProfile profile =
      WorldGenerationResourceProfile::Balanced);

  WorldGenerationResourceProfile profile() const;
  void setProfile(WorldGenerationResourceProfile profile);

  // Suggest pass budgets from observed demand and recent cost.
  WorldGenerationExecutivePassBudget suggest(WorldGenerationResourceObservation const& observation) const;
  // Extended suggestion including park/drain preference (CPU-05 50% sombra).
  WorldGenerationResourceSuggestion suggestDetailed(
      WorldGenerationResourceObservation const& observation) const;

private:
  WorldGenerationResourceProfile m_profile = WorldGenerationResourceProfile::Balanced;
};

// H5 CPU-05 cut: local governor advice from profile + observed demand/cost.
// Not a live WorkerPool resizer, ticket owner or publish authority.

enum class WorldGenerationGovernorAction : uint8_t {
  Hold = 0,
  GrowConcurrency,
  DrainWorkers,
  PreferCpuBackend,
  PreferGpuBackend,
  Count
};

enum class WorldGenerationGovernorDemand : uint8_t {
  None = 0,
  Visible,
  Speculative,
  Count
};

struct WorldGenerationGovernorObservation {
  WorldGenerationGovernorDemand demand = WorldGenerationGovernorDemand::None;
  double observedDeliveryMs = 0;
  double targetDeliveryMs = 0;
  size_t retainedResults = 0;
  size_t maxRetainedResults = 0;
  bool renderPressure = false;
  bool memoryPressure = false;
};

struct WorldGenerationGovernorAdvice {
  WorldGenerationGovernorAction action = WorldGenerationGovernorAction::Hold;
  WorldGenerationHardwareRoutingBackend preferredBackend = WorldGenerationHardwareRoutingBackend::Cpu;
  WorldGenerationExecutionProfile profile = WorldGenerationExecutionProfile::Balanced;
  bool allowsGrowth = false;
};

inline WorldGenerationGovernorAdvice adviseWorldGenerationResources(
    WorldGenerationProfileBinding const& binding,
    WorldGenerationGovernorObservation const& observation,
    WorldGenerationHardwareSelection const& hardware) noexcept {
  WorldGenerationGovernorAdvice advice;
  advice.profile = binding.conceptual;
  advice.preferredBackend = hardware.backend;
  advice.allowsGrowth = binding.conceptual == WorldGenerationExecutionProfile::HighThroughput
      || binding.conceptual == WorldGenerationExecutionProfile::DynamicBias;

  if (observation.memoryPressure || observation.renderPressure) {
    advice.action = WorldGenerationGovernorAction::DrainWorkers;
    advice.allowsGrowth = false;
    return advice;
  }

  if (observation.maxRetainedResults != 0
      && observation.retainedResults >= observation.maxRetainedResults) {
    advice.action = WorldGenerationGovernorAction::DrainWorkers;
    advice.allowsGrowth = false;
    return advice;
  }

  if (hardware.backend == WorldGenerationHardwareRoutingBackend::Cpu
      && binding.allowsGpuSelection
      && hardware.reason == WorldGenerationHardwareSelectionReason::DeadlinePrefersCpu) {
    advice.action = WorldGenerationGovernorAction::PreferCpuBackend;
    return advice;
  }

  if (hardware.backend == WorldGenerationHardwareRoutingBackend::Gpu) {
    advice.action = WorldGenerationGovernorAction::PreferGpuBackend;
    return advice;
  }

  bool demand = observation.demand == WorldGenerationGovernorDemand::Visible
      || observation.demand == WorldGenerationGovernorDemand::Speculative;
  bool slow = observation.targetDeliveryMs > 0
      && observation.observedDeliveryMs > observation.targetDeliveryMs;
  if (demand && slow && advice.allowsGrowth) {
    advice.action = WorldGenerationGovernorAction::GrowConcurrency;
    return advice;
  }

  advice.action = WorldGenerationGovernorAction::Hold;
  return advice;
}

}
