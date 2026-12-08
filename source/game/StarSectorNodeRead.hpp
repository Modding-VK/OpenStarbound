#pragma once

#include <cstdint>

#include "StarVector.hpp"
#include "StarMap.hpp"
#include "StarList.hpp"

namespace Star {

// Etapa 5 — vanilla node level read (pure). W-object-5 is integrator-only.

struct SectorNodeRead {
  // Publish from previous Fase B. Immutable during Object::update.
  HashMap<Vec2I, List<bool>> inputLevel;
  HashMap<Vec2I, List<bool>> inputStale;
};

bool readInput(SectorNodeRead const& r, Vec2I tile, uint16_t node, bool* staleOut);
bool readOwnOutput(List<bool> const& localOutputs, uint16_t node);

// Branch helper so Object.cpp W-object-5 can be one line; modeOff never touches the map.
template <typename LegacyFn, typename SectorFn>
bool selectInput(bool modeOff, LegacyFn legacy, SectorFn sector) {
  if (modeOff)
    return legacy();
  return sector();
}

}
