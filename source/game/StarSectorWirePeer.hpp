#pragma once

#include <cstdint>

#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarSectorWireBorder.hpp"
#include "StarVector.hpp"
#include "StarWiring.hpp"

// WirePeerSlot lives in StarSectorWirePublish.hpp (etapa 2). When that header
// is not on tip yet, mirror the frozen contract so 3b can ship in parallel.
#if defined(__has_include)
#if __has_include("StarSectorWirePublish.hpp")
#include "StarSectorWirePublish.hpp"
#define STAR_SECTOR_WIRE_PEER_HAS_PUBLISH 1
#endif
#endif

#ifndef STAR_SECTOR_WIRE_PEER_HAS_PUBLISH
#ifndef STAR_WIRE_PEER_SLOT_DEFINED
#define STAR_WIRE_PEER_SLOT_DEFINED
namespace Star {
struct WirePeerSlot {
  int64_t entityId = 0; // 0 = empty / stale without materialised peer
  uint16_t nodeIndex = 0;
  int32_t sectorX = 0;
  int32_t sectorY = 0;
  bool stale = true;
  uint16_t localNode = 0;
};
}
#endif
#endif

namespace Star {

// Etapa 3b — WirePeer fill (lib pura). Does not call atTile / loadSector /
// write nodeState. Does not edit StarObject / WireProcessor / publish header.

struct PeerEntityRef {
  int64_t entityId = 0;
  Vec2I tile;
  SectorIndex sector;
};

struct PeerIndex {
  HashMap<Vec2I, int64_t> idAtTile;
  HashMap<Vec2I, SectorIndex> sectorAtTile;
  uint32_t duplicateTiles = 0;
};

struct PeerFillInput {
  Vec2I localTile;
  SectorIndex localSector;
  List<List<WireConnection>> inputsByNode;
  List<List<WireConnection>> outputsByNode;
};

struct PeerFillOutput {
  List<List<WirePeerSlot>> inputPeers;  // [node][connectionIndex]
  List<List<WirePeerSlot>> outputPeers;
};

PeerIndex indexEntities(List<PeerEntityRef> const& nodes);
PeerFillOutput fill(PeerFillInput const& node, PeerIndex const& index, BorderFn const& border);

// Region batch stays Active. A loaded peer outside the batch is readable for
// Lua discovery and stays non-evaluable, so Fase B does not take its bool.
SectorPresence peerPresenceForDiscovery(bool inRegionBatch, bool remoteEntityLoaded);

}
