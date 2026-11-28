#include "StarWorldRegionOpsM100.hpp"
#include "StarGameTypes.hpp"

#include "gtest/gtest.h"

#include <cstring>

using namespace Star;

namespace {

WorldRegionPartition partition() {
  return WorldRegionPartition(WorldGeometry(256, 128));
}

ByteArray token(char const* text) {
  return ByteArray(text, strlen(text));
}

List<Vec2U> borderFootprint() {
  return {{1, 0}, {2, 0}};
}

void admitPromoteShadow(WorldRegionRuntimeCoordinator& runtime, Vec2U sector) {
  ASSERT_EQ(runtime.noteInterest(sector, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  auto region = partition().regionForSector(sector);
  ASSERT_TRUE(region);
  ASSERT_EQ(runtime.promoteAuthoritative(*region), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow(*region), WorldRegionLocalShadowStartResult::Started);
}

void prepPair(WorldRegionRuntimeCoordinator& a, WorldRegionRuntimeCoordinator& b) {
  admitPromoteShadow(a, {0, 0});
  admitPromoteShadow(a, {2, 0});
  admitPromoteShadow(b, {0, 0});
  admitPromoteShadow(b, {2, 0});
}

}

TEST(WorldRegionOpsM100Test, T2_NoOsSockets) {
  EXPECT_FALSE(WorldRegionFakePeerTransport::exposesOsSockets());
  EXPECT_FALSE(WorldRegionOpsM100::exposesLiveNetworkApi());
}

TEST(WorldRegionOpsM100Test, R03_100_A_FakePeerCrossOp) {
  WorldRegionRuntimeCoordinator runtimeA(101, partition());
  WorldRegionRuntimeCoordinator runtimeB(102, partition());
  prepPair(runtimeA, runtimeB);
  WorldRegionOpsM100 pack(101, 102, partition(), runtimeA, runtimeB);

  Maybe<WorldRegionCrossIntentId> id;
  EXPECT_EQ(pack.peerA().publishCrossOpToPeer(pack.transport(), 2, 1, {0, 0}, {{1, 0}}, borderFootprint(),
                WorldRegionCrossIntentKind::BorderPublish, token("peer-border"), id),
      WorldRegionOpsM100Result::Ok);
  ASSERT_TRUE(id);
  EXPECT_EQ(pack.peerB().drainTransport(pack.transport()), WorldRegionOpsM100Result::Ok);
  EXPECT_GE(pack.transport().sentCount(), 2u); // announce + ack
  auto intent = pack.peerA().ops().localOps().ops().crossOps().intent(*id);
  ASSERT_TRUE(intent);
  EXPECT_EQ(WorldRegionCrossIntentState::Committed, intent->state);
}

TEST(WorldRegionOpsM100Test, R03_100_B_PeerClocksAndBarrierSync) {
  WorldRegionRuntimeCoordinator runtimeA(101, partition());
  WorldRegionRuntimeCoordinator runtimeB(102, partition());
  prepPair(runtimeA, runtimeB);
  WorldRegionOpsM100 pack(101, 102, partition(), runtimeA, runtimeB);
  EXPECT_EQ(0u, pack.peerA().localClock());
  EXPECT_EQ(pack.peerA().syncBarrier(pack.transport(), 2, 3), WorldRegionOpsM100Result::Ok);
  EXPECT_EQ(pack.peerB().drainTransport(pack.transport()), WorldRegionOpsM100Result::Ok);
  EXPECT_EQ(pack.peerA().drainTransport(pack.transport()), WorldRegionOpsM100Result::Ok);
  EXPECT_EQ(3u, pack.peerA().localClock());
  EXPECT_GE(pack.peerB().localClock(), 3u);
}

TEST(WorldRegionOpsM100Test, R03_100_C_PartitionDropsWithoutPartialHold) {
  WorldRegionRuntimeCoordinator runtimeA(101, partition());
  WorldRegionRuntimeCoordinator runtimeB(102, partition());
  prepPair(runtimeA, runtimeB);
  WorldRegionOpsM100 pack(101, 102, partition(), runtimeA, runtimeB);
  pack.transport().partition();
  Maybe<WorldRegionCrossIntentId> id;
  // Local commit may still succeed; peer send fails under partition.
  auto result = pack.peerA().publishCrossOpToPeer(pack.transport(), 2, 1, {0, 0}, {{1, 0}}, borderFootprint(),
      WorldRegionCrossIntentKind::Generic, {}, id);
  EXPECT_EQ(WorldRegionOpsM100Result::PeerPartitioned, result);
  EXPECT_GE(pack.transport().droppedCount(), 1u);
  EXPECT_EQ(0u, pack.transport().pendingFor(2));
}

TEST(WorldRegionOpsM100Test, R03_100_D_LocalEquivalenceCommitted) {
  WorldRegionRuntimeCoordinator runtimeA(101, partition());
  WorldRegionRuntimeCoordinator runtimeB(102, partition());
  prepPair(runtimeA, runtimeB);
  WorldRegionOpsM100 pack(101, 102, partition(), runtimeA, runtimeB);

  Maybe<WorldRegionCrossIntentId> peerId;
  ASSERT_EQ(pack.peerA().publishCrossOpToPeer(pack.transport(), 2, 1, {0, 0}, {{1, 0}}, borderFootprint(),
                WorldRegionCrossIntentKind::WireBridge, token("eq"), peerId),
      WorldRegionOpsM100Result::Ok);
  auto peerIntent = pack.peerA().ops().localOps().ops().crossOps().intent(*peerId);
  ASSERT_TRUE(peerIntent);
  EXPECT_EQ(WorldRegionCrossIntentState::Committed, peerIntent->state);

  // Local-only M75 path on peer B for step 1 equivalence of terminal state.
  Maybe<WorldRegionCrossIntentId> localId;
  ASSERT_EQ(pack.peerB().ops().runMailboxCrossOp(1, {0, 0}, {{1, 0}}, borderFootprint(),
                WorldRegionCrossIntentKind::WireBridge, token("eq-local"), localId),
      WorldRegionOpsM75Result::Ok);
  auto localIntent = pack.peerB().ops().localOps().ops().crossOps().intent(*localId);
  ASSERT_TRUE(localIntent);
  EXPECT_EQ(peerIntent->state, localIntent->state);
}

TEST(WorldRegionOpsM100Test, R04_100_A_B_C_CrossPeerHandoffIndex) {
  WorldRegionRuntimeCoordinator runtimeA(101, partition());
  WorldRegionRuntimeCoordinator runtimeB(102, partition());
  prepPair(runtimeA, runtimeB);
  WorldRegionOpsM100 pack(101, 102, partition(), runtimeA, runtimeB);

  WorldRegionEntityId player{900, 1};
  WorldRegionEntityId monster{901, 1};
  WorldRegionEntityId vehicle{902, 1};
  WorldRegionEntityId stage{903, 1};
  ASSERT_TRUE(pack.peerA().ops().entities().seed({player, {0, 0}, 1}, WorldRegionShadowEntityType::PlayerLike));
  ASSERT_TRUE(pack.peerA().ops().entities().seed({monster, {0, 0}, 1}, WorldRegionShadowEntityType::MonsterLike));
  ASSERT_TRUE(pack.peerA().ops().entities().seed({vehicle, {0, 0}, 1}, WorldRegionShadowEntityType::VehicleLike));
  ASSERT_TRUE(pack.peerA().ops().entities().seed({stage, {0, 0}, 1}, WorldRegionShadowEntityType::StagehandProjection));

  Maybe<WorldRegionEntityHandoffId> hid;
  EXPECT_EQ(pack.peerA().publishHandoffToPeer(pack.transport(), 2, 1, player, {1, 0},
                WorldRegionShadowEntityType::PlayerLike, hid),
      WorldRegionOpsM100Result::Ok);
  ASSERT_TRUE(hid);
  EXPECT_EQ(pack.peerB().drainTransport(pack.transport()), WorldRegionOpsM100Result::Ok);
  EXPECT_EQ(Vec2U(1, 0), pack.peerA().ops().localOps().ops().handoffs().owner(player)->region);
  auto remote = pack.peerB().remoteOwner(player);
  ASSERT_TRUE(remote);
  EXPECT_EQ(Vec2U(1, 0), remote->region);

  EXPECT_EQ(WorldRegionShadowEntityType::MonsterLike, *pack.peerA().ops().entities().typeOf(monster));
  EXPECT_EQ(WorldRegionShadowEntityType::VehicleLike, *pack.peerA().ops().entities().typeOf(vehicle));
  EXPECT_EQ(WorldRegionShadowEntityType::StagehandProjection, *pack.peerA().ops().entities().typeOf(stage));
  EXPECT_FALSE(pack.peerA().ops().entities().stagehandAiExecuted(stage));
}

TEST(WorldRegionOpsM100Test, R05_100_A_PartitionFailHeal) {
  WorldRegionRuntimeCoordinator runtimeA(101, partition());
  WorldRegionRuntimeCoordinator runtimeB(102, partition());
  prepPair(runtimeA, runtimeB);
  WorldRegionOpsM100 pack(101, 102, partition(), runtimeA, runtimeB);

  ASSERT_EQ(pack.peerB().ops().localOps().ops().noteUnconfirmed(1, {0, 0}, 1),
      WorldRegionAuthoritativeGateResult::Allowed);
  WorldRegionFakePeerEnvelope fail;
  fail.fromPeer = 1;
  fail.toPeer = 2;
  fail.logicalStep = 1;
  fail.sourceRegion = {0, 0};
  fail.isFail = true;
  pack.transport().partition();
  EXPECT_FALSE(pack.transport().send(fail));
  EXPECT_GE(pack.transport().droppedCount(), 1u);
  pack.transport().heal();
  EXPECT_TRUE(pack.transport().send(fail));
  EXPECT_EQ(pack.peerB().drainTransport(pack.transport()), WorldRegionOpsM100Result::Ok);
  EXPECT_EQ(WorldRegionStepHealth::Failed, *pack.peerB().ops().localOps().ops().recovery().stepHealth(1));
}

TEST(WorldRegionOpsM100Test, R05_100_B_C_AdoptionDecision) {
  WorldRegionRuntimeCoordinator runtimeA(101, partition());
  WorldRegionRuntimeCoordinator runtimeB(102, partition());
  WorldRegionOpsM100 pack(101, 102, partition(), runtimeA, runtimeB);
  auto adopt = pack.evaluateAdoption(10, 100);
  EXPECT_EQ(WorldRegionOpsAdoptionVerdict::Adopt, adopt.verdict);
  auto refuse = pack.evaluateAdoption(200, 100);
  EXPECT_EQ(WorldRegionOpsAdoptionVerdict::Refuse, refuse.verdict);
  EXPECT_TRUE(refuse.reason && refuse.reason[0] != '\0');
}
