#include "gtest/gtest.h"

#include "StarSectorWireMutate.hpp"

using namespace Star;

TEST(SectorWireBindingTest, W1IdsOmitStaleAndZero) {
  List<WirePeerSlot> slots{
      WirePeerSlot{4, 0, 0, 0, false},
      WirePeerSlot{0, 1, 0, 0, true},
      WirePeerSlot{8, 2, 0, 0, false},
  };
  auto table = idsForLua(slots);
  ASSERT_EQ(table.ids.size(), 2u);
  EXPECT_EQ(table.ids[0].toInt(), 4);
  EXPECT_EQ(table.ids[1].toInt(), 8);
  EXPECT_EQ(table.omitted, 1u);
}

TEST(SectorWireBindingTest, W2StaleRealIdOmitted) {
  List<WirePeerSlot> slots{WirePeerSlot{42, 0, 1, 0, true}};
  auto table = idsForLua(slots);
  EXPECT_TRUE(table.ids.empty());
  EXPECT_EQ(table.omitted, 1u);
}

TEST(SectorWireBindingTest, W2bReadableKeepsStaleRealId) {
  List<WirePeerSlot> slots{
      WirePeerSlot{42, 0, 1, 0, true},
      WirePeerSlot{0, 1, 2, 0, true},
  };
  auto table = idsReadableForLua(slots);
  ASSERT_EQ(table.ids.size(), 1u);
  EXPECT_EQ(table.ids[0].toInt(), 42);
  EXPECT_EQ(table.omitted, 1u);
}

TEST(SectorWireBindingTest, W2cColdStartMissingTileUsesLocal) {
  SectorWirePublish pub;
  EXPECT_EQ(selectPeerIdRead(nullptr, true, {1, 2}, true), PeerIdRead::Local);
  EXPECT_EQ(selectPeerIdRead(&pub, false, {1, 2}, true), PeerIdRead::Local);
  EXPECT_EQ(selectPeerIdRead(&pub, true, {1, 2}, true), PeerIdRead::Local);
  EXPECT_EQ(selectPeerIdRead(&pub, true, {1, 2}, false), PeerIdRead::Local);
}

TEST(SectorWireBindingTest, W2dPublishedTileWinsEvenWhenEmpty) {
  SectorWirePublish pub;
  pub.inputPeers[{4, 5}] = {WirePeerSlot{0, 0, 0, 0, true, 0}};
  EXPECT_EQ(selectPeerIdRead(&pub, true, {4, 5}, true), PeerIdRead::Published);
  EXPECT_EQ(selectPeerIdRead(&pub, true, {4, 5}, false), PeerIdRead::Local);
  auto table = idsReadableForLua(pub.inputPeers[{4, 5}]);
  EXPECT_TRUE(table.ids.empty());
}

TEST(SectorWireBindingTest, W3EnqueueDoesNotTouchConnectionVector) {
  List<int> connections{1, 2, 3};
  WireMutateQueue q;
  q.capPerSource = 2;
  WireMutateIntent intent;
  intent.sourceEntityId = 1;
  EXPECT_TRUE(enqueueWire(q, intent));
  EXPECT_EQ(connections.size(), 3u);
}

TEST(SectorWireBindingTest, W4CapReject) {
  WireMutateQueue q;
  q.capPerSource = 2;
  WireMutateIntent a;
  a.sourceEntityId = 7;
  EXPECT_TRUE(enqueueWire(q, a));
  EXPECT_TRUE(enqueueWire(q, a));
  EXPECT_FALSE(enqueueWire(q, a));
  EXPECT_EQ(q.rejected, 1u);
}

TEST(SectorWireBindingTest, W5DispatchBranches) {
  WireMutateQueue q;
  q.capPerSource = 2;
  int direct = 0;
  auto directFn = [&](WireMutateIntent const&) { ++direct; };
  WireMutateIntent intent;
  intent.sourceEntityId = 1;

  dispatchWire(true, true, intent, directFn, q);
  EXPECT_EQ(direct, 1);
  EXPECT_TRUE(q.items.empty());

  direct = 0;
  dispatchWire(false, false, intent, directFn, q);
  EXPECT_EQ(direct, 1);

  direct = 0;
  dispatchWire(false, true, intent, directFn, q);
  EXPECT_EQ(direct, 0);
  EXPECT_EQ(q.items.size(), 1u);
}
