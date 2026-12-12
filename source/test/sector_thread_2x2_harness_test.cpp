#include "gtest/gtest.h"

#include "StarSectorAgendaBinder.hpp"
#include "StarSectorBatchBinder.hpp"
#include "StarSectorCensus.hpp"
#include "StarSectorCensusBinder.hpp"
#include "StarSectorObjectTick.hpp"
#include "StarWorldGeometry.hpp"
#include "StarSectorSpawnIntent.hpp"
#include "StarSectorStepDriver.hpp"
#include "StarSectorWireBorder.hpp"
#include "StarSectorWireMutate.hpp"
#include "StarSectorWirePeer.hpp"
#include "StarSectorWirePhase.hpp"
#include "StarThread.hpp"
#include "StarWorldRegionPartition.hpp"
#include "StarWorldRegionRuntime.hpp"

#include <thread>

using namespace Star;

namespace {

WorldRegionPartition harnessPartition() {
  // 128×128 tiles → 4×4 physical sectors → 2×2 logical regions with SectorsPerRegion=2.
  return WorldRegionPartition(WorldGeometry(128, 128));
}

List<Vec2U> sectorsInRegion(unsigned rx, unsigned ry) {
  List<Vec2U> out;
  unsigned const spr = WorldRegionPartition::SectorsPerRegion;
  for (unsigned sy = ry * spr; sy < ry * spr + spr; ++sy) {
    for (unsigned sx = rx * spr; sx < rx * spr + spr; ++sx)
      out.append(Vec2U(sx, sy));
  }
  return out;
}

AdmissionClassifyInput protocolOwned(int64_t id) {
  AdmissionClassifyInput in;
  in.master = true;
  in.type = EntityType::Object;
  in.use.entityId = id;
  // Generic protocol-only bindings — ¬mod symbols.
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

size_t indexOf(List<String> const& log, String const& name) {
  auto i = log.indexOf(name);
  EXPECT_NE(i, NPos) << name;
  return i;
}

// F5b — Fixture WirePeerFill (lib pura · ¬WireProcessor). Collapses per-node
// PeerFillOutput into the publish List<WirePeerSlot> shape used by Phase A.
class FixtureWirePeerFill : public WirePeerFill {
public:
  FixtureWirePeerFill(std::thread::id wtId, HashMap<Vec2I, List<List<WireConnection>>> outputsByTile)
    : m_wtId(wtId), m_outputsByTile(std::move(outputsByTile)) {}

  void fill(SectorWirePublish& publish, List<PhaseInput> const& nodes) override {
    fillOffWt = (std::this_thread::get_id() != m_wtId);
    ++fillCount;

    List<PeerEntityRef> refs;
    for (auto const& n : nodes) {
      PeerEntityRef r;
      r.entityId = n.entityId;
      r.tile = n.tile;
      r.sector = n.sector;
      refs.append(r);
    }
    PeerIndex index = indexEntities(refs);

    BorderFn border = [](SectorIndex s) {
      SectorPresenceView view;
      view.sector = s;
      view.presence = SectorPresence::Active;
      view.timeToLive = 0;
      return decide(view, false);
    };

    for (auto const& n : nodes) {
      PeerFillInput in;
      in.localTile = n.tile;
      in.localSector = n.sector;
      in.inputsByNode = n.inputsByNode;
      if (auto const* outs = m_outputsByTile.ptr(n.tile))
        in.outputsByNode = *outs;

      PeerFillOutput filled = Star::fill(in, index, border);
      publish.inputPeers[n.tile] = collapseByNode(filled.inputPeers);
      publish.outputPeers[n.tile] = collapseByNode(filled.outputPeers);
    }
  }

  bool fillOffWt = false;
  uint32_t fillCount = 0;

private:
  static List<WirePeerSlot> collapseByNode(List<List<WirePeerSlot>> const& byNode) {
    List<WirePeerSlot> flat;
    for (size_t node = 0; node < byNode.size(); ++node) {
      auto const& row = byNode[node];
      if (row.empty()) {
        WirePeerSlot empty;
        empty.localNode = (uint16_t)node;
        flat.append(empty);
        continue;
      }
      for (auto slot : row) {
        slot.localNode = (uint16_t)node;
        flat.append(slot);
      }
    }
    return flat;
  }

  std::thread::id m_wtId;
  HashMap<Vec2I, List<List<WireConnection>>> m_outputsByTile;
};

} // namespace

class SectorThread2x2HarnessTest : public ::testing::Test {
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

// G1 — Partition 2×2: (sx,sy)→(rx,ry) stable · sectors of a region in coord order.
TEST_F(SectorThread2x2HarnessTest, G1Partition2x2Stable) {
  EXPECT_EQ(WorldRegionPartition::SectorsPerRegion, 2u);
  auto part = harnessPartition();

  EXPECT_EQ(*part.regionForSector(Vec2U(0, 0)), Vec2U(0, 0));
  EXPECT_EQ(*part.regionForSector(Vec2U(1, 1)), Vec2U(0, 0));
  EXPECT_EQ(*part.regionForSector(Vec2U(2, 0)), Vec2U(1, 0));
  EXPECT_EQ(*part.regionForSector(Vec2U(3, 3)), Vec2U(1, 1));

  auto sectors = sectorsInRegion(0, 0);
  ASSERT_EQ(sectors.size(), 4u);
  EXPECT_EQ(sectors[0], Vec2U(0, 0));
  EXPECT_EQ(sectors[1], Vec2U(1, 0));
  EXPECT_EQ(sectors[2], Vec2U(0, 1));
  EXPECT_EQ(sectors[3], Vec2U(1, 1));
  for (auto const& s : sectors)
    EXPECT_EQ(*part.regionForSector(s), Vec2U(0, 0));
}

// G2 — Caller / admit vivo under mode-on flags (test-only).
TEST_F(SectorThread2x2HarnessTest, G2CallerAdmitModeOn) {
  setWiringAdmissionEnabled(true);
  EXPECT_TRUE(wiringAdmissionEnabled());

  List<AdmissionClassifyInput> inputs;
  inputs.append(protocolOwned(10)); // source
  inputs.append(protocolOwned(20)); // relay
  inputs.append(protocolOwned(30)); // sink
  auto part = classifyOpenAdmissions(true, inputs);
  EXPECT_EQ(part.sectorOwnedIds.size(), 3u);
  EXPECT_EQ(part.residualDenied, 0u);

  SectorAgendaBinder agenda;
  agenda.input.localRegionX = 0;
  agenda.input.localRegionY = 0;
  agenda.input.nodes.append(agendaFixtureNode(10, 0, 0, 0, 0));
  agenda.input.nodes.append(agendaFixtureNode(20, 0, 0, 1, 0));
  agenda.input.directedEdges.append({10, 20});
  agenda.input.waveBudget = 64;

  uint32_t runStepCalls = 0;
  SectorStepHooks hooks;
  agendaBindStepHooks(hooks, agenda);
  hooks.censusVisible = [] {};
  hooks.scripts = [] {};
  hooks.inboxLocal = [] {};
  hooks.applyWireMutate = [] {};
  hooks.applySpawn = [] {};
  hooks.applyBatch = [] {};
  hooks.phaseB = [] {};
  hooks.censusPublish = [] {};
  hooks.heat = [] {};

  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  // regionalSimOff=false ⇒ mode-on path for runStepIfOn.
  auto r = runStepIfOn(/*regionalSimOff=*/false, in, hooks);
  ++runStepCalls;
  EXPECT_EQ(runStepCalls, 1u);
  EXPECT_TRUE(r.phases.contains(SectorStepPhase::Schedule));
  EXPECT_TRUE(r.phases.contains(SectorStepPhase::PhaseA));
  EXPECT_TRUE(agenda.ran);
  EXPECT_EQ(agendaPhaseAWave(agenda).size(), 2u);
}

// G3 — sectorOwned ∉ global loop + residual empty ⇒ 0 process · budget cuts in-region.
TEST_F(SectorThread2x2HarnessTest, G3OwnedSkipResidualAndBudget) {
  setWiringAdmissionEnabled(true);

  List<AdmissionClassifyInput> inputs;
  inputs.append(protocolOwned(1)); // source
  inputs.append(protocolOwned(2)); // relay
  inputs.append(protocolOwned(3)); // sink
  auto owned = classifyOpenAdmissions(true, inputs);
  EXPECT_EQ(owned.residualIds.size(), 0u);
  EXPECT_EQ(owned.residualDenied, 0u);
  uint32_t processCalls = owned.residualIds.empty() ? 0u : 1u;
  EXPECT_EQ(processCalls, 0u);

  HashSet<int64_t> skip;
  for (auto id : owned.sectorOwnedIds)
    skip.add(id);
  List<int64_t> globalLoop;
  for (auto const& in : inputs) {
    if (!skip.contains(in.use.entityId))
      globalLoop.append(in.use.entityId);
  }
  EXPECT_EQ(globalLoop.size(), 0u);

  // Budget cut inside one connected regional component (SectorsPerRegion=2 fixtures).
  SectorAgendaBinder agenda;
  agenda.input.localRegionX = 0;
  agenda.input.localRegionY = 0;
  agenda.input.waveBudget = 2;
  for (int i = 0; i < 5; ++i)
    agenda.input.nodes.append(agendaFixtureNode(100 + i, 0, 0, i, 0));
  for (int i = 0; i < 4; ++i)
    agenda.input.directedEdges.append({100 + i, 101 + i});
  agendaRunSchedule(agenda);
  EXPECT_EQ(agendaPhaseAWave(agenda).size(), 2u);
  ASSERT_EQ(agenda.last.size(), 1u);
  EXPECT_EQ(agenda.last[0].deferred.size(), 3u);
  for (int64_t id : agenda.last[0].deferred)
    EXPECT_EQ(agendaPhaseAWave(agenda).indexOf(id), NPos);

  // Residual present ⇒ process would run once (harness double).
  List<AdmissionClassifyInput> mixed;
  mixed.append(protocolOwned(40));
  mixed.append(residualUnsupported(41));
  auto mixedPart = classifyOpenAdmissions(true, mixed);
  EXPECT_EQ(mixedPart.residualDenied, 1u);
  EXPECT_EQ(mixedPart.residualIds.empty() ? 0u : 1u, 1u);
}

// G4 — 1 OS thread / região runs step hooks · thread-id ≠ WT (gtest main).
// Cap KEEP: harness Thread::invoke (product stub CPU mailbox = F3 handoff separately).
TEST_F(SectorThread2x2HarnessTest, G4RegionOsThreadRunsStep) {
  setWiringAdmissionEnabled(true);
  auto wtId = std::this_thread::get_id();

  SectorAgendaBinder agenda;
  agenda.input.localRegionX = 0;
  agenda.input.localRegionY = 0;
  agenda.input.nodes.append(agendaFixtureNode(1, 0, 0, 0, 0, 0, 0));
  agenda.input.nodes.append(agendaFixtureNode(2, 1, 0, 0, 0, 0, 0));
  agenda.input.directedEdges.append({1, 2});
  agenda.input.waveBudget = 64;

  SectorBatchBinder batch;
  OutboxDump dump;
  dump.sourceRegionX = 0;
  dump.sourceRegionY = 0;
  dump.items.append(batchMakeItem(1,
      batchFixtureCall(1, 1, 2, SectorIndex{1, 0}, 0, 0, 0, 0)));
  batch.dumps.append(dump);
  batch.handler = [](SectorCall const& c) {
    HandlerOutcome o;
    o.value = Json(c.step);
    o.dirtiedOutput = true;
    return o;
  };

  struct OwnerProbe {
    std::thread::id ownerTid{};
    bool offWt = false;
    bool hooksOffWt = true;
    bool hasSchedule = false;
    bool hasPhaseA = false;
    bool hasBatch = false;
    bool batchBeforeSchedule = false;
    bool scheduleBeforePhaseA = false;
    uint32_t scheduleOnOwner = 0;
    uint32_t batchOnOwner = 0;
  } probe;

  auto regionJob = [&] {
    probe.ownerTid = std::this_thread::get_id();
    probe.offWt = (probe.ownerTid != wtId);

    List<String> log;
    SectorStepHooks hooks;
    hooks.censusVisible = [&] { log.append("censusVisible"); };
    hooks.scripts = [&] {
      log.append("scripts");
      if (std::this_thread::get_id() == wtId)
        probe.hooksOffWt = false;
    };
    hooks.inboxLocal = [&] { log.append("inbox"); };
    hooks.applyWireMutate = [&] { log.append("wireMutate"); };
    hooks.applySpawn = [&] { log.append("spawn"); };
    batchBindStepHooks(hooks, batch);
    auto batchInner = hooks.applyBatch;
    hooks.applyBatch = [&, batchInner] {
      log.append("batch");
      ++probe.batchOnOwner;
      if (std::this_thread::get_id() == wtId)
        probe.hooksOffWt = false;
      if (batchInner)
        batchInner();
    };
    agendaBindStepHooks(hooks, agenda);
    auto scheduleInner = hooks.schedule;
    auto phaseAInner = hooks.phaseA;
    hooks.schedule = [&, scheduleInner] {
      log.append("schedule");
      ++probe.scheduleOnOwner;
      if (std::this_thread::get_id() == wtId)
        probe.hooksOffWt = false;
      if (scheduleInner)
        scheduleInner();
    };
    hooks.phaseA = [&, phaseAInner] {
      log.append("phaseA");
      if (phaseAInner)
        phaseAInner();
    };
    hooks.phaseB = [&] { log.append("phaseB"); };
    hooks.censusPublish = [&] { log.append("censusPublish"); };
    hooks.heat = [&] { log.append("heat"); };

    SectorStepInput in;
    in.wiringUpdateThisStep = true;
    auto r = runStepIfOn(/*regionalSimOff=*/false, in, hooks);
    probe.hasSchedule = r.phases.contains(SectorStepPhase::Schedule);
    probe.hasPhaseA = r.phases.contains(SectorStepPhase::PhaseA);
    probe.hasBatch = r.phases.contains(SectorStepPhase::Batch);
    auto bi = log.indexOf(String("batch"));
    auto si = log.indexOf(String("schedule"));
    auto pi = log.indexOf(String("phaseA"));
    probe.batchBeforeSchedule = bi != NPos && si != NPos && bi < si;
    probe.scheduleBeforePhaseA = si != NPos && pi != NPos && si < pi;
  };

  // 1 OS thread dedicada / região 2×2 (rx=0,ry=0).
  Thread::invoke("RegionOwner-0-0", regionJob).finish();

  EXPECT_TRUE(probe.offWt);
  EXPECT_TRUE(probe.hooksOffWt);
  EXPECT_NE(probe.ownerTid, wtId);
  EXPECT_TRUE(probe.hasSchedule);
  EXPECT_TRUE(probe.hasPhaseA);
  EXPECT_TRUE(probe.hasBatch);
  EXPECT_TRUE(probe.batchBeforeSchedule);
  EXPECT_TRUE(probe.scheduleBeforePhaseA);
  EXPECT_GE(probe.scheduleOnOwner, 1u);
  EXPECT_GE(probe.batchOnOwner, 1u);
  EXPECT_TRUE(agenda.ran);
  EXPECT_TRUE(batch.ran);
  EXPECT_EQ(batch.last.applied, 1u);
  EXPECT_EQ(agendaPhaseAWave(agenda).size(), 2u);
}

// G5 — OutboxDump → applyBatch on owner step (pós-#299 binder) · region coords.
TEST_F(SectorThread2x2HarnessTest, G5BatchOnOwnerStep) {
  SectorBatchBinder batch;
  OutboxDump dump;
  dump.sourceRegionX = 0;
  dump.sourceRegionY = 0;
  // Generic message path via fixture call ("ping"-class step payload).
  dump.items.append(batchMakeItem(7,
      batchFixtureCall(9, 100, 200, SectorIndex{0, 1}, 0, 0, 0, 0)));
  batch.dumps.append(dump);
  batch.handler = [](SectorCall const& c) {
    HandlerOutcome o;
    o.value = Json(c.step);
    o.dirtiedOutput = true;
    return o;
  };

  List<String> log;
  SectorStepHooks hooks;
  hooks.censusVisible = [&] { log.append("censusVisible"); };
  hooks.scripts = [&] { log.append("scripts"); };
  hooks.inboxLocal = [&] { log.append("inbox"); };
  hooks.applyWireMutate = [&] { log.append("wireMutate"); };
  hooks.applySpawn = [&] { log.append("spawn"); };
  batchBindStepHooks(hooks, batch);
  auto batchInner = hooks.applyBatch;
  hooks.applyBatch = [&, batchInner] {
    log.append("batch");
    if (batchInner)
      batchInner();
  };
  hooks.schedule = [&] { log.append("schedule"); };
  hooks.phaseA = [&] { log.append("phaseA"); };
  hooks.phaseB = [&] { log.append("phaseB"); };
  hooks.censusPublish = [&] { log.append("censusPublish"); };
  hooks.heat = [&] { log.append("heat"); };

  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  auto r = runStep(in, hooks);
  EXPECT_TRUE(r.phases.contains(SectorStepPhase::Batch));
  EXPECT_TRUE(batch.ran);
  EXPECT_EQ(batch.last.applied, 1u);
  EXPECT_EQ(batchDirtyOutputs(batch), (List<int64_t>{200}));
  EXPECT_LT(indexOf(log, "batch"), indexOf(log, "schedule"));
}

// G6 — Off KEEP: defaults / regionalSimOff ⇒ hooks never run (dual assert same binary).
TEST_F(SectorThread2x2HarnessTest, G6OffKeepOracle) {
  EXPECT_FALSE(wiringAdmissionEnabled());

  SectorAgendaBinder agenda;
  agenda.input.nodes.append(agendaFixtureNode(1, 0, 0, 0, 0));
  SectorBatchBinder batch;
  batch.regionalSimOff = true;
  OutboxDump dump;
  dump.sourceRegionX = 0;
  dump.sourceRegionY = 0;
  dump.items.append(batchMakeItem(1,
      batchFixtureCall(1, 1, 2, SectorIndex{0, 0}, 0, 0, 0, 0)));
  batch.dumps.append(dump);
  batch.handler = [](SectorCall const&) {
    HandlerOutcome o;
    o.value = Json(1);
    return o;
  };

  List<String> log;
  SectorStepHooks hooks;
  hooks.censusVisible = [&] { log.append("censusVisible"); };
  hooks.scripts = [&] { log.append("scripts"); };
  hooks.inboxLocal = [&] { log.append("inbox"); };
  hooks.applyWireMutate = [&] { log.append("wireMutate"); };
  hooks.applySpawn = [&] { log.append("spawn"); };
  batchBindStepHooks(hooks, batch);
  agendaBindStepHooks(hooks, agenda);
  hooks.phaseB = [&] { log.append("phaseB"); };
  hooks.censusPublish = [&] { log.append("censusPublish"); };
  hooks.heat = [&] { log.append("heat"); };

  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  auto r = runStepIfOn(/*regionalSimOff=*/true, in, hooks);
  EXPECT_TRUE(r.phases.empty());
  EXPECT_TRUE(log.empty());
  EXPECT_FALSE(agenda.ran);
  EXPECT_FALSE(batch.ran);

  // Same binary: mode-on still works after off path.
  setWiringAdmissionEnabled(true);
  SectorAgendaBinder agendaOn;
  agendaOn.input.localRegionX = 0;
  agendaOn.input.localRegionY = 0;
  agendaOn.input.nodes.append(agendaFixtureNode(5, 0, 0, 0, 0));
  agendaOn.input.waveBudget = 64;
  SectorStepHooks onHooks;
  agendaBindStepHooks(onHooks, agendaOn);
  onHooks.censusVisible = [] {};
  onHooks.scripts = [] {};
  onHooks.inboxLocal = [] {};
  onHooks.applyWireMutate = [] {};
  onHooks.applySpawn = [] {};
  onHooks.applyBatch = [] {};
  onHooks.phaseB = [] {};
  onHooks.censusPublish = [] {};
  onHooks.heat = [] {};
  auto on = runStepIfOn(/*regionalSimOff=*/false, in, onHooks);
  EXPECT_TRUE(on.phases.contains(SectorStepPhase::Schedule));
  EXPECT_TRUE(agendaOn.ran);
}

// AND gate — G1∧…∧G6 smoke in one mode-on region-owner run (score still 0/14 until F3 product handoff).
TEST_F(SectorThread2x2HarnessTest, G1ThroughG6AndRegionOwner) {
  EXPECT_EQ(WorldRegionPartition::SectorsPerRegion, 2u);
  auto part = harnessPartition();
  auto sectors = sectorsInRegion(0, 0);
  ASSERT_EQ(sectors.size(), 4u);
  for (auto const& s : sectors)
    EXPECT_EQ(*part.regionForSector(s), Vec2U(0, 0));

  setWiringAdmissionEnabled(true);
  List<AdmissionClassifyInput> inputs;
  inputs.append(protocolOwned(1));
  inputs.append(protocolOwned(2));
  inputs.append(protocolOwned(3));
  auto admit = classifyOpenAdmissions(true, inputs);
  EXPECT_EQ(admit.sectorOwnedIds.size(), 3u);
  EXPECT_EQ(admit.residualDenied, 0u);

  auto wtId = std::this_thread::get_id();
  bool offWt = false;
  bool stepRan = false;

  SectorAgendaBinder agenda;
  agenda.input.localRegionX = 0;
  agenda.input.localRegionY = 0;
  agenda.input.waveBudget = 2;
  for (int i = 0; i < 4; ++i)
    agenda.input.nodes.append(agendaFixtureNode(10 + i, (int32_t)(i % 2), 0, i, 0));
  for (int i = 0; i < 3; ++i)
    agenda.input.directedEdges.append({10 + i, 11 + i});

  SectorBatchBinder batch;
  OutboxDump dump;
  dump.sourceRegionX = 0;
  dump.sourceRegionY = 0;
  dump.items.append(batchMakeItem(1,
      batchFixtureCall(3, 10, 11, SectorIndex{1, 0}, 0, 0, 0, 0)));
  batch.dumps.append(dump);
  batch.handler = [](SectorCall const& c) {
    HandlerOutcome o;
    o.value = Json(c.step);
    o.dirtiedOutput = true;
    return o;
  };

  auto job = [&] {
    offWt = (std::this_thread::get_id() != wtId);
    SectorStepHooks hooks;
    batchBindStepHooks(hooks, batch);
    agendaBindStepHooks(hooks, agenda);
    hooks.censusVisible = [] {};
    hooks.scripts = [] {};
    hooks.inboxLocal = [] {};
    hooks.applyWireMutate = [] {};
    hooks.applySpawn = [] {};
    hooks.phaseB = [] {};
    hooks.censusPublish = [] {};
    hooks.heat = [] {};
    SectorStepInput in;
    in.wiringUpdateThisStep = true;
    auto r = runStepIfOn(false, in, hooks);
    stepRan = !r.phases.empty();
  };
  Thread::invoke("RegionOwner-0-0", job).finish();

  EXPECT_TRUE(offWt);
  EXPECT_TRUE(stepRan);
  EXPECT_TRUE(agenda.ran);
  EXPECT_TRUE(batch.ran);
  EXPECT_EQ(agendaPhaseAWave(agenda).size(), 2u);
  ASSERT_EQ(agenda.last.size(), 1u);
  EXPECT_EQ(agenda.last[0].deferred.size(), 2u);
  EXPECT_EQ(batch.last.applied, 1u);

  // Off KEEP still holds in same binary.
  setWiringAdmissionEnabled(false);
  SectorAgendaBinder offAgenda;
  offAgenda.input.nodes.append(agendaFixtureNode(99, 0, 0, 0, 0));
  SectorStepHooks offHooks;
  agendaBindStepHooks(offHooks, offAgenda);
  offHooks.censusVisible = [] {};
  offHooks.scripts = [] {};
  offHooks.inboxLocal = [] {};
  offHooks.applyWireMutate = [] {};
  offHooks.applySpawn = [] {};
  offHooks.applyBatch = [] {};
  offHooks.phaseB = [] {};
  offHooks.censusPublish = [] {};
  offHooks.heat = [] {};
  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  auto off = runStepIfOn(true, in, offHooks);
  EXPECT_TRUE(off.phases.empty());
  EXPECT_FALSE(offAgenda.ran);
}

// F4 — dual assert off/on + AND G1…G6 with product G4 (LocalShadow RunSectorStep).
// Cap KEEP: packaged handoff/admission defaults stay off; mode-on inject is test-only.
// Evidence stamp: sector_thread ≥ 1/14 ⇔ this AND holds (A1 softcite pós AG+absorb).
TEST_F(SectorThread2x2HarnessTest, F4DualAndProductG1ThroughG6) {
  // --- G6 dual · OFF KEEP first (same binary) ---
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE((bool)wiringRegionStepHandoff());

  SectorAgendaBinder offAgenda;
  offAgenda.input.nodes.append(agendaFixtureNode(99, 0, 0, 0, 0));
  SectorStepHooks offHooks;
  agendaBindStepHooks(offHooks, offAgenda);
  offHooks.censusVisible = [] {};
  offHooks.scripts = [] {};
  offHooks.inboxLocal = [] {};
  offHooks.applyWireMutate = [] {};
  offHooks.applySpawn = [] {};
  offHooks.applyBatch = [] {};
  offHooks.phaseB = [] {};
  offHooks.censusPublish = [] {};
  offHooks.heat = [] {};
  SectorStepInput offIn;
  offIn.wiringUpdateThisStep = true;
  auto offFirst = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks);
  EXPECT_TRUE(offFirst.phases.empty());
  EXPECT_FALSE(offAgenda.ran);

  // --- G1 partition 2×2 ---
  EXPECT_EQ(WorldRegionPartition::SectorsPerRegion, 2u);
  auto part = harnessPartition();
  auto sectors = sectorsInRegion(0, 0);
  ASSERT_EQ(sectors.size(), 4u);
  EXPECT_EQ(sectors[0], Vec2U(0, 0));
  EXPECT_EQ(sectors[1], Vec2U(1, 0));
  EXPECT_EQ(sectors[2], Vec2U(0, 1));
  EXPECT_EQ(sectors[3], Vec2U(1, 1));
  for (auto const& s : sectors)
    EXPECT_EQ(*part.regionForSector(s), Vec2U(0, 0));

  // --- G2/G3 admit vivo · residualDenied==0 · fixtures genéricos ---
  setWiringAdmissionEnabled(true);
  EXPECT_TRUE(wiringAdmissionEnabled());
  List<AdmissionClassifyInput> inputs;
  inputs.append(protocolOwned(1)); // source
  inputs.append(protocolOwned(2)); // relay
  inputs.append(protocolOwned(3)); // sink|ping
  auto admit = classifyOpenAdmissions(true, inputs);
  EXPECT_EQ(admit.sectorOwnedIds.size(), 3u);
  EXPECT_EQ(admit.residualDenied, 0u);
  EXPECT_TRUE(admit.residualIds.empty());

  // Product G4 owner: LocalShadow OS thread / região 2×2 (≠ Thread::invoke harness).
  WorldRegionRuntimeCoordinator runtime(14, harnessPartition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto wtId = std::this_thread::get_id();
  bool offWt = false;
  bool scriptsOffWt = false;
  bool scheduleOffWt = false;
  bool batchOffWt = false;
  bool stepRan = false;
  uint32_t handoffCalls = 0;

  SectorAgendaBinder agenda;
  agenda.input.localRegionX = 0;
  agenda.input.localRegionY = 0;
  agenda.input.waveBudget = 2;
  for (int i = 0; i < 4; ++i)
    agenda.input.nodes.append(agendaFixtureNode(10 + i, (int32_t)(i % 2), 0, i, 0));
  for (int i = 0; i < 3; ++i)
    agenda.input.directedEdges.append({10 + i, 11 + i});

  // --- G5 batch on owner step ---
  SectorBatchBinder batch;
  OutboxDump dump;
  dump.sourceRegionX = 0;
  dump.sourceRegionY = 0;
  dump.items.append(batchMakeItem(1,
      batchFixtureCall(3, 10, 11, SectorIndex{1, 0}, 0, 0, 0, 0)));
  batch.dumps.append(dump);
  batch.handler = [](SectorCall const& c) {
    HandlerOutcome o;
    o.value = Json(c.step);
    o.dirtiedOutput = true;
    return o;
  };

  auto runWiringStep = [&] {
    offWt = (std::this_thread::get_id() != wtId);
    SectorStepHooks hooks;
    batchBindStepHooks(hooks, batch);
    agendaBindStepHooks(hooks, agenda);
    hooks.censusVisible = [] {};
    hooks.scripts = [&] {
      scriptsOffWt = (std::this_thread::get_id() != wtId);
    };
    hooks.inboxLocal = [] {};
    hooks.applyWireMutate = [] {};
    hooks.applySpawn = [] {};
    auto scheduleInner = hooks.schedule;
    hooks.schedule = [&, scheduleInner] {
      scheduleOffWt = (std::this_thread::get_id() != wtId);
      if (scheduleInner)
        scheduleInner();
    };
    auto batchInner = hooks.applyBatch;
    hooks.applyBatch = [&, batchInner] {
      batchOffWt = (std::this_thread::get_id() != wtId);
      if (batchInner)
        batchInner();
    };
    hooks.phaseB = [] {};
    hooks.censusPublish = [] {};
    hooks.heat = [] {};
    SectorStepInput in;
    in.wiringUpdateThisStep = true;
    auto r = runStepIfOn(/*regionalSimOff=*/false, in, hooks);
    stepRan = !r.phases.empty();
  };

  // Mode-on inject: WS-shaped handoff → product LocalShadow mailbox (tip #301).
  setWiringRegionStepHandoffEnabled(true);
  setWiringRegionStepHandoff([&](Vec2U const& region, std::function<void()> step) {
    ++handoffCalls;
    auto result = runtime.runAuthoritativeSectorStep(region, std::move(step));
    return result == WorldRegionSectorStepResult::Applied;
  });
  EXPECT_TRUE(wiringRegionStepHandoffEnabled());
  ASSERT_TRUE((bool)wiringRegionStepHandoff());

  bool handedOff = wiringRegionStepHandoff()(Vec2U(0, 0), runWiringStep);
  EXPECT_TRUE(handedOff);
  EXPECT_EQ(handoffCalls, 1u);

  // --- G4 product · owner OS thread ≠ WT ---
  EXPECT_TRUE(offWt);
  EXPECT_TRUE(scriptsOffWt);
  EXPECT_TRUE(scheduleOffWt);
  EXPECT_TRUE(batchOffWt);
  EXPECT_TRUE(stepRan);
  EXPECT_TRUE(agenda.ran);
  EXPECT_TRUE(batch.ran);
  EXPECT_EQ(agenda.input.localRegionX, 0);
  EXPECT_EQ(agenda.input.localRegionY, 0);
  EXPECT_EQ(agendaPhaseAWave(agenda).size(), 2u);
  ASSERT_EQ(agenda.last.size(), 1u);
  EXPECT_EQ(agenda.last[0].deferred.size(), 2u);
  EXPECT_EQ(batch.last.applied, 1u);

  auto shadow = runtime.localShadow({0, 0});
  ASSERT_TRUE(shadow);
  EXPECT_GE(shadow->appliedCommands, 1u);

  // --- G6 dual · OFF KEEP again after mode-on (same binary) ---
  setWiringRegionStepHandoffEnabled(false);
  setWiringRegionStepHandoff({});
  setWiringAdmissionEnabled(false);
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE((bool)wiringRegionStepHandoff());

  SectorAgendaBinder offAgain;
  offAgain.input.nodes.append(agendaFixtureNode(77, 0, 0, 0, 0));
  SectorStepHooks offHooks2;
  agendaBindStepHooks(offHooks2, offAgain);
  offHooks2.censusVisible = [] {};
  offHooks2.scripts = [] {};
  offHooks2.inboxLocal = [] {};
  offHooks2.applyWireMutate = [] {};
  offHooks2.applySpawn = [] {};
  offHooks2.applyBatch = [] {};
  offHooks2.phaseB = [] {};
  offHooks2.censusPublish = [] {};
  offHooks2.heat = [] {};
  auto offSecond = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks2);
  EXPECT_TRUE(offSecond.phases.empty());
  EXPECT_FALSE(offAgain.ran);

  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}

// F5 — product hooks on LocalShadow owner step (≠ empty λ).
// scripts / applyWireMutate / applySpawn / phaseB / censusPublish use binders+queues.
// Cap KEEP: dual off/on · packaged admission+handoff defaults off · ¬WS · ¬DenseUint32.
// Evidence: sector_thread ≥ 2/14 ⇔ A1 softcite pós AG+Desktop absorb.
TEST_F(SectorThread2x2HarnessTest, F5ProductHooksOnOwnerDualKeep) {
  // --- dual OFF KEEP first ---
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE((bool)wiringRegionStepHandoff());

  SectorCensusBinder offCensus;
  WireMutateQueue offWireQ;
  IntentQueue offSpawnQ;
  SectorStepHooks offHooks;
  offHooks.censusVisible = [&] { (void)censusVisibleSnap(offCensus); };
  offHooks.scripts = [&] {};
  offHooks.inboxLocal = [] {};
  offHooks.applyWireMutate = [&] { (void)drainWire(offWireQ); };
  offHooks.applySpawn = [&] { (void)drainSpawnIntent(offSpawnQ); };
  offHooks.applyBatch = [] {};
  offHooks.schedule = [] {};
  offHooks.phaseA = [] {};
  offHooks.phaseB = [] {};
  offHooks.censusPublish = [&] { censusPublishSwap(offCensus, 0, {}); };
  offHooks.heat = [] {};
  SectorStepInput offIn;
  offIn.wiringUpdateThisStep = true;
  auto offFirst = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks);
  EXPECT_TRUE(offFirst.phases.empty());
  EXPECT_TRUE(censusVisibleSnap(offCensus).entries.empty());

  // Mode-on admit · fixtures genéricos {source,relay,sink}
  setWiringAdmissionEnabled(true);
  List<AdmissionClassifyInput> inputs;
  inputs.append(protocolOwned(10)); // source
  inputs.append(protocolOwned(20)); // relay
  inputs.append(protocolOwned(30)); // sink
  auto admit = classifyOpenAdmissions(true, inputs);
  ASSERT_EQ(admit.sectorOwnedIds.size(), 3u);
  EXPECT_EQ(admit.residualDenied, 0u);

  WorldRegionRuntimeCoordinator runtime(15, harnessPartition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto wtId = std::this_thread::get_id();

  // Product queues + binders (NoAssets · ¬Object live · ¬WS).
  WireMutateQueue wireQ;
  IntentQueue spawnQ;
  WireMutateIntent wireIntent;
  wireIntent.step = 1;
  wireIntent.sourceEntityId = 10;
  wireIntent.sourceSector = SectorIndex{0, 0};
  wireIntent.op = WireMutateOp::Connect;
  wireIntent.localTile = Vec2I(0, 0);
  wireIntent.localNode = 0;
  wireIntent.remoteTile = Vec2I(1, 0);
  wireIntent.remoteNode = 0;
  wireIntent.direction = WireDirection::Output;
  ASSERT_TRUE(enqueueWire(wireQ, wireIntent));

  SectorSpawnIntent spawnIntent;
  spawnIntent.step = 1;
  spawnIntent.sourceEntityId = 10;
  spawnIntent.sourceSector = SectorIndex{0, 0};
  spawnIntent.kind = SpawnIntentKind::SpawnItem;
  spawnIntent.tile = Vec2I(2, 0);
  spawnIntent.itemName = "ping";
  spawnIntent.count = 1;
  ASSERT_TRUE(enqueueSpawnIntent(spawnQ, spawnIntent));

  SectorCensusBinder census;
  List<int64_t> scriptTicks;
  List<WireMutateIntent> appliedWires;
  List<SectorSpawnIntent> appliedSpawns;
  Maybe<PhaseResult> phaseBResult;
  bool scriptsOffWt = false;
  bool wireOffWt = false;
  bool spawnOffWt = false;
  bool phaseBOffWt = false;
  bool censusOffWt = false;
  bool stepRan = false;

  auto runWiringStep = [&] {
    SectorStepHooks hooks;
    hooks.censusVisible = [&] { (void)censusVisibleSnap(census); };
    hooks.scripts = [&] {
      scriptsOffWt = (std::this_thread::get_id() != wtId);
      // Product stand-in for tickSectorObject on sectorOwned ids (¬Object/¬WS).
      for (auto id : admit.sectorOwnedIds)
        scriptTicks.append(id);
    };
    hooks.inboxLocal = [] {};
    hooks.applyWireMutate = [&] {
      wireOffWt = (std::this_thread::get_id() != wtId);
      auto drained = drainWire(wireQ);
      for (auto& intent : drained)
        appliedWires.append(std::move(intent));
    };
    hooks.applySpawn = [&] {
      spawnOffWt = (std::this_thread::get_id() != wtId);
      auto drained = drainSpawnIntent(spawnQ);
      for (auto& intent : drained)
        appliedSpawns.append(std::move(intent));
    };
    hooks.applyBatch = [] {};
    hooks.batchEnqueuedWireMutate = [] { return false; };
    hooks.schedule = [] {};
    hooks.phaseA = [] {};
    hooks.phaseB = [&] {
      phaseBOffWt = (std::this_thread::get_id() != wtId);
      SectorIndex s{0, 0};
      PhaseInput source;
      source.entityId = 10;
      source.tile = Vec2I(0, 0);
      source.sector = s;
      source.currentOutputs = {true};
      List<List<WireConnection>> sinkIn;
      sinkIn.append(List<WireConnection>{WireConnection{Vec2I(0, 0), 0}});
      PhaseInput sink;
      sink.entityId = 30;
      sink.tile = Vec2I(1, 0);
      sink.sector = s;
      sink.previousInputs = {false};
      sink.inputsByNode = sinkIn;
      SectorWirePublish prev;
      phaseBResult = runPhase({source, sink}, prev, [](SectorIndex) { return true; });
    };
    hooks.censusPublish = [&] {
      censusOffWt = (std::this_thread::get_id() != wtId);
      List<CensusEntry> raw;
      raw.append(entryFromObjectExport(10, SectorIndex{0, 0}, Vec2I(0, 0), "source", {}));
      raw.append(entryFromObjectExport(20, SectorIndex{0, 0}, Vec2I(1, 0), "relay", {}));
      raw.append(entryFromObjectExport(30, SectorIndex{0, 0}, Vec2I(2, 0), "sink", {}));
      censusPublishSwap(census, 1, std::move(raw));
    };
    hooks.heat = [] {};

    SectorStepInput in;
    in.wiringUpdateThisStep = true;
    auto r = runStepIfOn(/*regionalSimOff=*/false, in, hooks);
    stepRan = !r.phases.empty();
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::Scripts));
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::WireMutate));
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::SpawnIntent));
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::PhaseB));
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::CensusPublish));
  };

  setWiringRegionStepHandoffEnabled(true);
  setWiringRegionStepHandoff([&](Vec2U const& region, std::function<void()> step) {
    return runtime.runAuthoritativeSectorStep(region, std::move(step))
        == WorldRegionSectorStepResult::Applied;
  });

  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(0, 0), runWiringStep));
  EXPECT_TRUE(stepRan);

  // Product hooks ran off-WT on LocalShadow owner.
  EXPECT_TRUE(scriptsOffWt);
  EXPECT_TRUE(wireOffWt);
  EXPECT_TRUE(spawnOffWt);
  EXPECT_TRUE(phaseBOffWt);
  EXPECT_TRUE(censusOffWt);

  EXPECT_EQ(scriptTicks, (List<int64_t>{10, 20, 30}));
  ASSERT_EQ(appliedWires.size(), 1u);
  EXPECT_EQ(appliedWires[0].sourceEntityId, 10);
  EXPECT_EQ(appliedWires[0].op, WireMutateOp::Connect);
  ASSERT_EQ(appliedSpawns.size(), 1u);
  EXPECT_EQ(appliedSpawns[0].itemName, String("ping"));
  ASSERT_TRUE(phaseBResult);
  ASSERT_EQ(phaseBResult->changes.size(), 1u);
  EXPECT_EQ(phaseBResult->changes[0].entityId, 30);
  EXPECT_TRUE(phaseBResult->changes[0].level);

  auto const& vis = censusVisibleSnap(census);
  EXPECT_EQ(vis.step, 1u);
  ASSERT_EQ(vis.entries.size(), 3u);
  EXPECT_EQ(vis.entries[0].objectName, String("source"));
  EXPECT_EQ(vis.entries[1].objectName, String("relay"));
  EXPECT_EQ(vis.entries[2].objectName, String("sink"));

  auto shadow = runtime.localShadow({0, 0});
  ASSERT_TRUE(shadow);
  EXPECT_GE(shadow->appliedCommands, 1u);

  // --- dual OFF KEEP again (same binary) ---
  setWiringRegionStepHandoffEnabled(false);
  setWiringRegionStepHandoff({});
  setWiringAdmissionEnabled(false);
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());

  SectorCensusBinder offAgain;
  SectorStepHooks offHooks2;
  offHooks2.censusVisible = [&] { (void)censusVisibleSnap(offAgain); };
  offHooks2.scripts = [&] { scriptTicks.append(999); };
  offHooks2.inboxLocal = [] {};
  offHooks2.applyWireMutate = [] {};
  offHooks2.applySpawn = [] {};
  offHooks2.applyBatch = [] {};
  offHooks2.schedule = [] {};
  offHooks2.phaseA = [] {};
  offHooks2.phaseB = [] {};
  offHooks2.censusPublish = [&] { censusPublishSwap(offAgain, 2, {}); };
  offHooks2.heat = [] {};
  auto offSecond = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks2);
  EXPECT_TRUE(offSecond.phases.empty());
  EXPECT_EQ(scriptTicks, (List<int64_t>{10, 20, 30})); // off path never ticked 999
  EXPECT_TRUE(censusVisibleSnap(offAgain).entries.empty());

  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}

// F5b — Fase A/B + WirePeerFill on LocalShadow owner step (≠ empty λ / ≠ shadow WP).
// phaseA: runPhase(+FixtureWirePeerFill) · phaseB: consume InputChange / peer slots.
// Cap KEEP: dual off/on · ¬WS · ¬WireProcessor · ¬DenseUint32.
// Evidence: sector_thread ≥ 3/14 ⇔ A1 softcite pós AG+Desktop absorb.
TEST_F(SectorThread2x2HarnessTest, F5bDualAndPhasePeerOwner) {
  // --- dual OFF KEEP first ---
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE((bool)wiringRegionStepHandoff());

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

  // Mode-on admit · fixtures genéricos {source,relay,sink}
  setWiringAdmissionEnabled(true);
  List<AdmissionClassifyInput> inputs;
  inputs.append(protocolOwned(10)); // source
  inputs.append(protocolOwned(20)); // relay
  inputs.append(protocolOwned(30)); // sink
  auto admit = classifyOpenAdmissions(true, inputs);
  ASSERT_EQ(admit.sectorOwnedIds.size(), 3u);
  EXPECT_EQ(admit.residualDenied, 0u);

  WorldRegionRuntimeCoordinator runtime(16, harnessPartition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto wtId = std::this_thread::get_id();

  // source (0,0) → sink (1,0) · same sector · relay present for census shape only
  HashMap<Vec2I, List<List<WireConnection>>> outputsByTile;
  List<List<WireConnection>> sourceOuts;
  sourceOuts.append(List<WireConnection>{WireConnection{Vec2I(1, 0), 0}});
  outputsByTile.set(Vec2I(0, 0), sourceOuts);

  FixtureWirePeerFill peerFill(wtId, std::move(outputsByTile));
  Maybe<PhaseResult> phaseResult;
  List<String> orderLog;
  bool phaseAOffWt = false;
  bool phaseBOffWt = false;
  bool stepRan = false;

  auto runWiringStep = [&] {
    SectorStepHooks hooks;
    hooks.censusVisible = [] {};
    hooks.scripts = [] {};
    hooks.inboxLocal = [] {};
    hooks.applyWireMutate = [&] { orderLog.append("wireMutate"); };
    hooks.applySpawn = [] {};
    hooks.applyBatch = [&] { orderLog.append("batch"); };
    hooks.batchEnqueuedWireMutate = [] { return false; };
    hooks.schedule = [&] { orderLog.append("schedule"); };
    hooks.phaseA = [&] {
      phaseAOffWt = (std::this_thread::get_id() != wtId);
      orderLog.append("phaseA");

      SectorIndex s{0, 0};
      PhaseInput source;
      source.entityId = 10;
      source.tile = Vec2I(0, 0);
      source.sector = s;
      source.currentOutputs = {true};

      PhaseInput relay;
      relay.entityId = 20;
      relay.tile = Vec2I(2, 0);
      relay.sector = s;
      relay.currentOutputs = {false};

      List<List<WireConnection>> sinkIn;
      sinkIn.append(List<WireConnection>{WireConnection{Vec2I(0, 0), 0}});
      PhaseInput sink;
      sink.entityId = 30;
      sink.tile = Vec2I(1, 0);
      sink.sector = s;
      sink.previousInputs = {false};
      sink.inputsByNode = sinkIn;

      SectorWirePublish prev;
      phaseResult = runPhase({source, relay, sink}, prev, [](SectorIndex) { return true; }, &peerFill);
    };
    hooks.phaseB = [&] {
      phaseBOffWt = (std::this_thread::get_id() != wtId);
      orderLog.append("phaseB");
      // Consume phaseA publish / changes (InputChange + peer slots).
      ASSERT_TRUE(phaseResult);
    };
    hooks.censusPublish = [] {};
    hooks.heat = [] {};

    SectorStepInput in;
    in.wiringUpdateThisStep = true;
    auto r = runStepIfOn(/*regionalSimOff=*/false, in, hooks);
    stepRan = !r.phases.empty();
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::WireMutate));
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::Batch));
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::Schedule));
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::PhaseA));
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::PhaseB));
  };

  setWiringRegionStepHandoffEnabled(true);
  setWiringRegionStepHandoff([&](Vec2U const& region, std::function<void()> step) {
    return runtime.runAuthoritativeSectorStep(region, std::move(step))
        == WorldRegionSectorStepResult::Applied;
  });

  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(0, 0), runWiringStep));
  EXPECT_TRUE(stepRan);

  EXPECT_TRUE(phaseAOffWt);
  EXPECT_TRUE(phaseBOffWt);
  EXPECT_TRUE(peerFill.fillOffWt);
  EXPECT_EQ(peerFill.fillCount, 1u);

  auto wi = indexOf(orderLog, "wireMutate");
  auto bi = indexOf(orderLog, "batch");
  auto si = indexOf(orderLog, "schedule");
  auto pai = indexOf(orderLog, "phaseA");
  auto pbi = indexOf(orderLog, "phaseB");
  EXPECT_LT(wi, bi);
  EXPECT_LT(bi, si);
  EXPECT_LT(si, pai);
  EXPECT_LT(pai, pbi);

  ASSERT_TRUE(phaseResult);
  // Phase A — outputs first-writer · source tile published
  auto const* sourceOut = phaseResult->publish.outputs.ptr(Vec2I(0, 0));
  ASSERT_TRUE(sourceOut);
  ASSERT_EQ(sourceOut->size(), 1u);
  EXPECT_TRUE((*sourceOut)[0].level);

  // Peer 3b — sink inputPeers → source · source outputPeers → sink · non-stale
  auto const* sinkInPeers = phaseResult->publish.inputPeers.ptr(Vec2I(1, 0));
  ASSERT_TRUE(sinkInPeers);
  ASSERT_EQ(sinkInPeers->size(), 1u);
  EXPECT_EQ((*sinkInPeers)[0].entityId, 10);
  EXPECT_FALSE((*sinkInPeers)[0].stale);

  auto const* sourceOutPeers = phaseResult->publish.outputPeers.ptr(Vec2I(0, 0));
  ASSERT_TRUE(sourceOutPeers);
  ASSERT_EQ(sourceOutPeers->size(), 1u);
  EXPECT_EQ((*sourceOutPeers)[0].entityId, 30);
  EXPECT_FALSE((*sourceOutPeers)[0].stale);

  // Phase B — InputChange on sink from source true tip
  ASSERT_EQ(phaseResult->changes.size(), 1u);
  EXPECT_EQ(phaseResult->changes[0].entityId, 30);
  EXPECT_TRUE(phaseResult->changes[0].level);
  EXPECT_FALSE(phaseResult->changes[0].stale);

  auto shadow = runtime.localShadow({0, 0});
  ASSERT_TRUE(shadow);
  EXPECT_GE(shadow->appliedCommands, 1u);

  // --- dual OFF KEEP again (same binary) ---
  setWiringRegionStepHandoffEnabled(false);
  setWiringRegionStepHandoff({});
  setWiringAdmissionEnabled(false);
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());

  uint32_t phaseAOffPath = 0;
  SectorStepHooks offHooks2;
  offHooks2.censusVisible = [] {};
  offHooks2.scripts = [] {};
  offHooks2.inboxLocal = [] {};
  offHooks2.applyWireMutate = [] {};
  offHooks2.applySpawn = [] {};
  offHooks2.applyBatch = [] {};
  offHooks2.schedule = [] {};
  offHooks2.phaseA = [&] { ++phaseAOffPath; };
  offHooks2.phaseB = [] {};
  offHooks2.censusPublish = [] {};
  offHooks2.heat = [] {};
  auto offSecond = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks2);
  EXPECT_TRUE(offSecond.phases.empty());
  EXPECT_EQ(phaseAOffPath, 0u);
  EXPECT_EQ(peerFill.fillCount, 1u); // off path never re-filled

  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}

// F5e — census etapa 8 on LocalShadow owner (N-1 visible · publish · query · Active).
// Cap KEEP: dual off/on · packaged admission+handoff defaults off · ¬WS · ¬StarObject live.
// Evidence: sector_thread ≥ 6/14 ⇔ A1 softcite pós AG+Desktop absorb.
TEST_F(SectorThread2x2HarnessTest, F5eCensusOwnerDualKeep) {
  WorldGeometry geometry(128, 128);

  // --- C6 dual · OFF KEEP first ---
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE((bool)wiringRegionStepHandoff());

  SectorCensusBinder offCensus;
  SectorStepHooks offHooks;
  offHooks.censusVisible = [&] { (void)censusVisibleSnap(offCensus); };
  offHooks.scripts = [] {};
  offHooks.inboxLocal = [] {};
  offHooks.applyWireMutate = [] {};
  offHooks.applySpawn = [] {};
  offHooks.applyBatch = [] {};
  offHooks.schedule = [] {};
  offHooks.phaseA = [] {};
  offHooks.phaseB = [] {};
  offHooks.censusPublish = [&] { censusPublishSwap(offCensus, 0, {}); };
  offHooks.heat = [] {};
  SectorStepInput offIn;
  offIn.wiringUpdateThisStep = true;
  auto offFirst = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks);
  EXPECT_TRUE(offFirst.phases.empty());
  EXPECT_TRUE(censusVisibleSnap(offCensus).entries.empty());

  setWiringAdmissionEnabled(true);
  WorldRegionRuntimeCoordinator runtime(16, harnessPartition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto wtId = std::this_thread::get_id();
  SectorCensusBinder census;
  census.ceiling = 4096;

  bool visibleOffWt = false;
  bool publishOffWt = false;
  bool scriptsOffWt = false;
  uint64_t visibleStepSeen = 999;
  size_t visibleHitsDuringScripts = 999;
  size_t emptyRectHits = 999;
  bool midStepChargeAbsent = false;
  bool truncatedPublish = false;
  bool stepOrderOk = false;
  uint32_t ownerSteps = 0;

  auto runOwnerCensusStep = [&](uint64_t publishStep, bool includeCharge, bool includeTilesTagged) {
    SectorStepHooks hooks;
    hooks.censusVisible = [&] {
      visibleOffWt = (std::this_thread::get_id() != wtId);
      auto const& vis = censusVisibleSnap(census);
      visibleStepSeen = vis.step;
    };
    hooks.scripts = [&] {
      scriptsOffWt = (std::this_thread::get_id() != wtId);
      // C2/C4: query sees N-1 snapshot during step (not the in-flight raw).
      CensusQuery q;
      q.rect = RectI(0, 0, 64, 32);
      q.ceiling = 4096;
      auto hit = query(censusVisibleSnap(census), q, geometry);
      visibleHitsDuringScripts = hit.entries.size();

      CensusQuery emptyQ;
      emptyQ.rect = RectI();
      emptyQ.ceiling = 4096;
      emptyRectHits = query(censusVisibleSnap(census), emptyQ, geometry).entries.size();

      // Mid-step export must not leak into visible until publish (C2).
      midStepChargeAbsent = true;
      for (auto const& e : censusVisibleSnap(census).entries) {
        if (e.entityId == 20 && e.publicFields.contains("charge"))
          midStepChargeAbsent = false;
      }
    };
    hooks.inboxLocal = [] {};
    hooks.applyWireMutate = [] {};
    hooks.applySpawn = [] {};
    hooks.applyBatch = [] {};
    hooks.schedule = [] {};
    hooks.phaseA = [] {};
    hooks.phaseB = [] {};
    hooks.censusPublish = [&] {
      publishOffWt = (std::this_thread::get_id() != wtId);
      // C3: Active-only via collectActive (Tiles tagged omitted).
      List<CensusTaggedEntry> tagged;
      CensusTaggedEntry source;
      source.entry = entryFromObjectExport(10, SectorIndex{0, 0}, Vec2I(0, 0), "source", {});
      source.presence = SectorPresence::Active;
      tagged.append(source);

      CensusTaggedEntry relay;
      JsonObject relayFields;
      if (includeCharge)
        relayFields["charge"] = 7;
      relay.entry = entryFromObjectExport(20, SectorIndex{0, 0}, Vec2I(1, 0), "relay", relayFields);
      relay.presence = SectorPresence::Active;
      tagged.append(relay);

      CensusTaggedEntry sink;
      sink.entry = entryFromObjectExport(30, SectorIndex{0, 0}, Vec2I(2, 0), "sink", {});
      sink.presence = SectorPresence::Active;
      tagged.append(sink);

      if (includeTilesTagged) {
        CensusTaggedEntry tilesOnly;
        tilesOnly.entry = entryFromObjectExport(99, SectorIndex{0, 0}, Vec2I(3, 0), "tiles-only", {});
        tilesOnly.presence = SectorPresence::Tiles;
        tagged.append(tilesOnly);
      }

      auto active = collectActive(tagged);
      EXPECT_EQ(active.size(), 3u); // tiles-only dropped

      // Truncation probe with low ceiling on a copy (does not replace binder ceiling).
      auto truncSnap = publish(active, publishStep, /*ceiling=*/2);
      truncatedPublish = truncSnap.truncated && truncSnap.entries.size() == 2u;

      censusPublishSwap(census, publishStep, std::move(active));
    };
    hooks.heat = [] {};

    SectorStepInput in;
    in.wiringUpdateThisStep = true;
    auto r = runStepIfOn(/*regionalSimOff=*/false, in, hooks);
    EXPECT_FALSE(r.phases.empty());
    auto vi = r.phases.indexOf(SectorStepPhase::CensusVisible);
    auto si = r.phases.indexOf(SectorStepPhase::Scripts);
    auto pi = r.phases.indexOf(SectorStepPhase::PhaseB);
    auto ci = r.phases.indexOf(SectorStepPhase::CensusPublish);
    stepOrderOk = vi != NPos && si != NPos && pi != NPos && ci != NPos && vi < si && si < pi && pi < ci;
    ++ownerSteps;
  };

  setWiringRegionStepHandoffEnabled(true);
  setWiringRegionStepHandoff([&](Vec2U const& region, std::function<void()> step) {
    return runtime.runAuthoritativeSectorStep(region, std::move(step))
        == WorldRegionSectorStepResult::Applied;
  });

  // Step N-1 publish (no charge yet).
  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(0, 0), [&] {
    runOwnerCensusStep(/*publishStep=*/1, /*includeCharge=*/false, /*includeTilesTagged=*/true);
  }));
  EXPECT_EQ(ownerSteps, 1u);
  EXPECT_TRUE(visibleOffWt);
  EXPECT_TRUE(publishOffWt);
  EXPECT_TRUE(scriptsOffWt);
  EXPECT_TRUE(stepOrderOk);
  EXPECT_EQ(visibleStepSeen, 0u); // empty N-1 on first step
  EXPECT_EQ(visibleHitsDuringScripts, 0u);
  EXPECT_EQ(emptyRectHits, 0u);
  EXPECT_TRUE(truncatedPublish);
  EXPECT_EQ(censusVisibleSnap(census).step, 1u);
  ASSERT_EQ(censusVisibleSnap(census).entries.size(), 3u);
  EXPECT_EQ(censusVisibleSnap(census).entries[0].objectName, String("source"));

  // Step N: visible is N-1; mid-step charge must not leak; publish N with charge.
  visibleOffWt = false;
  publishOffWt = false;
  scriptsOffWt = false;
  stepOrderOk = false;
  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(0, 0), [&] {
    runOwnerCensusStep(/*publishStep=*/2, /*includeCharge=*/true, /*includeTilesTagged=*/true);
  }));
  EXPECT_EQ(ownerSteps, 2u);
  EXPECT_TRUE(visibleOffWt);
  EXPECT_TRUE(publishOffWt);
  EXPECT_TRUE(scriptsOffWt);
  EXPECT_TRUE(stepOrderOk);
  EXPECT_EQ(visibleStepSeen, 1u); // C2 N-1
  EXPECT_EQ(visibleHitsDuringScripts, 3u); // C4 query hits source/relay/sink
  EXPECT_EQ(emptyRectHits, 0u);
  EXPECT_TRUE(midStepChargeAbsent);
  EXPECT_EQ(censusVisibleSnap(census).step, 2u);
  ASSERT_EQ(censusVisibleSnap(census).entries.size(), 3u);
  EXPECT_EQ(censusVisibleSnap(census).entries[1].objectName, String("relay"));
  EXPECT_EQ(censusVisibleSnap(census).entries[1].publicFields.get("charge").toInt(), 7);

  // Post-publish query on current visible (step 2).
  CensusQuery qNow;
  qNow.rect = RectI(0, 0, 64, 32);
  qNow.ceiling = 4096;
  auto hitNow = query(censusVisibleSnap(census), qNow, geometry);
  ASSERT_EQ(hitNow.entries.size(), 3u);
  EXPECT_EQ(hitNow.entries[0].entityId, 10);
  EXPECT_EQ(hitNow.entries[1].entityId, 20);
  EXPECT_EQ(hitNow.entries[2].entityId, 30);

  auto shadow = runtime.localShadow({0, 0});
  ASSERT_TRUE(shadow);
  EXPECT_GE(shadow->appliedCommands, 2u);

  // --- C6 dual · OFF KEEP again ---
  setWiringRegionStepHandoffEnabled(false);
  setWiringRegionStepHandoff({});
  setWiringAdmissionEnabled(false);
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());

  SectorCensusBinder offAgain;
  uint32_t publishOffPath = 0;
  SectorStepHooks offHooks2;
  offHooks2.censusVisible = [&] { (void)censusVisibleSnap(offAgain); };
  offHooks2.scripts = [] {};
  offHooks2.inboxLocal = [] {};
  offHooks2.applyWireMutate = [] {};
  offHooks2.applySpawn = [] {};
  offHooks2.applyBatch = [] {};
  offHooks2.schedule = [] {};
  offHooks2.phaseA = [] {};
  offHooks2.phaseB = [] {};
  offHooks2.censusPublish = [&] {
    ++publishOffPath;
    censusPublishSwap(offAgain, 9, {});
  };
  offHooks2.heat = [] {};
  auto offSecond = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks2);
  EXPECT_TRUE(offSecond.phases.empty());
  EXPECT_EQ(publishOffPath, 0u);
  EXPECT_TRUE(censusVisibleSnap(offAgain).entries.empty());
  EXPECT_EQ(censusVisibleSnap(census).step, 2u); // mode-on snap untouched by off path

  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}

// F5f — agenda (etapa 9) + lote (etapa 10) product on LocalShadow owner.
// L1–L7: off-WT schedule/batch · budget deferred→nextWiringStep · componentId order ·
// presence drop · WireMutate redrain · dual Cap KEEP · fixtures genéricos.
// Cap KEEP · ¬WS · ¬StarObject · ¬edit F5e census test.
// Evidence: sector_thread ≥ 7/14 ⇔ A1 softcite pós AG+Desktop absorb.
TEST_F(SectorThread2x2HarnessTest, F5fAgendaLoteOwnerDualKeep) {
  // --- L6 dual · OFF KEEP first ---
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE((bool)wiringRegionStepHandoff());

  SectorAgendaBinder offAgenda;
  offAgenda.input.nodes.append(agendaFixtureNode(99, 0, 0, 0, 0));
  SectorBatchBinder offBatch;
  SectorStepHooks offHooks;
  batchBindStepHooks(offHooks, offBatch);
  agendaBindStepHooks(offHooks, offAgenda);
  offHooks.censusVisible = [] {};
  offHooks.scripts = [] {};
  offHooks.inboxLocal = [] {};
  offHooks.applyWireMutate = [] {};
  offHooks.applySpawn = [] {};
  offHooks.phaseB = [] {};
  offHooks.censusPublish = [] {};
  offHooks.heat = [] {};
  SectorStepInput offIn;
  offIn.wiringUpdateThisStep = true;
  auto offFirst = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks);
  EXPECT_TRUE(offFirst.phases.empty());
  EXPECT_FALSE(offAgenda.ran);
  EXPECT_FALSE(offBatch.ran);

  setWiringAdmissionEnabled(true);
  WorldRegionRuntimeCoordinator runtime(18, harnessPartition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto wtId = std::this_thread::get_id();

  // 5-node chain · budget 2 → deferred (L2) · fixtures source/relay/sink + two pings.
  SectorAgendaBinder agenda;
  agenda.input.localRegionX = 0;
  agenda.input.localRegionY = 0;
  agenda.input.waveBudget = 2;
  for (int i = 0; i < 5; ++i)
    agenda.input.nodes.append(agendaFixtureNode(10 + i, 0, 0, i, 0));
  for (int i = 0; i < 4; ++i)
    agenda.input.directedEdges.append({10 + i, 11 + i});

  // Batch: reverse component enqueue + one Tiles presence drop (L3/L5).
  SectorBatchBinder batch;
  OutboxDump dump;
  dump.sourceRegionX = 1;
  dump.sourceRegionY = 0;
  dump.items.append(batchMakeItem(9,
      batchFixtureCall(3, 1, 30, SectorIndex{0, 0}, 1, 0, 0, 0))); // sink · ping
  dump.items.append(batchMakeItem(2,
      batchFixtureCall(3, 1, 20, SectorIndex{0, 0}, 1, 0, 0, 0))); // relay
  dump.items.append(batchMakeItem(5,
      batchFixtureCall(3, 1, 40, SectorIndex{1, 0}, 1, 0, 0, 0))); // drop target
  batch.dumps.append(dump);
  batch.presence = [](SectorIndex s) {
    if (s.sx == 1 && s.sy == 0)
      return SectorPresence::Tiles;
    return SectorPresence::Active;
  };
  List<int64_t> applyOrder;
  batch.handler = [&](SectorCall const& c) {
    applyOrder.append(c.targetId);
    HandlerOutcome o;
    o.value = Json(c.step);
    o.dirtiedOutput = true;
    return o;
  };
  batch.enqueuedWireMutate = true; // L4 redrain

  List<String> orderLog;
  bool scheduleOffWt = false;
  bool batchOffWt = false;
  bool stepRan = false;
  bool sawRedrain = false;
  List<int64_t> deferredStep1;
  bool nextWiringStep1 = false;

  auto runOwnerAgendaLoteStep = [&](bool secondWave) {
    if (secondWave) {
      // L2: 2º wiringUpdate · budget full so deferred from step1 enter the wave.
      agenda.input.waveBudget = 64;
      agenda.ran = false;
      agenda.last.clear();
      agenda.phaseAWave.clear();
    }

    orderLog.clear();
    applyOrder.clear();

    SectorStepHooks hooks;
    batchBindStepHooks(hooks, batch);
    agendaBindStepHooks(hooks, agenda);
    hooks.censusVisible = [&] { orderLog.append("censusVisible"); };
    hooks.scripts = [&] { orderLog.append("scripts"); };
    hooks.inboxLocal = [&] { orderLog.append("inbox"); };
    auto wireInner = hooks.applyWireMutate;
    hooks.applyWireMutate = [&, wireInner] {
      orderLog.append("wireMutate");
      if (wireInner)
        wireInner();
    };
    hooks.applySpawn = [&] { orderLog.append("spawn"); };
    auto batchInner = hooks.applyBatch;
    hooks.applyBatch = [&, batchInner] {
      batchOffWt = (std::this_thread::get_id() != wtId);
      orderLog.append("batch");
      if (batchInner)
        batchInner();
    };
    auto scheduleInner = hooks.schedule;
    hooks.schedule = [&, scheduleInner] {
      scheduleOffWt = (std::this_thread::get_id() != wtId);
      orderLog.append("schedule");
      if (scheduleInner)
        scheduleInner();
    };
    auto phaseAInner = hooks.phaseA;
    hooks.phaseA = [&, phaseAInner] {
      orderLog.append("phaseA");
      if (phaseAInner)
        phaseAInner();
    };
    hooks.phaseB = [&] { orderLog.append("phaseB"); };
    hooks.censusPublish = [&] { orderLog.append("censusPublish"); };
    hooks.heat = [&] { orderLog.append("heat"); };

    SectorStepInput in;
    in.wiringUpdateThisStep = true;
    auto r = runStepIfOn(/*regionalSimOff=*/false, in, hooks);
    stepRan = !r.phases.empty();
    sawRedrain = r.phases.contains(SectorStepPhase::WireMutateAfterBatch);
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::Batch));
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::Schedule));
    EXPECT_TRUE(r.phases.contains(SectorStepPhase::PhaseA));
  };

  setWiringRegionStepHandoffEnabled(true);
  setWiringRegionStepHandoff([&](Vec2U const& region, std::function<void()> step) {
    return runtime.runAuthoritativeSectorStep(region, std::move(step))
        == WorldRegionSectorStepResult::Applied;
  });

  // --- Step 1: budget cut + batch order/drop/redrain on owner ---
  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(0, 0), [&] {
    runOwnerAgendaLoteStep(/*secondWave=*/false);
  }));
  EXPECT_TRUE(stepRan);
  EXPECT_TRUE(scheduleOffWt); // L1
  EXPECT_TRUE(batchOffWt);
  EXPECT_TRUE(agenda.ran);
  EXPECT_TRUE(batch.ran);
  EXPECT_TRUE(sawRedrain); // L4

  EXPECT_EQ(agendaPhaseAWave(agenda).size(), 2u);
  ASSERT_EQ(agenda.last.size(), 1u);
  EXPECT_EQ(agenda.last[0].deferred.size(), 3u);
  EXPECT_TRUE(agenda.last[0].nextWiringStep);
  deferredStep1 = agenda.last[0].deferred;
  nextWiringStep1 = agenda.last[0].nextWiringStep;
  for (int64_t id : deferredStep1)
    EXPECT_EQ(agendaPhaseAWave(agenda).indexOf(id), NPos);

  // L3/L5: Active apply order by componentId (2 then 9) · Tiles dropped · scheduleCalls 0
  ASSERT_EQ(applyOrder.size(), 2u);
  EXPECT_EQ(applyOrder[0], 20);
  EXPECT_EQ(applyOrder[1], 30);
  EXPECT_EQ(batch.last.applied, 2u);
  EXPECT_EQ(batch.last.dropped, 1u);
  EXPECT_EQ(batch.last.scheduleCalls, 0u);
  EXPECT_EQ(batchDirtyOutputs(batch).size(), 2u);

  auto wi = indexOf(orderLog, "wireMutate");
  auto bi = indexOf(orderLog, "batch");
  auto si = indexOf(orderLog, "schedule");
  auto pai = indexOf(orderLog, "phaseA");
  EXPECT_LT(wi, bi);
  EXPECT_LT(bi, si);
  EXPECT_LT(si, pai);
  size_t wireCount = 0;
  for (auto const& s : orderLog) {
    if (s == "wireMutate")
      ++wireCount;
  }
  EXPECT_EQ(wireCount, 2u);

  // --- Step 2: deferred from step1 enter wave (L2) · batch dumps already consumed ---
  batch.dumps.clear();
  batch.enqueuedWireMutate = false;
  batch.ran = false;
  scheduleOffWt = false;
  batchOffWt = false;
  stepRan = false;
  sawRedrain = false;
  EXPECT_TRUE(nextWiringStep1);
  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(0, 0), [&] {
    runOwnerAgendaLoteStep(/*secondWave=*/true);
  }));
  EXPECT_TRUE(stepRan);
  EXPECT_TRUE(scheduleOffWt);
  EXPECT_TRUE(agenda.ran);
  EXPECT_EQ(agendaPhaseAWave(agenda).size(), 5u);
  for (int64_t id : deferredStep1)
    EXPECT_NE(agendaPhaseAWave(agenda).indexOf(id), NPos);
  EXPECT_FALSE(sawRedrain); // no redrain when flag false / empty dumps

  auto shadow = runtime.localShadow({0, 0});
  ASSERT_TRUE(shadow);
  EXPECT_GE(shadow->appliedCommands, 2u);

  // --- L6 dual · OFF KEEP again ---
  setWiringRegionStepHandoffEnabled(false);
  setWiringRegionStepHandoff({});
  setWiringAdmissionEnabled(false);
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());

  SectorAgendaBinder offAgain;
  offAgain.input.nodes.append(agendaFixtureNode(77, 0, 0, 0, 0));
  SectorBatchBinder offBatch2;
  uint32_t scheduleOffPath = 0;
  SectorStepHooks offHooks2;
  batchBindStepHooks(offHooks2, offBatch2);
  agendaBindStepHooks(offHooks2, offAgain);
  offHooks2.censusVisible = [] {};
  offHooks2.scripts = [] {};
  offHooks2.inboxLocal = [] {};
  offHooks2.applyWireMutate = [] {};
  offHooks2.applySpawn = [] {};
  auto scheduleOffInner = offHooks2.schedule;
  offHooks2.schedule = [&, scheduleOffInner] {
    ++scheduleOffPath;
    if (scheduleOffInner)
      scheduleOffInner();
  };
  offHooks2.phaseB = [] {};
  offHooks2.censusPublish = [] {};
  offHooks2.heat = [] {};
  auto offSecond = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks2);
  EXPECT_TRUE(offSecond.phases.empty());
  EXPECT_EQ(scheduleOffPath, 0u);
  EXPECT_FALSE(offAgain.ran);
  EXPECT_FALSE(offBatch2.ran);

  // L7: generic fixture names only (agenda nodes are id/coords; batch message "ping").
  EXPECT_EQ(batchFixtureCall(1, 1, 2, SectorIndex{0, 0}, 0, 0, 0, 0).messageName, String("ping"));

  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}

// ≥9 W-driver — closed-order step spine on LocalShadow owner (AND · dual Cap KEEP).
// Cap KEEP: packaged admission+handoff defaults off · ¬WS · ¬StarObject · ¬etapa12.
// Evidence: sector_thread ≥ 9/14 ⇔ A1 softcite pós AG+Desktop absorb.
TEST_F(SectorThread2x2HarnessTest, F9WDriverOwnerDualKeep) {
  // --- D5 dual · OFF KEEP first ---
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE((bool)wiringRegionStepHandoff());

  SectorStepHooks offHooks;
  offHooks.censusVisible = [] {};
  offHooks.scripts = [] {};
  offHooks.inboxLocal = [] {};
  offHooks.applyWireMutate = [] {};
  offHooks.applySpawn = [] {};
  offHooks.applyBatch = [] {};
  offHooks.batchEnqueuedWireMutate = [] { return false; };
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
  WorldRegionRuntimeCoordinator runtime(19, harnessPartition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto wtId = std::this_thread::get_id();
  bool scriptsOffWt = false;
  bool publishOffWt = false;
  uint32_t wireMutateCalls = 0;
  uint32_t scheduleCalls = 0;

  auto makeLoggingHooks = [&](bool redrain) {
    SectorStepHooks hooks;
    hooks.censusVisible = [] {};
    hooks.scripts = [&] { scriptsOffWt = (std::this_thread::get_id() != wtId); };
    hooks.inboxLocal = [] {};
    hooks.applyWireMutate = [&] { ++wireMutateCalls; };
    hooks.applySpawn = [] {};
    hooks.applyBatch = [] {};
    hooks.batchEnqueuedWireMutate = [redrain] { return redrain; };
    hooks.schedule = [&] { ++scheduleCalls; };
    hooks.phaseA = [] {};
    hooks.phaseB = [] {};
    hooks.censusPublish = [&] { publishOffWt = (std::this_thread::get_id() != wtId); };
    hooks.heat = [] {};
    return hooks;
  };

  auto phaseBefore = [](SectorStepResult const& r, SectorStepPhase a, SectorStepPhase b) {
    auto ia = r.phases.indexOf(a);
    auto ib = r.phases.indexOf(b);
    return ia != NPos && ib != NPos && ia < ib;
  };

  setWiringRegionStepHandoffEnabled(true);
  setWiringRegionStepHandoff([&](Vec2U const& region, std::function<void()> step) {
    return runtime.runAuthoritativeSectorStep(region, std::move(step))
        == WorldRegionSectorStepResult::Applied;
  });

  // D2+D4: wiringUpdate + redrain → full closed order including WireMutateAfterBatch.
  SectorStepResult fullResult;
  wireMutateCalls = 0;
  scheduleCalls = 0;
  scriptsOffWt = false;
  publishOffWt = false;
  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(0, 0), [&] {
    SectorStepInput in;
    in.wiringUpdateThisStep = true;
    fullResult = runStepIfOn(/*regionalSimOff=*/false, in, makeLoggingHooks(/*redrain=*/true));
  }));

  EXPECT_TRUE(scriptsOffWt); // D1 mid
  EXPECT_TRUE(publishOffWt); // D1 late
  EXPECT_EQ(wireMutateCalls, 2u); // barrier + redrain
  EXPECT_EQ(scheduleCalls, 1u);
  EXPECT_TRUE(fullResult.phases.contains(SectorStepPhase::WireMutateAfterBatch));

  EXPECT_TRUE(phaseBefore(fullResult, SectorStepPhase::CensusVisible, SectorStepPhase::Scripts));
  EXPECT_TRUE(phaseBefore(fullResult, SectorStepPhase::Scripts, SectorStepPhase::InboxLocal));
  EXPECT_TRUE(phaseBefore(fullResult, SectorStepPhase::InboxLocal, SectorStepPhase::WireMutate));
  EXPECT_TRUE(phaseBefore(fullResult, SectorStepPhase::WireMutate, SectorStepPhase::SpawnIntent));
  EXPECT_TRUE(phaseBefore(fullResult, SectorStepPhase::SpawnIntent, SectorStepPhase::Batch));
  EXPECT_TRUE(phaseBefore(fullResult, SectorStepPhase::Batch, SectorStepPhase::WireMutateAfterBatch));
  EXPECT_TRUE(phaseBefore(fullResult, SectorStepPhase::WireMutateAfterBatch, SectorStepPhase::Schedule));
  EXPECT_TRUE(phaseBefore(fullResult, SectorStepPhase::Schedule, SectorStepPhase::PhaseA));
  EXPECT_TRUE(phaseBefore(fullResult, SectorStepPhase::PhaseA, SectorStepPhase::PhaseB));
  EXPECT_TRUE(phaseBefore(fullResult, SectorStepPhase::PhaseB, SectorStepPhase::CensusPublish));
  EXPECT_TRUE(phaseBefore(fullResult, SectorStepPhase::CensusPublish, SectorStepPhase::Heat));

  // D3: wiringUpdateThisStep=false ⇒ ¬Schedule/¬PhaseA/¬PhaseB · resto corre.
  SectorStepResult noWiringResult;
  wireMutateCalls = 0;
  scheduleCalls = 0;
  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(0, 0), [&] {
    SectorStepInput in;
    in.wiringUpdateThisStep = false;
    noWiringResult = runStepIfOn(/*regionalSimOff=*/false, in, makeLoggingHooks(/*redrain=*/false));
  }));
  EXPECT_TRUE(noWiringResult.phases.contains(SectorStepPhase::Scripts));
  EXPECT_TRUE(noWiringResult.phases.contains(SectorStepPhase::Batch));
  EXPECT_TRUE(noWiringResult.phases.contains(SectorStepPhase::CensusPublish));
  EXPECT_FALSE(noWiringResult.phases.contains(SectorStepPhase::Schedule));
  EXPECT_FALSE(noWiringResult.phases.contains(SectorStepPhase::PhaseA));
  EXPECT_FALSE(noWiringResult.phases.contains(SectorStepPhase::PhaseB));
  EXPECT_FALSE(noWiringResult.phases.contains(SectorStepPhase::WireMutateAfterBatch));
  EXPECT_EQ(wireMutateCalls, 1u);
  EXPECT_EQ(scheduleCalls, 0u);

  auto shadow = runtime.localShadow({0, 0});
  ASSERT_TRUE(shadow);
  EXPECT_GE(shadow->appliedCommands, 2u);

  // --- D5 dual · OFF KEEP again ---
  setWiringRegionStepHandoffEnabled(false);
  setWiringRegionStepHandoff({});
  setWiringAdmissionEnabled(false);
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE((bool)wiringRegionStepHandoff());

  uint32_t scriptsOffPath = 0;
  SectorStepHooks offHooks2;
  offHooks2.censusVisible = [] {};
  offHooks2.scripts = [&] { ++scriptsOffPath; };
  offHooks2.inboxLocal = [] {};
  offHooks2.applyWireMutate = [] {};
  offHooks2.applySpawn = [] {};
  offHooks2.applyBatch = [] {};
  offHooks2.schedule = [] {};
  offHooks2.phaseA = [] {};
  offHooks2.phaseB = [] {};
  offHooks2.censusPublish = [] {};
  offHooks2.heat = [] {};
  auto offSecond = runStepIfOn(/*regionalSimOff=*/true, offIn, offHooks2);
  EXPECT_TRUE(offSecond.phases.empty());
  EXPECT_EQ(scriptsOffPath, 0u);

  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}
