#pragma once

#include <cstddef>
#include <cstdint>

#include "StarWorldGenerationExecutiveScheduler.hpp"

namespace Star {

// CPU-05 shadow slice: capacity policy from executable demand / cost /
// render-GPU contention. Suggests park counts without resizing live pools.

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

}
