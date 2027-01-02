#include "StarLogicalWindowTestWorld.hpp"
#include "StarSectorHeatMapExtra.hpp"
#include "StarSkyParameters.hpp"
#include "StarUniverseSettings.hpp"

#include <atomic>

using namespace Star;

namespace {

class LogicalWindowWorldActionsTest : public Star::Test::LogicalWindowTestWorld {
protected:
  RectI const nearRegion = RectI::withSize({8, 8}, {1, 1});
  RectI const farRegion = RectI::withSize({1000, 200}, {1, 1});

  String worldScript() const override {
    return "function init() world.setProperty('clients', universe.numberOfClients()) end";
  }

  // A square of structure blocks, anchored at the middle of the world.
  static WorldStructure structure(int size) {
    JsonArray blocks;
    for (int x = 0; x < size; ++x) {
      for (int y = 0; y < size; ++y)
        blocks.append(JsonObject{{"position", JsonArray{x, y}}, {"materialId", StructureMaterialId}, {"residual", false}});
    }
    return WorldStructure(Json(JsonObject{
        {"region", JsonArray{JsonArray{0, 0}, JsonArray{size + 1, size + 1}}}, {"anchorPosition", JsonArray{0, 0}},
        {"config", JsonObject()}, {"backgroundOverlays", JsonArray()}, {"foregroundOverlays", JsonArray()},
        {"backgroundBlocks", blocks}, {"foregroundBlocks", blocks}, {"objects", JsonArray()},
        {"flaggedBlocks", JsonObject{{"playerSpawn", JsonArray{JsonArray{0, 0}}}}}}));
  }

  void SetUp() override {
    LogicalWindowTestWorld::SetUp();
    setPreview(true);
    createWorld();
  }

  bool regionActive(RectI const& region) {
    server->lockLogicalWindowLive();
    bool active = server->regionActive(region);
    server->unlockLogicalWindowLive();
    return active;
  }

  // Whether the call waits while another thread holds the live lock.
  bool waitsForTheLiveLock(std::function<void()> call) {
    std::atomic<bool> returned{false};
    std::thread caller;
    server->lockLogicalWindowLive();
    caller = std::thread([&] {
      call();
      returned = true;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    bool waited = !returned;
    server->unlockLogicalWindowLive();
    caller.join();
    return waited;
  }

  bool worldKeepsTicking() {
    auto step = [&] {
      uint64_t current = 0;
      thread->executeAction([&](WorldServerThread*, WorldServer* world) { current = world->currentStep(); });
      return current;
    };
    auto first = step();
    return waitFor([&] { return step() > first + 5 || thread->serverErrorOccurred(); }) && !thread->serverErrorOccurred();
  }

  bool liveLockIsFree() {
    std::atomic<bool> entered{false};
    requireReturns("Taking the live lock from another thread", [&] {
      server->lockLogicalWindowLive();
      entered = true;
      server->unlockLogicalWindowLive();
    });
    return entered;
  }
};

}

TEST_F(LogicalWindowWorldActionsTest, WorldRunsAndAcceptsAClient) {
  thread->start();
  requireReturns("Adding a client", [&] {
    EXPECT_TRUE(thread->addClient(1, SpawnTargetPosition(Vec2F(40, 40)), true, true, NetCompatibilityRules()));
  });
  EXPECT_TRUE(worldKeepsTicking());
  EXPECT_TRUE(thread->erroredClients().empty());
}

// The panel changes the option while the world runs, so the world thread turns
// it off with the live lock held.
TEST_F(LogicalWindowWorldActionsTest, OptionCanChangeWhileTheWorldRuns) {
  thread->start();
  requireReturns("Changing the option with the world open", [&] {
    EXPECT_TRUE(thread->addClient(1, SpawnTargetPosition(Vec2F(40, 40)), true, true, NetCompatibilityRules()));
    for (bool enabled : {false, true, false, true}) {
      setPreview(enabled);
      EXPECT_TRUE(worldKeepsTicking());
      EXPECT_EQ(server->logicalWindowPreviewEnabled(), enabled);
      thread->executeAction([&](WorldServerThread*, WorldServer* world) {
        world->generateRegion(enabled ? farRegion : nearRegion);
      });
    }
  });
}

TEST_F(LogicalWindowWorldActionsTest, ActionsHoldTheLiveLock) {
  bool ran = false;
  EXPECT_TRUE(waitsForTheLiveLock([&] {
    thread->executeAction([&](WorldServerThread*, WorldServer*) { ran = true; });
  }));
  EXPECT_TRUE(ran);
}

TEST_F(LogicalWindowWorldActionsTest, FailingActionReleasesTheLiveLock) {
  EXPECT_THROW(thread->executeAction([](WorldServerThread*, WorldServer*) {
    throw StarException("fixture action");
  }), StarException);
  EXPECT_TRUE(liveLockIsFree());
}

TEST_F(LogicalWindowWorldActionsTest, UniqueEntityTargetsHoldTheLiveLock) {
  SpawnTargetUniqueEntity missing("missing");
  ASSERT_TRUE(waitFor([&] { return !thread->spawnTargetPending(missing); }));
  EXPECT_TRUE(waitsForTheLiveLock([&] {
    EXPECT_FALSE(thread->spawnTargetValid(missing));
  }));
  // A missing target returns before the part of addClient that generates.
  EXPECT_TRUE(waitsForTheLiveLock([&] {
    EXPECT_FALSE(thread->addClient(1, missing, true, true, NetCompatibilityRules()));
  }));
}

TEST_F(LogicalWindowWorldActionsTest, GeneratingInsideAnActionReturnsWithTheLockHeldOnce) {
  requireReturns("Generating terrain inside an action", [&] {
    thread->executeAction([&](WorldServerThread*, WorldServer* world) {
      world->generateRegion(nearRegion);
      EXPECT_TRUE(world->regionActive(nearRegion));
      std::atomic<bool> entered{false};
      std::thread other([&] {
        world->lockLogicalWindowLive();
        entered = true;
        world->unlockLogicalWindowLive();
      });
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      EXPECT_FALSE(entered);
      world->unlockLogicalWindowLive();
      other.join();
      world->lockLogicalWindowLive();
    });
  });
  EXPECT_TRUE(liveLockIsFree());
}

// The regions that the world publishes afterwards must still be generated. A
// published region without a client lasts one tick, so renew it.
TEST_F(LogicalWindowWorldActionsTest, RegionThreadsKeepWorkingAfterAnActionGenerates) {
  requireReturns("Generating terrain inside an action", [&] {
    thread->executeAction([&](WorldServerThread*, WorldServer* world) {
      // The world thread also reaches generateRegion with its own hold.
      world->lockLogicalWindowLive();
      world->generateRegion(nearRegion);
      world->unlockLogicalWindowLive();
    });
  });
  ASSERT_FALSE(regionActive(farRegion));
  thread->start();
  EXPECT_TRUE(waitFor([&] {
    bool active = false;
    thread->executeAction([&](WorldServerThread*, WorldServer* world) {
      world->lockLogicalWindowLive();
      active = world->signalRegion(farRegion);
      world->unlockLogicalWindowLive();
    });
    return active;
  }));
  EXPECT_FALSE(thread->serverErrorOccurred());
}

// Scripts can run an action on another world through the universe callbacks.
TEST_F(LogicalWindowWorldActionsTest, GeneratingInOneWorldKeepsTheLockOfAnother) {
  auto other = make_shared<WorldServer>(Vec2U(256, 256), File::ephemeralFile());
  requireReturns("Generating in a second world", [&] {
    server->lockLogicalWindowLive();
    other->lockLogicalWindowLive();
    other->generateRegion(nearRegion);
    EXPECT_TRUE(other->regionActive(nearRegion));
    other->unlockLogicalWindowLive();

    std::atomic<bool> entered{false};
    std::thread waiter([&] {
      server->lockLogicalWindowLive();
      entered = true;
      server->unlockLogicalWindowLive();
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_FALSE(entered);
    server->unlockLogicalWindowLive();
    waiter.join();
  });
  requireReturns("Taking the lock of the second world", [&] {
    other->lockLogicalWindowLive();
    other->unlockLogicalWindowLive();
  });
  requireReturns("Destroying the second world", [&] { other.reset(); });
}

TEST_F(LogicalWindowWorldActionsTest, ActionsRunBesideTheWorldAndItsRegionThreads) {
  thread->start();
  requireReturns("Running actions beside a live world", [&] {
    for (unsigned i = 0; i < 60; ++i) {
      thread->executeAction([&](WorldServerThread*, WorldServer* world) {
        world->generateRegion(RectI::withSize({int(i * 37 % 256), int(i * 53 % 256)}, {1, 1}));
        world->forAllEntities([](EntityPtr const&) {});
      });
      ConnectionId clientId = 1 + i % 3;
      if (thread->hasClient(clientId))
        thread->removeClient(clientId);
      else
        EXPECT_TRUE(thread->addClient(clientId, i % 2 ? SpawnTarget() : SpawnTarget(SpawnTargetX(i * 4)), true, true, NetCompatibilityRules()));
    }
  });
  EXPECT_FALSE(thread->serverErrorOccurred());
}

TEST_F(LogicalWindowWorldActionsTest, WorldScriptsStartUnderTheLiveLock) {
  createUniverse();
  EXPECT_TRUE(waitsForTheLiveLock([&] { server->initLua(universe.get()); }));
  EXPECT_EQ(server->getProperty("clients"), Json(0));
}

TEST_F(LogicalWindowWorldActionsTest, CentralStructureChangesUnderTheLiveLock) {
  // Without blocks nothing generates, so only the function itself can wait.
  EXPECT_TRUE(waitsForTheLiveLock([&] { server->setCentralStructure(structure(0)); }));
}

// The same steps as shipWorldPromise. ThreadSanitizer reports any of them that
// runs beside a sector thread without the lock.
TEST_F(LogicalWindowWorldActionsTest, WorldSetupDoesNotRaceWithSectorThreads) {
  createUniverse();
  requireReturns("Setting up worlds with the preview on", [&] {
    for (unsigned i = 0; i < 2; ++i) {
      auto world = make_shared<WorldServer>(Vec2U(512, 256), File::ephemeralFile());
      world->setCentralStructure(structure(40));
      world->stopSectorThreads();
      world->setSpawningEnabled(false);
      world->setProperty("ship.level", 0);
      world->setUniverseSettings(make_shared<UniverseSettings>());
      auto clock = make_shared<Clock>();
      world->setReferenceClock(clock);
      clock->start();
      world->initLua(universe.get());
      EXPECT_EQ(world->getProperty("clients"), Json(0));
      auto center = Vec2I(world->geometry().size()) / 2;
      EXPECT_EQ(world->material(center, TileLayer::Foreground), StructureMaterialId);

      WorldServerThread worldThread(world, InstanceWorldId("setup"));
      worldThread.start();
      EXPECT_TRUE(worldThread.addClient(1, SpawnTarget(), true, true, NetCompatibilityRules()));
      EXPECT_FALSE(worldThread.serverErrorOccurred());
      worldThread.stop();
    }
  });
}

// init holds the live lock here, so each generateRegion must release it.
TEST_F(LogicalWindowWorldActionsTest, FloatingDungeonWorldsFinishGenerating) {
  requireReturns("Creating a floating dungeon world", [&] {
    auto worldTemplate = make_shared<WorldTemplate>(generateFloatingDungeonWorldParameters("fixture"), SkyParameters(), 1);
    auto world = make_shared<WorldServer>(worldTemplate, File::ephemeralFile());
    world->lockLogicalWindowLive();
    // The room hangs from the base height.
    EXPECT_TRUE(world->regionActive(RectI::withSize({0, 0}, {96, 64})));
    EXPECT_EQ(world->gravity(Vec2F(90, 30)), 0);
    EXPECT_EQ(world->dungeonId({90, 30}), 0);
    world->unlockLogicalWindowLive();
  });
}

TEST_F(LogicalWindowWorldActionsTest, HeatMapFindsThePlayerUnderTheLiveLock) {
  EXPECT_TRUE(server->addClient(1, SpawnTargetPosition(Vec2F(40, 40)), true));
  SectorHeatMapExtra::setEnabled(true);
  EXPECT_TRUE(waitsForTheLiveLock([&] { server->recordSectorHeatMapTick(0.001); }));
  SectorHeatMapExtra::setEnabled(false);
}
