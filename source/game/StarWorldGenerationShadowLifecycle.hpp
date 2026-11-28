#pragma once

#include "StarWorldGenerationFakeStorage.hpp"
#include "StarWorldGenerationPrefetchPlan.hpp"
#include "StarWorldGenerationProductRevisionCache.hpp"

#include <cstdint>

namespace Star {

// RAM-03 m75: process-pressure injector over H2-only reclaimable bytes.
// Never reads RSS or /proc; callers feed observed retainedBytes.
struct WorldGenerationShadowPressureInjector {
  size_t processBudgetBytes = 0;
  uint64_t injections = 0;
  uint64_t drained = 0;

  explicit WorldGenerationShadowPressureInjector(size_t budgetBytes)
    : processBudgetBytes(budgetBytes) {}

  // If cache retained bytes exceed the simulated process budget, reclaim via
  // applyExternalPressure. Soft latch must still prevent infinite speculative refill.
  size_t maybeReclaim(WorldGenerationProductRevisionCache& cache) {
    ++injections;
    if (cache.retainedBytes() <= processBudgetBytes)
      return 0;
    size_t n = cache.applyExternalPressure(processBudgetBytes);
    drained += n;
    return n;
  }
};

// RAM-05 m75: WorldServer-shaped teardown order without WorldServer.
// open → seed → closeWorld → flushProcess. Never installs or opens SQLite.
struct WorldGenerationShadowWorldLifecycle {
  uint64_t worldId = 0;
  WorldGenerationProductRevisionCache* cache = nullptr;
  WorldGenerationFakeStorage* storage = nullptr;
  uint64_t opens = 0;
  uint64_t closes = 0;
  uint64_t seeds = 0;

  bool open(uint64_t id, WorldGenerationProductRevisionCache& resident,
      WorldGenerationFakeStorage& fake) {
    if (cache || storage)
      return false;
    worldId = id;
    cache = &resident;
    storage = &fake;
    ++opens;
    return true;
  }

  size_t seedSector(Vec2U sector, ByteArray payload, uint64_t templateRevision = 1,
      uint64_t tileRevision = 1) {
    if (!cache || !storage || payload.empty())
      return 0;
    if (!storage->put(worldId, sector, ByteArray(payload)))
      return 0;
    WorldGenerationProductRevisionKey key{WorldGenerationResidentProductKind::PrivateBaseTiles,
        sector, templateRevision, tileRevision, 1, worldId};
    if (!cache->insertPayload(key, std::move(payload), WorldGenerationMemoryDemand::Speculative, 0))
      return 0;
    ++seeds;
    return 1;
  }

  size_t close() {
    if (!cache)
      return 0;
    size_t removed = cache->closeWorld(worldId);
    if (storage)
      storage->eraseWorld(worldId);
    ++closes;
    cache = nullptr;
    storage = nullptr;
    worldId = 0;
    return removed;
  }
};

inline size_t flushShadowProcess(WorldGenerationProductRevisionCache& cache,
    WorldGenerationFakeStorage& storage) {
  size_t flushed = cache.flushProcess();
  storage.clear();
  return flushed;
}

}
