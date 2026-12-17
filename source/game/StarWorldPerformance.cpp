#include "StarWorldPerformance.hpp"
#include "StarMathCommon.hpp"
#include "StarTime.hpp"

#include <atomic>
#include <map>
#include <mutex>
#include <utility>

namespace Star {

namespace {
std::atomic<bool> overlayEnabled{false};
std::atomic<bool> overlayDetailed{false};
std::atomic<uint64_t> overlayGeneration{0};
std::mutex snapshotMutex;
std::map<String, WorldPerformanceSnapshot> snapshots;

std::mutex regionOwnerMutex;
std::map<String, std::pair<double, std::vector<RegionOwnerThreadSnapshot>>> regionOwnerRows;
}

void worldPerformanceNoteSlowObject(WorldPerformanceSnapshot& snapshot,
    EntityId entityId, String name, double elapsedSeconds) {
  if (entityId == NullEntityId || elapsedSeconds <= 0.0)
    return;

  double milliseconds = elapsedSeconds * 1000.0;
  for (auto& entry : snapshot.slowObjects) {
    if (entry.entityId == entityId) {
      entry.hits += 1;
      entry.totalMilliseconds += milliseconds;
      entry.maxMilliseconds = max(entry.maxMilliseconds, milliseconds);
      if (!name.empty())
        entry.name = std::move(name);
      return;
    }
  }

  for (auto& entry : snapshot.slowObjects) {
    if (entry.entityId == NullEntityId) {
      entry.entityId = entityId;
      entry.name = std::move(name);
      entry.maxMilliseconds = milliseconds;
      entry.totalMilliseconds = milliseconds;
      entry.hits = 1;
      return;
    }
  }

  size_t weakest = 0;
  for (size_t i = 1; i < snapshot.slowObjects.size(); ++i) {
    if (snapshot.slowObjects[i].totalMilliseconds < snapshot.slowObjects[weakest].totalMilliseconds)
      weakest = i;
  }
  if (milliseconds <= snapshot.slowObjects[weakest].totalMilliseconds)
    return;

  auto& entry = snapshot.slowObjects[weakest];
  entry.entityId = entityId;
  entry.name = std::move(name);
  entry.maxMilliseconds = milliseconds;
  entry.totalMilliseconds = milliseconds;
  entry.hits = 1;
}

bool WorldPerformanceOverlay::enabled() {
  return overlayEnabled.load(std::memory_order_relaxed);
}

bool WorldPerformanceOverlay::detailed() {
  return overlayDetailed.load(std::memory_order_relaxed);
}

uint64_t WorldPerformanceOverlay::generation() {
  return overlayGeneration.load(std::memory_order_relaxed);
}

void WorldPerformanceOverlay::setEnabled(bool enabled) {
  if (overlayEnabled.exchange(enabled, std::memory_order_relaxed) != enabled) {
    overlayGeneration.fetch_add(1, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(snapshotMutex);
    snapshots.clear();
  }
}

void WorldPerformanceOverlay::setDetailed(bool detailed) {
  if (overlayDetailed.exchange(detailed, std::memory_order_relaxed) != detailed) {
    overlayGeneration.fetch_add(1, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(snapshotMutex);
    snapshots.clear();
  }
}

void WorldPerformanceOverlay::publish(WorldPerformanceSnapshot snapshot) {
  if (!enabled())
    return;

  std::lock_guard<std::mutex> lock(snapshotMutex);
  if (!enabled())
    return;

  for (auto it = snapshots.begin(); it != snapshots.end();) {
    if (snapshot.capturedAt - it->second.capturedAt > 3.0)
      it = snapshots.erase(it);
    else
      ++it;
  }
  snapshots[snapshot.worldId] = std::move(snapshot);
  while (snapshots.size() > 16) {
    auto oldest = snapshots.begin();
    for (auto it = snapshots.begin(); it != snapshots.end(); ++it) {
      if (it->second.capturedAt < oldest->second.capturedAt)
        oldest = it;
    }
    snapshots.erase(oldest);
  }
}

Maybe<WorldPerformanceSnapshot> WorldPerformanceOverlay::latest(String const& worldId) {
  if (!enabled())
    return {};

  std::lock_guard<std::mutex> lock(snapshotMutex);
  auto it = snapshots.find(worldId);
  if (it == snapshots.end() || Time::monotonicTime() - it->second.capturedAt > 3.0)
    return {};
  return it->second;
}

void RegionOwnerThreadOverlay::publish(String worldId, std::vector<RegionOwnerThreadSnapshot> rows) {
  double now = Time::monotonicTime();
  for (auto& row : rows) {
    if (row.worldId.empty())
      row.worldId = worldId;
    if (row.capturedAt <= 0)
      row.capturedAt = now;
  }
  std::lock_guard<std::mutex> lock(regionOwnerMutex);
  for (auto it = regionOwnerRows.begin(); it != regionOwnerRows.end();) {
    if (now - it->second.first > 3.0)
      it = regionOwnerRows.erase(it);
    else
      ++it;
  }
  regionOwnerRows[std::move(worldId)] = {now, std::move(rows)};
  while (regionOwnerRows.size() > 16) {
    auto oldest = regionOwnerRows.begin();
    for (auto it = regionOwnerRows.begin(); it != regionOwnerRows.end(); ++it) {
      if (it->second.first < oldest->second.first)
        oldest = it;
    }
    regionOwnerRows.erase(oldest);
  }
}

std::vector<RegionOwnerThreadSnapshot> RegionOwnerThreadOverlay::latest(String const& worldId) {
  std::lock_guard<std::mutex> lock(regionOwnerMutex);
  auto it = regionOwnerRows.find(worldId);
  if (it == regionOwnerRows.end() || Time::monotonicTime() - it->second.first > 3.0)
    return {};
  return it->second.second;
}

}
