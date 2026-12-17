#include "gtest/gtest.h"

#include "StarRegionalSim.hpp"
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

uint32_t processCallsFor(AdmissionClassifyResult const& part) {
  return part.residualIds.empty() ? 0u : 1u;
}

void fillNoopHooks(SectorStepHooks& hooks) {
  hooks.censusVisible = [] {};
  hooks.scripts = [] {};
  hooks.inboxLocal = [] {};
  hooks.applyWireMutate = [] {};
  hooks.applySpawn = [] {};
  hooks.applyBatch = [] {};
  hooks.schedule = [] {};
  hooks.phaseA = [] {};
  hooks.phaseB = [] {};
  hooks.censusPublish = [] {};
  hooks.heat = [] {};
}

} // namespace

class SectorEtapa12AdmitVivoTest : public ::testing::Test {
protected:
  void SetUp() override {
    // Oráculo D3 residual-on-WT: force residualSectorOwned off (OT-493 packaged ON).
    setWiringAdmissionEnabled(false);
    setWiringRegionStepHandoffEnabled(false);
    setWiringResidualSectorOwnedEnabled(false);
    setWiringRegionStepHandoff({});
  }
  void TearDown() override {
    setWiringAdmissionEnabled(false);
    setWiringRegionStepHandoffEnabled(false);
    setWiringResidualSectorOwnedEnabled(false);
    setWiringRegionStepHandoff({});
  }
};

// Etapa 12 — admitOpen vivo harness prove (D1–D6 + BindingId + dual Cap KEEP).
// Path-free vs A3 StarWorldServer · ¬reabrir #310–#312 · ¬StarObject live · packaged defaults off.
// Evidence: etapa12 softcite ⇔ A1 pós AG+Desktop absorb (¬inferir do PR).
TEST_F(SectorEtapa12AdmitVivoTest, Etapa12AdmitVivoHarnessDualKeep) {
  EXPECT_EQ(WorldRegionPartition::SectorsPerRegion, 2u);
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE((bool)wiringRegionStepHandoff());

  // Fixture etapa 11 roles: source/relay/sink protocol-only.
  List<AdmissionClassifyInput> fixture;
  fixture.append(protocolOwned(10)); // source
  fixture.append(protocolOwned(20)); // relay
  fixture.append(protocolOwned(30)); // sink

  // --- D2 · Cap KEEP OFF first ---
  auto offPart = classifyOpenAdmissions(false, fixture);
  EXPECT_EQ(offPart.sectorOwnedIds.size(), 0u);
  EXPECT_EQ(offPart.residualIds.size(), 0u);
  EXPECT_EQ(offPart.residualDenied, 0u);
  EXPECT_EQ(simulatedGlobalLoop(fixture, skipFromOwned(offPart)).size(), 3u);

  SectorStepHooks offHooks;
  fillNoopHooks(offHooks);
  SectorStepInput offIn;
  offIn.wiringUpdateThisStep = true;
  auto offFirst = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks);
  EXPECT_TRUE(offFirst.phases.empty());

  // D4 — admitOpen never consults isHardDenied (name path intact separately).
  static char const* const kDeniedName = "network_router";
  EXPECT_TRUE(ObjectSimAllowlist::isHardDenied(kDeniedName));
  ScriptBindingUse protocolUse;
  protocolUse.entityId = 1;
  protocolUse.used = {BindingId::GetInputLevel, BindingId::GetOutputLevel};
  auto d4 = admitOpen(true, true, EntityType::Object, protocolUse);
  EXPECT_TRUE(d4.sectorOwned);
  EXPECT_FALSE(d4.residual);

  setWiringAdmissionEnabled(true);
  WorldRegionRuntimeCoordinator runtime(12, harnessPartition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto wtId = std::this_thread::get_id();
  bool ownerOffWt = false;
  bool stepRan = false;
  List<int64_t> scriptsTicked;
  AdmissionClassifyResult d1Part;
  uint32_t d1ProcessCalls = 99;

  setWiringRegionStepHandoffEnabled(true);
  setWiringRegionStepHandoff([&](Vec2U const& region, std::function<void()> step) {
    return runtime.runAuthoritativeSectorStep(region, std::move(step))
        == WorldRegionSectorStepResult::Applied;
  });

  // --- D1 + D6 on LocalShadow owner (protocol fixture · residualDenied 0 · process 0) ---
  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(0, 0), [&] {
    ownerOffWt = (std::this_thread::get_id() != wtId);

    d1Part = classifyOpenAdmissions(true, fixture);
    auto skip = skipFromOwned(d1Part);
    auto global = simulatedGlobalLoop(fixture, skip);
    d1ProcessCalls = processCallsFor(d1Part);
    EXPECT_EQ(global.size(), 0u);

    // W-admit-2 route BindingId (flag on) · ¬name allowlist.
    auto route = wiringAdmitDecision(RegionalSimMode::On, true, EntityType::Object, fixture[0].use);
    EXPECT_TRUE(route.sectorOwned);
    EXPECT_EQ(routeObjectForWiringAdmission(RegionalSimMode::On, true, EntityType::Object, fixture[0].use),
        SimOwnerRoute::SimOwner);

    SectorStepHooks hooks;
    fillNoopHooks(hooks);
    hooks.scripts = [&] {
      scriptsTicked.clear();
      for (auto id : d1Part.sectorOwnedIds)
        scriptsTicked.append(id);
    };

    SectorStepInput in;
    in.wiringUpdateThisStep = true;
    auto r = runStepIfOn(/*regionalSimOff=*/false, in, hooks);
    stepRan = !r.phases.empty();
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::Scripts));
  }));

  EXPECT_TRUE(stepRan);
  EXPECT_TRUE(ownerOffWt);
  EXPECT_EQ(d1Part.sectorOwnedIds.size(), 3u);
  EXPECT_EQ(d1Part.residualIds.size(), 0u);
  EXPECT_EQ(d1Part.residualDenied, 0u);
  EXPECT_EQ(d1ProcessCalls, 0u);
  ASSERT_EQ(scriptsTicked.size(), 3u);
  EXPECT_EQ(scriptsTicked[0], 10);
  EXPECT_EQ(scriptsTicked[1], 20);
  EXPECT_EQ(scriptsTicked[2], 30);

  // --- D3 + residualDenied + processCalls==1 (Unsupported stays on global loop) ---
  List<AdmissionClassifyInput> mixed = fixture;
  mixed.append(residualUnsupported(40));
  auto mixedPart = classifyOpenAdmissions(true, mixed);
  EXPECT_EQ(mixedPart.sectorOwnedIds.size(), 3u);
  ASSERT_EQ(mixedPart.residualIds.size(), 1u);
  EXPECT_EQ(mixedPart.residualIds[0], 40);
  EXPECT_EQ(mixedPart.residualDenied, 1u);
  auto mixedGlobal = simulatedGlobalLoop(mixed, skipFromOwned(mixedPart));
  ASSERT_EQ(mixedGlobal.size(), 1u);
  EXPECT_EQ(mixedGlobal[0], 40);
  EXPECT_EQ(processCallsFor(mixedPart), 1u);
  EXPECT_EQ(routeObjectForWiringAdmission(RegionalSimMode::On, true, EntityType::Object, mixed[3].use),
      SimOwnerRoute::WorldThread);

  // --- noteBindingUse prior-step: empty used → owned; next step Unsupported → residual ---
  ScriptBindingUse prior;
  prior.entityId = 50;
  // First step empty used counts as supported.
  auto first = admitOpen(true, true, EntityType::Object, prior);
  EXPECT_TRUE(first.sectorOwned);
  noteBindingUse(prior, BindingId::Unsupported);
  auto next = admitOpen(true, true, EntityType::Object, prior);
  EXPECT_FALSE(next.sectorOwned);
  EXPECT_TRUE(next.residual);

  // --- Dual Cap KEEP OFF again · packaged defaults ---
  setWiringRegionStepHandoffEnabled(false);
  setWiringRegionStepHandoff({});
  setWiringAdmissionEnabled(false);
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE((bool)wiringRegionStepHandoff());

  auto offAgain = classifyOpenAdmissions(false, fixture);
  EXPECT_EQ(offAgain.sectorOwnedIds.size(), 0u);
  EXPECT_EQ(offAgain.residualDenied, 0u);
  EXPECT_EQ(simulatedGlobalLoop(fixture, skipFromOwned(offAgain)).size(), 3u);
  auto offSecond = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks);
  EXPECT_TRUE(offSecond.phases.empty());

  // Flag-off W-admit route stays WorldThread even with protocol use.
  EXPECT_EQ(routeObjectForWiringAdmission(RegionalSimMode::On, true, EntityType::Object, fixture[0].use),
      SimOwnerRoute::WorldThread);

  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}
