#include "StarLogicalSectorRuntime.hpp"
#include "StarLogicalWindow.hpp"

#include "gtest/gtest.h"

#include <map>
#include <set>

using namespace Star;

TEST(LogicalWindowRuntimeTest, ClampsWindowSizeAndKeepsPreviewOffByDefault) {
  EXPECT_EQ(clampLogicalWindowSize(0), 2u);
  EXPECT_EQ(clampLogicalWindowSize(2), 2u);
  EXPECT_EQ(clampLogicalWindowSize(8), 8u);
  EXPECT_EQ(clampLogicalWindowSize(9), 8u);
  EXPECT_FALSE(logicalWindowPreviewEnabled(false));
  EXPECT_TRUE(logicalWindowPreviewEnabled(true));
}

TEST(LogicalWindowRuntimeTest, BuildsCenteredWindowAndPhysicalRegion) {
  WorldRegionPartition partition(WorldGeometry(64 * 12, 64 * 12));
  auto regions = logicalWindowRegions(partition, Vec2I(64 * 4, 64 * 4), 2);
  EXPECT_EQ(regions.size(), 4u);
  auto physical = physicalSectorsForLogicalRegion(partition, Vec2U(2, 2));
  EXPECT_EQ(physical.size(), 4u);
}

TEST(LogicalWindowRuntimeTest, WrapsHorizontalWindow) {
  WorldRegionPartition partition(WorldGeometry(64 * 4, 64 * 4));
  auto regions = logicalWindowRegions(partition, Vec2I(0, 64), 2);
  std::set<std::pair<unsigned, unsigned>> seen;
  for (auto const& region : regions)
    seen.insert({region.x(), region.y()});
  EXPECT_TRUE(seen.count({0, 0}) || seen.count({1, 0}));
  EXPECT_FALSE(regions.empty());
}

namespace {

class FakeLogicalHost : public LogicalSectorHost {
public:
  List<Vec2U> physicalSectors(Vec2U const& region) override {
    List<Vec2U> sectors;
    sectors.append(Vec2U(region.x() * 2, region.y() * 2));
    return sectors;
  }
  List<Vec2U> adjacentPhysicalSectors(Vec2U const& sector) override {
    List<Vec2U> adjacent;
    adjacent.append(sector);
    return adjacent;
  }
  bool advancePhysicalSector(Vec2U const& sector) override {
    advanced.insert({sector.x(), sector.y()});
    auto& level = generation[{sector.x(), sector.y()}];
    if (level < 4)
      ++level;
    return level >= 4;
  }
  LogicalSectorFact captureFact(Vec2U const& sector) override {
    LogicalSectorFact fact;
    fact.sector = sector;
    fact.generationLevel = generation[{sector.x(), sector.y()}];
    fact.loadLevel = fact.generationLevel ? 2 : 0;
    return fact;
  }
  void renewPhysicalSector(Vec2U const& sector) override {
    renewed.insert({sector.x(), sector.y()});
  }
  void servicePhysicalSectorLifetime(Vec2U const&, float) override {}
  bool physicalSectorLoaded(Vec2U const&) override { return true; }

  std::map<std::pair<unsigned, unsigned>, uint8_t> generation;
  std::set<std::pair<unsigned, unsigned>> advanced;
  std::set<std::pair<unsigned, unsigned>> renewed;
};

}

TEST(LogicalWindowRuntimeTest, RegionPassAdvancesOwnedPhysicalSector) {
  FakeLogicalHost host;
  LogicalSectorRuntime runtime(host);
  runtime.runRegionPass(Vec2U(1, 1));
  EXPECT_TRUE(host.advanced.count({2, 2}));
  EXPECT_TRUE(runtime.fact(Vec2U(2, 2)).present);
  runtime.stop();
}
