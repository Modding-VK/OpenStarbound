#pragma once

#include <cstdint>

#include "StarVector.hpp"
#include "StarMap.hpp"
#include "StarList.hpp"

namespace Star {

// Etapa 5 — vanilla node level read (pure). W-object-5 is integrator-only.

struct SectorNodeRead {
  // Last known input levels published for sector-owned scripts.
  // Immutable during Object::update.
  HashMap<Vec2I, List<bool>> inputLevel;
  HashMap<Vec2I, List<bool>> inputStale;
};

bool readInput(SectorNodeRead const& r, Vec2I tile, uint16_t node, bool* staleOut);
bool readOwnOutput(List<bool> const& localOutputs, uint16_t node);

// True when the prior holds an entry for this tile+node (Fase B published it
// at least once). Missing entries are the #331 residual / legacy cold-start.
bool hasPublishedInput(SectorNodeRead const& r, Vec2I tile, uint16_t node);

// Sector-owned script read with cold-start: a published prior entry wins
// (including a stable false). A never-published tile/node falls back to
// localLevel so legacy wired Objects keep working without a re-wire ritual.
bool readInputColdStart(SectorNodeRead const& r, Vec2I tile, uint16_t node, bool localLevel,
    bool* staleOut);

// Fase B emits an InputChange only when a level changes. Copy the last
// committed snapshot into the step accumulator before overlaying those
// changes, so a stable true level stays readable on the next sector-owned
// tick. A missing tile still reads false from readInput; scripts use
// readInputColdStart to fall back to the local WireProcessor state.
void seedNodeReadFromPrior(SectorNodeRead& accum, SectorNodeRead const& prior);

// Overlay one Fase B input change. Resizes a new tile the same way the
// previous merge did: missing levels start false, missing stale flags start true.
void writeNodeLevel(SectorNodeRead& dst, Vec2I tile, uint16_t node, bool level, bool stale);

// Branch helper so Object.cpp W-object-5 can be one line; modeOff never touches the map.
template <typename LegacyFn, typename SectorFn>
bool selectInput(bool modeOff, LegacyFn legacy, SectorFn sector) {
  if (modeOff)
    return legacy();
  return sector();
}

}
