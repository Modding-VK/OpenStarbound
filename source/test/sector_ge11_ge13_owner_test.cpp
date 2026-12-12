#include "gtest/gtest.h"

#include "StarSectorHeatMapExtra.hpp"
#include "StarSectorObjectTick.hpp"
#include "StarSectorStepDriver.hpp"
#include "StarWorldGeometry.hpp"
#include "StarWorldRegionPartition.hpp"
#include "StarWorldRegionRuntime.hpp"

#include <thread>

using namespace Star;

namespace {

WorldRegionPartition harnessPartition() {
  return WorldRegionPartition(WorldGeometry(128, 128));
}

AdmissionClassifyInput protocolOwned(int64_t id) {
  AdmissionClassifyInput in;
  in.master = true;
  in.type = EntityType::Object;
  in.use.entityId = id;
  in.use.used = {BindingId::GetInputLevel, BindingId::GetOutputLevel, BindingId::ExportPublic};
  return in;
}

AdmissionClassifyInput residualUnsupported(int64_t id) {
  AdmissionClassifyInput in;
  in.master = true;
  in.type = EntityType::Object;
  in.use.entityId = id;
  in.use.used = {BindingId::GetInputLevel, BindingId::Unsupported};
  return in;
}

HashSet<int64_t> skipFromOwned(AdmissionClassifyResult const& part) {
  HashSet<int64_t> skip;
  for (auto id : part.sectorOwnedIds)
    skip.add(id);
  return skip;
}

List<int64_t> simulatedGlobalLoop(List<AdmissionClassifyInput> const& inputs, HashSet<int64_t> const& skip) {
  List<int64_t> globalLoop;
  for (auto const& in : inputs) {
    if (!skip.contains(in.use.entityId))
      globalLoop.append(in.use.entityId);
  }
  return globalLoop;
}

} // namespace

class SectorGe11Ge13OwnerTest : public ::testing::Test {
protected:
  void SetUp() override {
    // Oráculo D3 residual-on-WT: force residualSectorOwned off (OT-493 packaged ON).
    setWiringAdmissionEnabled(false);
    setWiringRegionStepHandoffEnabled(false);
    setWiringResidualSectorOwnedEnabled(false);
    setWiringRegionStepHandoff({});
    SectorHeatMapExtra::setEnabled(false);
    SectorHeatMapExtra::clear();
  }
  void TearDown() override {
    setWiringAdmissionEnabled(false);
    setWiringRegionStepHandoffEnabled(false);
    setWiringResidualSectorOwnedEnabled(false);
    setWiringRegionStepHandoff({});
    SectorHeatMapExtra::setEnabled(false);
    SectorHeatMapExtra::clear();
  }
};

// ≥11 — skip/partition product on LocalShadow owner (classifyOpen + SkipSet).
// Cap KEEP dual · BindingId path · ¬allowlist name · ¬WS · ¬StarObject · ¬etapa12 FIRE.
// Evidence: sector_thread ≥11/14 ⇔ A1 softcite pós AG+Desktop absorb.
TEST_F(SectorGe11Ge13OwnerTest, Ge11SkipPartitionOwnerDualKeep) {
  EXPECT_EQ(WorldRegionPartition::SectorsPerRegion, 2u);
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());

  // Dual · OFF KEEP first — classifyOpen mode-off leaves everyone on global loop.
  List<AdmissionClassifyInput> fixture;
  fixture.append(protocolOwned(10)); // source
  fixture.append(protocolOwned(20)); // relay
  fixture.append(protocolOwned(30)); // sink
  fixture.append(residualUnsupported(40));
  auto offPart = classifyOpenAdmissions(false, fixture);
  EXPECT_EQ(offPart.sectorOwnedIds.size(), 0u);
  EXPECT_EQ(offPart.residualIds.size(), 0u);
  EXPECT_EQ(offPart.residualDenied, 0u);
  EXPECT_EQ(simulatedGlobalLoop(fixture, skipFromOwned(offPart)).size(), 4u);

  SectorStepHooks offHooks;
  offHooks.censusVisible = [] {};
  offHooks.scripts = [] {};
  offHooks.inboxLocal = [] {};
  offHooks.applyWireMutate = [] {};
  offHooks.applySpawn = [] {};
  offHooks.applyBatch = [] {};
  offHooks.schedule = [] {};
  offHooks.phaseA = [] {};
  offHooks.phaseB = [] {};
  offHooks.censusPublish = [] {};
  offHooks.heat = [] {};
  SectorStepInput offIn;
  offIn.wiringUpdateThisStep = true;
  auto offFirst = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks);
  EXPECT_TRUE(offFirst.phases.empty());

  setWiringAdmissionEnabled(true);
  WorldRegionRuntimeCoordinator runtime(21, harnessPartition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto wtId = std::this_thread::get_id();
  bool partitionOffWt = false;
  bool stepRan = false;
  AdmissionClassifyResult ownerPart;
  HashSet<int64_t> ownerSkip;
  List<int64_t> ownerGlobal;
  uint32_t processCalls = 0;

  setWiringRegionStepHandoffEnabled(true);
  setWiringRegionStepHandoff([&](Vec2U const& region, std::function<void()> step) {
    return runtime.runAuthoritativeSectorStep(region, std::move(step))
        == WorldRegionSectorStepResult::Applied;
  });

  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(0, 0), [&] {
    partitionOffWt = (std::this_thread::get_id() != wtId);

    // BindingId admission on owner — protocol fixture sectorOwned · Unsupported residual.
    ownerPart = classifyOpenAdmissions(true, fixture);
    ownerSkip = skipFromOwned(ownerPart);
    ownerGlobal = simulatedGlobalLoop(fixture, ownerSkip);
    processCalls = ownerPart.residualIds.empty() ? 0u : 1u;

    SectorStepHooks hooks;
    hooks.censusVisible = [] {};
    hooks.scripts = [&] {
      // Owner scripts only see sectorOwned SkipSet members.
      EXPECT_TRUE(ownerSkip.contains(10));
      EXPECT_TRUE(ownerSkip.contains(20));
      EXPECT_TRUE(ownerSkip.contains(30));
      EXPECT_FALSE(ownerSkip.contains(40));
    };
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
    auto r = runStepIfOn(/*regionalSimOff=*/false, in, hooks);
    stepRan = !r.phases.empty();
  }));

  EXPECT_TRUE(stepRan);
  EXPECT_TRUE(partitionOffWt);
  EXPECT_EQ(ownerPart.sectorOwnedIds.size(), 3u);
  EXPECT_EQ(ownerPart.residualIds.size(), 1u);
  EXPECT_EQ(ownerPart.residualIds[0], 40);
  EXPECT_EQ(ownerPart.residualDenied, 1u);
  EXPECT_EQ(ownerGlobal.size(), 1u);
  EXPECT_EQ(ownerGlobal[0], 40);
  EXPECT_EQ(processCalls, 1u);

  // Empty residual ⇒ processCalls 0 (D6 product on owner partition).
  List<AdmissionClassifyInput> protocolOnly;
  protocolOnly.append(protocolOwned(1));
  protocolOnly.append(protocolOwned(2));
  protocolOnly.append(protocolOwned(3));
  auto emptyResidual = classifyOpenAdmissions(true, protocolOnly);
  EXPECT_EQ(emptyResidual.residualDenied, 0u);
  EXPECT_EQ(emptyResidual.residualIds.empty() ? 0u : 1u, 0u);
  EXPECT_EQ(simulatedGlobalLoop(protocolOnly, skipFromOwned(emptyResidual)).size(), 0u);

  // Dual · OFF KEEP again.
  setWiringRegionStepHandoffEnabled(false);
  setWiringRegionStepHandoff({});
  setWiringAdmissionEnabled(false);
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  auto offAgain = classifyOpenAdmissions(false, fixture);
  EXPECT_EQ(offAgain.sectorOwnedIds.size(), 0u);
  EXPECT_EQ(offAgain.residualDenied, 0u);
  auto offStep = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks);
  EXPECT_TRUE(offStep.phases.empty());

  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}

// ≥13 — residual heat product: residual → WT load · ¬sector phase; owned → ObjectTick;
// heat binder on owner step · dual Cap KEEP · F6 HOLD (¬WS).
// Evidence: sector_thread ≥13/14 ⇔ A1 softcite pós AG+Desktop absorb.
TEST_F(SectorGe11Ge13OwnerTest, Ge13ResidualHeatOwnerDualKeep) {
  EXPECT_FALSE(SectorHeatMapExtra::enabled());
  EXPECT_FALSE(wiringAdmissionEnabled());

  SectorStepHooks offHooks;
  offHooks.censusVisible = [] {};
  offHooks.scripts = [] {};
  offHooks.inboxLocal = [] {};
  offHooks.applyWireMutate = [] {};
  offHooks.applySpawn = [] {};
  offHooks.applyBatch = [] {};
  offHooks.schedule = [] {};
  offHooks.phaseA = [] {};
  offHooks.phaseB = [] {};
  offHooks.censusPublish = [] {};
  uint32_t heatOffPath = 0;
  offHooks.heat = [&] { ++heatOffPath; };
  SectorStepInput offIn;
  offIn.wiringUpdateThisStep = true;
  auto offFirst = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks);
  EXPECT_TRUE(offFirst.phases.empty());
  EXPECT_EQ(heatOffPath, 0u);

  setWiringAdmissionEnabled(true);
  SectorHeatMapExtra::setEnabled(true);

  WorldRegionRuntimeCoordinator runtime(22, harnessPartition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto wtId = std::this_thread::get_id();
  bool heatOffWt = false;
  bool residualNotedOnWtAffinity = false;
  List<String> orderLog;
  uint32_t processCalls = 0;

  List<AdmissionClassifyInput> mixed;
  mixed.append(protocolOwned(10));
  mixed.append(protocolOwned(20));
  mixed.append(residualUnsupported(40));

  setWiringRegionStepHandoffEnabled(true);
  setWiringRegionStepHandoff([&](Vec2U const& region, std::function<void()> step) {
    return runtime.runAuthoritativeSectorStep(region, std::move(step))
        == WorldRegionSectorStepResult::Applied;
  });

  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(0, 0), [&] {
    auto part = classifyOpenAdmissions(true, mixed);
    EXPECT_EQ(part.sectorOwnedIds.size(), 2u);
    EXPECT_EQ(part.residualIds.size(), 1u);
    EXPECT_EQ(part.residualDenied, 1u);
    processCalls = part.residualIds.empty() ? 0u : 1u;

    SectorStepHooks hooks;
    hooks.censusVisible = [&] { orderLog.append("censusVisible"); };
    hooks.scripts = [&] {
      orderLog.append("scripts");
      // Owned ObjectTick lands on sector cell — not residual.
      SectorHeatMapExtra::noteSectorPhase(0, 0, SectorPhaseKind::ObjectTick, 0.15);
    };
    hooks.inboxLocal = [&] { orderLog.append("inbox"); };
    hooks.applyWireMutate = [&] { orderLog.append("wireMutate"); };
    hooks.applySpawn = [&] { orderLog.append("spawn"); };
    hooks.applyBatch = [&] { orderLog.append("batch"); };
    hooks.schedule = [&] { orderLog.append("schedule"); };
    hooks.phaseA = [&] { orderLog.append("phaseA"); };
    hooks.phaseB = [&] {
      orderLog.append("phaseB");
      SectorHeatMapExtra::noteSectorPhase(0, 0, SectorPhaseKind::PhaseB, 0.05);
    };
    hooks.censusPublish = [&] { orderLog.append("censusPublish"); };
    hooks.heat = [&] {
      heatOffWt = (std::this_thread::get_id() != wtId);
      orderLog.append("heat");
      // Residual process: no SectorPhaseKind — busy stays on world-thread layer.
      if (processCalls > 0) {
        SectorHeatMapExtra::noteWorldThreadLoad(0.4f);
        residualNotedOnWtAffinity = true;
      }
    };

    SectorStepInput in;
    in.wiringUpdateThisStep = true;
    auto r = runStepIfOn(/*regionalSimOff=*/false, in, hooks);
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::Heat));
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::Scripts));
  }));

  EXPECT_EQ(processCalls, 1u);
  EXPECT_TRUE(heatOffWt);
  EXPECT_TRUE(residualNotedOnWtAffinity);
  EXPECT_NE(orderLog.indexOf(String("heat")), NPos);
  EXPECT_LT(orderLog.indexOf(String("scripts")), orderLog.indexOf(String("heat")));

  SectorHeatMapExtra::publishViewport(0, 0);
  auto objectTick = SectorHeatMapExtra::latestPhaseSeconds(0, 0, SectorPhaseKind::ObjectTick);
  auto phaseB = SectorHeatMapExtra::latestPhaseSeconds(0, 0, SectorPhaseKind::PhaseB);
  ASSERT_TRUE(objectTick);
  ASSERT_TRUE(phaseB);
  EXPECT_NEAR(*objectTick, 0.15f, 1e-5f);
  EXPECT_NEAR(*phaseB, 0.05f, 1e-5f);
  // Residual must not invent a sector phase cell for the residual id path.
  auto snap = SectorHeatMapExtra::latest();
  ASSERT_TRUE(snap);
  EXPECT_NEAR(snap->worldThreadLoad, 0.4f, 1e-5f);
  EXPECT_NE(snap->worldThreadLoad, *objectTick);

  // Empty residual: heat binder still runs · ¬worldThreadLoad bump from residual.
  SectorHeatMapExtra::clear();
  SectorHeatMapExtra::setEnabled(true);
  orderLog.clear();
  processCalls = 0;
  residualNotedOnWtAffinity = false;
  List<AdmissionClassifyInput> protocolOnly;
  protocolOnly.append(protocolOwned(1));
  protocolOnly.append(protocolOwned(2));
  protocolOnly.append(protocolOwned(3));

  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(0, 0), [&] {
    auto part = classifyOpenAdmissions(true, protocolOnly);
    EXPECT_EQ(part.residualDenied, 0u);
    processCalls = part.residualIds.empty() ? 0u : 1u;

    SectorStepHooks hooks;
    hooks.censusVisible = [] {};
    hooks.scripts = [&] {
      SectorHeatMapExtra::noteSectorPhase(0, 0, SectorPhaseKind::ObjectTick, 0.1);
    };
    hooks.inboxLocal = [] {};
    hooks.applyWireMutate = [] {};
    hooks.applySpawn = [] {};
    hooks.applyBatch = [] {};
    hooks.schedule = [] {};
    hooks.phaseA = [] {};
    hooks.phaseB = [] {};
    hooks.censusPublish = [] {};
    hooks.heat = [&] {
      orderLog.append("heat");
      if (processCalls > 0) {
        SectorHeatMapExtra::noteWorldThreadLoad(0.9f);
        residualNotedOnWtAffinity = true;
      }
    };
    SectorStepInput in;
    in.wiringUpdateThisStep = true;
    runStepIfOn(/*regionalSimOff=*/false, in, hooks);
  }));

  EXPECT_EQ(processCalls, 0u);
  EXPECT_FALSE(residualNotedOnWtAffinity);
  EXPECT_NE(orderLog.indexOf(String("heat")), NPos);
  SectorHeatMapExtra::publishViewport(0, 0);
  auto emptyTick = SectorHeatMapExtra::latestPhaseSeconds(0, 0, SectorPhaseKind::ObjectTick);
  ASSERT_TRUE(emptyTick);
  EXPECT_NEAR(*emptyTick, 0.1f, 1e-5f);
  auto emptySnap = SectorHeatMapExtra::latest();
  ASSERT_TRUE(emptySnap);
  EXPECT_NEAR(emptySnap->worldThreadLoad, 0.0f, 1e-5f);

  // Dual · OFF KEEP.
  setWiringRegionStepHandoffEnabled(false);
  setWiringRegionStepHandoff({});
  setWiringAdmissionEnabled(false);
  SectorHeatMapExtra::setEnabled(false);
  SectorHeatMapExtra::clear();
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(SectorHeatMapExtra::enabled());
  heatOffPath = 0;
  auto offSecond = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks);
  EXPECT_TRUE(offSecond.phases.empty());
  EXPECT_EQ(heatOffPath, 0u);

  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}
