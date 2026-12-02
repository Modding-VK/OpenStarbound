#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "StarMaybe.hpp"

namespace Star {

// Extra 1 — Sector heat map debug panel (branch-only; ¬absorb until GO).
// Flag OFF by default. OFF = zero Extra sampling and cleared state.
enum class SectorHeatMapView : uint8_t {
  CpuTick = 0,
  Queue = 1
};

// Extra 4 — sectors panel dock without mouse coords.
enum class SectorHeatMapDock : uint8_t {
  Right = 0,
  Left = 1
};

enum class SectorHeatMapCellState : uint8_t {
  Missing = 0,
  Unloaded = 1,
  Loaded = 2
};

struct SectorHeatMapCell {
  int32_t sx = 0;
  int32_t sy = 0;
  SectorHeatMapCellState state = SectorHeatMapCellState::Missing;
  float cpuTick = 0;   // seconds attributed this publish window
  float queueLoad = 0; // S2
};

struct SectorHeatMapSnapshot {
  float worldThreadLoad = 0; // 0..1 fraction of ServerGlobalTimestep busy
  double updatedAt = 0;
  int32_t anchorX = 0;
  int32_t anchorY = 0;
  size_t gridN = 0;
  // Row-major, length gridN*gridN. Index = y * gridN + x.
  std::array<SectorHeatMapCell, 64> cells{};
};

class SectorHeatMapExtra {
public:
  static bool enabled();
  // ON opens panel gate; OFF closes and clears Extra state (zero samples).
  static void setEnabled(bool enabled);
  static SectorHeatMapView view();
  static void setView(SectorHeatMapView view);
  static SectorHeatMapDock dock();
  static void setDock(SectorHeatMapDock dock);
  static void clear();

  // Returns false when OFF (never increments). When ON, reserved for callers
  // that only want a gate check without noting metrics.
  static bool trySample();
  static uint64_t sampleCount();

  // World-thread only accumulators — no-op when OFF.
  static void noteWorldThreadLoad(float busyFraction01);
  static void noteSectorLoaded(int32_t sx, int32_t sy);
  static void noteSectorCpuTick(int32_t sx, int32_t sy, float seconds);
  // queueLoad weight (generation/prefetch queue). No-op when OFF.
  static void noteSectorQueueLoad(int32_t sx, int32_t sy, float weight);
  // Builds viewport snapshot around anchor, publishes for UI, clears window.
  static void publishViewport(int32_t anchorX, int32_t anchorY);

  static Maybe<SectorHeatMapSnapshot> latest();

  static constexpr size_t StubGridN = 8;
  static constexpr size_t MaxCells = StubGridN * StubGridN;
};

}
