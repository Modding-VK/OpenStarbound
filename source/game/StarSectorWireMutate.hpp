#pragma once

#include <cstdint>

#include "StarSectorObjectTick.hpp"
#include "StarWiring.hpp"
#include "StarJson.hpp"
#include "StarList.hpp"

namespace Star {

// Etapa 6 — wire binding helpers (pure). W-api / W-object-6 are integrator windows.
// WirePeerSlot: same shape as etapa 2 publish / 3b peer (guarded; tip may already define it).

#ifndef STAR_WIRE_PEER_SLOT_DEFINED
#define STAR_WIRE_PEER_SLOT_DEFINED
struct WirePeerSlot {
  int64_t entityId = 0;
  uint16_t nodeIndex = 0;
  int32_t sectorX = 0;
  int32_t sectorY = 0;
  bool stale = true;
};
#endif

enum class WireMutateOp : uint8_t { Connect, Disconnect };

struct WireMutateIntent {
  uint64_t step = 0;
  int64_t sourceEntityId = 0;
  SectorIndex sourceSector;
  WireMutateOp op = WireMutateOp::Connect;
  Vec2I localTile;
  uint16_t localNode = 0;
  Vec2I remoteTile;
  uint16_t remoteNode = 0;
  WireDirection direction = WireDirection::Input;
};

struct IdTable {
  JsonArray ids;
  uint32_t omitted = 0;
};

struct WireMutateQueue {
  List<WireMutateIntent> items;
  uint32_t rejected = 0;
  uint32_t capPerSource = 64;
};

IdTable idsForLua(List<WirePeerSlot> const& slots);
bool enqueueWire(WireMutateQueue& q, WireMutateIntent intent);
List<WireMutateIntent> drainWire(WireMutateQueue& q);

template <typename DirectFn>
void dispatchWire(
    bool modeOff, bool admitted, WireMutateIntent intent, DirectFn directMutate, WireMutateQueue& queue) {
  if (modeOff || !admitted) {
    directMutate(intent);
    return;
  }
  enqueueWire(queue, std::move(intent));
}

}
