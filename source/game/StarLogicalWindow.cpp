#include "StarLogicalWindow.hpp"

#include "StarGameTypes.hpp"

namespace Star {

unsigned clampLogicalWindowSize(unsigned size) {
  if (size < 2)
    return 2;
  if (size > 8)
    return 8;
  return size;
}

bool logicalWindowPreviewEnabled(bool previewFlag) {
  return previewFlag;
}

unsigned logicalWindowGenerationHaloRadius() {
  return 2;
}

static void regionGrid(WorldRegionPartition const& partition, unsigned& columns, unsigned& rows) {
  columns = 0;
  rows = 0;
  while (partition.regionBounds(Vec2U(columns, 0)))
    ++columns;
  while (partition.regionBounds(Vec2U(0, rows)))
    ++rows;
}

static Maybe<Vec2U> canonicalRegion(WorldRegionPartition const& partition, int regionX, int regionY, unsigned columns, unsigned rows) {
  if (regionY < 0 || static_cast<unsigned>(regionY) >= rows)
    return {};
  if (columns == 0)
    return {};
  int wrappedX = regionX % static_cast<int>(columns);
  if (wrappedX < 0)
    wrappedX += static_cast<int>(columns);
  Vec2U region(static_cast<unsigned>(wrappedX), static_cast<unsigned>(regionY));
  if (!partition.regionBounds(region))
    return {};
  return region;
}

static void appendUnique(List<Vec2U>& regions, Vec2U const& region) {
  for (auto const& existing : regions) {
    if (existing == region)
      return;
  }
  regions.append(region);
}

static void appendHalo(WorldRegionPartition const& partition, List<Vec2U>& regions, unsigned radius) {
  unsigned columns = 0;
  unsigned rows = 0;
  regionGrid(partition, columns, rows);
  auto seeds = regions;
  for (unsigned ring = 0; ring < radius; ++ring) {
    auto frontier = seeds;
    seeds.clear();
    for (auto const& region : frontier) {
      for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
          if (dx == 0 && dy == 0)
            continue;
          if (auto neighbor = canonicalRegion(partition, static_cast<int>(region.x()) + dx, static_cast<int>(region.y()) + dy, columns, rows)) {
            bool known = false;
            for (auto const& existing : regions) {
              if (existing == *neighbor)
                known = true;
            }
            if (!known) {
              appendUnique(regions, *neighbor);
              seeds.append(*neighbor);
            }
          }
        }
      }
    }
  }
}

List<Vec2U> logicalWindowRegions(WorldRegionPartition const& partition, Vec2I const& playerTile, unsigned size) {
  List<Vec2U> regions;
  auto playerRegion = partition.regionForPosition(playerTile);
  if (!playerRegion)
    return regions;

  size = clampLogicalWindowSize(size);
  unsigned columns = 0;
  unsigned rows = 0;
  regionGrid(partition, columns, rows);
  if (columns == 0 || rows == 0)
    return regions;

  int const shift = static_cast<int>((size - 1) / 2);
  int const originX = static_cast<int>(playerRegion->x()) - shift;
  int const originY = static_cast<int>(playerRegion->y()) - shift;
  for (unsigned dy = 0; dy < size; ++dy) {
    for (unsigned dx = 0; dx < size; ++dx) {
      if (auto region = canonicalRegion(partition, originX + static_cast<int>(dx), originY + static_cast<int>(dy), columns, rows))
        appendUnique(regions, *region);
    }
  }
  return regions;
}

List<Vec2U> logicalWindowRegionsWithHalo(WorldRegionPartition const& partition, Vec2I const& playerTile, unsigned size) {
  auto regions = logicalWindowRegions(partition, playerTile, size);
  appendHalo(partition, regions, logicalWindowGenerationHaloRadius());
  return regions;
}

List<Vec2U> logicalRegionWithHalo(WorldRegionPartition const& partition, Vec2U const& region) {
  List<Vec2U> regions;
  if (partition.regionBounds(region))
    regions.append(region);
  appendHalo(partition, regions, logicalWindowGenerationHaloRadius());
  return regions;
}

List<Vec2U> physicalSectorsForLogicalRegion(WorldRegionPartition const& partition, Vec2U const& region) {
  List<Vec2U> sectors;
  auto bounds = partition.regionBounds(region);
  if (!bounds)
    return sectors;
  int const sectorSize = static_cast<int>(WorldSectorSize);
  int const x0 = bounds->xMin() / sectorSize;
  int const y0 = bounds->yMin() / sectorSize;
  int const x1 = (bounds->xMax() - 1) / sectorSize;
  int const y1 = (bounds->yMax() - 1) / sectorSize;
  for (int y = y0; y <= y1; ++y) {
    for (int x = x0; x <= x1; ++x)
      sectors.append(Vec2U(static_cast<unsigned>(x), static_cast<unsigned>(y)));
  }
  return sectors;
}

}
