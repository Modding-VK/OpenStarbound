#pragma once

#include "StarList.hpp"
#include "StarVector.hpp"
#include "StarWorldRegionPartition.hpp"

namespace Star {

// Player-chosen logical window. N is the side of the N×N square of logical
// regions. The world thread publishes this set; it does not choose physical
// sectors.
unsigned clampLogicalWindowSize(unsigned size);
bool logicalWindowPreviewEnabled(bool previewFlag);

// Regions covering the N×N window centered on the player's logical region.
// Even N extends one extra region toward +X and +Y. Horizontal wrap uses the
// world width. Vertical positions outside the world are omitted.
List<Vec2U> logicalWindowRegions(WorldRegionPartition const& partition, Vec2I const& playerTile, unsigned size);

// Logical regions whose physical 3×3 halo touches any window region. The world
// thread publishes these too so a neighbor thread exists; it still does not
// generate terrain.
List<Vec2U> logicalWindowRegionsWithHalo(WorldRegionPartition const& partition, Vec2I const& playerTile, unsigned size);

// Physical sectors owned by one logical region, clipped to the world.
List<Vec2U> physicalSectorsForLogicalRegion(WorldRegionPartition const& partition, Vec2U const& region);

}
