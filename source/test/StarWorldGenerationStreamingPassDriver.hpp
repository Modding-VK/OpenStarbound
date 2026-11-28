#pragma once

#include "StarWorldGenerationPassHarness.hpp"
#include "StarWorldGenerationStreamingScenario.hpp"

#include <algorithm>
#include <stdexcept>
#include <vector>

namespace Star {

// Test-only multi-pass driver: feeds a fixed VAL-01 scenario into the pass
// harness window-by-window and builds an observed transcript. Virtual clock
// only — not WorldStorage streaming or wall-clock A/B.
struct WorldGenerationStreamingPassDriverResult {
  WorldGenerationStreamingTranscript transcript;
  unsigned passesRun = 0;
  unsigned harnessCompletions = 0;
  unsigned hotRevisitsRecorded = 0;
};

inline WorldGenerationStreamingPassDriverResult worldGenerationStreamingRunMultiPass(
    WorldGenerationStreamingScenario const& scenario, uint64_t budgetMilliseconds,
    WorldGenerationPassHarness::Options options = {}) {
  WorldGenerationStreamingPassDriverResult result;
  if (!scenario.valid() || budgetMilliseconds == 0)
    return result;

  options.budgetMilliseconds = budgetMilliseconds;
  WorldGenerationPassHarness harness;
  std::vector<WorldGenerationStreamingEvent> observed;
  std::vector<unsigned> completedOnce;

  auto windows = worldGenerationStreamingPassWindows(scenario, budgetMilliseconds);
  for (auto const& window : windows) {
    harness.advanceTo(window.windowStartMs);
    for (size_t index : window.arrivingWaypointIndexes) {
      auto const& waypoint = scenario.route[index];
      bool alreadyDone = std::find(completedOnce.begin(), completedOnce.end(), waypoint.sectorKey)
          != completedOnce.end();
      if (alreadyDone) {
        // HotRevisit: record without regenerating or re-completing in the harness.
        observed.push_back({waypoint.sectorKey, waypoint.arriveTickMs,
            WorldGenerationStreamingSectorOrigin::HotRevisit});
        ++result.hotRevisitsRecorded;
        continue;
      }
      if (!harness.hasRoot(waypoint.sectorKey))
        harness.add(waypoint.sectorKey, {}, waypoint.initialLevel);
    }

    auto passResult = harness.run(options);
    ++result.passesRun;
    for (unsigned key : passResult.completed) {
      bool previous = std::find(completedOnce.begin(), completedOnce.end(), key) != completedOnce.end();
      if (previous)
        throw std::logic_error("Pass harness completed a sector twice");
      observed.push_back({key, harness.now(), worldGenerationStreamingClassify(scenario, key, false)});
      completedOnce.push_back(key);
      ++result.harnessCompletions;
    }
  }

  // Drain remaining queued work with additional passes (same budget) until idle.
  while (!harness.empty()) {
    auto passResult = harness.run(options);
    ++result.passesRun;
    if (passResult.completed.empty() && passResult.levelsAdvanced == 0)
      break;
    for (unsigned key : passResult.completed) {
      bool previous = std::find(completedOnce.begin(), completedOnce.end(), key) != completedOnce.end();
      if (previous)
        throw std::logic_error("Pass harness completed a sector twice");
      observed.push_back({key, harness.now(), worldGenerationStreamingClassify(scenario, key, false)});
      completedOnce.push_back(key);
      ++result.harnessCompletions;
    }
  }

  result.transcript = worldGenerationStreamingObserveTranscript(scenario, observed);
  return result;
}

}
