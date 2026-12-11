#include "gtest/gtest.h"

#include "StarRegionalSim.hpp"

using namespace Star;

TEST(RegionalSimP4Test, ModeFromConfigDefaultsOn) {
  // OT-493 Cap flip: omitted regionalSim → packaged "on".
  auto packaged = RegionalSimConfig::fromWorldThreadingJson(JsonObject{});
  EXPECT_EQ(packaged.mode, RegionalSimMode::On);
  EXPECT_TRUE(packaged.allowlistNames.empty());

  auto off = RegionalSimConfig::fromWorldThreadingJson(JsonObject{{"regionalSim", "off"}});
  EXPECT_EQ(off.mode, RegionalSimMode::Off);

  auto on = RegionalSimConfig::fromWorldThreadingJson(JsonObject{
      {"regionalSim", "on"},
      {"objectSimAllowlist", JsonArray{"outpostlight", "apexfountain1"}},
      {"regionalSimIntentCap", 8}});
  EXPECT_EQ(on.mode, RegionalSimMode::On);
  EXPECT_EQ(on.allowlistNames.size(), 2u);
  EXPECT_EQ(on.intentCapPerOwner, 8u);
  EXPECT_STREQ(regionalSimModeName(RegionalSimMode::Shadow), "shadow");
}

TEST(RegionalSimP4Test, HardDenyNetworkRouterAndM7) {
  ObjectSimAllowlist allow({"network_router", "outpostlight", "isn_batterystation"});
  EXPECT_TRUE(ObjectSimAllowlist::isHardDenied("network_router"));
  EXPECT_TRUE(ObjectSimAllowlist::isHardDenied("isn_batterystation"));
  EXPECT_TRUE(ObjectSimAllowlist::isHardDenied("fu_powersolarpanel"));
  EXPECT_FALSE(ObjectSimAllowlist::isHardDenied("outpostlight"));

  // Even if listed, hard deny wins.
  EXPECT_FALSE(allow.isAllowed("network_router"));
  EXPECT_FALSE(allow.isAllowed("isn_batterystation"));
  EXPECT_TRUE(allow.isAllowed("outpostlight"));
}

TEST(RegionalSimP4Test, RouteRespectsModeAndAllowlist) {
  ObjectSimAllowlist allow({"outpostlight"});
  EXPECT_EQ(routeObjectForRegionalSim(RegionalSimMode::Off, allow, "outpostlight"), SimOwnerRoute::WorldThread);
  EXPECT_EQ(routeObjectForRegionalSim(RegionalSimMode::Shadow, allow, "outpostlight"), SimOwnerRoute::SimOwner);
  EXPECT_EQ(routeObjectForRegionalSim(RegionalSimMode::On, allow, "outpostlight"), SimOwnerRoute::SimOwner);
  EXPECT_EQ(routeObjectForRegionalSim(RegionalSimMode::On, allow, "chest"), SimOwnerRoute::WorldThread);
  EXPECT_EQ(routeObjectForRegionalSim(RegionalSimMode::On, allow, "network_router"), SimOwnerRoute::HardDenied);
}

TEST(RegionalSimP4Test, ParallelOwnersTickAllowlistedAcrossTwoRegions) {
  WorldGeometry geometry(128, 128);
  RegionalSimConfig cfg;
  cfg.mode = RegionalSimMode::On;
  cfg.allowlistNames = {"outpostlight", "apexfountain1"};

  FakeLocalWorldView view(geometry);
  LocalWorldTileSample sample;
  sample.material = 7;
  view.setTile({10, 10}, sample);
  view.setTile({80, 10}, sample);

  SimOwnerObjectTickHarness harness(geometry, cfg);
  harness.setView(&view);

  // Place two allowlisted objects far apart → distinct 2×2 regions.
  EXPECT_TRUE(harness.admit({1, "outpostlight", {10.5f, 10.5f}, {}}));
  EXPECT_TRUE(harness.admit({2, "apexfountain1", {80.5f, 10.5f}, {}}));
  // Denied / residual stay on WT path.
  EXPECT_FALSE(harness.admit({3, "network_router", {12.f, 12.f}, {}}));
  EXPECT_FALSE(harness.admit({4, "chest", {11.f, 11.f}, {}}));

  auto m = harness.runStep(/*step=*/9, /*parallel=*/true);
  EXPECT_EQ(m.objectsTicked, 2u);
  EXPECT_EQ(m.ownerSteps, 2u);
  EXPECT_EQ(m.parallelOwnersUsed, 2u);
  EXPECT_EQ(m.hardDenied, 1u);
  EXPECT_EQ(m.worldThreadResidual, 1u);
  // material is Allow: enqueueFromBinding returns accepted without growing the intent queue.
  EXPECT_EQ(m.intentsAccepted, 2u);
  EXPECT_EQ(m.intentsRejected, 0u);
}

TEST(RegionalSimP4Test, OffModeNeverAdmitsEvenIfAllowlisted) {
  RegionalSimConfig cfg;
  cfg.mode = RegionalSimMode::Off;
  cfg.allowlistNames = {"outpostlight"};
  SimOwnerObjectTickHarness harness(WorldGeometry(64, 64), cfg);
  EXPECT_FALSE(harness.admit({1, "outpostlight", {5.f, 5.f}, {}}));
  auto m = harness.runStep(1, true);
  EXPECT_EQ(m.objectsTicked, 0u);
  EXPECT_EQ(m.worldThreadResidual, 1u);
}
