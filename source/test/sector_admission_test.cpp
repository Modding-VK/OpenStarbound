#include "gtest/gtest.h"

#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarSectorObjectTick.hpp"
#include "StarRegionalSim.hpp"

using namespace Star;

namespace {

Json loadAdmissionGraph() {
#ifdef SECTOR_MOD_LOAD_GRAPH
  return Json::parseJson(File::readFileString(SECTOR_MOD_LOAD_GRAPH));
#else
  return Json::parseJson(File::readFileString("fixtures/sector_mod_load/graph.json"));
#endif
}

// Fixture script ops → protocol BindingId (harness table). Unknown → Unsupported.
BindingId bindingForScriptOp(String const& op) {
  if (op == "setOutput")
    return BindingId::GetOutputLevel;
  if (op == "export")
    return BindingId::ExportPublic;
  if (op == "call" || op == "onCall")
    return BindingId::CallScript;
  if (op == "liquidAlongLine")
    return BindingId::Unsupported;
  return BindingId::Unsupported;
}

ScriptBindingUse useFromObjectJson(Json const& obj) {
  ScriptBindingUse use;
  use.entityId = obj.getInt("id");
  for (auto const& step : obj.getArray("script")) {
    if (!step.isType(Json::Type::Object))
      continue;
    noteBindingUse(use, bindingForScriptOp(step.getString("op")));
  }
  return use;
}

List<AdmissionClassifyInput> classifyInputsFromGraph(Json const& graph) {
  List<AdmissionClassifyInput> inputs;
  for (auto const& obj : graph.getArray("objects")) {
    AdmissionClassifyInput in;
    in.master = true;
    in.type = EntityType::Object;
    in.use = useFromObjectJson(obj);
    inputs.append(std::move(in));
  }
  return inputs;
}

} // namespace

class SectorAdmissionTest : public ::testing::Test {
protected:
  void SetUp() override {
    setWiringAdmissionEnabled(false);
    setWiringRegionStepHandoffEnabled(false);
    setWiringResidualSectorOwnedEnabled(false);
    setWiringRegionStepHandoff({});
    resetWiringResidualDenied();
    if (wiringBindingCaptureActive())
      endWiringBindingCapture();
  }
  void TearDown() override {
    setWiringAdmissionEnabled(false);
    setWiringRegionStepHandoffEnabled(false);
    setWiringResidualSectorOwnedEnabled(false);
    setWiringRegionStepHandoff({});
    resetWiringResidualDenied();
    if (wiringBindingCaptureActive())
      endWiringBindingCapture();
  }
};

TEST_F(SectorAdmissionTest, DefaultFlagHarnessOffPackagedOn) {
  // SetUp forces oráculo off; Cap flip packaged empty → ON (OT-493).
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringResidualSectorOwnedEnabled());
  syncWiringGatesFromWorldThreadingJson(JsonObject{});
  EXPECT_TRUE(wiringAdmissionEnabled());
  EXPECT_TRUE(wiringResidualSectorOwnedEnabled());
}

// D3 — Unsupported (harness maps liquidAlongLine → BindingId::Unsupported). No name branch.
TEST_F(SectorAdmissionTest, D3UnsupportedResidual) {
  ScriptBindingUse use;
  use.entityId = 99;
  use.used = {BindingId::GetInputLevel, BindingId::Unsupported};
  auto d = admitOpen(true, true, EntityType::Object, use);
  EXPECT_FALSE(d.sectorOwned);
  EXPECT_TRUE(d.residual);
}

// OT-491 — residual ¬admit → setor when wiringResidualSectorOwned on (Cap KEEP default off).
TEST_F(SectorAdmissionTest, D3bUnsupportedResidualSectorOwned) {
  setWiringResidualSectorOwnedEnabled(true);
  ScriptBindingUse use;
  use.entityId = 99;
  use.used = {BindingId::GetInputLevel, BindingId::Unsupported};
  auto d = admitOpen(true, true, EntityType::Object, use);
  EXPECT_TRUE(d.sectorOwned);
  EXPECT_TRUE(d.residual);

  AdmissionClassifyInput in;
  in.master = true;
  in.type = EntityType::Object;
  in.use = use;
  auto part = classifyOpenAdmissions(true, {in});
  ASSERT_EQ(part.sectorOwnedIds.size(), 1u);
  EXPECT_EQ(part.sectorOwnedIds[0], 99);
  ASSERT_EQ(part.residualIds.size(), 1u);
  EXPECT_EQ(part.residualDenied, 1u);
}

// OT-492 — BindingId::Container residual stays on WT even when residualSectorOwned
// (05b sync inventory / FU item-transport cross-entity).
TEST_F(SectorAdmissionTest, D3cContainerResidualStaysOnWt) {
  setWiringResidualSectorOwnedEnabled(true);
  ScriptBindingUse use;
  use.entityId = 42;
  use.used = {BindingId::Query, BindingId::Container};
  auto d = admitOpen(true, true, EntityType::Object, use);
  EXPECT_FALSE(d.sectorOwned);
  EXPECT_TRUE(d.residual);
  EXPECT_TRUE(scriptUseHasContainer(use));
  EXPECT_TRUE(bindingIsUnsupported(BindingId::Container));

  AdmissionClassifyInput in;
  in.master = true;
  in.type = EntityType::Object;
  in.use = use;
  auto part = classifyOpenAdmissions(true, {in});
  EXPECT_TRUE(part.sectorOwnedIds.empty());
  ASSERT_EQ(part.residualIds.size(), 1u);
  EXPECT_EQ(part.residualIds[0], 42);
}

// OT-492 — Query / SpawnItem alone remain protocol sectorOwned.
TEST_F(SectorAdmissionTest, D3dQuerySpawnProtocolOwned) {
  ScriptBindingUse use;
  use.entityId = 7;
  use.used = {BindingId::Query, BindingId::SpawnItem};
  auto d = admitOpen(true, true, EntityType::Object, use);
  EXPECT_TRUE(d.sectorOwned);
  EXPECT_FALSE(d.residual);
}

// D4 — protocol-only use → sectorOwned. admitOpen never consults isHardDenied.
TEST_F(SectorAdmissionTest, D4ProtocolOwnedIgnoresHardDeniedName) {
  static char const* const kDeniedName = "network_router";
  EXPECT_TRUE(ObjectSimAllowlist::isHardDenied(kDeniedName));

  ScriptBindingUse use;
  use.entityId = 1;
  use.used = {BindingId::GetInputLevel, BindingId::GetOutputLevel};
  auto d = admitOpen(true, true, EntityType::Object, use);
  EXPECT_TRUE(d.sectorOwned);
  EXPECT_FALSE(d.residual);
}

TEST_F(SectorAdmissionTest, EmptyUsedFirstStepOwned) {
  ScriptBindingUse use;
  use.entityId = 2;
  auto d = admitOpen(true, true, EntityType::Object, use);
  EXPECT_TRUE(d.sectorOwned);
  EXPECT_FALSE(d.residual);
}

TEST_F(SectorAdmissionTest, ModeOffBothFalse) {
  ScriptBindingUse use;
  use.used = {BindingId::GetInputLevel};
  auto d = admitOpen(false, true, EntityType::Object, use);
  EXPECT_FALSE(d.sectorOwned);
  EXPECT_FALSE(d.residual);
}

TEST_F(SectorAdmissionTest, SlaveNotOwned) {
  ScriptBindingUse use;
  use.used = {BindingId::SpawnItem};
  auto d = admitOpen(true, false, EntityType::Object, use);
  EXPECT_FALSE(d.sectorOwned);
  EXPECT_FALSE(d.residual);
}

TEST_F(SectorAdmissionTest, NonObjectNotOwned) {
  ScriptBindingUse use;
  use.used = {BindingId::Query};
  auto d = admitOpen(true, true, EntityType::Npc, use);
  EXPECT_FALSE(d.sectorOwned);
  EXPECT_FALSE(d.residual);
}

TEST_F(SectorAdmissionTest, HarnessFlagToggle) {
  EXPECT_FALSE(wiringAdmissionEnabled());
  setWiringAdmissionEnabled(true);
  EXPECT_TRUE(wiringAdmissionEnabled());
  setWiringAdmissionEnabled(false);
  EXPECT_FALSE(wiringAdmissionEnabled());
}

TEST_F(SectorAdmissionTest, NoteBindingUseDedupes) {
  ScriptBindingUse use;
  use.entityId = 7;
  noteBindingUse(use, BindingId::GetInputLevel);
  noteBindingUse(use, BindingId::GetInputLevel);
  noteBindingUse(use, BindingId::ConnectWire);
  ASSERT_EQ(use.used.size(), 2u);
  EXPECT_EQ(use.used[0], BindingId::GetInputLevel);
  EXPECT_EQ(use.used[1], BindingId::ConnectWire);
}

TEST_F(SectorAdmissionTest, ClassifyPartitionsAndResidualDenied) {
  List<AdmissionClassifyInput> inputs;

  AdmissionClassifyInput owned;
  owned.use.entityId = 1;
  owned.use.used = {BindingId::GetInputLevel, BindingId::ExportPublic};
  inputs.append(owned);

  AdmissionClassifyInput residual;
  residual.use.entityId = 2;
  noteBindingUse(residual.use, BindingId::Unsupported);
  inputs.append(residual);

  AdmissionClassifyInput slave;
  slave.master = false;
  slave.use.entityId = 3;
  slave.use.used = {BindingId::SpawnItem};
  inputs.append(slave);

  auto off = classifyOpenAdmissions(false, inputs);
  EXPECT_EQ(off.sectorOwnedIds.size(), 0u);
  EXPECT_EQ(off.residualIds.size(), 0u);
  EXPECT_EQ(off.residualDenied, 0u);

  auto on = classifyOpenAdmissions(true, inputs);
  ASSERT_EQ(on.sectorOwnedIds.size(), 1u);
  EXPECT_EQ(on.sectorOwnedIds[0], 1);
  ASSERT_EQ(on.residualIds.size(), 1u);
  EXPECT_EQ(on.residualIds[0], 2);
  EXPECT_EQ(on.residualDenied, 1u);
}

// W-ws-4 (WorldServer): when wiringAdmissionEnabled && regionalSim on, sectorOwned
// skips updateAllEntities; WireProcessor stays process() full (OT-474 H1);
// runStepIfOn caller
// ticks owned scripts. Off / flag-off path unchanged (Cap KEEP). This file stays
// NoAssets partition — live G1–G6 harness is a separate prove step.

// D1 — graph.json masters with protocol scripts are sectorOwned; residualDenied 0;
// simulated updateAllEntities set ∩ fixture ids is empty.
TEST_F(SectorAdmissionTest, D1GraphOnSectorOwnedNoResidual) {
  auto graph = loadAdmissionGraph();
  auto inputs = classifyInputsFromGraph(graph);
  ASSERT_EQ(inputs.size(), 3u);

  setWiringAdmissionEnabled(true);
  auto part = classifyOpenAdmissions(true, inputs);
  EXPECT_EQ(part.sectorOwnedIds.size(), 3u);
  EXPECT_EQ(part.residualIds.size(), 0u);
  EXPECT_EQ(part.residualDenied, 0u);

  HashSet<int64_t> owned;
  for (auto id : part.sectorOwnedIds)
    owned.add(id);
  // updateAllEntities sees only non-sectorOwned.
  List<int64_t> globalLoop;
  for (auto const& in : inputs) {
    if (!owned.contains(in.use.entityId))
      globalLoop.append(in.use.entityId);
  }
  EXPECT_EQ(globalLoop.size(), 0u);
}

// D2 — flag/mode off: all three stay on global loop; process would run (oracle KEEP owns legacy).
TEST_F(SectorAdmissionTest, D2GraphOffGlobalLoop) {
  auto graph = loadAdmissionGraph();
  auto inputs = classifyInputsFromGraph(graph);
  auto part = classifyOpenAdmissions(false, inputs);
  EXPECT_EQ(part.sectorOwnedIds.size(), 0u);
  EXPECT_EQ(part.residualIds.size(), 0u);
  EXPECT_EQ(inputs.size(), 3u);
}

// D6 — empty residual ⇒ process working-set empty (0 process calls in harness).
TEST_F(SectorAdmissionTest, D6EmptyResidualSkipsProcess) {
  auto graph = loadAdmissionGraph();
  auto inputs = classifyInputsFromGraph(graph);
  auto part = classifyOpenAdmissions(true, inputs);
  EXPECT_EQ(part.residualIds.size(), 0u);
  uint32_t processCalls = part.residualIds.empty() ? 0u : 1u;
  EXPECT_EQ(processCalls, 0u);
}

// W-ws-4 residual — noteBindingUse via TLS capture → prior map → next-step residual.
// Mirrors WorldServer begin/end around Object ticks (Cap KEEP: inactive without begin).
TEST_F(SectorAdmissionTest, ResidualCaptureNotesUnsupportedIntoPrior) {
  EXPECT_FALSE(wiringBindingCaptureActive());
  noteActiveBindingUse(BindingId::Unsupported);
  EXPECT_FALSE(wiringBindingCaptureActive());

  beginWiringBindingCapture(42);
  EXPECT_TRUE(wiringBindingCaptureActive());
  noteActiveBindingUse(BindingId::GetInputLevel);
  noteActiveBindingUse(BindingId::Unsupported);
  noteActiveBindingUse(BindingId::Unsupported); // once
  auto captured = endWiringBindingCapture();
  EXPECT_FALSE(wiringBindingCaptureActive());
  EXPECT_EQ(captured.entityId, 42);
  ASSERT_EQ(captured.used.size(), 2u);
  EXPECT_EQ(captured.used[0], BindingId::GetInputLevel);
  EXPECT_EQ(captured.used[1], BindingId::Unsupported);

  // Integrator stores capture into prior; next classify residualDenied += 1.
  AdmissionClassifyInput in;
  in.master = true;
  in.type = EntityType::Object;
  in.use = captured;
  auto part = classifyOpenAdmissions(true, {in});
  EXPECT_EQ(part.sectorOwnedIds.size(), 0u);
  EXPECT_EQ(part.residualIds.size(), 1u);
  EXPECT_EQ(part.residualDenied, 1u);
  addWiringResidualDenied(part.residualDenied);
  EXPECT_EQ(wiringResidualDeniedTotal(), 1u);
}

TEST_F(SectorAdmissionTest, ResidualDeniedCounterDefaultsZero) {
  EXPECT_EQ(wiringResidualDeniedTotal(), 0u);
}

// W-admit-2 — RegionalSim bridge: flag on routes by BindingId; name path untouched when flag off.
TEST_F(SectorAdmissionTest, WAdmit2RouteByBindingNotName) {
  ScriptBindingUse use;
  use.entityId = 1;
  use.used = {BindingId::GetInputLevel, BindingId::ExportPublic};

  setWiringAdmissionEnabled(false);
  auto off = wiringAdmitDecision(RegionalSimMode::On, true, EntityType::Object, use);
  EXPECT_FALSE(off.sectorOwned);
  EXPECT_FALSE(off.residual);
  EXPECT_EQ(routeObjectForWiringAdmission(RegionalSimMode::On, true, EntityType::Object, use),
      SimOwnerRoute::WorldThread);

  setWiringAdmissionEnabled(true);
  auto on = wiringAdmitDecision(RegionalSimMode::On, true, EntityType::Object, use);
  EXPECT_TRUE(on.sectorOwned);
  EXPECT_FALSE(on.residual);
  EXPECT_EQ(routeObjectForWiringAdmission(RegionalSimMode::On, true, EntityType::Object, use),
      SimOwnerRoute::SimOwner);

  ScriptBindingUse bad;
  bad.entityId = 2;
  noteBindingUse(bad, BindingId::Unsupported);
  auto residual = wiringAdmitDecision(RegionalSimMode::On, true, EntityType::Object, bad);
  EXPECT_TRUE(residual.residual);
  EXPECT_FALSE(residual.sectorOwned);
  EXPECT_EQ(routeObjectForWiringAdmission(RegionalSimMode::On, true, EntityType::Object, bad),
      SimOwnerRoute::WorldThread);

  setWiringResidualSectorOwnedEnabled(true);
  auto residualOwned = wiringAdmitDecision(RegionalSimMode::On, true, EntityType::Object, bad);
  EXPECT_TRUE(residualOwned.residual);
  EXPECT_TRUE(residualOwned.sectorOwned);
  EXPECT_EQ(routeObjectForWiringAdmission(RegionalSimMode::On, true, EntityType::Object, bad),
      SimOwnerRoute::SimOwner);

  // etapa 4 allowlist route still exists for flag-off / p4.
  EXPECT_EQ(routeObjectForRegionalSim(RegionalSimMode::Off, ObjectSimAllowlist({"x"}), "x"),
      SimOwnerRoute::WorldThread);
}

TEST_F(SectorAdmissionTest, ResidualSectorOwnedJsonGateDefaultsOn) {
  // OT-493 Cap flip: omitted key → packaged ON.
  syncWiringGatesFromWorldThreadingJson(JsonObject{});
  EXPECT_TRUE(wiringResidualSectorOwnedEnabled());
  syncWiringGatesFromWorldThreadingJson(JsonObject{{"wiringResidualSectorOwned", false}});
  EXPECT_FALSE(wiringResidualSectorOwnedEnabled());
  syncWiringGatesFromWorldThreadingJson(JsonObject{{"wiringResidualSectorOwned", true}});
  EXPECT_TRUE(wiringResidualSectorOwnedEnabled());
  syncWiringGatesFromWorldThreadingJson(JsonObject{});
  EXPECT_TRUE(wiringResidualSectorOwnedEnabled());
}

// D5 lag remains owned by sector_mod_load_fixture Arrangement2; admission must not invent same-step RPC.
TEST_F(SectorAdmissionTest, D5Arrangement2AdmissionDoesNotForceSameStepReply) {
  // Cross-region call under admitOpen still partitions as sectorOwned when protocol-only;
  // immediateReply emptiness is asserted in SectorModLoadFixtureTest.Arrangement2CrossRegionLag.
  ScriptBindingUse use;
  use.entityId = 1;
  use.used = {BindingId::CallScript, BindingId::ExportPublic};
  auto d = admitOpen(true, true, EntityType::Object, use);
  EXPECT_TRUE(d.sectorOwned);
  EXPECT_FALSE(d.residual);
}

// F3/OT-457 — harness SetUp forces off; empty packaged JSON Cap-flips ON (OT-493).
TEST_F(SectorAdmissionTest, F3RegionStepHandoffHarnessOffPackagedOn) {
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE((bool)wiringRegionStepHandoff());
  syncWiringGatesFromWorldThreadingJson(JsonObject{});
  EXPECT_TRUE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE((bool)wiringRegionStepHandoff());
}

TEST_F(SectorAdmissionTest, F3RegionStepHandoffInjectEnqueues) {
  uint32_t calls = 0;
  Vec2U seenRegion{};
  setWiringRegionStepHandoffEnabled(true);
  setWiringRegionStepHandoff([&](Vec2U const& region, std::function<void()> step) {
    seenRegion = region;
    if (step)
      step();
    ++calls;
    return true;
  });
  EXPECT_TRUE(wiringRegionStepHandoffEnabled());
  ASSERT_TRUE((bool)wiringRegionStepHandoff());
  bool ran = wiringRegionStepHandoff()(Vec2U(1, 0), [&] { calls += 10; });
  EXPECT_TRUE(ran);
  EXPECT_EQ(seenRegion, Vec2U(1, 0));
  EXPECT_EQ(calls, 11u);
}
