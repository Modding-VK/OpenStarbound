#include "StarSectorStepDriver.hpp"
#include "StarString.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

SectorStepHooks loggingHooks(List<String>& log, bool& redrainFlag) {
  SectorStepHooks h;
  h.censusVisible = [&] { log.append("censusVisible"); };
  h.scripts = [&] { log.append("scripts"); };
  h.inboxLocal = [&] { log.append("inbox"); };
  h.applyWireMutate = [&] { log.append("wireMutate"); };
  h.applySpawn = [&] { log.append("spawn"); };
  h.applyBatch = [&] { log.append("batch"); };
  h.batchEnqueuedWireMutate = [&] { return redrainFlag; };
  h.schedule = [&] { log.append("schedule"); };
  h.phaseA = [&] { log.append("phaseA"); };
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

TEST(SectorStepDriver, OrderWireMutateBeforePhaseA) {
  List<String> log;
  bool redrain = false;
  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  auto r = runStep(in, loggingHooks(log, redrain));

  EXPECT_LT(indexOf(log, "wireMutate"), indexOf(log, "phaseA"));
  EXPECT_LT(indexOf(log, "spawn"), indexOf(log, "phaseA"));
  EXPECT_LT(indexOf(log, "batch"), indexOf(log, "phaseA"));
  // Gap9: schedule sits between batch and Fase A on wiringUpdate ticks.
  EXPECT_LT(indexOf(log, "batch"), indexOf(log, "schedule"));
  EXPECT_LT(indexOf(log, "schedule"), indexOf(log, "phaseA"));
  EXPECT_LT(indexOf(log, "phaseA"), indexOf(log, "phaseB"));
  EXPECT_EQ(r.phases.size(), 11u); // no WireMutateAfterBatch
}

TEST(SectorStepDriver, SpawnAfterWireMutate) {
  List<String> log;
  bool redrain = false;
  SectorStepInput in;
  in.wiringUpdateThisStep = false;
  runStep(in, loggingHooks(log, redrain));
  EXPECT_LT(indexOf(log, "wireMutate"), indexOf(log, "spawn"));
}

TEST(SectorStepDriver, BatchBeforePhaseA) {
  List<String> log;
  bool redrain = false;
  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  runStep(in, loggingHooks(log, redrain));
  EXPECT_LT(indexOf(log, "batch"), indexOf(log, "phaseA"));
}

TEST(SectorStepDriver, RedrainWireMutateAfterBatch) {
  List<String> log;
  bool redrain = true;
  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  auto r = runStep(in, loggingHooks(log, redrain));

  // wireMutate appears twice: barrier then after batch.
  size_t first = NPos;
  size_t second = NPos;
  for (size_t i = 0; i < log.size(); ++i) {
    if (log[i] == "wireMutate") {
      if (first == NPos)
        first = i;
      else
        second = i;
    }
  }
  ASSERT_NE(first, NPos);
  ASSERT_NE(second, NPos);
  EXPECT_LT(indexOf(log, "batch"), second);
  EXPECT_LT(second, indexOf(log, "phaseA"));
  EXPECT_TRUE(r.phases.contains(SectorStepPhase::WireMutateAfterBatch));
}

TEST(SectorStepDriver, SkipPhasesWhenNotWiringUpdate) {
  List<String> log;
  bool redrain = false;
  SectorStepInput in;
  in.wiringUpdateThisStep = false;
  auto r = runStep(in, loggingHooks(log, redrain));

  EXPECT_EQ(log.indexOf("schedule"), NPos);
  EXPECT_EQ(log.indexOf("phaseA"), NPos);
  EXPECT_EQ(log.indexOf("phaseB"), NPos);
  EXPECT_FALSE(r.phases.contains(SectorStepPhase::PhaseA));
  EXPECT_TRUE(r.phases.contains(SectorStepPhase::Scripts));
  EXPECT_TRUE(r.phases.contains(SectorStepPhase::Batch));
}

TEST(SectorStepDriver, KeepPhasePriorsWhenNotWiringUpdate) {
  // Scripts run every step. Fase A/B and the prior commit do not.
  EXPECT_TRUE(shouldCommitOwnerPhasePriors(true, true));
  EXPECT_FALSE(shouldCommitOwnerPhasePriors(true, false));
  EXPECT_FALSE(shouldCommitOwnerPhasePriors(false, true));
  EXPECT_FALSE(shouldCommitOwnerPhasePriors(false, false));
}

TEST(SectorStepDriver, OffPathNeverRuns) {
  List<String> log;
  bool redrain = false;
  SectorStepInput in;
  in.wiringUpdateThisStep = true;
  auto r = runStepIfOn(/*regionalSimOff=*/true, in, loggingHooks(log, redrain));
  EXPECT_TRUE(r.phases.empty());
  EXPECT_TRUE(log.empty());
}
