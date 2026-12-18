#include "StarSectorWirePhase.hpp"
#include "StarGameTypes.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

PhaseBorderFn allInBatchEvaluable() {
  return [](SectorIndex) { return true; };
}

PhaseInput makeNode(
    int64_t id,
    Vec2I tile,
    SectorIndex sector,
    List<bool> previousInputs,
    List<List<WireConnection>> inputs,
    List<bool> outputs) {
  PhaseInput n;
  n.entityId = id;
  n.tile = tile;
  n.sector = sector;
  n.previousInputs = std::move(previousInputs);
  n.inputsByNode = std::move(inputs);
  n.currentOutputs = std::move(outputs);
  return n;
}

} // namespace

TEST(SectorWirePhase, ConfigFlagsDefaultOff) {
  EXPECT_FALSE(wiringPhaseShadowDefault());
  EXPECT_FALSE(wiringPhaseApplyDefault());
}

TEST(SectorWirePhase, F1SameSector) {
  // A output true → B input, previous false → one change true/not stale
  SectorIndex s{0, 0};
  auto a = makeNode(1, {0, 0}, s, {}, {}, {true});
  List<List<WireConnection>> bIn;
  bIn.append(List<WireConnection>{WireConnection{{0, 0}, 0}});
  auto b = makeNode(2, {1, 0}, s, {false}, bIn, {});

  SectorWirePublish prev;
  auto r = runPhase({a, b}, prev, allInBatchEvaluable());
  ASSERT_EQ(r.changes.size(), 1u);
  EXPECT_EQ(r.changes[0].entityId, 2);
  EXPECT_TRUE(r.changes[0].level);
  EXPECT_FALSE(r.changes[0].stale);
  EXPECT_EQ(r.changes[0].nodeIndex, 0);
}

TEST(SectorWirePhase, F2NoReentrySameRun) {
  // First run sees false. Second run with updated outputs sees true.
  SectorIndex s{0, 0};
  auto a = makeNode(1, {0, 0}, s, {}, {}, {false});
  List<List<WireConnection>> bIn;
  bIn.append(List<WireConnection>{WireConnection{{0, 0}, 0}});
  auto b = makeNode(2, {1, 0}, s, {false}, bIn, {});

  SectorWirePublish prev;
  auto r1 = runPhase({a, b}, prev, allInBatchEvaluable());
  EXPECT_EQ(r1.changes.size(), 0u);

  a.currentOutputs = {true};
  auto r2 = runPhase({a, b}, r1.publish, allInBatchEvaluable());
  ASSERT_EQ(r2.changes.size(), 1u);
  EXPECT_TRUE(r2.changes[0].level);
}

TEST(SectorWirePhase, F3TwoSectorsSameBatch) {
  auto a = makeNode(1, {0, 0}, {0, 0}, {}, {}, {true});
  List<List<WireConnection>> bIn;
  bIn.append(List<WireConnection>{WireConnection{{0, 0}, 0}});
  // tile in sector (1,0): WorldSectorSize=32
  auto b = makeNode(2, {32, 0}, {1, 0}, {false}, bIn, {});

  SectorWirePublish prev;
  auto r = runPhase({a, b}, prev, allInBatchEvaluable());
  ASSERT_EQ(r.changes.size(), 1u);
  EXPECT_TRUE(r.changes[0].level);
  EXPECT_FALSE(r.changes[0].stale);
}

TEST(SectorWirePhase, F4AbsentSectorKeepsPrevious) {
  uint32_t loadCalls = 0;
  auto border = [&](SectorIndex) {
    ++loadCalls;
    return true;
  };

  // Only B in the batch; A is outside → connection to A's tile is absent sector.
  List<List<WireConnection>> bIn;
  bIn.append(List<WireConnection>{WireConnection{{0, 0}, 0}});
  auto b = makeNode(2, {32, 0}, {1, 0}, {true}, bIn, {});

  SectorWirePublish prev;
  auto r = runPhase({b}, prev, border);
  EXPECT_EQ(loadCalls, 0u); // never loadSector; border not consulted for absent-batch
  EXPECT_EQ(r.changes.size(), 0u); // previous true, level stays true, changed false
  // Re-run with previous false to see stale path produce false without change... 
  // Accept: stale hold of previous true, no change.
}

TEST(SectorWirePhase, ResidualOutputSnapshotUnsticksConsumer) {
  // Consumer only: remote tile is outside the batch, so the input stays at
  // the previous level. A WT residual snapshot (outputs only) publishes that
  // tile and the consumer follows it. The residual itself gets no InputChange.
  SectorIndex s{0, 0};
  List<List<WireConnection>> bIn;
  bIn.append(List<WireConnection>{WireConnection{{0, 0}, 0}});
  auto consumer = makeNode(2, {1, 0}, s, {false}, bIn, {});

  SectorWirePublish prev;
  auto stuck = runPhase({consumer}, prev, allInBatchEvaluable());
  EXPECT_EQ(stuck.changes.size(), 0u);

  auto residual = makeNode(9, {0, 0}, s, {true}, bIn, {true});
  List<PhaseInput> nodes = {consumer};
  mergeResidualOutputSnapshots(nodes, {residual});
  auto live = runPhase(std::move(nodes), prev, allInBatchEvaluable());
  ASSERT_EQ(live.changes.size(), 1u);
  EXPECT_EQ(live.changes[0].entityId, 2);
  EXPECT_TRUE(live.changes[0].level);
  EXPECT_FALSE(live.changes[0].stale);
}

TEST(SectorWirePhase, ResidualSnapshotIgnoresRegionIdentity) {
  // Sector-owned producers stay out. An unknown region stays out.
  // A known region snapshots whether or not it matches the consumer 2×2.
  EXPECT_FALSE(includeResidualOutputSnapshot(true, true));
  EXPECT_FALSE(includeResidualOutputSnapshot(true, false));
  EXPECT_FALSE(includeResidualOutputSnapshot(false, false));
  EXPECT_TRUE(includeResidualOutputSnapshot(false, true));
}

TEST(SectorWirePhase, CrossRegionResidualSectorUnsticksConsumer) {
  // Tile x=64 is sector (2,0). With SectorsPerRegion = 2 that is the next
  // region over from sector (0,0). The snapshot still feeds the consumer.
  Vec2I residualTile{64, 0};
  SectorIndex residualSector = sectorIndexForTile(residualTile);
  EXPECT_EQ(residualSector.sx, 2);
  EXPECT_EQ(residualSector.sy, 0);

  List<List<WireConnection>> bIn;
  bIn.append(List<WireConnection>{WireConnection{residualTile, 0}});
  auto consumer = makeNode(2, {1, 0}, SectorIndex{0, 0}, {false}, bIn, {});
  auto residual = makeNode(9, residualTile, residualSector, {}, {}, {true});

  List<PhaseInput> nodes = {consumer};
  mergeResidualOutputSnapshots(nodes, {residual});
  SectorWirePublish prev;
  auto live = runPhase(std::move(nodes), prev, allInBatchEvaluable());
  ASSERT_EQ(live.changes.size(), 1u);
  EXPECT_EQ(live.changes[0].entityId, 2);
  EXPECT_TRUE(live.changes[0].level);
  EXPECT_FALSE(live.changes[0].stale);

  bool residualChanged = false;
  for (auto const& ch : live.changes) {
    if (ch.entityId == 9)
      residualChanged = true;
  }
  EXPECT_FALSE(residualChanged);
}

TEST(SectorWirePhase, F5AbsentNoPrevious) {
  List<List<WireConnection>> bIn;
  bIn.append(List<WireConnection>{WireConnection{{0, 0}, 0}});
  auto b = makeNode(2, {32, 0}, {1, 0}, {}, bIn, {}); // previous implicit false

  SectorWirePublish prev;
  auto r = runPhase({b}, prev, allInBatchEvaluable());
  EXPECT_EQ(r.changes.size(), 0u); // level false, previous false
}

TEST(SectorWirePhase, F6Or) {
  SectorIndex s{0, 0};
  auto aTrue = makeNode(1, {0, 0}, s, {}, {}, {true});
  auto aFalse = makeNode(2, {2, 0}, s, {}, {}, {false});
  List<List<WireConnection>> bIn;
  bIn.append(List<WireConnection>{WireConnection{{0, 0}, 0}, WireConnection{{2, 0}, 0}});
  auto b = makeNode(3, {4, 0}, s, {false}, bIn, {});

  SectorWirePublish prev;
  auto r = runPhase({aTrue, aFalse, b}, prev, allInBatchEvaluable());
  ASSERT_EQ(r.changes.size(), 1u);
  EXPECT_TRUE(r.changes[0].level);
  EXPECT_FALSE(r.changes[0].stale);
}

TEST(SectorWirePhase, F7MixedLiveAndStale) {
  SectorIndex s{0, 0};
  auto a = makeNode(1, {0, 0}, s, {}, {}, {true});
  List<List<WireConnection>> bIn;
  // live tip + absent tip
  bIn.append(List<WireConnection>{WireConnection{{0, 0}, 0}, WireConnection{{64, 0}, 0}});
  auto b = makeNode(2, {1, 0}, s, {false}, bIn, {});

  SectorWirePublish prev;
  auto r = runPhase({a, b}, prev, allInBatchEvaluable());
  ASSERT_EQ(r.changes.size(), 1u);
  EXPECT_TRUE(r.changes[0].level);
  EXPECT_TRUE(r.changes[0].stale);
}

TEST(SectorWirePhase, F8StableOrder) {
  SectorIndex s{0, 0};
  // Three sinks that all flip from false→true via A
  auto a = makeNode(1, {0, 0}, s, {}, {}, {true});
  List<List<WireConnection>> in;
  in.append(List<WireConnection>{WireConnection{{0, 0}, 0}});
  auto b = makeNode(10, {5, 0}, s, {false}, in, {});
  auto c = makeNode(11, {3, 0}, s, {false}, in, {});
  auto d = makeNode(12, {4, 0}, s, {false}, in, {});

  SectorWirePublish prev;
  auto r1 = runPhase({d, a, c, b}, prev, allInBatchEvaluable());
  auto r2 = runPhase({b, d, a, c}, prev, allInBatchEvaluable());
  ASSERT_EQ(r1.changes.size(), 3u);
  ASSERT_EQ(r2.changes.size(), 3u);
  for (size_t i = 0; i < 3; ++i) {
    EXPECT_EQ(r1.changes[i].entityId, r2.changes[i].entityId);
    EXPECT_EQ(r1.changes[i].tile, r2.changes[i].tile);
    EXPECT_EQ(r1.changes[i].nodeIndex, r2.changes[i].nodeIndex);
  }
  // Order by tile then id: (3,0)#11, (4,0)#12, (5,0)#10
  EXPECT_EQ(r1.changes[0].entityId, 11);
  EXPECT_EQ(r1.changes[1].entityId, 12);
  EXPECT_EQ(r1.changes[2].entityId, 10);
}

TEST(SectorWirePhase, F9DuplicateTile) {
  SectorIndex s{0, 0};
  auto low = makeNode(1, {0, 0}, s, {}, {}, {true});
  auto high = makeNode(99, {0, 0}, s, {}, {}, {false});
  List<List<WireConnection>> bIn;
  bIn.append(List<WireConnection>{WireConnection{{0, 0}, 0}});
  auto b = makeNode(2, {1, 0}, s, {false}, bIn, {});

  SectorWirePublish prev;
  auto r = runPhase({high, low, b}, prev, allInBatchEvaluable());
  EXPECT_EQ(r.duplicateTile, 1u);
  ASSERT_EQ(r.changes.size(), 1u);
  EXPECT_TRUE(r.changes[0].level); // lower entityId wins → true
}

TEST(SectorWirePhase, MonolithicOracleSameLoadedSet) {
  // Local oracle: copy outputs then OR, same as WireProcessor over an already-loaded set.
  SectorIndex s{0, 0};
  auto a = makeNode(1, {0, 0}, s, {}, {}, {true});
  auto c = makeNode(3, {2, 0}, s, {}, {}, {false});
  List<List<WireConnection>> bIn;
  bIn.append(List<WireConnection>{WireConnection{{0, 0}, 0}, WireConnection{{2, 0}, 0}});
  auto b = makeNode(2, {1, 0}, s, {false}, bIn, {});

  HashMap<Vec2I, List<bool>> copied;
  for (auto const& n : List<PhaseInput>{a, c, b})
    copied[n.tile] = n.currentOutputs;

  auto oracleOr = [&](List<WireConnection> const& conns) {
    bool acc = false;
    for (auto const& conn : conns) {
      if (auto* pins = copied.ptr(conn.entityLocation)) {
        if (conn.nodeIndex < pins->size())
          acc = acc || (*pins)[conn.nodeIndex];
      }
    }
    return acc;
  };

  bool oracleLevel = oracleOr(b.inputsByNode[0]);
  SectorWirePublish prev;
  auto r = runPhase({a, c, b}, prev, allInBatchEvaluable());
  ASSERT_EQ(r.changes.size(), 1u);
  EXPECT_EQ(r.changes[0].level, oracleLevel);
}
