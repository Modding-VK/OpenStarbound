#pragma once

#include "StarByteArray.hpp"
#include "StarList.hpp"
#include "StarWorldGenerationPrefetchPlan.hpp"
#include "StarWorldGenerationProductRevisionCache.hpp"

#include <cstdint>

namespace Star {

// H2 streaming-axis m25: drive ProductRevisionCache from a VAL-01-shaped route
 // without owning VAL-01 or touching live WorldStorage.
 // Origin numeric values match WorldGenerationStreamingSectorOrigin (H0).

enum class WorldGenerationStreamSectorKind : uint8_t {
  StartupWarmup = 0,
  NewTerrain = 1,
  SavedCompletion = 2,
  HotRevisit = 3
};

struct WorldGenerationStreamPrefetchStep {
  Vec2U sector{};
  WorldGenerationStreamSectorKind kind = WorldGenerationStreamSectorKind::NewTerrain;
};

struct WorldGenerationStreamPrefetchMetrics {
  uint64_t seeded = 0;
  uint64_t hotHits = 0;
  uint64_t hotMisses = 0;
  uint64_t skippedSaved = 0;
  uint64_t refusedSeeds = 0;
  uint64_t steps = 0;
};

// Apply one streaming-shaped step list to the resident product cache.
// SavedCompletion never seeds; HotRevisit consumes when present; NewTerrain /
 // StartupWarmup insert speculative payloads (subject to soft pressure).
inline WorldGenerationStreamPrefetchMetrics applyStreamPrefetchRoute(
    WorldGenerationProductRevisionCache& cache, List<WorldGenerationStreamPrefetchStep> const& steps,
    ByteArray const& seedPayload, uint64_t templateRevision = 1, uint64_t tileRevision = 1, uint64_t worldId = 0,
    uint64_t assetGeneration = 1) {
  WorldGenerationStreamPrefetchMetrics metrics;
  metrics.steps = steps.size();
  for (auto const& step : steps) {
    WorldGenerationProductRevisionKey key{WorldGenerationResidentProductKind::PrivateBaseTiles, step.sector,
        templateRevision, tileRevision, assetGeneration, worldId};
    switch (step.kind) {
      case WorldGenerationStreamSectorKind::SavedCompletion:
        ++metrics.skippedSaved;
        break;
      case WorldGenerationStreamSectorKind::HotRevisit: {
        WorldGenerationPrefetchMetrics hitMetrics;
        if (consumePrefetchHit(cache, step.sector, templateRevision, tileRevision, worldId, hitMetrics,
                assetGeneration))
          ++metrics.hotHits;
        else
          ++metrics.hotMisses;
        break;
      }
      case WorldGenerationStreamSectorKind::StartupWarmup:
      case WorldGenerationStreamSectorKind::NewTerrain: {
        if (seedPayload.empty()) {
          ++metrics.refusedSeeds;
          break;
        }
        if (cache.insertPayload(key, ByteArray(seedPayload), WorldGenerationMemoryDemand::Speculative, 0))
          ++metrics.seeded;
        else
          ++metrics.refusedSeeds;
        break;
      }
    }
  }
  return metrics;
}

// Convenience: plan a directional horizon then treat each sector as NewTerrain
 // seed — cloud-safe stand-in for “stream ahead of the player”.
inline WorldGenerationStreamPrefetchMetrics seedStreamHorizonAsNewTerrain(
    WorldGenerationProductRevisionCache& cache, WorldGenerationPrefetchPlan const& plan, ByteArray const& seedPayload,
    uint64_t templateRevision = 1, uint64_t tileRevision = 1, uint64_t worldId = 0, uint64_t assetGeneration = 1) {
  List<WorldGenerationStreamPrefetchStep> steps;
  for (auto const& sector : plan.sectors)
    steps.append({sector, WorldGenerationStreamSectorKind::NewTerrain});
  return applyStreamPrefetchRoute(cache, steps, seedPayload, templateRevision, tileRevision, worldId, assetGeneration);
}

}
