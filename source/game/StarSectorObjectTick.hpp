#pragma once

#include "StarGameTypes.hpp"
#include "StarEntity.hpp" // EntityType
#include "StarString.hpp"
#include "StarVector.hpp"
#include "StarList.hpp"
#include "StarSet.hpp"
#include "StarMap.hpp"

#include <functional>

namespace Star {

// Etapa 4 — Object master tick planning (pure). Integrator owns W-ws-3 / update.
// Cap KEEP: default regionalSim off never calls planTicks.

struct SectorIndex {
  int32 sx = 0;
  int32 sy = 0;

  bool operator==(SectorIndex const& o) const {
    return sx == o.sx && sy == o.sy;
  }
  bool operator<(SectorIndex const& o) const {
    if (sx != o.sx)
      return sx < o.sx;
    return sy < o.sy;
  }
};

inline SectorIndex sectorIndexForTile(Vec2I tile) {
  // Truncate toward -inf for negatives (same as floor-division for WorldSectorSize).
  auto div = [](int v) -> int32 {
    if (v >= 0)
      return (int32)(v / (int)WorldSectorSize);
    return (int32)((v - (int)WorldSectorSize + 1) / (int)WorldSectorSize);
  };
  return SectorIndex{div(tile[0]), div(tile[1])};
}

struct SectorObjectTickInput {
  int64 entityId = 0;
  EntityType type = EntityType::Object;
  bool master = true;
  Vec2I tile;
  bool tileFinite = true; // false → skipped (O5)
  SectorIndex anchor; // ignored when tileFinite; filled by planTicks from tile
  String name;
  uint64 worldStep = 0;
};

struct SectorTickBatch {
  SectorIndex sector;
  List<int64> ids; // caller EntityMap order; planTicks does not reorder
};

struct SkipSet {
  HashSet<int64> admittedThisStep;
};

struct AllowlistView {
  std::function<bool(String const&)> listed;
  std::function<bool(String const&)> denied;
};

struct SectorObjectTickPlan {
  List<SectorTickBatch> batches; // sorted by (sx, sy)
  SkipSet skip;
  uint32 skipped = 0; // non-finite tiles
};

bool admitObjectTick(SectorObjectTickInput const& o, AllowlistView const& allow);
SectorObjectTickPlan planTicks(List<SectorObjectTickInput> const& objects, AllowlistView const& allow);

}
