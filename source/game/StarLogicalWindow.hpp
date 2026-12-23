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

// Complete needs neighbors at CaveLiquid, those neighbors need MicroDungeons,
// and those need BaseTiles. That is three physical sectors. A logical region
// is two physical sectors, so the outer sector of a window region needs two
// logical halo regions. One logical region covers only two of those sectors.
unsigned logicalWindowGenerationHaloRadius();

// Regions covering the N×N window centered on the player's logical region.
// Even N extends one extra region toward +X and +Y. Horizontal wrap uses the
// world width. Vertical positions outside the world are omitted.
List<Vec2U> logicalWindowRegions(WorldRegionPartition const& partition, Vec2I const& playerTile, unsigned size);

// Window regions plus the logical halo those regions need so neighbor threads
// exist for the generation dependency. The world thread still does not generate.
List<Vec2U> logicalWindowRegionsWithHalo(WorldRegionPartition const& partition, Vec2I const& playerTile, unsigned size);

// One logical region plus the same generation halo, used when a request names
// physical sectors instead of a player window.
List<Vec2U> logicalRegionWithHalo(WorldRegionPartition const& partition, Vec2U const& region);

// Physical sectors owned by one logical region, clipped to the world.
List<Vec2U> physicalSectorsForLogicalRegion(WorldRegionPartition const& partition, Vec2U const& region);

}
