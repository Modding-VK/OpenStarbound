#include "StarLogicalSectorPerformanceBudget.hpp"
#include "StarLogicalWindowTestWorld.hpp"
#include "StarThread.hpp"
#include "StarWorldGeneration.hpp"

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
  // The sector worker pool is created once. Ask for workers before the first
  // world, so a later preview-off test still has them.
  setThreading(true, "aggressive", 8);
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

TEST_F(LogicalWindowSectorTableTest, PreviewOffComputesCaveLiquidAndFinalizeOnWorkers) {
  setThreading(false, "aggressive", 8);
  requireReturns("Generating with CaveLiquid and Finalize off the world thread", [&] {
    createWorld();
    server->generateRegion(RectI::withSize({16, 16}, {1, 1}));
  });
  EXPECT_FALSE(server->logicalWindowPreviewEnabled());
  EXPECT_TRUE(regionActive(RectI::withSize({16, 16}, {1, 1})));
  // The pool is process-wide and keeps the size chosen on first use. This
  // suite asks for workers before any world starts, so the two stages must
  // have run on them.
  ASSERT_GT(worldSectorWorkerPool().getWorkerCount(), 0u);
  EXPECT_GT(server->ownerStagesComputedOnWorkers(), 0u);
}

TEST_F(LogicalWindowSectorTableTest, PreviewOnDoesNotUseOwnerStageWorkers) {
  setPreview(true);
  requireReturns("Generating with the logical window preview", [&] {
    createWorld();
    server->generateRegion(RectI::withSize({512, 16}, {1, 1}));
  });
  EXPECT_TRUE(server->logicalWindowPreviewEnabled());
  EXPECT_TRUE(regionActive(RectI::withSize({512, 16}, {1, 1})));
  EXPECT_EQ(server->ownerStagesComputedOnWorkers(), 0u);
}

TEST_F(LogicalWindowSectorTableTest, PreviewOffReloadsSavedCompleteSectors) {
  setThreading(false, "aggressive", 8);
  String path = File::relativeTo(storageDirectory.path(), "saved-world");
  requireReturns("Generating a world that will be saved", [&] {
    createWorld(File::open(path, IOMode::ReadWrite));
    server->generateRegion(RectI::withSize({16, 16}, {1, 1}));
  });
  EXPECT_TRUE(regionActive(RectI::withSize({16, 16}, {1, 1})));
  ASSERT_GT(worldSectorWorkerPool().getWorkerCount(), 0u);
  EXPECT_GT(server->ownerStagesComputedOnWorkers(), 0u);
  requireReturns("Stopping the saved world", [&] {
    if (thread)
      thread->stop();
    thread.reset();
    server.reset();
  });

  requireReturns("Reloading the saved world", [&] {
    // createWorld writes a new database and clears the file. Open the saved
    // world so Complete sectors come back from disk.
    server = make_shared<WorldServer>(File::open(path, IOMode::ReadWrite));
    thread = std::make_unique<WorldServerThread>(server, InstanceWorldId("fixture"));
    server->generateRegion(RectI::withSize({16, 16}, {1, 1}));
  });
  EXPECT_TRUE(regionActive(RectI::withSize({16, 16}, {1, 1})));
  // A Complete sector comes back from disk. CaveLiquid and Finalize do not run again.
  EXPECT_EQ(server->ownerStagesComputedOnWorkers(), 0u);
}

// With the preview off, WorldServer::update still runs generateQueue. The
// queue asks for CaveLiquid and Finalize without waiting, so those stages
// must finish on the workers across ticks.
TEST_F(LogicalWindowSectorTableTest, PreviewOffQueueFinishesCaveLiquidAndFinalizeOnWorkers) {
  setThreading(false, "aggressive", 8);
  RectI const region = RectI::withSize({512, 16}, {1, 1});
  requireReturns("Starting a world whose queue will generate a far region", [&] {
    createWorld();
    EXPECT_FALSE(regionActive(region));
    thread->start();
    thread->executeAction([&](WorldServerThread*, WorldServer* world) {
      world->signalRegion(region);
    });
  });
  ASSERT_TRUE(waitFor([&] {
    if (thread->serverErrorOccurred())
      return true;
    bool active = false;
    thread->executeAction([&](WorldServerThread*, WorldServer* world) {
      active = world->regionActive(region);
    });
    return active;
  }));
  EXPECT_FALSE(thread->serverErrorOccurred());
  bool active = false;
  uint64_t stages = 0;
  thread->executeAction([&](WorldServerThread*, WorldServer* world) {
    active = world->regionActive(region);
    stages = world->ownerStagesComputedOnWorkers();
  });
  EXPECT_TRUE(active);
  ASSERT_GT(worldSectorWorkerPool().getWorkerCount(), 0u);
  EXPECT_GT(stages, 0u);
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
