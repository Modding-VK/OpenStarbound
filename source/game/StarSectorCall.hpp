#pragma once

#include "StarJson.hpp"
#include "StarList.hpp"
#include "StarString.hpp"

namespace Star {

// Shared sector coordinate (canonical). Guarded so parallel P1 libs agree.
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
    return sx < o.sx || (sx == o.sx && sy < o.sy);
  }
};
#endif

// Same presence ladder as etapa 3 (StarSectorWireBorder). Guarded for parallel P1.
#ifndef STAR_SECTOR_PRESENCE_DEFINED
#define STAR_SECTOR_PRESENCE_DEFINED
enum class SectorPresence : uint8_t {
  None = 0,
  Tiles = 1,
  EntitiesIncomplete = 2,
  Active = 3
};
#endif

enum class CallKind : uint8_t {
  SendMessage = 0,
  CallScript = 1,
  Query = 2
};

struct SectorCall {
  uint64_t step = 0;
  int64_t sourceId = 0;
  SectorIndex sourceSector;
  int32_t sourceRegionX = 0;
  int32_t sourceRegionY = 0;
  int64_t targetId = 0;
  SectorIndex targetSector;
  int32_t targetRegionX = 0;
  int32_t targetRegionY = 0;
  CallKind kind = CallKind::SendMessage;
  String messageName;
  Json args;
  uint8_t depth = 1; // 1 = from script update; 2 = from a SectorCall handler
};

struct CallResult {
  bool ran = false;
  bool queuedRemote = false;
  bool dropped = false;
  bool rejected = false;
  Json value; // empty unless ran
};

struct LocalInbox {
  List<SectorCall> pending;
};

struct CrossRegionOutbox {
  List<SectorCall> items;
};

// Production default: 64 calls per source per step. Tests pass 2.
static constexpr uint32_t SectorCallCapProduction = 64;

// Pure routing. Does not run Lua. Caller executes the handler only when ran==true.
CallResult submit(SectorCall call,
    SectorPresence targetPresence,
    LocalInbox& local,
    CrossRegionOutbox& remote,
    uint32_t capAlreadyUsed,
    uint32_t cap = SectorCallCapProduction);

// Swap pending for empty and return the previous list (drain once per step).
List<SectorCall> drainLocalInbox(LocalInbox& local);

}
