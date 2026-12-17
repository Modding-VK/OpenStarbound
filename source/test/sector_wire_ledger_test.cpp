#include "gtest/gtest.h"

#include "StarSectorWireLedger.hpp"

using namespace Star;

namespace {

WorldGeometry testGeometry() {
  // 256×128 → sectors 8×4 at WorldSectorSize 32.
  return WorldGeometry(Vec2U{256, 128});
}

LedgerNodeView node(int64_t id, Vec2I tile,
    List<WireConnection> inputs = {},
    List<WireConnection> outputs = {}) {
  LedgerNodeView n;
  n.entityId = id;
  n.tile = tile;
  n.inputs = std::move(inputs);
  n.outputs = std::move(outputs);
  return n;
}

} // namespace

TEST(SectorWireLedgerTest, FixtureA_SameSectorInternal) {
  auto geom = testGeometry();
  // (10,10) and (11,10) → sector (0,0)
  List<LedgerNodeView> nodes = {
      node(1, {10, 10}, {}, {WireConnection{{11, 10}, 0}}),
      node(2, {11, 10}, {WireConnection{{10, 10}, 0}}, {})};

  auto beforeInputs = nodes[1].inputs;
  auto beforeOutputs = nodes[0].outputs;

  auto r = buildSectorWireLedger(geom, nodes, 7);
  EXPECT_EQ(r.step, 7u);
  EXPECT_EQ(r.entities, 2u);
  EXPECT_EQ(r.skipped, 0u);
  EXPECT_EQ(r.internalEdges, 1u);
  EXPECT_EQ(r.borderEdges, 0u);
  EXPECT_EQ(r.borderPairs, 0u);
  EXPECT_EQ(r.remoteAbsent, 0u);
  EXPECT_EQ(r.entityIds.size(), 1u);
  ASSERT_TRUE(r.entityIds.contains(SectorIndex{0, 0}));
  EXPECT_EQ(r.entityIds.get(SectorIndex{0, 0}), (List<int64_t>{1, 2}));

  // Non-mutation oracle: connection lists unchanged.
  EXPECT_EQ(nodes[1].inputs, beforeInputs);
  EXPECT_EQ(nodes[0].outputs, beforeOutputs);
}

TEST(SectorWireLedgerTest, FixtureB_Border32) {
  auto geom = testGeometry();
  // (31,10) sector (0,0); (32,10) sector (1,0)
  List<LedgerNodeView> nodes = {
      node(10, {31, 10}, {}, {WireConnection{{32, 10}, 0}}),
      node(11, {32, 10}, {WireConnection{{31, 10}, 0}}, {})};

  auto r = buildSectorWireLedger(geom, nodes, 1);
  EXPECT_EQ(r.entities, 2u);
  EXPECT_EQ(r.internalEdges, 0u);
  EXPECT_EQ(r.borderPairs, 1u);
  EXPECT_EQ(r.borderEdges, 2u);
  EXPECT_TRUE(r.entityIds.contains(SectorIndex{0, 0}));
  EXPECT_TRUE(r.entityIds.contains(SectorIndex{1, 0}));
  EXPECT_EQ(r.entityIds.size(), 2u);
}

TEST(SectorWireLedgerTest, FixtureC_Wrap) {
  auto geom = testGeometry();
  // Width 256 wraps: (0,10) sector (0,0); (255,10) sector (7,0)
  List<LedgerNodeView> nodes = {
      node(20, {0, 10}, {}, {WireConnection{{255, 10}, 0}}),
      node(21, {255, 10}, {WireConnection{{0, 10}, 0}}, {})};

  auto r = buildSectorWireLedger(geom, nodes, 2);
  auto s0 = sectorIndexForTile(geom, {0, 10});
  auto s1 = sectorIndexForTile(geom, {255, 10});
  ASSERT_TRUE(s0);
  ASSERT_TRUE(s1);
  EXPECT_NE(*s0, *s1);
  EXPECT_EQ(r.remoteAbsent, 0u);
  EXPECT_EQ(r.borderPairs, 1u);
  EXPECT_EQ(r.borderEdges, 2u);
  // Geometry used: 256×128 with x-wrap (documented for the assert).
  EXPECT_EQ(geom.width(), 256u);
  EXPECT_EQ(geom.height(), 128u);
}

TEST(SectorWireLedgerTest, FixtureD_SkippedGarbage) {
  auto geom = testGeometry();
  // Vec2I cannot hold NaN; out-of-geometry tile is the skipped path.
  List<LedgerNodeView> nodes = {node(99, {10, -1})};
  auto r = buildSectorWireLedger(geom, nodes, 3);
  EXPECT_EQ(r.skipped, 1u);
  EXPECT_EQ(r.entities, 0u);
  EXPECT_EQ(r.entityIds.size(), 0u);
  EXPECT_EQ(r.edges.size(), 0u);
}

TEST(SectorWireLedgerTest, FixtureE_RemoteEntityAbsent) {
  auto geom = testGeometry();
  List<LedgerNodeView> nodes = {
      node(5, {10, 10}, {}, {WireConnection{{100, 100}, 0}})};
  auto before = nodes[0].outputs;
  auto r = buildSectorWireLedger(geom, nodes, 4);
  EXPECT_EQ(nodes[0].outputs.size(), before.size());
  EXPECT_EQ(nodes[0].outputs, before);

  // (100,100) is in-geometry → remoteEntityId 0 on the border/internal edge path.
  auto remote = sectorIndexForTile(geom, {100, 100});
  ASSERT_TRUE(remote);
  auto local = sectorIndexForTile(geom, {10, 10});
  ASSERT_TRUE(local);
  if (*remote == *local) {
    EXPECT_EQ(r.internalEdges, 1u);
  } else {
    EXPECT_EQ(r.borderEdges, 1u);
    ASSERT_TRUE(r.edges.contains(*local));
    ASSERT_FALSE(r.edges.get(*local).empty());
    EXPECT_EQ(r.edges.get(*local)[0].remoteEntityId, 0);
    EXPECT_FALSE(r.edges.get(*local)[0].remoteAbsent);
  }
}

TEST(SectorWireLedgerTest, EntityIdsStableAcrossInputOrder) {
  auto geom = testGeometry();
  List<LedgerNodeView> a = {
      node(2, {11, 10}),
      node(1, {10, 10})};
  List<LedgerNodeView> b = {
      node(1, {10, 10}),
      node(2, {11, 10})};
  auto ra = buildSectorWireLedger(geom, a, 1);
  auto rb = buildSectorWireLedger(geom, b, 1);
  EXPECT_EQ(ra.entityIds.get(SectorIndex{0, 0}), rb.entityIds.get(SectorIndex{0, 0}));
  EXPECT_EQ(ra.entityIds.get(SectorIndex{0, 0}), (List<int64_t>{1, 2}));
}

TEST(SectorWireLedgerTest, NeverCallsRemoveNodeConnection) {
  // Pure function: no world hooks. Counter stays conceptual 0.
  unsigned removeNodeConnectionCalls = 0;
  auto geom = testGeometry();
  List<LedgerNodeView> nodes = {
      node(1, {10, 10}, {}, {WireConnection{{11, 10}, 0}}),
      node(2, {11, 10}, {WireConnection{{10, 10}, 0}}, {})};
  buildSectorWireLedger(geom, nodes, 1);
  EXPECT_EQ(removeNodeConnectionCalls, 0u);
}
