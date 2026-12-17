#include "gtest/gtest.h"

#include "StarSectorObjectTick.hpp"
#include "StarRegionalSim.hpp"

using namespace Star;

namespace {

AllowlistView makeAllow(List<String> listed) {
  ObjectSimAllowlist allow(std::move(listed));
  AllowlistView view;
  view.listed = [allow](String const& n) { return allow.isAllowed(n); };
  view.denied = [](String const& n) { return ObjectSimAllowlist::isHardDenied(n); };
  return view;
}

SectorObjectTickInput mk(
    int64_t id, String name, Vec2I tile, bool master = true, EntityType type = EntityType::Object, bool finite = true) {
  SectorObjectTickInput o;
  o.entityId = id;
  o.name = std::move(name);
  o.tile = tile;
  o.tileFinite = finite;
  o.master = master;
  o.type = type;
  o.worldStep = 1;
  return o;
}

}

TEST(SectorObjectTickTest, O1ListedAndUnlisted) {
  auto allow = makeAllow({"relay", "source"});
  auto plan = planTicks(
      {mk(1, "relay", {1, 1}), mk(2, "source", {2, 2}), mk(3, "other", {3, 3})}, allow);
  ASSERT_EQ(plan.batches.size(), 1u);
  EXPECT_EQ(plan.batches[0].sector.sx, 0);
  ASSERT_EQ(plan.batches[0].ids.size(), 2u);
  EXPECT_EQ(plan.batches[0].ids[0], 1);
  EXPECT_EQ(plan.batches[0].ids[1], 2);
  EXPECT_TRUE(plan.skip.admittedThisStep.contains(1));
  EXPECT_TRUE(plan.skip.admittedThisStep.contains(2));
  EXPECT_FALSE(plan.skip.admittedThisStep.contains(3));
}

TEST(SectorObjectTickTest, O2DeniedEvenIfListed) {
  // isHardDenied already rejects network_router — do not add fu_/isn_ names to allowlist.
  auto allow = makeAllow({"network_router", "relay"});
  auto plan = planTicks({mk(9, "network_router", {0, 0}), mk(1, "relay", {0, 0})}, allow);
  ASSERT_EQ(plan.batches.size(), 1u);
  ASSERT_EQ(plan.batches[0].ids.size(), 1u);
  EXPECT_EQ(plan.batches[0].ids[0], 1);
  EXPECT_FALSE(admitObjectTick(mk(9, "network_router", {0, 0}), allow));
}

TEST(SectorObjectTickTest, O3SlaveSkipped) {
  auto allow = makeAllow({"relay"});
  auto plan = planTicks({mk(1, "relay", {0, 0}, false)}, allow);
  EXPECT_TRUE(plan.batches.empty());
}

TEST(SectorObjectTickTest, O4NonObjectSkipped) {
  auto allow = makeAllow({"relay"});
  auto plan = planTicks({mk(1, "relay", {0, 0}, true, EntityType::Npc)}, allow);
  EXPECT_TRUE(plan.batches.empty());
}

TEST(SectorObjectTickTest, O5NonFiniteSkipped) {
  auto allow = makeAllow({"relay"});
  auto plan = planTicks({mk(1, "relay", {0, 0}, true, EntityType::Object, false)}, allow);
  EXPECT_EQ(plan.skipped, 1u);
  EXPECT_TRUE(plan.batches.empty());
}

TEST(SectorObjectTickTest, O6TwoSectorsOnceEach) {
  auto allow = makeAllow({"relay", "sink"});
  auto plan = planTicks({mk(1, "relay", {1, 1}), mk(2, "sink", {40, 1})}, allow);
  ASSERT_EQ(plan.batches.size(), 2u);
  EXPECT_EQ(plan.batches[0].sector.sx, 0);
  EXPECT_EQ(plan.batches[0].sector.sy, 0);
  ASSERT_EQ(plan.batches[0].ids.size(), 1u);
  EXPECT_EQ(plan.batches[0].ids[0], 1);
  EXPECT_EQ(plan.batches[1].sector.sx, 1);
  EXPECT_EQ(plan.batches[1].sector.sy, 0);
  ASSERT_EQ(plan.batches[1].ids.size(), 1u);
  EXPECT_EQ(plan.batches[1].ids[0], 2);
}

TEST(SectorObjectTickTest, O8HardDeniedStringFromHeader) {
  auto allow = makeAllow({"network_router"});
  EXPECT_FALSE(admitObjectTick(mk(1, "network_router", {0, 0}), allow));
}
