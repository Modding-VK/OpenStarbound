#include "gtest/gtest.h"

#include "StarSectorWireBorder.hpp"
#include "StarSectorWirePeer.hpp"

using namespace Star;

namespace {

PeerEntityRef ent(int64_t id, int x, int y, int sx, int sy) {
  PeerEntityRef e;
  e.entityId = id;
  e.tile = Vec2I(x, y);
  e.sector = SectorIndex{sx, sy};
  return e;
}

WireConnection conn(int x, int y, size_t nodeIndex) {
  return WireConnection{Vec2I(x, y), nodeIndex};
}

BorderFn borderPresence(SectorPresence presence) {
  return [presence](SectorIndex) {
    SectorPresenceView v;
    v.presence = presence;
    return decide(v, false);
  };
}

}

TEST(SectorWirePeerTest, P1_OrderPreservedNotSortedById) {
  List<PeerEntityRef> nodes;
  nodes.append(ent(30, 10, 0, 0, 0));
  nodes.append(ent(10, 20, 0, 0, 0));
  nodes.append(ent(20, 30, 0, 0, 0));
  auto index = indexEntities(nodes);

  PeerFillInput in;
  in.localTile = Vec2I(0, 0);
  in.localSector = {0, 0};
  List<WireConnection> inputs;
  inputs.append(conn(10, 0, 0));
  inputs.append(conn(20, 0, 1));
  inputs.append(conn(30, 0, 2));
  in.inputsByNode.append(inputs);

  auto out = fill(in, index, borderPresence(SectorPresence::Active));
  ASSERT_EQ(out.inputPeers.size(), 1u);
  ASSERT_EQ(out.inputPeers[0].size(), 3u);
  EXPECT_EQ(out.inputPeers[0][0].entityId, 30);
  EXPECT_EQ(out.inputPeers[0][1].entityId, 10);
  EXPECT_EQ(out.inputPeers[0][2].entityId, 20);
  EXPECT_FALSE(out.inputPeers[0][0].stale);
  EXPECT_FALSE(out.inputPeers[0][1].stale);
  EXPECT_FALSE(out.inputPeers[0][2].stale);
}

TEST(SectorWirePeerTest, P2_MissingTileStaleKeepsSize) {
  PeerIndex index;
  PeerFillInput in;
  in.localTile = Vec2I(0, 0);
  in.localSector = {0, 0};
  List<WireConnection> inputs;
  inputs.append(conn(99, 99, 3));
  inputs.append(conn(98, 98, 4));
  size_t before = inputs.size();
  in.inputsByNode.append(inputs);

  auto out = fill(in, index, borderPresence(SectorPresence::Active));
  ASSERT_EQ(out.inputPeers.size(), 1u);
  EXPECT_EQ(out.inputPeers[0].size(), before);
  EXPECT_EQ(out.inputPeers[0][0].entityId, 0);
  EXPECT_TRUE(out.inputPeers[0][0].stale);
  EXPECT_EQ(out.inputPeers[0][0].nodeIndex, 3);
}

TEST(SectorWirePeerTest, P3_DuplicateKeepsSmallerId) {
  List<PeerEntityRef> nodes;
  nodes.append(ent(9, 5, 5, 0, 0));
  nodes.append(ent(5, 5, 5, 0, 0));
  auto index = indexEntities(nodes);
  EXPECT_EQ(index.duplicateTiles, 1u);
  EXPECT_EQ(index.idAtTile.get(Vec2I(5, 5)), 5);
}

TEST(SectorWirePeerTest, P4_TilesReadableNotEvaluableKeepsIdStale) {
  List<PeerEntityRef> nodes;
  nodes.append(ent(42, 8, 8, 1, 1));
  auto index = indexEntities(nodes);

  PeerFillInput in;
  in.localTile = Vec2I(0, 0);
  in.localSector = {0, 0};
  List<WireConnection> inputs;
  inputs.append(conn(8, 8, 1));
  in.inputsByNode.append(inputs);

  auto out = fill(in, index, borderPresence(SectorPresence::Tiles));
  ASSERT_EQ(out.inputPeers[0].size(), 1u);
  EXPECT_EQ(out.inputPeers[0][0].entityId, 42);
  EXPECT_TRUE(out.inputPeers[0][0].stale);
  EXPECT_EQ(out.inputPeers[0][0].sectorX, 1);
  EXPECT_EQ(out.inputPeers[0][0].sectorY, 1);
}

TEST(SectorWirePeerTest, P5_NoneBorderIdZeroStale) {
  List<PeerEntityRef> nodes;
  nodes.append(ent(7, 3, 3, 0, 0));
  auto index = indexEntities(nodes);

  PeerFillInput in;
  in.localTile = Vec2I(0, 0);
  in.localSector = {0, 0};
  List<WireConnection> inputs;
  inputs.append(conn(3, 3, 0));
  in.inputsByNode.append(inputs);

  auto out = fill(in, index, borderPresence(SectorPresence::None));
  ASSERT_EQ(out.inputPeers[0].size(), 1u);
  EXPECT_EQ(out.inputPeers[0][0].entityId, 0);
  EXPECT_TRUE(out.inputPeers[0][0].stale);
}

TEST(SectorWirePeerTest, P7_LoadedRemoteOutsideBatchStaysReadable) {
  EXPECT_EQ(peerPresenceForDiscovery(true, false), SectorPresence::Active);
  EXPECT_EQ(peerPresenceForDiscovery(false, true), SectorPresence::EntitiesIncomplete);
  EXPECT_EQ(peerPresenceForDiscovery(false, false), SectorPresence::None);

  List<PeerEntityRef> nodes;
  nodes.append(ent(42, 40, 0, 1, 0));
  auto index = indexEntities(nodes);

  PeerFillInput in;
  in.localTile = Vec2I(0, 0);
  in.localSector = {0, 0};
  List<WireConnection> inputs;
  inputs.append(conn(40, 0, 1));
  in.inputsByNode.append(inputs);

  auto out = fill(in, index, borderPresence(peerPresenceForDiscovery(false, true)));
  ASSERT_EQ(out.inputPeers[0].size(), 1u);
  EXPECT_EQ(out.inputPeers[0][0].entityId, 42);
  EXPECT_TRUE(out.inputPeers[0][0].stale);
  EXPECT_EQ(out.inputPeers[0][0].nodeIndex, 1);
}

TEST(SectorWirePeerTest, P6_FillTwiceNoNodeState) {
  List<PeerEntityRef> nodes;
  nodes.append(ent(1, 1, 1, 0, 0));
  auto index = indexEntities(nodes);
  PeerFillInput in;
  in.localTile = Vec2I(0, 0);
  in.localSector = {0, 0};
  List<WireConnection> inputs;
  inputs.append(conn(1, 1, 0));
  in.inputsByNode.append(inputs);

  auto a = fill(in, index, borderPresence(SectorPresence::Active));
  auto b = fill(in, index, borderPresence(SectorPresence::Active));
  ASSERT_EQ(a.inputPeers[0].size(), b.inputPeers[0].size());
  EXPECT_EQ(a.inputPeers[0][0].entityId, b.inputPeers[0][0].entityId);
  // fill receives no object / nodeState pointer by construction.
}
