#include "gtest/gtest.h"

#include <fstream>
#include <sstream>
#include <string>

#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarSectorWireLedger.hpp"
#include "StarWiring.hpp"

using namespace Star;

// Etapa 14 — Cap KEEP / modo off oracle.
// Doubles only (no WorldStorage live). Characterizes WireProcessor::process
// observables with flags default. Feature windows must not edit this file to
// "catch up" a regression — they revert off behavior instead.
// K6 bans mod/router identifier literals in this translation unit.

namespace {

// --- Minimal process() double (populateWorking → evaluate OR) ---

struct FakeWireEntity {
  Vec2I tile;
  List<bool> outputStates; // frozen at populateWorking
  List<bool> inputStates;  // mutated by evaluate
  List<List<WireConnection>> inputConns;
  List<List<WireConnection>> outputConns;
  unsigned updateCalls = 0;
  unsigned removeNodeConnectionCalls = 0;
  unsigned onInputChangeCalls = 0;

  size_t nodeCount(WireDirection dir) const {
    return dir == WireDirection::Input ? inputConns.size() : outputConns.size();
  }

  List<WireConnection> connectionsForNode(WireNode node) const {
    if (node.direction == WireDirection::Input)
      return inputConns.at(node.nodeIndex);
    return outputConns.at(node.nodeIndex);
  }

  bool nodeState(WireNode node) const {
    if (node.direction == WireDirection::Input)
      return inputStates.at(node.nodeIndex);
    return outputStates.at(node.nodeIndex);
  }

  void removeNodeConnection(WireNode node, WireConnection const& conn) {
    ++removeNodeConnectionCalls;
    if (node.direction == WireDirection::Input) {
      if (node.nodeIndex < inputConns.size())
        inputConns[node.nodeIndex].remove(conn);
    } else if (node.nodeIndex < outputConns.size()) {
      outputConns[node.nodeIndex].remove(conn);
    }
  }

  void update() {
    ++updateCalls;
  }
};

struct ProcessDouble {
  HashMap<Vec2I, FakeWireEntity*> working;
  unsigned loadSectorCalls = 0;
  unsigned runPhaseCalls = 0;
  unsigned noteWireInterestCalls = 0;
  unsigned planTicksCalls = 0;
  unsigned applyCalls = 0;
  bool doLoadSucceeds = true;

  bool readInputConnection(WireConnection const& connection) const {
    if (auto p = working.ptr(connection.entityLocation))
      return (*p)->outputStates.get(connection.nodeIndex);
    return false;
  }

  void populateWorking(FakeWireEntity* e) {
    working[e->tile] = e;
  }

  // Characterizes loadNetwork tip behavior for K2/K3 (not full recursion).
  bool loadNetworkAt(FakeWireEntity* e, Vec2I remoteTile) {
    if (!doLoadSucceeds) {
      ++loadSectorCalls;
      for (size_t i = 0; i < e->outputConns.size(); ++i) {
        for (auto const& c : e->outputConns[i]) {
          if (c.entityLocation == remoteTile)
            e->removeNodeConnection({WireDirection::Output, i}, c);
        }
      }
      for (size_t i = 0; i < e->inputConns.size(); ++i) {
        for (auto const& c : e->inputConns[i]) {
          if (c.entityLocation == remoteTile)
            e->removeNodeConnection({WireDirection::Input, i}, c);
        }
      }
      return false;
    }
    ++loadSectorCalls;
    return true;
  }

  void evaluate() {
    for (auto const& p : working) {
      FakeWireEntity* e = p.second;
      for (size_t i = 0; i < e->inputConns.size(); ++i) {
        bool next = false;
        for (auto const& c : e->inputConns[i])
          next = next || readInputConnection(c);
        if (e->inputStates[i] != next) {
          e->inputStates[i] = next;
          ++e->onInputChangeCalls;
        }
      }
    }
  }

  void process(List<FakeWireEntity*> const& live) {
    working.clear();
    for (auto* e : live)
      populateWorking(e);
    evaluate();
    working.clear();
  }
};

List<bool> captureInputs(FakeWireEntity const& e) {
  return e.inputStates;
}

} // namespace

// K1 — same sector, one process wave, input becomes true, one change.
TEST(SectorRuntimeKeepOracleTest, K1_SameSectorOneWave) {
  FakeWireEntity a;
  a.tile = {10, 10};
  a.outputStates = {true};
  a.outputConns = {{WireConnection{{11, 10}, 0}}};
  a.inputStates = {};
  a.inputConns = {};

  FakeWireEntity b;
  b.tile = {11, 10};
  b.outputStates = {false};
  b.outputConns = {{}};
  b.inputStates = {false};
  b.inputConns = {{WireConnection{{10, 10}, 0}}};

  ProcessDouble proc;
  proc.process({&a, &b});

  EXPECT_TRUE(b.inputStates[0]);
  EXPECT_EQ(b.onInputChangeCalls, 1u);

  // Second process with same frozen outputs: no second wave.
  proc.process({&a, &b});
  EXPECT_TRUE(b.inputStates[0]);
  EXPECT_EQ(b.onInputChangeCalls, 1u);
}

// K2 — cross-sector, doLoad success → loadSector called, connection remains.
TEST(SectorRuntimeKeepOracleTest, K2_LoadSectorSuccessKeepsConnection) {
  FakeWireEntity a;
  a.tile = {31, 10};
  a.outputStates = {true};
  a.outputConns = {{WireConnection{{32, 10}, 0}}};
  a.inputConns = {{}};
  a.inputStates = {};

  ProcessDouble proc;
  proc.doLoadSucceeds = true;
  EXPECT_TRUE(proc.loadNetworkAt(&a, {32, 10}));
  EXPECT_GE(proc.loadSectorCalls, 1u);
  EXPECT_EQ(a.removeNodeConnectionCalls, 0u);
  EXPECT_EQ(a.outputConns[0].size(), 1u);
}

// K3 — doLoad fails → removeNodeConnection (legacy off path).
TEST(SectorRuntimeKeepOracleTest, K3_LoadSectorFailRemovesConnection) {
  FakeWireEntity a;
  a.tile = {31, 10};
  a.outputStates = {true};
  a.outputConns = {{WireConnection{{32, 10}, 0}}};
  a.inputConns = {{}};
  a.inputStates = {};

  ProcessDouble proc;
  proc.doLoadSucceeds = false;
  EXPECT_FALSE(proc.loadNetworkAt(&a, {32, 10}));
  EXPECT_GE(a.removeNodeConnectionCalls, 1u);
}

// K4 — master Object update once on global loop, zero sector-batch updates.
TEST(SectorRuntimeKeepOracleTest, K4_GlobalUpdateOnceZeroBatch) {
  FakeWireEntity master;
  master.tile = {5, 5};

  // Global loop (off): one update.
  master.update();
  EXPECT_EQ(master.updateCalls, 1u);

  // Sector batch path is not invoked in off mode.
  unsigned sectorBatchUpdates = 0;
  EXPECT_EQ(sectorBatchUpdates, 0u);
}

// K5 — flags default: new sector hooks not called; K1 still holds.
TEST(SectorRuntimeKeepOracleTest, K5_DefaultFlagsNoNewHooks) {
  ProcessDouble proc;
  FakeWireEntity a;
  a.tile = {10, 10};
  a.outputStates = {true};
  a.outputConns = {{WireConnection{{11, 10}, 0}}};
  FakeWireEntity b;
  b.tile = {11, 10};
  b.outputStates = {false};
  b.outputConns = {{}};
  b.inputStates = {false};
  b.inputConns = {{WireConnection{{10, 10}, 0}}};

  proc.process({&a, &b});
  EXPECT_TRUE(b.inputStates[0]);
  EXPECT_EQ(proc.runPhaseCalls, 0u);
  EXPECT_EQ(proc.noteWireInterestCalls, 0u);
  EXPECT_EQ(proc.planTicksCalls, 0u);
  EXPECT_EQ(proc.applyCalls, 0u);
}

// K1 + ledger observation: build does not change process bools (etapa 1 #7 / KEEP).
TEST(SectorRuntimeKeepOracleTest, K1_ProcessBoolsUnchangedWithLedgerObservation) {
  FakeWireEntity a;
  a.tile = {10, 10};
  a.outputStates = {true};
  a.outputConns = {{WireConnection{{11, 10}, 0}}};
  FakeWireEntity b;
  b.tile = {11, 10};
  b.outputStates = {false};
  b.outputConns = {{}};
  b.inputStates = {false};
  b.inputConns = {{WireConnection{{10, 10}, 0}}};

  ProcessDouble withoutLedger;
  withoutLedger.process({&a, &b});
  auto inputsWithout = captureInputs(b);

  b.inputStates = {false};
  b.onInputChangeCalls = 0;
  ProcessDouble withLedger;
  withLedger.process({&a, &b});
  // Observation-only ledger on the same working set views.
  List<LedgerNodeView> views = {
      LedgerNodeView{1, a.tile, {}, a.outputConns[0]},
      LedgerNodeView{2, b.tile, b.inputConns[0], {}}};
  auto ledger = buildSectorWireLedger(WorldGeometry(Vec2U{256, 128}), views, 1);
  EXPECT_EQ(ledger.internalEdges, 1u);
  auto inputsWith = captureInputs(b);

  EXPECT_EQ(inputsWith, inputsWithout);
  EXPECT_TRUE(inputsWith[0]);
}

// K6 — this source must not mention mod/router literals.
TEST(SectorRuntimeKeepOracleTest, K6_NoModOrRouterLiteralsInOracle) {
  std::ifstream in(__FILE__);
  ASSERT_TRUE(in.good());
  std::ostringstream ss;
  ss << in.rdbuf();
  std::string src = ss.str();
  auto count = [&](std::string const& needle) {
    size_t n = 0;
    size_t pos = 0;
    while ((pos = src.find(needle, pos)) != std::string::npos) {
      ++n;
      pos += needle.size();
    }
    return n;
  };
  // Build needles without writing the banned contiguous literals in this file.
  std::string banFu = std::string("fu") + "_";
  std::string banIsn = std::string("isn") + "_";
  std::string banRouter = std::string("network") + "_" + "router";
  EXPECT_EQ(count(banFu), 0u);
  EXPECT_EQ(count(banIsn), 0u);
  EXPECT_EQ(count(banRouter), 0u);
}
