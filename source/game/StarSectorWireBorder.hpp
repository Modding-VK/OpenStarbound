#pragma once

#include <cstdint>
#include <functional>

#include "StarMaybe.hpp"
#include "StarVector.hpp"

// SectorIndex + sectorIndexForTile live in StarSectorWirePublish.hpp (etapa 2).
// Fallback mirror keeps P1 parallel until that header is on tip — merge A2 before
// A3 so this TU does not redefine the type.
#if defined(__has_include)
#if __has_include("StarSectorWirePublish.hpp")
#include "StarSectorWirePublish.hpp"
#define STAR_SECTOR_WIRE_BORDER_HAS_PUBLISH 1
#endif
#endif

#ifndef STAR_SECTOR_WIRE_BORDER_HAS_PUBLISH
#include "StarGameTypes.hpp"
#include "StarHash.hpp"
namespace Star {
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

inline SectorIndex sectorIndexForTile(Vec2I const& tile) {
  auto floorDiv = [](int32_t v, int32_t d) -> int32_t {
    int32_t q = v / d;
    int32_t r = v % d;
    if (r != 0 && ((r < 0) != (d < 0)))
      --q;
    return q;
  };
  return SectorIndex{floorDiv(tile[0], (int32_t)WorldSectorSize),
      floorDiv(tile[1], (int32_t)WorldSectorSize)};
}

template <>
struct hash<SectorIndex> {
  size_t operator()(SectorIndex const& s) const {
    size_t h = 0;
    hashCombine(h, (size_t)(uint32_t)s.sx);
    hashCombine(h, (size_t)(uint32_t)s.sy);
    return h;
  }
};
}
#endif

namespace Star {

// Etapa 3 — borda sem forçar carga (lib pura; ¬W-st / ¬WireProcessor nesta fatia).
// Same presence ladder as Call/Census; guard for same-TU include order (W-msg etc.).

#ifndef STAR_SECTOR_PRESENCE_DEFINED
#define STAR_SECTOR_PRESENCE_DEFINED
enum class SectorPresence : uint8_t {
  None = 0,
  Tiles = 1,
  EntitiesIncomplete = 2,
  Active = 3
};
#endif

struct SectorPresenceView {
  SectorIndex sector;
  SectorPresence presence = SectorPresence::None;
  uint64_t timeToLive = 0; // read-only snapshot; decide does not mutate
};

struct BorderDecision {
  bool evaluable = false;      // enters Phase B as a live tip
  bool readable = false;       // connection may be shown to Lua (etapa 6)
  bool keepConnection = true;  // always true under this policy
  bool staleInput = false;
  bool queueSectorCall = false; // false for None / Tiles / EntitiesIncomplete
  bool ticket = false;         // true only when interestFlag and presence != Active
};

// Optional TTL ticket for W-st. Border lib never calls setSectorTimeToLive.
struct WireInterest {
  SectorIndex sector;
  uint64_t desiredTtl = 0; // min(desired, randomizedSectorTTL()); never lowers a larger TTL
};

// Default game config: ticket interest off. Integrators must not flip this here.
constexpr bool WiringBorderInterestDefault = false;

// Pure policy. Does not load sectors, remove connections, or touch storage.
BorderDecision decide(SectorPresenceView const& remote, bool interestFlag);

// Pure TTL clamp used by W-st / test doubles. Never lowers currentTtl.
uint64_t wireInterestTtl(uint64_t currentTtl, uint64_t desiredTtl, uint64_t randomizedCap);

// If decision.ticket, returns WireInterest for the remote sector; else none.
Maybe<WireInterest> wireInterestFrom(BorderDecision const& decision,
    SectorPresenceView const& remote, uint64_t randomizedCap);

using BorderFn = std::function<BorderDecision(SectorIndex)>;

}
