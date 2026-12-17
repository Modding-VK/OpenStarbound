#pragma once

#include <cstdint>

#include "StarSectorObjectTick.hpp"
#include "StarSectorWirePublish.hpp" // WirePeerSlot (etapa 2) — do not redefine here
#include "StarWiring.hpp"
#include "StarJson.hpp"
#include "StarList.hpp"

namespace Star {

// Etapa 6 — wire binding helpers (pure). W-api / W-object-6 are integrator windows.
// WirePeerSlot comes from StarSectorWirePublish.hpp (canonical etapa 2).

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
// Discovery map for object.getInputNodeIds/getOutputNodeIds. A loaded peer may
// be stale for Fase B and still be readable, so a real entity id is kept.
IdTable idsReadableForLua(List<WirePeerSlot> const& slots);

// Same-thread illusion for node ids (ORDER-B cold-start). A published tile
// wins, including an empty node list. A tile that never entered the prior
// falls back to the local connection list (legacy atTile).
enum class PeerIdRead : uint8_t { Local, Published };

PeerIdRead selectPeerIdRead(SectorWirePublish const* publish, bool active, Vec2I tile, bool inputSide);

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
