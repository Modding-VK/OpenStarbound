#pragma once

#include "StarGameTypes.hpp"
#include "StarMap.hpp"
#include "StarVector.hpp"
#include "StarList.hpp"
#include "StarWiring.hpp"
#include "StarHash.hpp"

namespace Star {

// Canonical physical sector index (WorldSectorSize tiles). Owned surface for
// etapa 2; later etapas include this header and must not redefine the type.
#ifndef STAR_SECTOR_INDEX_DEFINED
#define STAR_SECTOR_INDEX_DEFINED
struct SectorIndex {
  int32_t sx = 0;
  int32_t sy = 0;

  bool operator==(SectorIndex const& o) const {
    return sx == o.sx && sy == o.sy;
  }

  bool operator!=(SectorIndex const& o) const {
    return !(*this == o);
  }

  bool operator<(SectorIndex const& o) const {
    if (sx != o.sx)
      return sx < o.sx;
    return sy < o.sy;
  }
};
#endif

#ifndef STAR_SECTOR_INDEX_FOR_TILE_DEFINED
#define STAR_SECTOR_INDEX_FOR_TILE_DEFINED
inline SectorIndex sectorIndexForTile(Vec2I const& tile) {
  // Floor-division toward -inf so negative tiles land in the correct sector.
  auto floorDiv = [](int32_t v, int32_t d) -> int32_t {
    int32_t q = v / d;
    int32_t r = v % d;
    if (r != 0 && ((r < 0) != (d < 0)))
      --q;
    return q;
  };
  return SectorIndex{floorDiv(tile[0], (int32_t)WorldSectorSize), floorDiv(tile[1], (int32_t)WorldSectorSize)};
}
#endif

template <>
struct hash<SectorIndex> {
  size_t operator()(SectorIndex const& s) const {
    size_t h = 0;
    hashCombine(h, (size_t)(uint32_t)s.sx);
    hashCombine(h, (size_t)(uint32_t)s.sy);
    return h;
  }
};

// Peer slot filled by etapa 3b. Until then entityId stays 0 and stale stays true.
#ifndef STAR_WIRE_PEER_SLOT_DEFINED
#define STAR_WIRE_PEER_SLOT_DEFINED
struct WirePeerSlot {
  int64_t entityId = 0;
  uint16_t nodeIndex = 0;
  int32_t sectorX = 0;
  int32_t sectorY = 0;
  bool stale = true;
  // Local node that owns this connection. Publish keeps every connection so
  // Lua getInputNodeIds/getOutputNodeIds can rebuild the vanilla entity map.
  uint16_t localNode = 0;
};
#endif

struct OutputPin {
  bool level = false;
};

struct InputPin {
  bool level = false;
  bool stale = false;
  bool changed = false;
};

struct SectorWirePublish {
  uint64_t step = 0;
  HashMap<Vec2I, List<OutputPin>> outputs;
  HashMap<Vec2I, List<WirePeerSlot>> inputPeers;
  HashMap<Vec2I, List<WirePeerSlot>> outputPeers;
};

struct PhaseInput {
  int64_t entityId = 0;
  Vec2I tile;
  SectorIndex sector;
  List<bool> previousInputs;
  List<List<WireConnection>> inputsByNode;
  List<bool> currentOutputs;
};

struct InputChange {
  int64_t entityId = 0;
  Vec2I tile;
  uint16_t nodeIndex = 0;
  bool level = false;
  bool stale = false;
};

struct PhaseResult {
  SectorWirePublish publish;
  List<InputChange> changes;
  uint32_t duplicateTile = 0;
};

// Defaults for worldThreading keys — never on in this etapa.
inline bool wiringPhaseShadowDefault() {
  return false;
}

inline bool wiringPhaseApplyDefault() {
  return false;
}

}
