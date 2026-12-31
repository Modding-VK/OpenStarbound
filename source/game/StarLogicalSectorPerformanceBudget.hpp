#pragma once

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace Star {

// Pure SectorThreadTerrain budget. Inputs are performanceMode and core count.
// sectorWorkers is not an input: it stays on the legacy single queue.
//
// Slice 3: a published region pass reads regionPassDeadlineMilliseconds from
// this function. A newly created WorldGenerator sizes its template compute
// pool from computeLeases. A later performanceMode change does not rebuild a
// pool that is already in use. sectorWorkers stays on the legacy queue.
//
// Deadlines scale from the current 4 ms region pass with the same default
// ratios the legacy queue already uses (base 12 ms, adaptive/dynamic cap 24 ms,
// aggressive cap 36 ms). This function has no queue depth or update elapsed
// time, so it returns those static defaults.
//
// Compute leases stay at least 1, never above core count, and never above
// LogicalSectorMaximumComputeLeases (8), the current template-pool hard cap.
// legacy is the most contained profile: base
// deadline and a lease ceiling of 1. adaptive, aggressive and dynamic keep
// the current hardware ceiling min(cores, 8). Unknown mode strings use the
// legacy profile. A core count of 0 is treated as 1.
struct LogicalSectorPerformanceBudget {
  unsigned regionPassDeadlineMilliseconds = 4;
  std::size_t computeLeases = 1;
};

inline constexpr unsigned LogicalSectorLegacyRegionPassDeadlineMilliseconds = 4;
inline constexpr unsigned LogicalSectorAdaptiveRegionPassDeadlineMilliseconds = 8;
inline constexpr unsigned LogicalSectorAggressiveRegionPassDeadlineMilliseconds = 12;
inline constexpr unsigned LogicalSectorDynamicRegionPassDeadlineMilliseconds = 8;
inline constexpr std::size_t LogicalSectorMaximumComputeLeases = 8;

inline std::string_view canonicalLogicalSectorPerformanceMode(std::string_view performanceMode) {
  if (performanceMode == "adaptive")
    return "adaptive";
  if (performanceMode == "aggressive")
    return "aggressive";
  if (performanceMode == "dynamic")
    return "dynamic";
  return "legacy";
}

inline unsigned logicalSectorRegionPassDeadlineMilliseconds(std::string_view performanceMode) {
  auto const mode = canonicalLogicalSectorPerformanceMode(performanceMode);
  if (mode == "aggressive")
    return LogicalSectorAggressiveRegionPassDeadlineMilliseconds;
  if (mode == "adaptive")
    return LogicalSectorAdaptiveRegionPassDeadlineMilliseconds;
  if (mode == "dynamic")
    return LogicalSectorDynamicRegionPassDeadlineMilliseconds;
  return LogicalSectorLegacyRegionPassDeadlineMilliseconds;
}

inline std::size_t logicalSectorComputeLeaseCeiling(std::string_view performanceMode) {
  if (canonicalLogicalSectorPerformanceMode(performanceMode) == "legacy")
    return 1;
  return LogicalSectorMaximumComputeLeases;
}

inline std::size_t logicalSectorComputeLeases(std::string_view performanceMode, std::size_t coreCount) {
  std::size_t const cores = coreCount == 0 ? 1 : coreCount;
  std::size_t const hardware = std::clamp(cores, std::size_t{1}, LogicalSectorMaximumComputeLeases);
  return std::min(hardware, logicalSectorComputeLeaseCeiling(performanceMode));
}

inline LogicalSectorPerformanceBudget logicalSectorPerformanceBudget(
    std::string_view performanceMode, std::size_t coreCount) {
  LogicalSectorPerformanceBudget budget;
  budget.regionPassDeadlineMilliseconds = logicalSectorRegionPassDeadlineMilliseconds(performanceMode);
  budget.computeLeases = logicalSectorComputeLeases(performanceMode, coreCount);
  return budget;
}

}
