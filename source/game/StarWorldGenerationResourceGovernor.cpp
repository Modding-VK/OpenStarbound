#include "StarMathCommon.hpp"
#include "StarWorldGenerationResourceGovernor.hpp"

namespace Star {

WorldGenerationResourceGovernor::WorldGenerationResourceGovernor(WorldGenerationResourceProfile profile)
  : m_profile(profile) {}

WorldGenerationResourceProfile WorldGenerationResourceGovernor::profile() const {
  return m_profile;
}

void WorldGenerationResourceGovernor::setProfile(WorldGenerationResourceProfile profile) {
  m_profile = profile;
}

WorldGenerationExecutivePassBudget WorldGenerationResourceGovernor::suggest(
    WorldGenerationResourceObservation const& observation) const {
  return suggestDetailed(observation).budget;
}

WorldGenerationResourceSuggestion WorldGenerationResourceGovernor::suggestDetailed(
    WorldGenerationResourceObservation const& observation) const {
  WorldGenerationResourceSuggestion suggestion;
  size_t baseStarts = 1;
  size_t drainBase = 16;

  if (m_profile == WorldGenerationResourceProfile::HighThroughput) {
    baseStarts = 4;
    drainBase = 64;
  } else if (m_profile == WorldGenerationResourceProfile::Dynamic) {
    int32_t bias = observation.dynamicBias;
    if (bias > 100)
      bias = 100;
    if (bias < -100)
      bias = -100;
    baseStarts = bias >= 0 ? (size_t)(2 + bias / 50) : 1;
    drainBase = bias >= 0 ? (size_t)(32 + bias) : 16;
  } else if (m_profile == WorldGenerationResourceProfile::Manual) {
    suggestion.budget.maxStarts = observation.manualMaxStarts;
    suggestion.budget.maxDrainMessages = observation.manualMaxDrain ? observation.manualMaxDrain : 16;
    suggestion.preferDrain = observation.mailboxDepth > 0;
    if (observation.activeWorkers > suggestion.budget.maxStarts)
      suggestion.parkWorkers = observation.activeWorkers - suggestion.budget.maxStarts;
    return suggestion;
  }

  suggestion.budget.maxDrainMessages = observation.mailboxDepth == 0
      ? drainBase
      : min(drainBase, max<size_t>(observation.mailboxDepth, 1));
  suggestion.preferDrain = observation.mailboxDepth > 0;

  size_t starts = min(baseStarts, observation.executableFrontier);
  if (observation.targetPassTicks != 0 && observation.lastPassTicksSpent > observation.targetPassTicks)
    starts = min<size_t>(starts, 1);
  if (observation.retainedProducts > 32)
    starts = min<size_t>(starts, 1);
  // Render/GPU contention: shrink starts when combined load is high.
  size_t contention = observation.renderBusyUnits + observation.gpuBusyUnits;
  if (contention >= 8)
    starts = min<size_t>(starts, 1);
  else if (contention >= 4)
    starts = min<size_t>(starts, 2);

  suggestion.budget.maxStarts = starts;
  if (observation.activeWorkers > starts)
    suggestion.parkWorkers = observation.activeWorkers - starts;
  return suggestion;
}

}
