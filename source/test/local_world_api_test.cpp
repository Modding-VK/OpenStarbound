#include "gtest/gtest.h"

#include "StarLocalWorldApi.hpp"

using namespace Star;

TEST(LocalWorldApiTest, CatalogCoversAllowDenyAndIntentHop) {
  auto const& catalog = localWorldBindingCatalog();
  ASSERT_GE(catalog.size(), 20u);

  size_t allow = 0;
  size_t deny = 0;
  size_t hop = 0;
  for (auto const& e : catalog) {
    switch (e.klass) {
      case LocalWorldBindingClass::Allow:
        ++allow;
        break;
      case LocalWorldBindingClass::Deny:
        ++deny;
        break;
      case LocalWorldBindingClass::IntentHop:
        ++hop;
        break;
    }
    EXPECT_TRUE(e.name && e.name[0] != '\0');
    EXPECT_TRUE(e.rationale && e.rationale[0] != '\0');
  }
  EXPECT_GT(allow, 0u);
  EXPECT_GT(deny, 0u);
  EXPECT_GT(hop, 0u);
}

TEST(LocalWorldApiTest, ClassifyKnownBindingsAndFailClosedUnknown) {
  EXPECT_TRUE(localWorldBindingAllowed("material"));
  EXPECT_TRUE(localWorldBindingAllowed("world.liquidAt"));
  EXPECT_TRUE(localWorldBindingIntentHop("spawnItem"));
  EXPECT_TRUE(localWorldBindingIntentHop("world.entityQuery"));
  EXPECT_TRUE(localWorldBindingIntentHop("wire"));
  EXPECT_TRUE(localWorldBindingDenied("world.findPlatformerPath"));

  EXPECT_FALSE(localWorldClassifyBinding("totallyUnknownBinding"));
  EXPECT_EQ(localWorldClassifyOrDeny("totallyUnknownBinding"), LocalWorldBindingClass::Deny);
}

TEST(LocalWorldApiTest, FakeViewReadsTilesWithoutWorldPointer) {
  static_assert(localWorldViewContractHolds<FakeLocalWorldView>(), "FakeLocalWorldView must not hold World*");
  static_assert(!FakeLocalWorldView::HoldsLiveWorldPointer, "sentinel");

  FakeLocalWorldView view(WorldGeometry(100, 50));
  LocalWorldTileSample sample;
  sample.material = 42;
  sample.collision = 5;
  sample.liquidId = 1;
  sample.liquidLevel = 0.5f;
  view.setTile({10, 20}, sample);
  view.setProperty("biome", "forest");

  auto got = view.tile({10, 20});
  ASSERT_TRUE(got);
  EXPECT_EQ(got->material, 42);
  EXPECT_TRUE(view.pointCollision({10.2f, 20.1f}));
  EXPECT_FALSE(view.pointCollision({11.2f, 20.1f}));
  auto biome = view.property("biome");
  ASSERT_TRUE(biome);
  EXPECT_EQ(*biome, "forest");
  EXPECT_EQ(view.geometry().width(), 100u);
}

TEST(LocalWorldApiTest, IntentQueueCapsAndRejectsDeny) {
  LocalWorldIntentQueue queue(2);

  auto a = queue.enqueueFromBinding("spawnItem", 11, {1, 2}, "money", 7);
  EXPECT_TRUE(a.accepted);
  EXPECT_EQ(queue.size(), 1u);
  EXPECT_EQ(queue.intents()[0].kind, LocalWorldIntentKind::SpawnEntity);
  EXPECT_EQ(queue.intents()[0].sourceEntity, 11);

  auto b = queue.enqueueFromBinding("placeObject", 11, {3, 4}, "outpostlight", 7);
  EXPECT_TRUE(b.accepted);
  EXPECT_EQ(queue.size(), 2u);

  auto over = queue.enqueueFromBinding("spawnMonster", 11, {5, 6}, "gleap", 7);
  EXPECT_FALSE(over.accepted);
  EXPECT_TRUE(over.rejectedOverCap);

  auto deny = queue.enqueueFromBinding("findPlatformerPath", 11, {0, 0}, "", 7);
  EXPECT_FALSE(deny.accepted);
  EXPECT_TRUE(deny.rejectedDenyClass);

  // Allow path does not grow the queue.
  size_t before = queue.size();
  auto allow = queue.enqueueFromBinding("material", 11, {0, 0}, "", 7);
  EXPECT_TRUE(allow.accepted);
  EXPECT_EQ(queue.size(), before);

  queue.clear();
  auto wireHop = queue.enqueueFromBinding("wire", 11, {0, 0}, "", 7);
  EXPECT_TRUE(wireHop.accepted);
  EXPECT_EQ(queue.intents()[0].kind, LocalWorldIntentKind::WireMutate);
}

TEST(LocalWorldApiTest, ZeroWorldPointerOnSimOwnerPathContract) {
  // P3b PASS criterion: LocalWorldView path never declares a live World*.
  EXPECT_FALSE(LocalWorldView::HoldsLiveWorldPointer);
  EXPECT_FALSE(FakeLocalWorldView::HoldsLiveWorldPointer);

  // Deny list must keep path-on-World* / liquid engine off the owner.
  for (auto const& name : {"findPlatformerPath", "liquidAlongLine", "loadRegion"}) {
    EXPECT_EQ(localWorldClassifyOrDeny(name), LocalWorldBindingClass::Deny) << name;
  }
  // Spawns + wire are hops, never silent Allow. Off-mode still skips enqueue via Object context.
  for (auto const& name : {"spawnItem", "spawnNpc", "spawnLiquid", "placeObject", "wire"}) {
    EXPECT_EQ(localWorldClassifyOrDeny(name), LocalWorldBindingClass::IntentHop) << name;
  }
}
