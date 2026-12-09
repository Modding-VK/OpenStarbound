#pragma once

#include "StarSectorCall.hpp"
#include "StarSectorWirePublish.hpp"
#include "StarMaybe.hpp"

namespace Star {

// W-msg — Cap KEEP: default inactive → world Lua bindings keep the legacy path.
// Driver / W-ws-4 set the context when a sector owner thread is ticking.
// This header must not be edited from StarObject / WireProcessor / WorldServer windows.

struct SectorMsgBindingContext {
  bool active = false;
  uint64_t step = 0;
  int64_t sourceId = 0;
  SectorIndex sourceSector;
  int32_t sourceRegionX = 0;
  int32_t sourceRegionY = 0;
  uint8_t depth = 1;
  LocalInbox* inbox = nullptr;
  CrossRegionOutbox* outbox = nullptr;
  uint32_t capAlreadyUsed = 0;
  uint32_t cap = SectorCallCapProduction;
};

SectorMsgBindingContext& sectorMsgBindingContext();

void setSectorMsgBinding(SectorMsgBindingContext ctx);
void clearSectorMsgBinding();
bool sectorMsgBindingActive();

inline void regionCoordsForSector(SectorIndex s, int32_t& rx, int32_t& ry) {
  // WorldRegionPartition::SectorsPerRegion == 2
  constexpr int32_t k = 2;
  auto floorDiv = [](int32_t v, int32_t d) -> int32_t {
    if (v >= 0)
      return v / d;
    return -(((-v) + d - 1) / d);
  };
  rx = floorDiv(s.sx, k);
  ry = floorDiv(s.sy, k);
}

// When inactive → none (caller uses legacy binding).
// When active → submit; caller runs the legacy handler only if result.ran.
Maybe<CallResult> routeSectorMsg(CallKind kind,
    int64_t targetId,
    SectorIndex targetSector,
    int32_t targetRegionX,
    int32_t targetRegionY,
    SectorPresence targetPresence,
    String messageName,
    Json args);

}
