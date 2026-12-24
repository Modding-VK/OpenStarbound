#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "StarGameTypes.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"
#include "StarLogicalGenerationMetrics.hpp"

namespace Star {

enum class WorldPerformanceCategory : size_t {
  Npc,
  Object,
  OtherEntities,
  WorldScripts,
  Generation,
  Storage,
  Other,
  Idle,
  Count
};

constexpr size_t WorldPerformanceCategoryCount = static_cast<size_t>(WorldPerformanceCategory::Count);
constexpr size_t WorldPerformanceTickHistory = 64;
// P0 / W1: named top offenders when /debug perf is on (WT restructure).
constexpr size_t WorldPerformanceSlowObjectTopN = 8;

// One slow Object update aggregate for the ~1 s performance window.
struct WorldPerformanceSlowObject {
  EntityId entityId = NullEntityId;
  String name;
  double maxMilliseconds = 0;
  double totalMilliseconds = 0;
  uint64_t hits = 0;
};

// Wall-clock diagnostics for one world and one bounded reporting window.
struct WorldPerformanceSnapshot {
  std::array<double, WorldPerformanceCategoryCount> seconds{};
  std::array<float, WorldPerformanceTickHistory> tickBusyMilliseconds{};
  std::array<WorldPerformanceSlowObject, WorldPerformanceSlowObjectTopN> slowObjects{};
  String worldId;
  double capturedAt = 0;
  double windowSeconds = 0;
  double busySeconds = 0;
  double idleSeconds = 0;
  double maximumTickMilliseconds = 0;
  double excessTickMilliseconds = 0;
  double oldestQueuedMilliseconds = 0;
  double maximumQueuedMilliseconds = 0;
  bool detailed = false;
  uint64_t ticks = 0;
  uint64_t overBudgetTicks = 0;
  uint64_t slowNpcUpdates = 0;
  uint64_t slowObjectUpdates = 0;
  size_t queuedSectors = 0;
  size_t prefetchedSectors = 0;
  size_t overdueSectors = 0;
  size_t peakQueuedSectors = 0;
  size_t lateCompletedSectors = 0;
  LogicalGenerationMetricsSnapshot generationMetrics;
};

// Accumulate a slow Object sample into the window top-N (by totalMilliseconds).
// Only called from WorldServerThread when /debug perf sampling is active.
void worldPerformanceNoteSlowObject(WorldPerformanceSnapshot& snapshot,
    EntityId entityId, String name, double elapsedSeconds);

// Only the local client requests sampling. Publishing once per window and
// periodic UI reads take a short lock; entity and sector work never takes it.
class WorldPerformanceOverlay {
public:
  static bool enabled();
  static bool detailed();
  static uint64_t generation();
  static void setEnabled(bool enabled);
  static void setDetailed(bool detailed);
  static void publish(WorldPerformanceSnapshot snapshot);
  static Maybe<WorldPerformanceSnapshot> latest(String const& worldId);
};

// OT-479 / sector-perf-parity: LocalShadow owner rows for /debug threads +
// compact /debug perf region busy lines. Publisher is WorldServer when
// worldThreading.regionOwnerThreadMetrics is true (default false).
struct RegionOwnerThreadSnapshot {
  String name;
  String worldId;
  String phase;
  unsigned regionX = 0;
  unsigned regionY = 0;
  uint64_t stubThreadId = 0;
  uint64_t appliedCommands = 0;
  uint64_t busyMicroseconds = 0;
  uint64_t waitMicroseconds = 0;
  uint64_t tickCount = 0;
  // Stub WorldPerformanceCategory seconds: Npc…Other stay 0; Other holds busy;
  // Idle holds wait-derived idle for the publish window (sim setorial incompleta).
  double busySeconds = 0;
  double idleSeconds = 0;
  double capturedAt = 0;
};

class RegionOwnerThreadOverlay {
public:
  static void publish(String worldId, std::vector<RegionOwnerThreadSnapshot> rows);
  static std::vector<RegionOwnerThreadSnapshot> latest(String const& worldId);
};

}
