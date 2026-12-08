#pragma once

#include "StarSectorObjectTick.hpp"
#include "StarWiring.hpp"
#include "StarJson.hpp"
#include "StarList.hpp"

namespace Star {

// Etapa 6 — wire binding helpers (pure). W-api / W-object-6 are integrator windows.
// WirePeerSlot mirrors etapa 2 publish header fields (entityId, node, sector, stale).

struct WirePeerSlot {
  int64 entityId = 0;
  uint16_t nodeIndex = 0;
  int32 sectorX = 0;
  int32 sectorY = 0;
  bool stale = true;
};

enum class WireMutateOp : uint8_t { Connect, Disconnect };

struct WireMutateIntent {
  uint64 step = 0;
  int64 sourceEntityId = 0;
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
  uint32 omitted = 0;
};

struct WireMutateQueue {
  List<WireMutateIntent> items;
  uint32 rejected = 0;
  uint32 capPerSource = 64;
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
