#include "gtest/gtest.h"

#include "StarSectorLateOutput.hpp"
#include "StarSectorNodeRead.hpp"
#include "StarSectorWirePhase.hpp"

using namespace Star;

TEST(SectorLateOutputTest, MarkingInactiveIsNoOp) {
  LateOutputDirtySet dirty;
  HashSet<EntityId> skip;
  skip.add(7);
  EXPECT_FALSE(lateOutputMarkingActive());
  noteLateOutputChange(7);
  EXPECT_TRUE(dirty.empty());
  endLateOutputMarking();
}

TEST(SectorLateOutputTest, MarksOnlySectorOwned) {
  LateOutputDirtySet dirty;
  HashSet<EntityId> skip;
  skip.add(10);
  beginLateOutputMarking(&skip, &dirty);
  EXPECT_TRUE(lateOutputMarkingActive());
  noteLateOutputChange(10);
  noteLateOutputChange(99); // not in skip
  EXPECT_TRUE(dirty.contains(10));
  EXPECT_FALSE(dirty.contains(99));
  EXPECT_EQ(dirty.size(), 1u);
  endLateOutputMarking();
  EXPECT_FALSE(lateOutputMarkingActive());
}

TEST(SectorLateOutputTest, ShouldRunGate) {
  LateOutputDirtySet empty;
  LateOutputDirtySet dirty;
  dirty.add(1);
  EXPECT_FALSE(shouldRunLateOutputRepass(false, true, dirty));
  EXPECT_FALSE(shouldRunLateOutputRepass(true, false, dirty));
  EXPECT_FALSE(shouldRunLateOutputRepass(true, true, empty));
  EXPECT_TRUE(shouldRunLateOutputRepass(true, true, dirty));
}

TEST(SectorLateOutputTest, LateEdgeOverlaysSeededPrior) {
  // #331: seed keeps stable true; late re-pass writeNodeLevel adds a new edge
  // without wiping the seeded map.
  SectorNodeRead prior;
  prior.inputLevel[{1, 1}] = {true};
  prior.inputStale[{1, 1}] = {false};

  SectorNodeRead accum;
  seedNodeReadFromPrior(accum, prior);

  // Late InputChange on another tile (railsensor consumer).
  writeNodeLevel(accum, {2, 2}, 0, true, false);

  bool stale = true;
  EXPECT_TRUE(readInput(accum, {1, 1}, 0, &stale));
  EXPECT_FALSE(stale);
  stale = true;
  EXPECT_TRUE(readInput(accum, {2, 2}, 0, &stale));
  EXPECT_FALSE(stale);
}

TEST(SectorLateOutputTest, RepassPreviousInputsAvoidDoubleFire) {
  // Early Fase B already applied input true. Late re-pass with same OR and
  // previousInputs=current state must emit no InputChange.
  PhaseInput producer;
  producer.entityId = 1;
  producer.tile = {0, 0};
  producer.sector = sectorIndexForTile(producer.tile);
  producer.currentOutputs = {true};

  PhaseInput consumer;
  consumer.entityId = 2;
  consumer.tile = {1, 0};
  consumer.sector = sectorIndexForTile(consumer.tile);
  consumer.previousInputs = {true}; // already applied early
  consumer.inputsByNode = {{{producer.tile, 0}}};
  consumer.currentOutputs = {};

  SectorWirePublish prev;
  auto r = runPhase({producer, consumer}, prev, [](SectorIndex) { return true; });
  EXPECT_TRUE(r.changes.empty());

  // Late edge: previous was false, output now true → one change.
  consumer.previousInputs = {false};
  auto r2 = runPhase({producer, consumer}, prev, [](SectorIndex) { return true; });
  ASSERT_EQ(r2.changes.size(), 1u);
  EXPECT_EQ(r2.changes[0].entityId, 2);
  EXPECT_TRUE(r2.changes[0].level);
}
