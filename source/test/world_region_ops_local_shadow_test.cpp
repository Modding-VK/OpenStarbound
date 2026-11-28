#include "StarWorldRegionOpsLocalShadow.hpp"
#include "StarGameTypes.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldRegionPartition partition() {
  return WorldRegionPartition(WorldGeometry(256, 128));
}

List<Vec2U> borderFootprint() {
  return {{1, 0}, {2, 0}};
}

WorldRegionEntityId entity() {
  return {11, 1};
}

void admitPromoteShadow(WorldRegionRuntimeCoordinator& runtime, Vec2U sector) {
  ASSERT_EQ(runtime.noteInterest(sector, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  auto region = partition().regionForSector(sector);
  ASSERT_TRUE(region);
  ASSERT_EQ(runtime.promoteAuthoritative(*region), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow(*region), WorldRegionLocalShadowStartResult::Started);
}

}

TEST(WorldRegionOpsLocalShadowTest, CrossOpRequiresLocalShadowWorkers) {
  WorldRegionRuntimeCoordinator runtime(9, partition());
  WorldRegionOpsLocalShadow ops(9, partition(), runtime);

  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.noteInterest({2, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.promoteAuthoritative({1, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  runtime.setLocalShadowCreationAllowed(false);

  Maybe<WorldRegionCrossIntentId> id;
  EXPECT_EQ(ops.runCrossOp(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::BorderPublish, id),
      WorldRegionOpsLocalResult::LocalShadowAbsent);
  EXPECT_FALSE(id);
}

TEST(WorldRegionOpsLocalShadowTest, CrossOpCommitsUnderSharedCheckpoint) {
  WorldRegionRuntimeCoordinator runtime(9, partition());
  WorldRegionOpsLocalShadow ops(9, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});
  EXPECT_EQ(2u, runtime.runningLocalShadowCount());

  Maybe<WorldRegionCrossIntentId> id;
  EXPECT_EQ(ops.runCrossOp(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::BorderPublish, id),
      WorldRegionOpsLocalResult::Ok);
  ASSERT_TRUE(id);
  auto intent = ops.ops().crossOps().intent(*id);
  ASSERT_TRUE(intent);
  EXPECT_EQ(WorldRegionCrossIntentState::Committed, intent->state);
  EXPECT_EQ(1u, runtime.committedCheckpoint());

  auto cost = ops.cost();
  EXPECT_EQ(2u, cost.runningLocalShadows);
  EXPECT_EQ(1u, cost.committedCrossOps);
  EXPECT_EQ(1u, cost.committedCheckpoint);
  EXPECT_EQ(0u, cost.reservedSectors);
}

TEST(WorldRegionOpsLocalShadowTest, CrossOpReportsBarrierWaitWhenPeerLags) {
  WorldRegionRuntimeCoordinator runtime(9, partition());
  WorldRegionOpsLocalShadow ops(9, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});
  // Third active authoritative owner never confirms step 1 → barrier waits.
  admitPromoteShadow(runtime, {0, 2});

  Maybe<WorldRegionCrossIntentId> id;
  EXPECT_EQ(ops.runCrossOp(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::BorderPublish, id),
      WorldRegionOpsLocalResult::CheckpointLagging);
  ASSERT_TRUE(id);
  auto intent = ops.ops().crossOps().intent(*id);
  ASSERT_TRUE(intent);
  EXPECT_EQ(WorldRegionCrossIntentState::Reserved, intent->state);
  EXPECT_GE(ops.cost().barrierWaits, 1u);
  EXPECT_GT(ops.cost().reservedSectors, 0u);
}

TEST(WorldRegionOpsLocalShadowTest, EntityHandoffBetweenLocalShadowOwners) {
  WorldRegionRuntimeCoordinator runtime(9, partition());
  WorldRegionOpsLocalShadow ops(9, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});

  ASSERT_TRUE(ops.ops().handoffs().seedOwner({entity(), {0, 0}, 1}));

  Maybe<WorldRegionEntityHandoffId> id;
  EXPECT_EQ(ops.runEntityHandoff(1, entity(), {1, 0}, id), WorldRegionOpsLocalResult::Ok);
  ASSERT_TRUE(id);
  auto owner = ops.ops().handoffs().owner(entity());
  ASSERT_TRUE(owner);
  EXPECT_EQ(Vec2U(1, 0), owner->region);
  EXPECT_EQ(1u, ops.cost().committedHandoffs);
  EXPECT_EQ(1u, runtime.committedCheckpoint());
}

TEST(WorldRegionOpsLocalShadowTest, RecoveryFailInvalidatesAndCheckpointsPeers) {
  WorldRegionRuntimeCoordinator runtime(9, partition());
  WorldRegionOpsLocalShadow ops(9, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});

  Maybe<WorldRegionCrossIntentId> crossId;
  ASSERT_EQ(ops.runCrossOp(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::WireBridge, crossId),
      WorldRegionOpsLocalResult::Ok);

  // New unconfirmed intent on source for step 2, then fail before commit.
  ASSERT_EQ(ops.ops().noteUnconfirmed(2, {0, 0}, 99), WorldRegionAuthoritativeGateResult::Allowed);
  EXPECT_EQ(1u, ops.ops().recovery().unconfirmedCount(2, {0, 0}));

  Maybe<WorldRegionFailureRecord> failure;
  EXPECT_EQ(ops.runRecoveryFail(2, {0, 0}, {{1, 0}}, failure), WorldRegionOpsLocalResult::Ok);
  ASSERT_TRUE(failure);
  EXPECT_EQ(Vec2U(0, 0), failure->region);
  ASSERT_FALSE(failure->invalidatedIntentSequences.empty());
  EXPECT_EQ(99u, failure->invalidatedIntentSequences[0]);
  EXPECT_EQ(WorldRegionStepHealth::Checkpointed, *ops.ops().recovery().stepHealth(2));
  EXPECT_EQ(1u, ops.cost().recoveryFailures);
  EXPECT_FALSE(ops.ops().recovery().regionPartiallyPublished({1, 0}));
}

TEST(WorldRegionOpsLocalShadowTest, NoLiveMultiplayerSurface) {
  // Compile-time / API smoke: local ops expose cost + ledgers only — no peer,
  // socket, or WorldServerThread hooks on the R2 50% surface.
  WorldRegionRuntimeCoordinator runtime(9, partition());
  WorldRegionOpsLocalShadow ops(9, partition(), runtime);
  auto cost = ops.cost();
  EXPECT_EQ(0u, cost.runningLocalShadows);
  EXPECT_EQ(0u, cost.committedCrossOps);
  EXPECT_EQ(0u, cost.committedHandoffs);
  EXPECT_EQ(&runtime, &ops.runtime());
}
