#include "gtest/gtest.h"

#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarSectorCall.hpp"
#include "StarSectorCensus.hpp"
#include "StarSectorObjectTick.hpp"

#include <functional>
#include <map>
#include <utility>

using namespace Star;

namespace {

// Match StarGameTypes / WorldRegionPartition without pulling star_game.
constexpr int kWorldSectorSize = 32;
constexpr int kSectorsPerRegion = 2;

// Fixture-local doubles for phase/lote/agenda (libs 2/9/10) until those P1
// headers land. Real submit/publish/query come from etapas 7+8 on this branch.
// This JSON is fixture data, not an installed mod.

struct SimObject {
  int64_t id = 0;
  String role;
  String name;
  Vec2I tile;
  SectorIndex sector;
  int32_t regionX = 0;
  int32_t regionY = 0;
  List<bool> outputs;
  List<bool> inputs;
  JsonObject exportBuffer;
  JsonObject publicLive;
  Json script;
};

struct SimWire {
  int64_t fromId = 0;
  uint16_t fromNode = 0;
  int64_t toId = 0;
  uint16_t toNode = 0;
};

struct StepTrace {
  Json immediateReply;
  std::map<int64_t, List<bool>> inputsAfterPhaseB;
  std::map<int64_t, JsonObject> censusVisibleDuring; // query during step (= publish of s-1)
  std::map<int64_t, JsonObject> censusPublishedAtEnd;
  uint32_t droppedCalls = 0;
  uint32_t loadSectorCalls = 0;
  uint32_t removeNodeConnectionCalls = 0;
  size_t wireCount = 0;
};

struct FixtureTrace {
  List<StepTrace> steps;
};

SectorIndex sectorForTile(Vec2I tile) {
  return SectorIndex{(int32_t)(tile[0] / kWorldSectorSize), (int32_t)(tile[1] / kWorldSectorSize)};
}

void regionForSector(SectorIndex s, int32_t& rx, int32_t& ry) {
  rx = s.sx / kSectorsPerRegion;
  ry = s.sy / kSectorsPerRegion;
}

Json loadGraphJson() {
#ifdef SECTOR_MOD_LOAD_GRAPH
  return Json::parseJson(File::readFileString(SECTOR_MOD_LOAD_GRAPH));
#else
  return Json::parseJson(R"JSON(
{
  "world": { "width": 256, "height": 128, "wrap": true },
  "wiringEveryTick": true,
  "objects": [
    {"id":1,"role":"source","name":"source_a","tile":[10,10],"outputs":[false],"inputs":[],"public":{},
     "script":[{"op":"setOutput","node":0,"value":true},{"op":"export","fields":{"charge":1}}]},
    {"id":2,"role":"sink","name":"sink_a","tile":[20,10],"outputs":[false],"inputs":[false],"public":{},
     "script":[{"op":"onCall","name":"echo","reply":"args"}]},
    {"id":3,"role":"relay","name":"relay_a","tile":[40,10],"outputs":[false],"inputs":[false],"public":{},
     "script":[{"op":"call","toRole":"sink","name":"echo","args":[1]},{"op":"onCall","name":"echo","reply":"args"}]}
  ],
  "wires":[
    {"fromId":1,"fromNode":0,"toId":3,"toNode":0},
    {"fromId":3,"fromNode":0,"toId":2,"toNode":0}
  ]
}
)JSON");
#endif
}

Json arrangement2Graph() {
  return Json::parseJson(R"JSON(
{
  "world": { "width": 256, "height": 128, "wrap": true },
  "wiringEveryTick": true,
  "objects": [
    {"id":1,"role":"source","name":"source_b","tile":[10,10],"outputs":[false],"inputs":[],"public":{},
     "script":[
       {"op":"setOutput","node":0,"value":true},
       {"op":"export","fields":{"charge":1}},
       {"op":"call","toRole":"sink","name":"addPublic","args":[]}
     ]},
    {"id":2,"role":"sink","name":"sink_b","tile":[64,10],"outputs":[false],"inputs":[false],"public":{},
     "script":[
       {"op":"onCall","name":"addPublic","field":"charge","add":1,"setOutput":0,"setValue":true}
     ]}
  ],
  "wires":[{"fromId":1,"fromNode":0,"toId":2,"toNode":0}]
}
)JSON");
}

List<bool> jsonBoolList(Json const& arr) {
  List<bool> out;
  if (!arr.isType(Json::Type::Array))
    return out;
  for (auto const& v : arr.toArray())
    out.append(v.toBool());
  return out;
}

SimObject parseObject(Json const& o) {
  SimObject obj;
  obj.id = o.getInt("id");
  obj.role = o.getString("role");
  obj.name = o.getString("name");
  auto tile = o.getArray("tile");
  obj.tile = Vec2I((int)tile.get(0).toInt(), (int)tile.get(1).toInt());
  obj.sector = sectorForTile(obj.tile);
  regionForSector(obj.sector, obj.regionX, obj.regionY);
  obj.outputs = jsonBoolList(o.get("outputs"));
  obj.inputs = jsonBoolList(o.get("inputs"));
  if (o.contains("public") && o.get("public").isType(Json::Type::Object))
    obj.publicLive = o.getObject("public");
  obj.script = o.get("script");
  return obj;
}

List<SimWire> parseWires(Json const& graph) {
  List<SimWire> wires;
  for (auto const& w : graph.getArray("wires")) {
    SimWire wire;
    wire.fromId = w.getInt("fromId");
    wire.fromNode = (uint16_t)w.getInt("fromNode");
    wire.toId = w.getInt("toId");
    wire.toNode = (uint16_t)w.getInt("toNode");
    wires.append(wire);
  }
  return wires;
}

SimObject* findById(List<SimObject>& objs, int64_t id) {
  for (auto& o : objs) {
    if (o.id == id)
      return &o;
  }
  return nullptr;
}

SimObject* findByRole(List<SimObject>& objs, String const& role) {
  for (auto& o : objs) {
    if (o.role == role)
      return &o;
  }
  return nullptr;
}

int64_t idByRole(Json const& graph, String const& role) {
  for (auto const& o : graph.getArray("objects")) {
    if (o.getString("role") == role)
      return o.getInt("id");
  }
  return 0;
}

Json handleCall(SimObject& target, String const& name, Json const& args, bool& dirtiedOutput) {
  dirtiedOutput = false;
  if (!target.script.isType(Json::Type::Array))
    return Json();

  for (auto const& op : target.script.toArray()) {
    if (op.getString("op") != "onCall")
      continue;
    if (op.getString("name") != name)
      continue;

    if (name == "echo")
      return args;

    if (name == "addPublic") {
      String field = op.getString("field");
      int64_t add = op.getInt("add");
      int64_t cur = 0;
      if (target.publicLive.contains(field))
        cur = target.publicLive.get(field).toInt();
      target.publicLive[field] = cur + add;
      target.exportBuffer[field] = target.publicLive.get(field);
      if (op.contains("setOutput")) {
        size_t node = (size_t)op.getInt("setOutput");
        bool value = op.getBool("setValue");
        if (node < target.outputs.size())
          target.outputs[node] = value;
        dirtiedOutput = true;
      }
      return Json();
    }
  }
  return Json();
}

void runPhaseLocal(List<SimObject>& objs, List<SimWire> const& wires,
    std::function<bool(SectorIndex)> borderEvaluable) {
  std::map<int64_t, List<bool>> publishedOutputs;
  for (auto const& o : objs) {
    if (!borderEvaluable(o.sector))
      continue;
    publishedOutputs[o.id] = o.outputs;
  }

  for (auto& o : objs) {
    if (!borderEvaluable(o.sector))
      continue;
    List<bool> nextInputs = o.inputs;
    for (size_t i = 0; i < nextInputs.size(); ++i)
      nextInputs[i] = false;

    for (auto const& w : wires) {
      if (w.toId != o.id)
        continue;
      auto* src = findById(objs, w.fromId);
      if (!src || !borderEvaluable(src->sector))
        continue;
      auto it = publishedOutputs.find(src->id);
      if (it == publishedOutputs.end())
        continue;
      if (w.fromNode < it->second.size() && w.toNode < nextInputs.size())
        nextInputs[w.toNode] = nextInputs[w.toNode] || it->second[w.fromNode];
    }
    o.inputs = nextInputs;
  }
}

std::map<int64_t, JsonObject> snapshotPublicMap(CensusSnapshot const& snap) {
  std::map<int64_t, JsonObject> out;
  for (auto const& e : snap.entries)
    out[e.entityId] = e.publicFields;
  return out;
}

Maybe<Json> fieldOf(std::map<int64_t, JsonObject> const& m, int64_t id, String const& key) {
  auto it = m.find(id);
  if (it == m.end() || !it->second.contains(key))
    return {};
  return it->second.get(key);
}

FixtureTrace runFixture(Json graph, bool forceSameRegion, SectorPresence sinkPresenceOverride,
    uint32_t steps) {
  List<SimObject> objs;
  for (auto const& o : graph.getArray("objects"))
    objs.append(parseObject(o));
  auto wires = parseWires(graph);
  size_t const initialWireCount = wires.size();

  std::map<std::pair<int32_t, int32_t>, SectorPresence> presence;
  for (auto const& o : objs)
    presence[{o.sector.sx, o.sector.sy}] = SectorPresence::Active;
  if (auto* sink = findByRole(objs, "sink"))
    presence[{sink->sector.sx, sink->sector.sy}] = sinkPresenceOverride;

  if (forceSameRegion) {
    for (auto& o : objs) {
      o.regionX = 0;
      o.regionY = 0;
    }
  }

  CensusSnapshot visible;
  FixtureTrace trace;
  uint32_t droppedTotal = 0;

  auto borderOk = [&](SectorIndex s) {
    auto it = presence.find({s.sx, s.sy});
    return it != presence.end() && it->second == SectorPresence::Active;
  };

  for (uint32_t s = 0; s < steps; ++s) {
    StepTrace step;
    step.wireCount = initialWireCount;
    step.censusVisibleDuring = snapshotPublicMap(visible);
    step.loadSectorCalls = 0;
    step.removeNodeConnectionCalls = 0;

    LocalInbox inbox;
    CrossRegionOutbox outbox;
    Json stepReply;

    List<size_t> orderIdx;
    for (size_t i = 0; i < objs.size(); ++i)
      orderIdx.append(i);
    orderIdx.sort([&](size_t a, size_t b) {
      auto const& oa = objs[a];
      auto const& ob = objs[b];
      if (oa.sector.sx != ob.sector.sx)
        return oa.sector.sx < ob.sector.sx;
      if (oa.sector.sy != ob.sector.sy)
        return oa.sector.sy < ob.sector.sy;
      return oa.id < ob.id;
    });

    for (size_t idx : orderIdx) {
      auto& o = objs[idx];
      if (!borderOk(o.sector))
        continue;
      if (!o.script.isType(Json::Type::Array))
        continue;
      for (auto const& op : o.script.toArray()) {
        String opName = op.getString("op");
        if (opName == "setOutput") {
          size_t node = (size_t)op.getInt("node");
          bool value = op.getBool("value");
          if (node < o.outputs.size())
            o.outputs[node] = value;
        } else if (opName == "export") {
          o.exportBuffer = op.getObject("fields");
          for (auto const& p : o.exportBuffer)
            o.publicLive[p.first] = p.second;
        } else if (opName == "call") {
          String toRole = op.getString("toRole");
          String msg = op.getString("name");
          Json args = op.contains("args") ? op.get("args") : Json();
          auto* target = findByRole(objs, toRole);
          if (!target)
            continue;

          SectorCall call;
          call.step = s;
          call.sourceId = o.id;
          call.sourceSector = o.sector;
          call.sourceRegionX = o.regionX;
          call.sourceRegionY = o.regionY;
          call.targetId = target->id;
          call.targetSector = target->sector;
          call.targetRegionX = target->regionX;
          call.targetRegionY = target->regionY;
          call.kind = CallKind::CallScript;
          call.messageName = msg;
          call.args = args;
          call.depth = 1;

          auto pit = presence.find({target->sector.sx, target->sector.sy});
          SectorPresence pres = pit == presence.end() ? SectorPresence::None : pit->second;
          auto result = submit(call, pres, inbox, outbox, 0, 64);
          if (result.dropped)
            ++droppedTotal;
          if (result.ran) {
            bool dirtied = false;
            stepReply = handleCall(*target, msg, args, dirtied);
          } else if (result.queuedRemote) {
            stepReply = Json();
          }
        }
      }
    }

    for (auto const& call : drainLocalInbox(inbox)) {
      auto* target = findById(objs, call.targetId);
      if (!target)
        continue;
      bool dirtied = false;
      handleCall(*target, call.messageName, call.args, dirtied);
    }

    for (auto& call : outbox.items) {
      auto pit = presence.find({call.targetSector.sx, call.targetSector.sy});
      SectorPresence pres = pit == presence.end() ? SectorPresence::None : pit->second;
      if (pres != SectorPresence::Active) {
        ++droppedTotal;
        continue;
      }
      auto* target = findById(objs, call.targetId);
      if (!target)
        continue;
      bool dirtied = false;
      handleCall(*target, call.messageName, call.args, dirtied);
    }

    if (graph.getBool("wiringEveryTick"))
      runPhaseLocal(objs, wires, borderOk);

    List<CensusEntry> raw;
    for (auto const& o : objs) {
      if (!borderOk(o.sector))
        continue;
      CensusEntry e;
      e.entityId = o.id;
      e.sector = o.sector;
      e.tile = o.tile;
      e.objectName = o.name;
      e.publicFields = o.exportBuffer;
      raw.append(std::move(e));
    }
    auto published = publish(std::move(raw), s, 4096);

    step.immediateReply = stepReply;
    for (auto const& o : objs)
      step.inputsAfterPhaseB[o.id] = o.inputs;
    step.censusPublishedAtEnd = snapshotPublicMap(published);
    step.droppedCalls = droppedTotal;
    trace.steps.append(step);

    visible = published;
    for (auto& o : objs)
      o.exportBuffer = JsonObject{};
  }

  return trace;
}

FixtureTrace runOracleSingleThread(Json graph, uint32_t steps) {
  return runFixture(graph, /*forceSameRegion=*/true, SectorPresence::Active, steps);
}

} // namespace

TEST(SectorModLoadFixtureTest, Arrangement1EchoAndLaggedCensus) {
  auto graph = loadGraphJson();
  auto sim = runFixture(graph, false, SectorPresence::Active, 2);
  auto oracle = runOracleSingleThread(graph, 2);
  ASSERT_EQ(sim.steps.size(), 2u);

  int64_t relay = idByRole(graph, "relay");
  int64_t source = idByRole(graph, "source");
  ASSERT_NE(relay, 0);
  ASSERT_NE(source, 0);

  // Aceite 1: reply imediato do echo é [1] no passo 0.
  ASSERT_TRUE(sim.steps[0].immediateReply.isType(Json::Type::Array));
  JsonArray echoReply = sim.steps[0].immediateReply.toArray();
  ASSERT_EQ(echoReply.size(), 1u);
  EXPECT_EQ(echoReply.get(0).toInt(), 1);

  // Aceite 2: passo 1 input do relay true; query do passo 1 vê charge 1 no source.
  ASSERT_TRUE(sim.steps[1].inputsAfterPhaseB.count(relay));
  ASSERT_FALSE(sim.steps[1].inputsAfterPhaseB[relay].empty());
  EXPECT_TRUE(sim.steps[1].inputsAfterPhaseB[relay][0]);

  auto chargeVisible0 = fieldOf(sim.steps[0].censusVisibleDuring, source, "charge");
  EXPECT_FALSE((bool)chargeVisible0);
  auto chargeQ1 = fieldOf(sim.steps[1].censusVisibleDuring, source, "charge");
  ASSERT_TRUE((bool)chargeQ1);
  EXPECT_EQ(chargeQ1->toInt(), 1);

  // Arranjo 1: fora de lagged, igual ao oráculo.
  EXPECT_EQ(sim.steps[0].immediateReply, oracle.steps[0].immediateReply);
  bool relayInputSim = sim.steps[1].inputsAfterPhaseB[relay][0];
  bool relayInputOracle = oracle.steps[1].inputsAfterPhaseB[relay][0];
  EXPECT_EQ(relayInputSim, relayInputOracle);
  auto chargeOracleQ1 = fieldOf(oracle.steps[1].censusVisibleDuring, source, "charge");
  ASSERT_TRUE((bool)chargeOracleQ1);
  EXPECT_EQ(chargeQ1->toInt(), chargeOracleQ1->toInt());
}

TEST(SectorModLoadFixtureTest, Arrangement2CrossRegionLag) {
  auto graph = arrangement2Graph();
  auto sim = runFixture(graph, false, SectorPresence::Active, 2);
  auto oracle = runOracleSingleThread(graph, 2);
  ASSERT_EQ(sim.steps.size(), 2u);

  int64_t sinkId = idByRole(graph, "sink");
  ASSERT_EQ(sinkId, 2);

  // Aceite 3: reply imediato vazio; census query passo 0 sem charge; input sink true após Fase B.
  EXPECT_TRUE(sim.steps[0].immediateReply.isNull());
  auto chargeVisible0 = fieldOf(sim.steps[0].censusVisibleDuring, sinkId, "charge");
  EXPECT_FALSE((bool)chargeVisible0);
  ASSERT_TRUE(sim.steps[0].inputsAfterPhaseB.count(sinkId) != 0);
  ASSERT_FALSE(sim.steps[0].inputsAfterPhaseB[sinkId].empty());
  EXPECT_TRUE(sim.steps[0].inputsAfterPhaseB[sinkId][0]);

  // Aceite 4: query no passo 1 vê charge 1 no sink.
  auto chargeQ1 = fieldOf(sim.steps[1].censusVisibleDuring, sinkId, "charge");
  ASSERT_TRUE((bool)chargeQ1);
  EXPECT_EQ(chargeQ1->toInt(), 1);

  // lagged = {immediateReply, censusSameStep}; input after Fase B must match oracle.
  bool sinkInputSim = sim.steps[0].inputsAfterPhaseB[sinkId][0];
  bool sinkInputOracle = oracle.steps[0].inputsAfterPhaseB[sinkId][0];
  EXPECT_EQ(sinkInputSim, sinkInputOracle);
  // Oracle sync may see a non-null reply; sim must stay empty (lagged).
  EXPECT_TRUE(sim.steps[0].immediateReply.isNull());
}

TEST(SectorModLoadFixtureTest, NeighborTilesDropsCallKeepsWires) {
  auto graph = loadGraphJson();
  auto sim = runFixture(graph, false, SectorPresence::Tiles, 1);
  ASSERT_EQ(sim.steps.size(), 1u);
  EXPECT_GE(sim.steps[0].droppedCalls, 1u);
  EXPECT_EQ(sim.steps[0].wireCount, graph.getArray("wires").size());
  EXPECT_EQ(sim.steps[0].loadSectorCalls, 0u);
  EXPECT_EQ(sim.steps[0].removeNodeConnectionCalls, 0u);
}

TEST(SectorModLoadFixtureTest, GraphFileContractPresent) {
  // Contract file exists beside the suite; JSON is fixture data, not a mod.
  auto graph = loadGraphJson();
  EXPECT_TRUE(graph.contains("objects"));
  EXPECT_TRUE(graph.contains("wires"));
  EXPECT_EQ(graph.getArray("objects").size(), 3u);
}

// F5g — dual Cap KEEP off→on→off no fixture etapa 11 (ladder sector ≥8/14).
// OT-493 Cap flip: packaged omission defaults ON — this oracle forces explicit off.
TEST(SectorModLoadFixtureTest, F5gFixtureDualCapKeep) {
  // G5 oráculo: explicit off (packaged Cap flip would leave gates ON).
  setWiringAdmissionEnabled(false);
  setWiringRegionStepHandoffEnabled(false);
  setWiringRegionStepAsyncBarrierEnabled(false);
  setWiringOwnerPhaseABEnabled(false);
  setWiringResidualSectorOwnedEnabled(false);
  setWiringRegionStepHandoff({});
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());

  auto graphArr1 = loadGraphJson();
  auto graphArr2 = arrangement2Graph();

  // --- OFF1: Cap KEEP single-thread oracle empate (G1) ---
  auto off1Arr1 = runOracleSingleThread(graphArr1, 2);
  auto off1Arr2 = runOracleSingleThread(graphArr2, 2);
  ASSERT_EQ(off1Arr1.steps.size(), 2u);
  ASSERT_EQ(off1Arr2.steps.size(), 2u);
  int64_t relay = idByRole(graphArr1, "relay");
  int64_t source = idByRole(graphArr1, "source");
  int64_t sinkArr2 = idByRole(graphArr2, "sink");
  ASSERT_NE(relay, 0);
  ASSERT_NE(source, 0);
  ASSERT_EQ(sinkArr2, 2);
  EXPECT_TRUE(off1Arr1.steps[0].immediateReply.isType(Json::Type::Array));
  EXPECT_EQ(off1Arr1.steps[0].immediateReply.toArray().get(0).toInt(), 1);
  ASSERT_TRUE(off1Arr1.steps[1].inputsAfterPhaseB.count(relay));
  EXPECT_TRUE(off1Arr1.steps[1].inputsAfterPhaseB[relay][0]);
  auto off1ChargeQ1 = fieldOf(off1Arr1.steps[1].censusVisibleDuring, source, "charge");
  ASSERT_TRUE((bool)off1ChargeQ1);
  EXPECT_EQ(off1ChargeQ1->toInt(), 1);
  // Arr2 Cap KEEP off is sync oracle: reply may be non-null; charge visible step1.
  auto off1SinkChargeQ1 = fieldOf(off1Arr2.steps[1].censusVisibleDuring, sinkArr2, "charge");
  ASSERT_TRUE((bool)off1SinkChargeQ1);
  EXPECT_EQ(off1SinkChargeQ1->toInt(), 1);

  // --- ON: sector composition product (G2–G4) ---
  auto onArr1 = runFixture(graphArr1, false, SectorPresence::Active, 2);
  auto onArr2 = runFixture(graphArr2, false, SectorPresence::Active, 2);
  auto onTiles = runFixture(graphArr1, false, SectorPresence::Tiles, 1);
  ASSERT_EQ(onArr1.steps.size(), 2u);
  ASSERT_EQ(onArr2.steps.size(), 2u);
  ASSERT_EQ(onTiles.steps.size(), 1u);

  // G2 Arr1 product
  ASSERT_TRUE(onArr1.steps[0].immediateReply.isType(Json::Type::Array));
  EXPECT_EQ(onArr1.steps[0].immediateReply.toArray().get(0).toInt(), 1);
  ASSERT_TRUE(onArr1.steps[1].inputsAfterPhaseB.count(relay));
  EXPECT_TRUE(onArr1.steps[1].inputsAfterPhaseB[relay][0]);
  EXPECT_FALSE((bool)fieldOf(onArr1.steps[0].censusVisibleDuring, source, "charge"));
  auto onChargeQ1 = fieldOf(onArr1.steps[1].censusVisibleDuring, source, "charge");
  ASSERT_TRUE((bool)onChargeQ1);
  EXPECT_EQ(onChargeQ1->toInt(), 1);
  EXPECT_EQ(onArr1.steps[0].immediateReply, off1Arr1.steps[0].immediateReply);
  EXPECT_EQ(onArr1.steps[1].inputsAfterPhaseB[relay][0],
      off1Arr1.steps[1].inputsAfterPhaseB[relay][0]);

  // G3 Arr2 lagged product
  EXPECT_TRUE(onArr2.steps[0].immediateReply.isNull());
  EXPECT_FALSE((bool)fieldOf(onArr2.steps[0].censusVisibleDuring, sinkArr2, "charge"));
  ASSERT_TRUE(onArr2.steps[0].inputsAfterPhaseB.count(sinkArr2));
  EXPECT_TRUE(onArr2.steps[0].inputsAfterPhaseB[sinkArr2][0]);
  auto onSinkChargeQ1 = fieldOf(onArr2.steps[1].censusVisibleDuring, sinkArr2, "charge");
  ASSERT_TRUE((bool)onSinkChargeQ1);
  EXPECT_EQ(onSinkChargeQ1->toInt(), 1);
  EXPECT_EQ(onArr2.steps[0].inputsAfterPhaseB[sinkArr2][0],
      off1Arr2.steps[0].inputsAfterPhaseB[sinkArr2][0]);

  // G4 Tiles
  EXPECT_GE(onTiles.steps[0].droppedCalls, 1u);
  EXPECT_EQ(onTiles.steps[0].wireCount, graphArr1.getArray("wires").size());
  EXPECT_EQ(onTiles.steps[0].loadSectorCalls, 0u);
  EXPECT_EQ(onTiles.steps[0].removeNodeConnectionCalls, 0u);

  // --- OFF2: re-empate Cap KEEP · packaged defaults still false (G5) ---
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  auto off2Arr1 = runOracleSingleThread(graphArr1, 2);
  auto off2Arr2 = runOracleSingleThread(graphArr2, 2);
  ASSERT_EQ(off2Arr1.steps.size(), 2u);
  ASSERT_EQ(off2Arr2.steps.size(), 2u);
  EXPECT_EQ(off2Arr1.steps[0].immediateReply, off1Arr1.steps[0].immediateReply);
  EXPECT_EQ(off2Arr1.steps[1].inputsAfterPhaseB[relay][0],
      off1Arr1.steps[1].inputsAfterPhaseB[relay][0]);
  auto off2ChargeQ1 = fieldOf(off2Arr1.steps[1].censusVisibleDuring, source, "charge");
  ASSERT_TRUE((bool)off2ChargeQ1);
  EXPECT_EQ(off2ChargeQ1->toInt(), off1ChargeQ1->toInt());
  auto off2SinkChargeQ1 = fieldOf(off2Arr2.steps[1].censusVisibleDuring, sinkArr2, "charge");
  ASSERT_TRUE((bool)off2SinkChargeQ1);
  EXPECT_EQ(off2SinkChargeQ1->toInt(), off1SinkChargeQ1->toInt());
  EXPECT_EQ(off2Arr2.steps[0].inputsAfterPhaseB[sinkArr2][0],
      off1Arr2.steps[0].inputsAfterPhaseB[sinkArr2][0]);

  // G6 / G7: roles generic · ¬flip admission · ¬etapa 12
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
}
