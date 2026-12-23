#include "StarLogicalSectorRuntime.hpp"
#include "StarLogicalWindow.hpp"

#include "gtest/gtest.h"

#include <chrono>
#include <map>
#include <set>
#include <thread>

using namespace Star;

TEST(LogicalWindowRuntimeTest, ClampsWindowSizeAndKeepsPreviewOffByDefault) {
  EXPECT_EQ(clampLogicalWindowSize(0), 2u);
  EXPECT_EQ(clampLogicalWindowSize(2), 2u);
  EXPECT_EQ(clampLogicalWindowSize(8), 8u);
  EXPECT_EQ(clampLogicalWindowSize(9), 8u);
  EXPECT_FALSE(logicalWindowPreviewEnabled(false));
  EXPECT_TRUE(logicalWindowPreviewEnabled(true));
  EXPECT_EQ(logicalWindowGenerationHaloRadius(), 2u);
}

TEST(LogicalWindowRuntimeTest, BuildsCenteredWindowAndPhysicalRegion) {
  WorldRegionPartition partition(WorldGeometry(64 * 12, 64 * 12));
  auto regions = logicalWindowRegions(partition, Vec2I(64 * 4, 64 * 4), 2);
  EXPECT_EQ(regions.size(), 4u);
  auto withHalo = logicalWindowRegionsWithHalo(partition, Vec2I(64 * 4, 64 * 4), 2);
  EXPECT_GT(withHalo.size(), regions.size());
  auto physical = physicalSectorsForLogicalRegion(partition, Vec2U(2, 2));
  EXPECT_EQ(physical.size(), 4u);
}

TEST(LogicalWindowRuntimeTest, WindowSizeEightPublishesSixtyFourRegions) {
  WorldRegionPartition partition(WorldGeometry(64 * 40, 64 * 40));
  auto regions = logicalWindowRegions(partition, Vec2I(64 * 20, 64 * 20), 8);
  EXPECT_EQ(regions.size(), 64u);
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
    loaded.insert({sector.x(), sector.y()});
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
  void servicePhysicalSectorLifetime(Vec2U const& sector, float) override {
    loaded.erase({sector.x(), sector.y()});
  }
  bool physicalSectorLoaded(Vec2U const& sector) override {
    return loaded.count({sector.x(), sector.y()}) != 0;
  }

  std::map<std::pair<unsigned, unsigned>, uint8_t> generation;
  std::set<std::pair<unsigned, unsigned>> advanced;
  std::set<std::pair<unsigned, unsigned>> renewed;
  std::set<std::pair<unsigned, unsigned>> loaded;
};

class NeighborLogicalHost : public FakeLogicalHost {
public:
  List<Vec2U> adjacentPhysicalSectors(Vec2U const& sector) override {
    List<Vec2U> adjacent;
    adjacent.append(sector);
    adjacent.append(Vec2U(sector.x() + 1, sector.y()));
    return adjacent;
  }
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

TEST(LogicalWindowRuntimeTest, PublishedRegionStartsItsOwnThread) {
  FakeLogicalHost host;
  LogicalSectorRuntime runtime(host);
  List<Vec2U> regions;
  regions.append(Vec2U(1, 1));
  runtime.publishLogicalRegions(regions, 1);
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (!runtime.fact(Vec2U(2, 2)).present && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  EXPECT_EQ(runtime.threadCount(), 1u);
  EXPECT_TRUE(host.advanced.count({2, 2}));
  runtime.stop();
}

TEST(LogicalWindowRuntimeTest, MissingNeighborFactBlocksLaterGeneration) {
  NeighborLogicalHost host;
  LogicalSectorRuntime runtime(host);
  runtime.runRegionPass(Vec2U(1, 1));
  EXPECT_EQ(host.generation[{2, 2}], 1);
  runtime.runRegionPass(Vec2U(1, 1));
  EXPECT_EQ(host.generation[{2, 2}], 1);
  runtime.stop();
}

TEST(LogicalWindowRuntimeTest, UnpublishedRegionDrainsAndStopsThread) {
  FakeLogicalHost host;
  LogicalSectorRuntime runtime(host);
  List<Vec2U> regions;
  regions.append(Vec2U(1, 1));
  runtime.publishLogicalRegions(regions, 1);
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (!host.physicalSectorLoaded(Vec2U(2, 2)) && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  runtime.resume(1.0f);
  runtime.publishLogicalRegions({}, 2);
  deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (runtime.threadCount() != 0 && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  EXPECT_EQ(runtime.threadCount(), 0u);
  runtime.stop();
}
