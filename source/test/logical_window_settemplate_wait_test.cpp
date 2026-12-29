#include "StarLogicalWindowTestWorld.hpp"
#include "StarStagehand.hpp"
#include "StarStagehandDatabase.hpp"

using namespace Star;

namespace {

class LogicalWindowSetTemplateWaitTest : public Star::Test::LogicalWindowTestWorld {
protected:
  RectI const farRegion = RectI::withSize({1500, 40}, {1, 1});

  String worldScript() const override {
    return R"(
      function init()
        message.setHandler("applyTemplate", function()
          world.setTemplate(world.template())
          return true
        end)
      end
    )";
  }

  String stagehandScript() const override {
    return R"(
      function init()
        script.setUpdateDelta(1)
        if root.getConfiguration("stagehandInitTemplate") then
          world.setTemplate(world.template())
          root.setConfiguration("stagehandInitTemplate", false)
        end
      end

      function update(dt)
        if root.getConfiguration("stagehandUpdateTemplate") then
          world.setTemplate(world.template())
          root.setConfiguration("stagehandUpdateTemplate", false)
        end
      end
    )";
  }

  void writeAssets() override {
    LogicalWindowTestWorld::writeAssets();
    // unloadAll stores loaded entities. Without this key the fixture throws
    // and the region-thread case never reloads the stagehand.
    source.write("versioning.config", R"({"WorldMetadata": 1, "StagehandEntity": 1})");
  }

  void SetUp() override {
    LogicalWindowTestWorld::SetUp();
    setPreview(true);
    createWorld();
    createUniverse();
    server->initLua(universe.get());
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

  void addStagehand(Vec2F position) {
    auto stagehand = Root::singleton().stagehandDatabase()->createStagehand("fixture");
    stagehand->setPosition(position);
    server->addEntity(stagehand);
  }
};

}

// A Lua world.setTemplate with a client present must return without waiting
// for sectors on the shared lua_State. The world thread re-adds the client
// after the callback.
TEST_F(LogicalWindowSetTemplateWaitTest, WorldScriptSetTemplateReturnsWithAClient) {
  thread->start();
  requireReturns("Adding a client", [&] {
    EXPECT_TRUE(thread->addClient(1, SpawnTargetPosition(Vec2F(40, 40)), true, true, NetCompatibilityRules()));
  });
  requireReturns("Applying the template from a world script", [&] {
    thread->executeAction([&](WorldServerThread*, WorldServer* world) {
      world->receiveMessage(ServerConnectionId, "applyTemplate", {});
    });
  });
  EXPECT_TRUE(thread->hasClient(1));
  EXPECT_TRUE(worldKeepsTicking());
  EXPECT_FALSE(thread->serverErrorOccurred());
}

// The entity update loop holds pointers into the map. setTemplate from that
// loop must not wait, or a region thread can drop those entries.
TEST_F(LogicalWindowSetTemplateWaitTest, EntityUpdateSetTemplateReturnsWithAClient) {
  thread->start();
  requireReturns("Adding a client and a stagehand", [&] {
    EXPECT_TRUE(thread->addClient(1, SpawnTargetPosition(Vec2F(40, 40)), true, true, NetCompatibilityRules()));
    thread->executeAction([&](WorldServerThread*, WorldServer*) {
      server->generateRegion(RectI::withSize({40, 40}, {1, 1}));
      addStagehand(Vec2F(40, 40));
    });
  });
  root->configuration()->set("stagehandUpdateTemplate", true);
  requireReturns("Waiting for the stagehand update to set the template", [&] {
    EXPECT_TRUE(waitFor([&] {
      return root->configuration()->get("stagehandUpdateTemplate") == Json(false);
    }));
  });
  EXPECT_TRUE(thread->hasClient(1));
  EXPECT_TRUE(worldKeepsTicking());
  EXPECT_FALSE(thread->serverErrorOccurred());
}

// After unload, a region thread loads the stagehand and runs init. With a
// client present that init must not wait for the sector it is committing.
TEST_F(LogicalWindowSetTemplateWaitTest, RegionThreadInitSetTemplateReturnsWithAClient) {
  requireReturns("Storing a distant stagehand", [&] {
    server->generateRegion(farRegion);
    addStagehand(Vec2F(1500, 40));
    thread->unloadAll(true);
    EXPECT_FALSE(thread->serverErrorOccurred());
  });
  root->configuration()->set("stagehandInitTemplate", true);
  thread->start();
  requireReturns("Adding a client", [&] {
    EXPECT_TRUE(thread->addClient(1, SpawnTargetPosition(Vec2F(40, 40)), true, true, NetCompatibilityRules()));
  });
  requireReturns("Loading the stagehand sector", [&] {
    thread->executeAction([&](WorldServerThread*, WorldServer* world) {
      world->generateRegion(farRegion);
    });
  });
  requireReturns("Waiting for the region thread init to set the template", [&] {
    EXPECT_TRUE(waitFor([&] {
      return thread->serverErrorOccurred()
          || root->configuration()->get("stagehandInitTemplate") == Json(false);
    }));
    EXPECT_FALSE(thread->serverErrorOccurred());
    EXPECT_EQ(root->configuration()->get("stagehandInitTemplate"), Json(false));
  });
  EXPECT_TRUE(thread->hasClient(1));
  EXPECT_TRUE(worldKeepsTicking());
  EXPECT_FALSE(thread->serverErrorOccurred());
}
