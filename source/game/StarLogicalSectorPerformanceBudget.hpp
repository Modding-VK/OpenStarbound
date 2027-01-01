#pragma once

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace Star {

// Pure SectorThreadTerrain budget. Inputs are performanceMode and core count.
// sectorWorkers is not an input: it stays on the legacy single queue.
//
// Slice 3: a published region pass reads regionPassDeadlineMilliseconds from
// this function. WorldGenerator sizes template compute leases from
// computeLeases and refreshes that limit when performanceMode changes.
// sectorWorkers stays on the preview-off queue. The pool may resize when the
// mode or the worker count changes and no pool job is active.
//
// Deadlines scale from the current 4 ms region pass with the same default
// ratios the legacy queue already uses (base 12 ms, adaptive/dynamic cap 24 ms,
// aggressive cap 36 ms). This function has no queue depth or update elapsed
// time, so it returns those static defaults.
//
// Compute leases stay at least 1, never above the in-flight ceiling, and never
// above LogicalSectorMaximumComputeLeases (8), the template-pool memory bound
// already measured for this project. They are not a C2ME worker count.
//
// The in-flight ceiling is the work that may generate or load at once. It is
// the core count minus reservedSystemWorkers (default 1), and at least 1, so
// the world tick and the client keep a core. legacy stays the contained
// profile: deadline 4 ms, one compute lease, and one region advance in flight.
// adaptive, aggressive and dynamic use the reservation ceiling. Unknown mode
// strings use the legacy profile. A core count of 0 is treated as 1.
//
// Pool workers, compute leases and region threads are separate counts. The
// region thread count still follows the published regions. The ceiling limits
// how many of those threads generate or load at the same time.
struct LogicalSectorPerformanceBudget {
  unsigned regionPassDeadlineMilliseconds = 4;
  std::size_t computeLeases = 1;
  std::size_t inFlightCeiling = 1;
  std::size_t regionAdvanceCeiling = 1;
  std::size_t reservedCores = 0;
};

inline constexpr unsigned LogicalSectorDefaultReservedSystemWorkers = 1;
// Previous process-local pool bound. It is a memory cap already in this code,
// not the reservation ceiling and not a C2ME number.
inline constexpr unsigned LogicalSectorPoolMemoryCap = 32;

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

inline std::size_t logicalSectorCoreCount(std::size_t coreCount) {
  return coreCount == 0 ? 1 : coreCount;
}

inline std::size_t logicalSectorReservedCores(
    std::size_t coreCount, std::size_t reservedSystemWorkers = LogicalSectorDefaultReservedSystemWorkers) {
  std::size_t const cores = logicalSectorCoreCount(coreCount);
  if (cores <= 1)
    return 0;
  return std::min(reservedSystemWorkers, cores - 1);
}

// Generation and load in flight. Leaves reserved cores for the tick and the client.
inline std::size_t logicalSectorInFlightCeiling(
    std::size_t coreCount, std::size_t reservedSystemWorkers = LogicalSectorDefaultReservedSystemWorkers) {
  std::size_t const cores = logicalSectorCoreCount(coreCount);
  return cores - logicalSectorReservedCores(cores, reservedSystemWorkers);
}

inline std::size_t logicalSectorComputeLeaseCeiling(std::string_view performanceMode) {
  if (canonicalLogicalSectorPerformanceMode(performanceMode) == "legacy")
    return 1;
  return LogicalSectorMaximumComputeLeases;
}

inline std::size_t logicalSectorComputeLeases(
    std::string_view performanceMode, std::size_t coreCount,
    std::size_t reservedSystemWorkers = LogicalSectorDefaultReservedSystemWorkers) {
  std::size_t const ceiling = logicalSectorInFlightCeiling(coreCount, reservedSystemWorkers);
  return std::min(ceiling, logicalSectorComputeLeaseCeiling(performanceMode));
}

inline std::size_t logicalSectorRegionAdvanceCeiling(
    std::string_view performanceMode, std::size_t coreCount,
    std::size_t reservedSystemWorkers = LogicalSectorDefaultReservedSystemWorkers) {
  if (canonicalLogicalSectorPerformanceMode(performanceMode) == "legacy")
    return 1;
  return logicalSectorInFlightCeiling(coreCount, reservedSystemWorkers);
}

inline LogicalSectorPerformanceBudget logicalSectorPerformanceBudget(
    std::string_view performanceMode, std::size_t coreCount,
    std::size_t reservedSystemWorkers = LogicalSectorDefaultReservedSystemWorkers) {
  LogicalSectorPerformanceBudget budget;
  budget.regionPassDeadlineMilliseconds = logicalSectorRegionPassDeadlineMilliseconds(performanceMode);
  budget.reservedCores = logicalSectorReservedCores(coreCount, reservedSystemWorkers);
  budget.inFlightCeiling = logicalSectorInFlightCeiling(coreCount, reservedSystemWorkers);
  budget.computeLeases = logicalSectorComputeLeases(performanceMode, coreCount, reservedSystemWorkers);
  budget.regionAdvanceCeiling = logicalSectorRegionAdvanceCeiling(performanceMode, coreCount, reservedSystemWorkers);
  return budget;
}

// WorldSectorGeneration size. sectorWorkers 0 in legacy leaves the pool at 0.
// An explicit count stays available for A/B tests, then the reservation
// ceiling and the previous memory cap of 32 both apply.
inline unsigned logicalSectorGenerationWorkerCount(
    unsigned sectorWorkers, std::string_view performanceMode, unsigned hardwareWorkers,
    unsigned reservedSystemWorkers = LogicalSectorDefaultReservedSystemWorkers,
    unsigned maximumWorkers = 0) {
  unsigned const hardware = std::max(1u, hardwareWorkers);
  auto const ceiling = static_cast<unsigned>(logicalSectorInFlightCeiling(hardware, reservedSystemWorkers));
  unsigned workers = sectorWorkers;
  auto const mode = canonicalLogicalSectorPerformanceMode(performanceMode);
  if (workers == 0 && mode != "legacy") {
    unsigned const reserved = static_cast<unsigned>(logicalSectorReservedCores(hardware, reservedSystemWorkers));
    workers = std::max(1u, hardware - reserved);
    if (maximumWorkers != 0)
      workers = std::min(workers, maximumWorkers);
  }
  workers = std::min(workers, LogicalSectorPoolMemoryCap);
  if (workers > ceiling)
    workers = ceiling;
  return workers;
}

}
