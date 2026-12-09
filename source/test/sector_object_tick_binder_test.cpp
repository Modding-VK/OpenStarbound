#include "gtest/gtest.h"

#include "StarSectorObjectTickBinder.hpp"
#include "StarSectorStepDriver.hpp"

using namespace Star;

namespace {

AllowlistView makeAllow(List<String> listed) {
  AllowlistView view;
  view.listed = [listed](String const& n) {
    for (auto const& x : listed) {
      if (x == n)
        return true;
    }
    return false;
  };
  // Mirror isHardDenied("network_router") without linking RegionalSim / Object.
  view.denied = [](String const& n) { return n == "network_router"; };
  return view;
}

} // namespace

class SectorObjectTickBinderTest : public ::testing::Test {
protected:
  void SetUp() override {
    setWiringAdmissionEnabled(false);
    setWiringRegionStepHandoffEnabled(false);
    setWiringRegionStepHandoff({});
  }
  void TearDown() override {
    setWiringAdmissionEnabled(false);
    setWiringRegionStepHandoffEnabled(false);
    setWiringRegionStepHandoff({});
  }
};

// G1 — Cap KEEP off: runStepIfOn(regionalSimOff) ⇒ scripts never planTicks.
TEST_F(SectorObjectTickBinderTest, G1KeepOffNoPlanTicks) {
  SectorObjectTickBinder b;
  b.objects.append(objectTickFixture(1, "relay", {1, 1}));
  b.allow = makeAllow({"relay"});
  b.regionalSimOff = true;

  SectorStepHooks hooks;
  objectTickBindStepHooks(hooks, b);
  hooks.censusVisible = [] {};
  hooks.inboxLocal = [] {};
  hooks.applyWireMutate = [] {};
  hooks.applySpawn = [] {};
  hooks.applyBatch = [] {};
  hooks.schedule = [] {};
  hooks.phaseA = [] {};
  hooks.phaseB = [] {};
  hooks.censusPublish = [] {};
  hooks.heat = [] {};

  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  auto off = runStepIfOn(/*regionalSimOff=*/true, in, hooks);
  EXPECT_TRUE(off.phases.empty());
  EXPECT_EQ(b.planTicksCalls, 0u);
  EXPECT_FALSE(b.ran);
  EXPECT_EQ(objectTickUpdateCount(b, 1), 0u);

  // Even if caller forgets regionalSimOff on binder, step gate keeps KEEP.
  b.regionalSimOff = false;
  auto stillOff = runStepIfOn(true, in, hooks);
  EXPECT_TRUE(stillOff.phases.empty());
  EXPECT_EQ(b.planTicksCalls, 0u);
}

// G2 — mode-on scripts: listed masters tick once · unlisted absent · SkipSet.
TEST_F(SectorObjectTickBinderTest, G2PlanTicksOnScriptsHook) {
  SectorObjectTickBinder b;
  b.objects.append(objectTickFixture(1, "relay", {1, 1}));
  b.objects.append(objectTickFixture(2, "source", {2, 2}));
  b.objects.append(objectTickFixture(3, "other", {3, 3}));
  b.allow = makeAllow({"relay", "source"});
  b.regionalSimOff = false;

  SectorStepHooks hooks;
  objectTickBindStepHooks(hooks, b);
  hooks.censusVisible = [] {};
  hooks.inboxLocal = [] {};
  hooks.applyWireMutate = [] {};
  hooks.applySpawn = [] {};
  hooks.applyBatch = [] {};
  hooks.schedule = [] {};
  hooks.phaseA = [] {};
  hooks.phaseB = [] {};
  hooks.censusPublish = [] {};
  hooks.heat = [] {};

  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  auto r = runStepIfOn(false, in, hooks);
  EXPECT_TRUE(r.phases.contains(SectorStepPhase::Scripts));
  EXPECT_EQ(b.planTicksCalls, 1u);
  EXPECT_TRUE(b.ran);
  ASSERT_EQ(objectTickBatches(b).size(), 1u);
  ASSERT_EQ(objectTickBatches(b)[0].ids.size(), 2u);
  EXPECT_EQ(objectTickBatches(b)[0].ids[0], 1);
  EXPECT_EQ(objectTickBatches(b)[0].ids[1], 2);
  EXPECT_EQ(objectTickUpdateCount(b, 1), 1u);
  EXPECT_EQ(objectTickUpdateCount(b, 2), 1u);
  EXPECT_EQ(objectTickUpdateCount(b, 3), 0u);
  EXPECT_TRUE(objectTickSkip(b).admittedThisStep.contains(1));
  EXPECT_FALSE(objectTickSkip(b).admittedThisStep.contains(3));
}

// G3 — denied even if listed · slave · non-finite skipped.
TEST_F(SectorObjectTickBinderTest, G3DeniedSlaveNonFinite) {
  SectorObjectTickBinder b;
  b.objects.append(objectTickFixture(9, "network_router", {0, 0}));
  b.objects.append(objectTickFixture(1, "relay", {0, 0}, /*master=*/false));
  b.objects.append(objectTickFixture(2, "sink", {0, 0}, true, /*tileFinite=*/false));
  b.objects.append(objectTickFixture(3, "source", {0, 0}));
  b.allow = makeAllow({"network_router", "relay", "sink", "source"});
  b.regionalSimOff = false;

  objectTickRunScripts(b);
  EXPECT_EQ(b.planTicksCalls, 1u);
  ASSERT_EQ(objectTickBatches(b).size(), 1u);
  ASSERT_EQ(objectTickBatches(b)[0].ids.size(), 1u);
  EXPECT_EQ(objectTickBatches(b)[0].ids[0], 3);
  EXPECT_EQ(b.last.skipped, 1u);
  EXPECT_EQ(objectTickUpdateCount(b, 9), 0u);
  EXPECT_EQ(objectTickUpdateCount(b, 1), 0u);
  EXPECT_EQ(objectTickUpdateCount(b, 2), 0u);
  EXPECT_EQ(objectTickUpdateCount(b, 3), 1u);
}

// G4 — two sectors · each id once (O6).
TEST_F(SectorObjectTickBinderTest, G4TwoSectorsOnceEach) {
  SectorObjectTickBinder b;
  b.objects.append(objectTickFixture(1, "relay", {1, 1}));
  b.objects.append(objectTickFixture(2, "sink", {40, 1}));
  b.allow = makeAllow({"relay", "sink"});
  objectTickRunScripts(b);
  ASSERT_EQ(objectTickBatches(b).size(), 2u);
  EXPECT_EQ(objectTickBatches(b)[0].sector.sx, 0);
  EXPECT_EQ(objectTickBatches(b)[1].sector.sx, 1);
  EXPECT_EQ(objectTickUpdateCount(b, 1), 1u);
  EXPECT_EQ(objectTickUpdateCount(b, 2), 1u);
}

// G5 — binder.regionalSimOff alone blocks planTicks (hook path).
TEST_F(SectorObjectTickBinderTest, G5BinderOffFlag) {
  SectorObjectTickBinder b;
  b.objects.append(objectTickFixture(1, "relay", {0, 0}));
  b.allow = makeAllow({"relay"});
  b.regionalSimOff = true;
  objectTickRunScripts(b);
  EXPECT_EQ(b.planTicksCalls, 0u);
  EXPECT_FALSE(b.ran);
  EXPECT_EQ(objectTickUpdateCount(b, 1), 0u);
}

// G6 — NodeRead N3: update sees prior publish · N6 modeOff skips map.
TEST_F(SectorObjectTickBinderTest, G6NodeReadPriorPublishAndModeOff) {
  SectorObjectTickBinder b;
  b.nodeRead.inputLevel[{1, 1}] = {false};
  b.nodeRead.inputStale[{1, 1}] = {false};
  b.nodeReadModeOff = false;
  bool stale = true;
  EXPECT_FALSE(objectTickReadInput(b, {1, 1}, 0, &stale));
  EXPECT_EQ(b.nodeMapReads, 1u);

  b.nodeRead.inputLevel[{1, 1}] = {true};
  EXPECT_TRUE(objectTickReadInput(b, {1, 1}, 0, &stale));
  EXPECT_EQ(b.nodeMapReads, 2u);

  b.nodeReadModeOff = true;
  uint32_t before = b.nodeMapReads;
  EXPECT_FALSE(objectTickReadInput(b, {1, 1}, 0, &stale));
  EXPECT_EQ(b.nodeMapReads, before);
}

// G7 — dual KEEP: off step then on scripts then off again (same binder binary).
TEST_F(SectorObjectTickBinderTest, G7DualKeepOffOnOff) {
  SectorObjectTickBinder b;
  b.objects.append(objectTickFixture(10, "source", {0, 0}));
  b.objects.append(objectTickFixture(20, "relay", {1, 0}));
  b.objects.append(objectTickFixture(30, "sink", {2, 0}));
  b.allow = makeAllow({"source", "relay", "sink"});

  SectorStepHooks hooks;
  objectTickBindStepHooks(hooks, b);
  hooks.censusVisible = [] {};
  hooks.inboxLocal = [] {};
  hooks.applyWireMutate = [] {};
  hooks.applySpawn = [] {};
  hooks.applyBatch = [] {};
  hooks.schedule = [] {};
  hooks.phaseA = [] {};
  hooks.phaseB = [] {};
  hooks.censusPublish = [] {};
  hooks.heat = [] {};
  SectorStepInput in;
  in.wiringUpdateThisStep = true;

  auto off1 = runStepIfOn(true, in, hooks);
  EXPECT_TRUE(off1.phases.empty());
  EXPECT_EQ(b.planTicksCalls, 0u);

  auto on = runStepIfOn(false, in, hooks);
  EXPECT_TRUE(on.phases.contains(SectorStepPhase::Scripts));
  EXPECT_EQ(b.planTicksCalls, 1u);
  EXPECT_EQ(objectTickUpdateCount(b, 10), 1u);
  EXPECT_EQ(objectTickUpdateCount(b, 20), 1u);
  EXPECT_EQ(objectTickUpdateCount(b, 30), 1u);

  auto off2 = runStepIfOn(true, in, hooks);
  EXPECT_TRUE(off2.phases.empty());
  EXPECT_EQ(b.planTicksCalls, 1u); // off path never re-ran
}

// G8 — ¬fu_/isn_ fixtures; protocol names only.
TEST_F(SectorObjectTickBinderTest, G8GenericProtocolNames) {
  SectorObjectTickBinder b;
  b.objects.append(objectTickFixture(1, "source", {0, 0}));
  b.objects.append(objectTickFixture(2, "relay", {1, 0}));
  b.objects.append(objectTickFixture(3, "sink", {2, 0}));
  b.allow = makeAllow({"source", "relay", "sink"});
  objectTickRunScripts(b);
  for (auto const& o : b.objects) {
    EXPECT_EQ(o.name.find("fu_"), NPos);
    EXPECT_EQ(o.name.find("isn_"), NPos);
  }
  EXPECT_EQ(objectTickBatches(b)[0].ids.size(), 3u);
}
