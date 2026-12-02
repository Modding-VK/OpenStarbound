#pragma once

#include "StarByteArray.hpp"
#include "StarList.hpp"
#include "StarVector.hpp"
#include "StarWorldGenerationProductRevisionCache.hpp"

#include <cmath>
#include <cstdint>

namespace Star {

// RAM-04: private speculative sector plan. Never loads WorldStorage tiles and
// never starts scripts/entities. Callers feed the resulting sectors into a
// resident cache under Speculative demand and a separate byte budget.
struct WorldGenerationPrefetchPlan {
  // v3: optional wall-clock TTL on speculative PrivateBaseTiles offers (H2-TTL-PRODUCT).
  static constexpr unsigned ModelVersion = 3;
  List<Vec2U> sectors;
  size_t speculativeBudgetBytes = 0;
  size_t estimatedBytesPerSector = 0;
  // 0 = no clock TTL. When expiresAtMs != 0, plan is expired at nowMs >= expiresAtMs.
  uint64_t ttlMs = 0;
  uint64_t expiresAtMs = 0;
};

inline bool prefetchPlanExpired(WorldGenerationPrefetchPlan const& plan, uint64_t nowMs) {
  if (plan.expiresAtMs == 0)
    return false;
  return nowMs >= plan.expiresAtMs;
}

inline unsigned wrapSectorX(int x, unsigned sectorCountX) {
  if (sectorCountX == 0)
    return 0;
  int width = (int)sectorCountX;
  int wrapped = x % width;
  if (wrapped < 0)
    wrapped += width;
  return (unsigned)wrapped;
}

// Build an ordered speculative horizon from position/velocity. When velocity
// is near zero, expand a small Moore neighborhood. World wrap applies only on X.
inline WorldGenerationPrefetchPlan planWorldGenerationPrefetch(Vec2F position, Vec2F velocity,
    unsigned sectorCountX, unsigned sectorCountY, unsigned horizonSectors,
    size_t speculativeBudgetBytes, size_t estimatedBytesPerSector = 1) {
  WorldGenerationPrefetchPlan plan;
  plan.speculativeBudgetBytes = speculativeBudgetBytes;
  plan.estimatedBytesPerSector = estimatedBytesPerSector ? estimatedBytesPerSector : 1;
  if (sectorCountX == 0 || sectorCountY == 0 || horizonSectors == 0 || speculativeBudgetBytes == 0)
    return plan;

  int originX = (int)std::floor(position[0]);
  int originY = (int)std::floor(position[1]);
  float speed = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1]);
  int dirX = 0;
  int dirY = 0;
  if (speed > 1e-4f) {
    dirX = velocity[0] > 0.25f ? 1 : velocity[0] < -0.25f ? -1 : 0;
    dirY = velocity[1] > 0.25f ? 1 : velocity[1] < -0.25f ? -1 : 0;
    if (dirX == 0 && dirY == 0) {
      dirX = std::fabs(velocity[0]) >= std::fabs(velocity[1]) ? (velocity[0] >= 0 ? 1 : -1) : 0;
      dirY = dirX == 0 ? (velocity[1] >= 0 ? 1 : -1) : (std::fabs(velocity[1]) > 0.25f ? (velocity[1] >= 0 ? 1 : -1) : 0);
    }
  }

  size_t maxSectors = speculativeBudgetBytes / plan.estimatedBytesPerSector;
  if (maxSectors == 0)
    return plan;

  auto tryAdd = [&](int sx, int sy) {
    if (sy < 0 || (unsigned)sy >= sectorCountY)
      return;
    if (plan.sectors.size() >= maxSectors)
      return;
    Vec2U sector{wrapSectorX(sx, sectorCountX), (unsigned)sy};
    for (auto const& existing : plan.sectors) {
      if (existing == sector)
        return;
    }
    plan.sectors.append(sector);
  };

  if (dirX == 0 && dirY == 0) {
    tryAdd(originX, originY);
    for (unsigned ring = 1; ring <= horizonSectors && plan.sectors.size() < maxSectors; ++ring) {
      int r = (int)ring;
      for (int dx = -r; dx <= r; ++dx) {
        tryAdd(originX + dx, originY - r);
        tryAdd(originX + dx, originY + r);
      }
      for (int dy = -r + 1; dy <= r - 1; ++dy) {
        tryAdd(originX - r, originY + dy);
        tryAdd(originX + r, originY + dy);
      }
    }
  } else {
    for (unsigned step = 1; step <= horizonSectors && plan.sectors.size() < maxSectors; ++step) {
      int s = (int)step;
      tryAdd(originX + dirX * s, originY + dirY * s);
      if (dirX != 0 && dirY != 0) {
        tryAdd(originX + dirX * s, originY);
        tryAdd(originX, originY + dirY * s);
      } else if (dirX != 0) {
        tryAdd(originX + dirX * s, originY - 1);
        tryAdd(originX + dirX * s, originY + 1);
      } else {
        tryAdd(originX - 1, originY + dirY * s);
        tryAdd(originX + 1, originY + dirY * s);
      }
    }
  }
  return plan;
}

// RAM-04 beyond first shadow: sectors that left the horizon after a route change.
inline List<Vec2U> staleWorldGenerationPrefetchSectors(WorldGenerationPrefetchPlan const& previous,
    WorldGenerationPrefetchPlan const& next) {
  List<Vec2U> stale;
  for (auto const& sector : previous.sectors) {
    bool found = false;
    for (auto const& keep : next.sectors) {
      if (keep == sector) {
        found = true;
        break;
      }
    }
    if (!found)
      stale.append(sector);
  }
  return stale;
}

// Drop stale speculative residents after direction/teleport invalidates them.
inline size_t dropStalePrefetchFromCache(WorldGenerationProductRevisionCache& cache,
    List<Vec2U> const& staleSectors, uint64_t templateRevision, uint64_t tileRevision,
    uint64_t assetGeneration = 1, uint64_t worldId = 0) {
  size_t dropped = 0;
  for (auto const& sector : staleSectors) {
    WorldGenerationProductRevisionKey key{WorldGenerationResidentProductKind::PrivateBaseTiles, sector,
        templateRevision, tileRevision, assetGeneration, worldId};
    if (cache.erase(key))
      ++dropped;
  }
  return dropped;
}

// Drop PrivateBaseTiles speculative keys for an expired plan (clock TTL). Returns erase count.
inline size_t dropExpiredPrefetchFromCache(WorldGenerationPrefetchPlan const& plan,
    WorldGenerationProductRevisionCache& cache, uint64_t nowMs, uint64_t templateRevision,
    uint64_t tileRevision, uint64_t worldId = 0, uint64_t assetGeneration = 1) {
  if (!prefetchPlanExpired(plan, nowMs))
    return 0;
  size_t dropped = 0;
  for (auto const& sector : plan.sectors) {
    WorldGenerationProductRevisionKey key{WorldGenerationResidentProductKind::PrivateBaseTiles, sector,
        templateRevision, tileRevision, assetGeneration, worldId};
    if (cache.erase(key))
      ++dropped;
  }
  return dropped;
}

// Seed opaque speculative payloads for every planned sector (beyond size-only shadow).
// Expired plans refuse seed (clock TTL · PrivateBaseTiles only).
inline size_t seedPrefetchPayloads(WorldGenerationPrefetchPlan const& plan,
    WorldGenerationProductRevisionCache& cache, uint64_t templateRevision, uint64_t tileRevision,
    uint64_t worldId = 0, uint64_t assetGeneration = 1, uint64_t nowMs = 0) {
  if (prefetchPlanExpired(plan, nowMs))
    return 0;
  size_t inserted = 0;
  size_t bytes = plan.estimatedBytesPerSector ? plan.estimatedBytesPerSector : 1;
  for (auto const& sector : plan.sectors) {
    ByteArray payload((size_t)bytes, (char)((sector[0] * 31u) ^ (sector[1] * 17u) ^ (unsigned)worldId));
    WorldGenerationProductRevisionKey key{WorldGenerationResidentProductKind::PrivateBaseTiles, sector,
        templateRevision, tileRevision, assetGeneration, worldId};
    if (cache.insertPayload(key, std::move(payload), WorldGenerationMemoryDemand::Speculative, 0))
      ++inserted;
  }
  return inserted;
}

// RAM-04 m75: observable prefetch consumption vs stale drops (no WorldStorage).
struct WorldGenerationPrefetchMetrics {
  uint64_t seeded = 0;
  uint64_t depsSeeded = 0;
  uint64_t droppedStale = 0;
  uint64_t consumedHits = 0;
  uint64_t refusedSeeds = 0;
};

// For each planned sector, admit PureField (or CandidatePlan) dependency before
// PrivateBaseTiles speculative payload.
inline WorldGenerationPrefetchMetrics seedPrefetchWithDeps(WorldGenerationPrefetchPlan const& plan,
    WorldGenerationProductRevisionCache& cache, uint64_t templateRevision, uint64_t tileRevision,
    uint64_t worldId = 0, uint64_t assetGeneration = 1,
    WorldGenerationResidentProductKind depKind = WorldGenerationResidentProductKind::PureField,
    uint64_t nowMs = 0) {
  WorldGenerationPrefetchMetrics metrics;
  if (prefetchPlanExpired(plan, nowMs))
    return metrics;
  size_t bytes = plan.estimatedBytesPerSector ? plan.estimatedBytesPerSector : 1;
  for (auto const& sector : plan.sectors) {
    ByteArray depPayload((size_t)bytes, (char)(0x40 + (sector[0] & 0x1fu)));
    WorldGenerationProductRevisionKey depKey{depKind, sector, templateRevision, tileRevision,
        assetGeneration, worldId};
    if (cache.insertPayload(depKey, std::move(depPayload), WorldGenerationMemoryDemand::Dependency, 2))
      ++metrics.depsSeeded;
    else
      ++metrics.refusedSeeds;

    ByteArray basePayload((size_t)bytes, (char)((sector[0] * 31u) ^ (sector[1] * 17u)));
    WorldGenerationProductRevisionKey baseKey{WorldGenerationResidentProductKind::PrivateBaseTiles,
        sector, templateRevision, tileRevision, assetGeneration, worldId};
    if (cache.insertPayload(baseKey, std::move(basePayload), WorldGenerationMemoryDemand::Speculative, 0))
      ++metrics.seeded;
    else
      ++metrics.refusedSeeds;
  }
  return metrics;
}

inline WorldGenerationPrefetchMetrics revisePrefetchRoute(WorldGenerationPrefetchPlan const& previous,
    WorldGenerationPrefetchPlan const& next, WorldGenerationProductRevisionCache& cache,
    uint64_t templateRevision, uint64_t tileRevision, uint64_t worldId = 0,
    uint64_t assetGeneration = 1) {
  WorldGenerationPrefetchMetrics metrics;
  auto stale = staleWorldGenerationPrefetchSectors(previous, next);
  metrics.droppedStale = dropStalePrefetchFromCache(cache, stale, templateRevision, tileRevision,
      assetGeneration, worldId);
  // Also drop dependency layers for stale sectors.
  for (auto const& sector : stale) {
    WorldGenerationProductRevisionKey dep{WorldGenerationResidentProductKind::PureField, sector,
        templateRevision, tileRevision, assetGeneration, worldId};
    if (cache.erase(dep))
      ++metrics.droppedStale;
  }
  auto seeded = seedPrefetchWithDeps(next, cache, templateRevision, tileRevision, worldId,
      assetGeneration);
  metrics.seeded = seeded.seeded;
  metrics.depsSeeded = seeded.depsSeeded;
  metrics.refusedSeeds = seeded.refusedSeeds;
  return metrics;
}

// Mark a speculative BaseTiles resident as consumed (Visible hit) without install.
inline bool consumePrefetchHit(WorldGenerationProductRevisionCache& cache, Vec2U sector,
    uint64_t templateRevision, uint64_t tileRevision, uint64_t worldId,
    WorldGenerationPrefetchMetrics& metrics, uint64_t assetGeneration = 1) {
  WorldGenerationProductRevisionKey key{WorldGenerationResidentProductKind::PrivateBaseTiles, sector,
      templateRevision, tileRevision, assetGeneration, worldId};
  auto hit = cache.find(key);
  if (!hit.has_value())
    return false;
  // Promote demand to Visible for retention; never writes WorldStorage.
  // Re-insertPayload preserves opaque bytes (size-only insert would wipe them).
  if (hit->hasPayload) {
    auto payload = cache.payload(key);
    if (!payload.has_value())
      return false;
    if (!cache.insertPayload(key, ByteArray(*payload), WorldGenerationMemoryDemand::Visible,
            hit->benefit + 1))
      return false;
  } else if (!cache.insert(key, hit->retainedBytes, WorldGenerationMemoryDemand::Visible,
                   hit->benefit + 1)) {
    return false;
  }
  ++metrics.consumedHits;
  return true;
}

}
