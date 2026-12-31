#include "StarLogicalSectorPerformanceBudget.hpp"
#include "StarLogicalWindowTestWorld.hpp"
#include "StarThread.hpp"

using namespace Star;

namespace {

class LogicalWindowSectorTableTest : public Star::Test::LogicalWindowTestWorld {
protected:
  bool regionActive(RectI const& region) {
    server->lockLogicalWindowLive();
    bool active = server->regionActive(region);
    server->unlockLogicalWindowLive();
    return active;
  }

  void setThreading(bool preview, char const* performanceMode, unsigned sectorWorkers = 0) {
    root->configuration()->set("worldThreading", JsonObject{
        {"logicalWindowPreview", preview},
        {"performanceMode", performanceMode},
        {"sectorWorkers", sectorWorkers}});
  }
};

}

// Every generated region adds sectors to the table while the threads of the
// regions before it still visit their complete sectors. The caller holds no
// lock, like the one that creates a world. Only ThreadSanitizer can see an
// unlocked lookup here; without it this checks that all regions finish.
TEST_F(LogicalWindowSectorTableTest, RegionsGenerateWhileTheSectorTableGrows) {
  setPreview(true);
  requireReturns("Generating regions across the world", [&] {
    createWorld();
    for (int x = 16; x < 2048; x += 384) {
      for (int y : {16, 144})
        server->generateRegion(RectI::withSize({x, y}, {1, 1}));
      EXPECT_TRUE(regionActive(RectI::withSize({x, 16}, {1, 1})));
    }
  });
}

TEST_F(LogicalWindowSectorTableTest, NewWorldUsesBudgetLeasesAndKeepsThemAfterAModeChange) {
  unsigned const cores = Thread::numberOfProcessors();
  for (auto const* mode : {"legacy", "adaptive", "aggressive", "dynamic"}) {
    setThreading(true, mode);
    requireReturns("Creating a world for the template pool", [&] { createWorld(); });
    auto const budget = logicalSectorPerformanceBudget(mode, cores);
    EXPECT_EQ(server->logicalComputeLeaseLimit(), budget.computeLeases) << mode;
    size_t const created = server->logicalComputeLeaseLimit();

    setThreading(true, "aggressive");
    EXPECT_EQ(server->logicalComputeLeaseLimit(), created) << mode;

    requireReturns("Stopping the world", [&] {
      if (thread)
        thread->stop();
      thread.reset();
      server.reset();
    });
  }
}

TEST_F(LogicalWindowSectorTableTest, RegionPassDeadlineMatchesBudgetWhenPreviewIsOn) {
  unsigned const cores = Thread::numberOfProcessors();
  // createWorld generates the spawn halo and then stops the region runtime.
  // {16, 16} is inside that halo, so a later generateRegion can return while
  // the new runtime still holds its initial 4 ms. {512, 16} is outside the
  // halo: generateRegion waits until a published pass records the budget and
  // finishes that sector.
  RectI const region = RectI::withSize({512, 16}, {1, 1});
  for (auto const* mode : {"legacy", "adaptive", "aggressive", "dynamic"}) {
    setThreading(true, mode);
    requireReturns("Creating a world for the region deadline", [&] { createWorld(); });
    EXPECT_TRUE(server->logicalWindowPreviewEnabled()) << mode;
    EXPECT_FALSE(regionActive(region)) << mode;
    requireReturns("Generating with the region deadline", [&] {
      server->generateRegion(region);
    });
    auto const budget = logicalSectorPerformanceBudget(mode, cores);
    EXPECT_EQ(server->lastLogicalRegionPassDeadlineMilliseconds(), budget.regionPassDeadlineMilliseconds) << mode;

    requireReturns("Stopping the world", [&] {
      if (thread)
        thread->stop();
      thread.reset();
      server.reset();
    });
  }
}

TEST_F(LogicalWindowSectorTableTest, PreviewOffKeepsLegacyGeneration) {
  setThreading(false, "aggressive", 8);
  requireReturns("Generating with SectorThreadTerrain off", [&] {
    createWorld();
    server->generateRegion(RectI::withSize({16, 16}, {1, 1}));
  });
  EXPECT_FALSE(server->logicalWindowPreviewEnabled());
  EXPECT_TRUE(regionActive(RectI::withSize({16, 16}, {1, 1})));
  EXPECT_EQ(server->lastLogicalRegionPassDeadlineMilliseconds(), 0u);
  // The unused template pool is still sized at world creation. The legacy
  // queue and sectorWorkers pool are the path that generated this region.
  EXPECT_EQ(server->logicalComputeLeaseLimit(),
      logicalSectorPerformanceBudget("aggressive", Thread::numberOfProcessors()).computeLeases);
}
