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

// Etapa 13 — per-sector phase CPU kinds (lib only; ¬WorldServer call sites).
enum class SectorPhaseKind : uint8_t {
  ObjectTick = 0, // Object::update of admitted master on anchor sector
  PhaseB = 1,     // OR + onInputNodeChange
  SectorCall = 2, // handler on target sector
  Census = 3,     // build sector slice / schedule share
  Batch = 4       // apply batch targeting the sector
};

static constexpr size_t SectorPhaseKindCount = 5;

struct SectorHeatMapCell {
  int32_t sx = 0;
  int32_t sy = 0;
  SectorHeatMapCellState state = SectorHeatMapCellState::Missing;
  float cpuTick = 0;   // seconds attributed this publish window
  float queueLoad = 0; // S2
  // Phase layer (etapa 13). Independent of worldThreadLoad / cpuTick rateio.
  std::array<float, SectorPhaseKindCount> phaseSeconds{};
};

// Capacity for P1 configurable viewport (MaxGridN^2). Keep in sync with MaxCells.
static constexpr size_t SectorHeatMapMaxCells = 16 * 16;

struct SectorHeatMapSnapshot {
  float worldThreadLoad = 0; // 0..1 fraction of ServerGlobalTimestep busy
  double updatedAt = 0;
  int32_t anchorX = 0;
  int32_t anchorY = 0;
  size_t gridN = 0;
  // Row-major, length gridN*gridN (<= MaxCells). Index = y * gridN + x.
  std::array<SectorHeatMapCell, SectorHeatMapMaxCells> cells{};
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
  // Viewport grid side length (sectors). Clamped to [MinGridN, MaxGridN].
  // OFF/clear resets to StubGridN (default).
  static size_t gridN();
  static void setGridN(size_t n);
  static void clear();

  // Returns false when OFF (never increments). When ON, reserved for callers
  // that only want a gate check without noting metrics.
  static bool trySample();
  static uint64_t sampleCount();

  // Accumulators. No-op when OFF. Notes, publish and clear share one mutex,
  // so a client-thread clear cannot race a world-thread or owner-thread note.
  static void noteWorldThreadLoad(float busyFraction01);
  static void noteSectorLoaded(int32_t sx, int32_t sy);
  static void noteSectorCpuTick(int32_t sx, int32_t sy, float seconds);
  // queueLoad weight (generation/prefetch queue). No-op when OFF.
  static void noteSectorQueueLoad(int32_t sx, int32_t sy, float weight);
  // Etapa 13 — attribute measured CPU seconds to (sx,sy,kind). No-op when OFF.
  // seconds < 0 increments negativeIgnored and leaves the cell unchanged.
  static void noteSectorPhase(int32_t sx, int32_t sy, SectorPhaseKind kind, double seconds);
  static uint64_t negativeIgnoredCount();
  // Builds viewport snapshot around anchor using current gridN, publishes, clears window.
  static void publishViewport(int32_t anchorX, int32_t anchorY);

  static Maybe<SectorHeatMapSnapshot> latest();
  // Reads phaseSeconds[kind] from the latest published cell (sx,sy). None if OFF / missing.
  static Maybe<float> latestPhaseSeconds(int32_t sx, int32_t sy, SectorPhaseKind kind);

  // Extra1 P3: paint scale from percentiles (anti-outlier). Pure / NoAssets-testable.
  // Defaults p5–p95 over the usable metric sample for the current viewport.
  struct PaintSpan {
    float lo = 0.0f;
    float hi = 0.0f;
    bool have = false;
  };
  static constexpr float PaintLowPercentile = 5.0f;
  static constexpr float PaintHighPercentile = 95.0f;
  // `values` unsorted sample of usable cell metrics (cpuTick or queueLoad).
  // Empty → have=false. Single sample → lo=hi=value.
  static PaintSpan paintPercentileSpan(float const* values, size_t count,
      float lowPercentile = PaintLowPercentile, float highPercentile = PaintHighPercentile);

  // StubGridN = default N (historical 8×8). MaxGridN raises capacity for P1.
  static constexpr size_t StubGridN = 8;
  static constexpr size_t MinGridN = 1;
  static constexpr size_t MaxGridN = 16;
  static constexpr size_t MaxCells = SectorHeatMapMaxCells;
};

static_assert(SectorHeatMapExtra::MaxCells == SectorHeatMapMaxCells, "heatmap cell capacity mismatch");
static_assert(SectorHeatMapExtra::MaxGridN * SectorHeatMapExtra::MaxGridN == SectorHeatMapExtra::MaxCells,
    "MaxCells must equal MaxGridN^2");

}
