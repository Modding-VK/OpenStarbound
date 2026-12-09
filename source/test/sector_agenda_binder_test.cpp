#include "gtest/gtest.h"

#include "StarSectorAgendaBinder.hpp"
#include "StarString.hpp"

using namespace Star;

namespace {

SectorStepHooks loggingHooks(List<String>& log, SectorAgendaBinder& binder, bool& redrainFlag) {
  SectorStepHooks h;
  h.censusVisible = [&] { log.append("censusVisible"); };
  h.scripts = [&] { log.append("scripts"); };
  h.inboxLocal = [&] { log.append("inbox"); };
  h.applyWireMutate = [&] { log.append("wireMutate"); };
  h.applySpawn = [&] { log.append("spawn"); };
  h.applyBatch = [&] { log.append("batch"); };
  h.batchEnqueuedWireMutate = [&] { return redrainFlag; };
  agendaBindStepHooks(h, binder);
  auto scheduleInner = h.schedule;
  auto phaseAInner = h.phaseA;
  h.schedule = [&, scheduleInner] {
    log.append("schedule");
    if (scheduleInner)
      scheduleInner();
  };
  h.phaseA = [&, phaseAInner] {
    log.append("phaseA");
    if (phaseAInner)
      phaseAInner();
  };
  h.phaseB = [&] { log.append("phaseB"); };
  h.censusPublish = [&] { log.append("censusPublish"); };
  h.heat = [&] { log.append("heat"); };
  return h;
}

size_t indexOf(List<String> const& log, String const& name) {
  auto i = log.indexOf(name);
  EXPECT_NE(i, NPos) << name;
  return i;
}

} // namespace

TEST(SectorAgendaBinderTest, G1EmptyKeepWaveEmpty) {
  SectorAgendaBinder b;
  EXPECT_FALSE(b.ran);
  EXPECT_EQ(agendaPhaseAWave(b).size(), 0u);
  agendaRunSchedule(b);
  EXPECT_TRUE(b.ran);
  EXPECT_EQ(agendaPhaseAWave(b).size(), 0u);
  EXPECT_EQ(b.last.size(), 0u);
}

TEST(SectorAgendaBinderTest, G2LineOrderByKeyNotPushOrder) {
  SectorAgendaBinder b;
  b.input.localRegionX = 0;
  b.input.localRegionY = 0;
  // Push reverse key order; schedule sorts by (sector, tile, id).
  b.input.nodes.append(agendaFixtureNode(30, 0, 0, 30, 0));
  b.input.nodes.append(agendaFixtureNode(10, 0, 0, 10, 0));
  b.input.nodes.append(agendaFixtureNode(20, 0, 0, 20, 0));
  b.input.directedEdges.append({10, 20});
  b.input.directedEdges.append({20, 30});
  b.input.waveBudget = 64;

  agendaRunSchedule(b);
  auto const& wave = agendaPhaseAWave(b);
  ASSERT_EQ(wave.size(), 3u);
  EXPECT_EQ(wave[0], 10);
  EXPECT_EQ(wave[1], 20);
  EXPECT_EQ(wave[2], 30);
}

TEST(SectorAgendaBinderTest, G3BudgetCutsDeferredOutOfWave) {
  SectorAgendaBinder b;
  b.input.localRegionX = 0;
  b.input.localRegionY = 0;
  b.input.waveBudget = 2;
  // One connected component (edges required — isolated nodes are 5 budgets of 1).
  for (int i = 0; i < 5; ++i)
    b.input.nodes.append(agendaFixtureNode(100 + i, 0, 0, i, 0));
  for (int i = 0; i < 4; ++i)
    b.input.directedEdges.append({100 + i, 101 + i});

  agendaRunSchedule(b);
  auto const& wave = agendaPhaseAWave(b);
  EXPECT_EQ(wave.size(), 2u);
  ASSERT_EQ(b.last.size(), 1u);
  EXPECT_EQ(b.last[0].deferred.size(), 3u);
  EXPECT_TRUE(b.last[0].nextWiringStep);
  // Deferred ids must not appear in FaseA wave.
  for (int64_t id : b.last[0].deferred) {
    EXPECT_EQ(wave.indexOf(id), NPos);
  }
}

TEST(SectorAgendaBinderTest, G4DriverBatchScheduleBeforePhaseA) {
  List<String> log;
  bool redrain = false;
  SectorAgendaBinder binder;
  binder.input.localRegionX = 0;
  binder.input.localRegionY = 0;
  binder.input.nodes.append(agendaFixtureNode(1, 0, 0, 0, 0));
  binder.input.nodes.append(agendaFixtureNode(2, 0, 0, 1, 0));
  binder.input.directedEdges.append({1, 2});
  binder.input.waveBudget = 64;

  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  auto r = runStep(in, loggingHooks(log, binder, redrain));

  EXPECT_LT(indexOf(log, "batch"), indexOf(log, "schedule"));
  EXPECT_LT(indexOf(log, "wireMutate"), indexOf(log, "schedule"));
  EXPECT_LT(indexOf(log, "schedule"), indexOf(log, "phaseA"));
  EXPECT_LT(indexOf(log, "phaseA"), indexOf(log, "phaseB"));
  EXPECT_TRUE(r.phases.contains(SectorStepPhase::Schedule));
  EXPECT_TRUE(r.phases.contains(SectorStepPhase::PhaseA));

  auto const& wave = agendaPhaseAWave(binder);
  ASSERT_EQ(wave.size(), 2u);
  EXPECT_EQ(wave[0], 1);
  EXPECT_EQ(wave[1], 2);
}

TEST(SectorAgendaBinderTest, G5SkipAgendaWhenNotWiringUpdate) {
  List<String> log;
  bool redrain = false;
  SectorAgendaBinder binder;
  binder.input.nodes.append(agendaFixtureNode(1, 0, 0, 0, 0));

  SectorStepInput in;
  in.wiringUpdateThisStep = false;
  runStep(in, loggingHooks(log, binder, redrain));

  EXPECT_EQ(log.indexOf("schedule"), NPos);
  EXPECT_EQ(log.indexOf("phaseA"), NPos);
  EXPECT_FALSE(binder.ran);
  EXPECT_EQ(agendaPhaseAWave(binder).size(), 0u);
}

TEST(SectorAgendaBinderTest, G6OffPathNeverSchedules) {
  List<String> log;
  bool redrain = false;
  SectorAgendaBinder binder;
  binder.input.nodes.append(agendaFixtureNode(1, 0, 0, 0, 0));

  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  auto r = runStepIfOn(/*regionalSimOff=*/true, in, loggingHooks(log, binder, redrain));
  EXPECT_TRUE(r.phases.empty());
  EXPECT_TRUE(log.empty());
  EXPECT_FALSE(binder.ran);
}
