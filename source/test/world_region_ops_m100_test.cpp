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

TEST(WorldRegionOpsM100Test, M25_C1_C2_PersistedConfigPeerSyncRoundTrip) {
  WorldGeometry geom(256, 128);
  WorldRegionRuntimeCoordinator runtimeA(201, WorldRegionPartition(geom));
  WorldRegionRuntimeCoordinator runtimeB(202, WorldRegionPartition(geom));
  prepPair(runtimeA, runtimeB);
  ASSERT_EQ(runtimeA.fakeStorage().installSector({0, 0}), WorldRegionFakeStorageInstallResult::Installed);
  ASSERT_EQ(runtimeA.fakeStorage().installSector({1, 0}), WorldRegionFakeStorageInstallResult::Installed);

  WorldRegionOpsM100 pack(201, 202, WorldRegionPartition(geom), runtimeA, runtimeB);

  WorldRegionPersistedConfigShadow local;
  ASSERT_EQ(local.capture(runtimeA, geom), WorldRegionPersistedConfigResult::Ok);
  auto bytes = local.serialize();
  ASSERT_FALSE(bytes.empty());

  // C1: envelope carries config payload via publish path
  EXPECT_EQ(pack.peerA().publishPersistedConfigToPeer(pack.transport(), 2, 1, bytes),
      WorldRegionOpsM100Result::Ok);
  EXPECT_EQ(1u, pack.transport().pendingFor(2));

  // C2: Peer B drain → loadSerialized; held() equivalent
  EXPECT_EQ(pack.peerB().drainTransport(pack.transport()), WorldRegionOpsM100Result::Ok);
  ASSERT_FALSE(pack.peerB().persistedConfig().empty());
  auto heldA = local.held();
  auto heldB = pack.peerB().persistedConfig().held();
  ASSERT_TRUE(heldA);
  ASSERT_TRUE(heldB);
  EXPECT_EQ(*heldA, *heldB);
  EXPECT_EQ(2u, heldB->fakeStorageInstalledCount);
}

TEST(WorldRegionOpsM100Test, M25_C3_PartitionDropsConfigHealDoesNotInvent) {
  WorldGeometry geom(256, 128);
  WorldRegionRuntimeCoordinator runtimeA(301, WorldRegionPartition(geom));
  WorldRegionRuntimeCoordinator runtimeB(302, WorldRegionPartition(geom));
  prepPair(runtimeA, runtimeB);
  WorldRegionOpsM100 pack(301, 302, WorldRegionPartition(geom), runtimeA, runtimeB);

  WorldRegionPersistedConfigShadow local;
  ASSERT_EQ(local.capture(runtimeA, geom), WorldRegionPersistedConfigResult::Ok);
  auto bytes = local.serialize();
  ASSERT_FALSE(bytes.empty());

  auto droppedBefore = pack.transport().droppedCount();
  pack.transport().partition();
  EXPECT_EQ(pack.peerA().publishPersistedConfigToPeer(pack.transport(), 2, 1, bytes),
      WorldRegionOpsM100Result::PeerPartitioned);
  EXPECT_GT(pack.transport().droppedCount(), droppedBefore);
  EXPECT_EQ(0u, pack.transport().pendingFor(2));
  EXPECT_TRUE(pack.peerB().persistedConfig().empty());

  // Heal does not invent a snapshot
  pack.transport().heal();
  EXPECT_EQ(pack.peerB().drainTransport(pack.transport()), WorldRegionOpsM100Result::Ok);
  EXPECT_TRUE(pack.peerB().persistedConfig().empty());
}

TEST(WorldRegionOpsM100Test, M25_C4_CloudSafeFlagsUnchanged) {
  EXPECT_FALSE(WorldRegionFakePeerTransport::exposesOsSockets());
  EXPECT_FALSE(WorldRegionOpsM100::exposesLiveNetworkApi());
  EXPECT_FALSE(WorldRegionPersistedConfigShadow::WritesWorldStorage);
  EXPECT_FALSE(WorldRegionPersistedConfigShadow::OpensSqlite);
  EXPECT_FALSE(WorldRegionPersistedConfigShadow::RenamesPerformanceMode);
  EXPECT_FALSE(WorldRegionPersistedConfigShadow::ActivatesFromPerformanceModeString);
}

TEST(WorldRegionOpsM100Test, G3_M25_C1_ConnectPeersN3) {
  WorldRegionFakePeerTransport transport;
  transport.connectPeers({10, 20, 30});
  EXPECT_EQ(3u, transport.peerCount());
  EXPECT_TRUE(transport.hasPeer(10));
  EXPECT_TRUE(transport.hasPeer(20));
  EXPECT_TRUE(transport.hasPeer(30));
  EXPECT_FALSE(transport.hasPeer(99));

  // connect(a,b) still two-peer convenience
  WorldRegionFakePeerTransport duplex;
  duplex.connect(1, 2);
  EXPECT_EQ(2u, duplex.peerCount());
  EXPECT_TRUE(duplex.hasPeer(1));
  EXPECT_TRUE(duplex.hasPeer(2));
}

TEST(WorldRegionOpsM100Test, G3_M25_C2_TriadCrossOpAndConfig) {
  WorldGeometry geom(256, 128);
  WorldRegionPartition part(geom);
  WorldRegionRuntimeCoordinator runtimeA(401, part);
  WorldRegionRuntimeCoordinator runtimeB(402, part);
  WorldRegionRuntimeCoordinator runtimeC(403, part);
  admitPromoteShadow(runtimeA, {0, 0});
  admitPromoteShadow(runtimeA, {2, 0});
  admitPromoteShadow(runtimeB, {0, 0});
  admitPromoteShadow(runtimeB, {2, 0});
  admitPromoteShadow(runtimeC, {0, 0});
  admitPromoteShadow(runtimeC, {2, 0});

  WorldRegionFakePeerTransport transport;
  transport.connectPeers({1, 2, 3});
  WorldRegionOpsM100Peer peerA(1, 401, part, runtimeA);
  WorldRegionOpsM100Peer peerB(2, 402, part, runtimeB);
  WorldRegionOpsM100Peer peerC(3, 403, part, runtimeC);

  Maybe<WorldRegionCrossIntentId> idB;
  EXPECT_EQ(peerA.publishCrossOpToPeer(transport, 2, 1, {0, 0}, {{1, 0}}, borderFootprint(),
                WorldRegionCrossIntentKind::BorderPublish, token("a-to-b"), idB),
      WorldRegionOpsM100Result::Ok);
  ASSERT_TRUE(idB);
  EXPECT_EQ(peerB.drainTransport(transport), WorldRegionOpsM100Result::Ok);

  Maybe<WorldRegionCrossIntentId> idC;
  EXPECT_EQ(peerA.publishCrossOpToPeer(transport, 3, 2, {0, 0}, {{1, 0}}, borderFootprint(),
                WorldRegionCrossIntentKind::WireBridge, token("a-to-c"), idC),
      WorldRegionOpsM100Result::Ok);
  ASSERT_TRUE(idC);
  EXPECT_EQ(peerC.drainTransport(transport), WorldRegionOpsM100Result::Ok);

  WorldRegionPersistedConfigShadow local;
  ASSERT_EQ(local.capture(runtimeB, geom), WorldRegionPersistedConfigResult::Ok);
  auto bytes = local.serialize();
  ASSERT_FALSE(bytes.empty());
  EXPECT_EQ(peerB.publishPersistedConfigToPeer(transport, 3, 3, bytes), WorldRegionOpsM100Result::Ok);
  EXPECT_EQ(peerC.drainTransport(transport), WorldRegionOpsM100Result::Ok);
  ASSERT_FALSE(peerC.persistedConfig().empty());
  EXPECT_EQ(*local.held(), *peerC.persistedConfig().held());
}

TEST(WorldRegionOpsM100Test, G3_M25_C3_UnknownPeerAndPartition) {
  WorldRegionFakePeerTransport transport;
  transport.connectPeers({1, 2, 3});
  WorldRegionFakePeerEnvelope env;
  env.fromPeer = 1;
  env.toPeer = 99;
  env.logicalStep = 1;
  EXPECT_FALSE(transport.send(env));
  EXPECT_EQ(0u, transport.droppedCount()); // unknown peer ≠ partition drop
  EXPECT_FALSE(transport.hasPeer(99));

  env.toPeer = 2;
  transport.partition();
  EXPECT_FALSE(transport.send(env));
  EXPECT_GE(transport.droppedCount(), 1u);
  EXPECT_EQ(0u, transport.pendingFor(2));
  transport.heal();
  EXPECT_TRUE(transport.send(env));
  EXPECT_EQ(1u, transport.pendingFor(2));
}

TEST(WorldRegionOpsM100Test, G3_M25_C4_NoSocketsAndDuplexRegression) {
  EXPECT_FALSE(WorldRegionFakePeerTransport::exposesOsSockets());
  EXPECT_FALSE(WorldRegionOpsM100::exposesLiveNetworkApi());

  WorldRegionRuntimeCoordinator runtimeA(501, partition());
  WorldRegionRuntimeCoordinator runtimeB(502, partition());
  prepPair(runtimeA, runtimeB);
  WorldRegionOpsM100 pack(501, 502, partition(), runtimeA, runtimeB);
  EXPECT_EQ(2u, pack.transport().peerCount());
  Maybe<WorldRegionCrossIntentId> id;
  EXPECT_EQ(pack.peerA().publishCrossOpToPeer(pack.transport(), 2, 1, {0, 0}, {{1, 0}}, borderFootprint(),
                WorldRegionCrossIntentKind::Generic, {}, id),
      WorldRegionOpsM100Result::Ok);
  EXPECT_EQ(pack.peerB().drainTransport(pack.transport()), WorldRegionOpsM100Result::Ok);
}
