#pragma once

#include <cstddef>
#include <cstdint>

namespace Star {

// Extra 1 — Sector heat map debug panel (branch-only; ¬absorb until GO).
// Flag OFF by default. OFF = zero Extra sampling and cleared stub state.
enum class SectorHeatMapView : uint8_t {
  CpuTick = 0,
  Queue = 1
};

class SectorHeatMapExtra {
public:
  static bool enabled();
  // ON opens panel gate; OFF closes and clears Extra stub state.
  static void setEnabled(bool enabled);
  static SectorHeatMapView view();
  static void setView(SectorHeatMapView view);
  static void clear();

  // S0: no real hooks. Returns false when OFF (and never increments).
  // When ON, still no sampling in S0 — stub only.
  static bool trySample();
  static uint64_t sampleCount();

  // Stub grid size for the S0 panel (N×N sectors around anchor).
  static constexpr size_t StubGridN = 8;
};

}
