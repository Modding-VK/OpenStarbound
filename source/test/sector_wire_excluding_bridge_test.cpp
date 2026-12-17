#include "gtest/gtest.h"

#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarSet.hpp"
#include "StarWiring.hpp"

using namespace Star;

// Characterizes processExcluding same-thread bridge (OT-528):
// residual seed + excluded live producer → photograph outputs, keep edge,
// evaluate residual only. Doubles only (¬WorldStorage).

namespace {

struct FakeWire {
  int64_t id = 0;
  Vec2I tile;
  List<bool> outputStates;
  List<bool> inputStates;
  List<List<WireConnection>> inputConns;
  List<List<WireConnection>> outputConns;
  unsigned evaluateCalls = 0;
  unsigned removeNodeConnectionCalls = 0;
};

struct ExcludingBridgeDouble {
  HashMap<Vec2I, FakeWire*> working;
  HashMap<Vec2I, FakeWire*> liveAtTile;
  HashSet<int64_t> excludeIds;

  bool readInputConnection(WireConnection const& c) const {
    if (auto p = working.ptr(c.entityLocation))
      return (*p)->outputStates.get(c.nodeIndex);
    return false;
  }

  void populateWorking(FakeWire* e) {
    working[e->tile] = e;
  }

  void photographExcludedPeers() {
    List<Vec2I> seed = working.keys();
    for (auto const& tile : seed) {
      FakeWire* we = working.get(tile);
      for (auto const& row : we->inputConns) {
        for (auto const& c : row) {
          if (working.contains(c.entityLocation))
            continue;
          if (auto* remote = liveAtTile.ptr(c.entityLocation)) {
            if (excludeIds.contains((*remote)->id))
              populateWorking(*remote);
          }
        }
      }
    }
  }

  void evaluateSkippingExcluded() {
    for (auto const& p : working) {
      FakeWire* e = p.second;
      if (excludeIds.contains(e->id))
        continue;
      ++e->evaluateCalls;
      for (size_t i = 0; i < e->inputConns.size(); ++i) {
        bool next = false;
        for (auto const& c : e->inputConns[i])
          next = next || readInputConnection(c);
        e->inputStates[i] = next;
      }
    }
  }

  // Legacy hole: loadNetwork fails when excluded peer missing from working → remove.
  void legacyDropMissingRemote(FakeWire* residual) {
    for (size_t i = 0; i < residual->inputConns.size(); ++i) {
      for (auto const& c : residual->inputConns[i]) {
        if (!working.contains(c.entityLocation)) {
          ++residual->removeNodeConnectionCalls;
          residual->inputConns[i].remove(c);
        }
      }
    }
  }
};

} // namespace

TEST(SectorWireExcludingBridgeTest, WithoutBridgeExcludedPeerReadsFalseAndDropsEdge) {
  FakeWire producer;
  producer.id = 1;
  producer.tile = {10, 10};
  producer.outputStates = {true};
  producer.outputConns = {{}};

  FakeWire residual;
  residual.id = 2;
  residual.tile = {11, 10};
  residual.outputStates = {false};
  residual.inputStates = {false};
  residual.inputConns = {{WireConnection{{10, 10}, 0}}};
  residual.outputConns = {{}};

  ExcludingBridgeDouble proc;
  proc.excludeIds.add(1);
  proc.liveAtTile[producer.tile] = &producer;
  proc.liveAtTile[residual.tile] = &residual;
  proc.populateWorking(&residual); // seed skips excluded

  EXPECT_FALSE(proc.readInputConnection(WireConnection{{10, 10}, 0}));
  proc.legacyDropMissingRemote(&residual);
  EXPECT_GE(residual.removeNodeConnectionCalls, 1u);
  EXPECT_TRUE(residual.inputConns[0].empty());
}

TEST(SectorWireExcludingBridgeTest, WithBridgeExcludedPeerKeepsLevelAndSkipsEvaluate) {
  FakeWire producer;
  producer.id = 1;
  producer.tile = {10, 10};
  producer.outputStates = {true};
  producer.outputConns = {{}};

  FakeWire residual;
  residual.id = 2;
  residual.tile = {11, 10};
  residual.outputStates = {false};
  residual.inputStates = {false};
  residual.inputConns = {{WireConnection{{10, 10}, 0}}};
  residual.outputConns = {{}};

  ExcludingBridgeDouble proc;
  proc.excludeIds.add(1);
  proc.liveAtTile[producer.tile] = &producer;
  proc.liveAtTile[residual.tile] = &residual;
  proc.populateWorking(&residual);
  proc.photographExcludedPeers();
  proc.evaluateSkippingExcluded();

  EXPECT_TRUE(residual.inputStates[0]);
  EXPECT_EQ(residual.evaluateCalls, 1u);
  EXPECT_EQ(producer.evaluateCalls, 0u);
  EXPECT_EQ(residual.removeNodeConnectionCalls, 0u);
  EXPECT_EQ(residual.inputConns[0].size(), 1u);
}
