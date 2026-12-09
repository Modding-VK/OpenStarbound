#pragma once

#include "StarSectorCensus.hpp"

#include <memory>

namespace Star {

// W-census-binder — pointer swap for census N-1 / publish-at-barrier.
// Cap KEEP: empty visible + never-called publish ⇒ oracle identical.
// ¬WorldServer · ¬WireProcessor · ¬LocalWorldApi · ¬edit StarSectorCensus / StepDriver.

struct SectorCensusBinder {
  shared_ptr<CensusSnapshot const> visible;
  uint32_t ceiling = 4096;
};

// censusVisible hook: expose snapshot N-1 (empty on step 0 / off).
CensusSnapshot const& censusVisibleSnap(SectorCensusBinder const& b);

// censusPublish hook: publish raw (caller filtered Active Object masters) and swap visible.
void censusPublishSwap(SectorCensusBinder& b, uint64_t step, List<CensusEntry> raw);

CensusEntry entryFromObjectExport(int64_t entityId,
    SectorIndex sector,
    Vec2I tile,
    String objectName,
    JsonObject const& exportedPublicFields);

}
