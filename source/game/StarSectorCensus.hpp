#pragma once

#include "StarJson.hpp"
#include "StarList.hpp"
#include "StarString.hpp"
#include "StarWorldGeometry.hpp"

namespace Star {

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

#ifndef STAR_SECTOR_PRESENCE_DEFINED
#define STAR_SECTOR_PRESENCE_DEFINED
enum class SectorPresence : uint8_t {
  None = 0,
  Tiles = 1,
  EntitiesIncomplete = 2,
  Active = 3
};
#endif

struct CensusEntry {
  int64_t entityId = 0;
  SectorIndex sector;
  Vec2I tile;
  String objectName;
  JsonObject publicFields;
};

struct CensusSnapshot {
  uint64_t step = 0;
  List<CensusEntry> entries;
  bool truncated = false;
};

struct CensusQuery {
  RectI rect;
  uint32_t ceiling = 4096;
};

struct CensusHit {
  List<CensusEntry> entries;
  bool truncated = false;
};

struct CensusTaggedEntry {
  CensusEntry entry;
  SectorPresence presence = SectorPresence::None;
};

// Caller only passes master Object entries from Active sectors.
// publish sorts, truncates at ceiling, stamps step. Does not rewrite publicFields.
CensusSnapshot publish(List<CensusEntry> raw, uint64_t step, uint32_t ceiling);

// Filter helper for callers: drop non-Active before publish.
List<CensusEntry> collectActive(List<CensusTaggedEntry> const& tagged);

CensusHit query(CensusSnapshot const& snap, CensusQuery q, WorldGeometry geometry);

}
