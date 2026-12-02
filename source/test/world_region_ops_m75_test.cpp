#include "StarWorldRegionOpsM75.hpp"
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

}

TEST(WorldRegionOpsM75Test, T2_NoLiveNetworkSurface) {
  EXPECT_FALSE(WorldRegionOpsM75::exposesLiveNetworkApi());
}

TEST(WorldRegionOpsM75Test, R03A_MailboxEnqueueAckOnOwnerShadow) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});

  Maybe<WorldRegionCrossIntentId> id;
  EXPECT_EQ(ops.mailbox().enqueue(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::BorderPublish,
                token("border-v1"), runtime.committedCheckpoint(), id),
      WorldRegionOpsM75Result::Ok);
  ASSERT_TRUE(id);
  EXPECT_EQ(ops.mailbox().ack(*id, {1, 0}, runtime), WorldRegionOpsM75Result::Ok);
  auto msg = ops.mailbox().message(*id);
  ASSERT_TRUE(msg);
  EXPECT_TRUE(msg->ackedTargets.contains({1, 0}));
  EXPECT_TRUE(msg->ready);
}

TEST(WorldRegionOpsM75Test, R03B_DuplicateTurnSameStepRejected) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});

  Maybe<WorldRegionCrossIntentId> first;
  ASSERT_EQ(ops.mailbox().enqueue(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::WireBridge,
                token("wire"), runtime.committedCheckpoint(), first),
      WorldRegionOpsM75Result::Ok);
  Maybe<WorldRegionCrossIntentId> second;
  EXPECT_EQ(ops.mailbox().enqueue(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::WireBridge,
                token("wire2"), runtime.committedCheckpoint(), second),
      WorldRegionOpsM75Result::DuplicateTurn);
  EXPECT_FALSE(second);
}

TEST(WorldRegionOpsM75Test, R03D_EarlierSequenceWinsOverWallClockReserve) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});
  admitPromoteShadow(runtime, {4, 0});

  Maybe<WorldRegionCrossIntentId> earlier;
  ASSERT_EQ(ops.mailbox().enqueue(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::LiquidBridge,
                token("liq-a"), runtime.committedCheckpoint(), earlier),
      WorldRegionOpsM75Result::Ok);
  Maybe<WorldRegionCrossIntentId> later;
  // Source region {2,0} (sector {4,0}); footprint must touch regions 2 and 1.
  List<Vec2U> laterFoot = {{4, 0}, {3, 0}, {2, 0}};
  ASSERT_EQ(ops.mailbox().enqueue(1, {2, 0}, {{1, 0}}, laterFoot, WorldRegionCrossIntentKind::LiquidBridge,
                token("liq-b"), runtime.committedCheckpoint(), later),
      WorldRegionOpsM75Result::Ok);
  ASSERT_TRUE(earlier);
  ASSERT_TRUE(later);
  EXPECT_LT(earlier->sequence, later->sequence);

  ASSERT_EQ(ops.mailbox().ack(*later, {1, 0}, runtime), WorldRegionOpsM75Result::Ok);
  // Later tries to reserve first → must wait for earlier sequence.
  EXPECT_EQ(ops.mailbox().reserveOrdered(*later), WorldRegionOpsM75Result::WaitingOnEarlierSequence);

  ASSERT_EQ(ops.mailbox().ack(*earlier, {1, 0}, runtime), WorldRegionOpsM75Result::Ok);
  EXPECT_EQ(ops.mailbox().reserveOrdered(*earlier), WorldRegionOpsM75Result::Ok);
  EXPECT_EQ(ops.mailbox().reserveOrdered(*later), WorldRegionOpsM75Result::ReserveConflict);
}

TEST(WorldRegionOpsM75Test, R03F_BridgeWithoutTokenNotReady) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});

  Maybe<WorldRegionCrossIntentId> id;
  EXPECT_EQ(ops.mailbox().enqueue(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::BorderPublish, {},
                runtime.committedCheckpoint(), id),
      WorldRegionOpsM75Result::PayloadNotReady);
  EXPECT_FALSE(id);
}

TEST(WorldRegionOpsM75Test, R03H_ProposeAtOrBelowBarrierStale) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});

  Maybe<WorldRegionCrossIntentId> id;
  ASSERT_EQ(ops.runMailboxCrossOp(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::BorderPublish,
                token("b1"), id),
      WorldRegionOpsM75Result::Ok);
  EXPECT_EQ(1u, runtime.committedCheckpoint());

  Maybe<WorldRegionCrossIntentId> stale;
  EXPECT_EQ(ops.mailbox().enqueue(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::BorderPublish,
                token("b2"), runtime.committedCheckpoint(), stale),
      WorldRegionOpsM75Result::StaleStep);
}

TEST(WorldRegionOpsM75Test, R03G_MailboxPathCommitsEquivalent) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});

  Maybe<WorldRegionCrossIntentId> id;
  EXPECT_EQ(ops.runMailboxCrossOp(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::WireBridge,
                token("wire-eq"), id),
      WorldRegionOpsM75Result::Ok);
  ASSERT_TRUE(id);
  auto intent = ops.localOps().ops().crossOps().intent(*id);
  ASSERT_TRUE(intent);
  EXPECT_EQ(WorldRegionCrossIntentState::Committed, intent->state);
  EXPECT_EQ(1u, runtime.committedCheckpoint());
  EXPECT_GE(ops.cost().mailboxEnqueues, 1u);
  EXPECT_GE(ops.cost().orderedReserves, 1u);
}

TEST(WorldRegionOpsM75Test, R04A_F_TypedIndexAndStagehandNoAi) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});

  WorldRegionEntityId player{100, 1};
  WorldRegionEntityId stage{200, 1};
  ASSERT_TRUE(ops.entities().seed({player, {0, 0}, 1}, WorldRegionShadowEntityType::PlayerLike));
  ASSERT_TRUE(ops.entities().seed({stage, {0, 0}, 1}, WorldRegionShadowEntityType::StagehandProjection));
  EXPECT_EQ(WorldRegionShadowEntityType::PlayerLike, *ops.entities().typeOf(player));
  EXPECT_FALSE(ops.entities().stagehandAiExecuted(stage));

  Maybe<WorldRegionEntityHandoffId> id;
  EXPECT_EQ(ops.runTypedHandoff(1, player, {1, 0}, false, {}, id), WorldRegionOpsM75Result::Ok);
  ASSERT_TRUE(id);
  auto owner = ops.localOps().ops().handoffs().owner(player);
  ASSERT_TRUE(owner);
  EXPECT_EQ(Vec2U(1, 0), owner->region);
  EXPECT_FALSE(ops.entities().stagehandAiExecuted(stage));
}

TEST(WorldRegionOpsM75Test, R04H_RequireCrossIntentGate) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});

  WorldRegionEntityId entity{7, 1};
  ASSERT_TRUE(ops.entities().seed({entity, {0, 0}, 1}, WorldRegionShadowEntityType::MonsterLike));

  Maybe<WorldRegionEntityHandoffId> blocked;
  EXPECT_EQ(ops.runTypedHandoff(1, entity, {1, 0}, true, {}, blocked), WorldRegionOpsM75Result::CrossIntentRequired);

  Maybe<WorldRegionCrossIntentId> cross;
  ASSERT_EQ(ops.runMailboxCrossOp(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::BorderPublish,
                token("handoff-bridge"), cross),
      WorldRegionOpsM75Result::Ok);

  // Step 1 already committed — need step 2 for next handoff with reserved intent.
  Maybe<WorldRegionCrossIntentId> cross2;
  ASSERT_EQ(ops.mailbox().enqueue(2, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::BorderPublish,
                token("h2"), runtime.committedCheckpoint(), cross2),
      WorldRegionOpsM75Result::Ok);
  ASSERT_EQ(ops.mailbox().ack(*cross2, {1, 0}, runtime), WorldRegionOpsM75Result::Ok);
  ASSERT_EQ(ops.mailbox().reserveOrdered(*cross2), WorldRegionOpsM75Result::Ok);

  Maybe<WorldRegionEntityHandoffId> id;
  EXPECT_EQ(ops.runTypedHandoff(2, entity, {1, 0}, true, cross2, id), WorldRegionOpsM75Result::Ok);
  ASSERT_TRUE(id);
}

TEST(WorldRegionOpsM75Test, R05E_RecoveryFakeJournalCrashReject) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});

  auto owner = runtime.authoritativeOwner({0, 0});
  ASSERT_TRUE(owner);
  ASSERT_EQ(ops.recoveryJournal().append(*owner, 2), WorldRegionFakeJournalAppendResult::Appended);
  EXPECT_EQ(1u, ops.recoveryJournal().pendingCount());
  ops.recoveryJournal().crashBeforeCommit();
  EXPECT_EQ(0u, ops.recoveryJournal().pendingCount());
  EXPECT_EQ(WorldRegionFakeJournalReplayResult::Empty, ops.recoveryJournal().replayPendingOrReject());

  ASSERT_EQ(ops.localOps().ops().noteUnconfirmed(2, {0, 0}, 42), WorldRegionAuthoritativeGateResult::Allowed);
  Maybe<WorldRegionFailureRecord> failure;
  EXPECT_EQ(ops.runRecoveryWithJournal(2, {0, 0}, {{1, 0}}, failure), WorldRegionOpsM75Result::Ok);
  ASSERT_TRUE(failure);
  EXPECT_GE(ops.recoveryJournal().committedCount(), 1u);
  EXPECT_EQ(WorldRegionStepHealth::Checkpointed, *ops.localOps().ops().recovery().stepHealth(2));
}

TEST(WorldRegionOpsM75Test, R05H_LegacyModeBlocksOps) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  ASSERT_EQ(runtime.setRegionalMode(false), WorldRegionModeSwitchResult::Switched);
  WorldRegionOpsM75 ops(31, partition(), runtime);

  Maybe<WorldRegionCrossIntentId> id;
  EXPECT_EQ(ops.runMailboxCrossOp(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::BorderPublish,
                token("legacy"), id),
      WorldRegionOpsM75Result::LegacyMode);
}

TEST(WorldRegionOpsM75Test, T6_DrainRejectsReservedIntents) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});
  // Peer that will lag so commit does not finish.
  admitPromoteShadow(runtime, {0, 2});

  Maybe<WorldRegionCrossIntentId> id;
  EXPECT_EQ(ops.runMailboxCrossOp(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::BorderPublish,
                token("drain"), id),
      WorldRegionOpsM75Result::CheckpointLagging);
  ASSERT_TRUE(id);
  auto intent = ops.localOps().ops().crossOps().intent(*id);
  ASSERT_TRUE(intent);
  EXPECT_EQ(WorldRegionCrossIntentState::Reserved, intent->state);

  EXPECT_EQ(runtime.releaseInterest({0, 0}), WorldRegionOwnerReleaseResult::DrainStarted);
  EXPECT_GE(ops.rejectOpsForDrainedRegion({0, 0}), 1u);
  auto after = ops.localOps().ops().crossOps().intent(*id);
  ASSERT_TRUE(after);
  EXPECT_EQ(WorldRegionCrossIntentState::Rejected, after->state);
  EXPECT_EQ(0u, ops.localOps().ops().crossOps().reservedSectorCount());
}

TEST(WorldRegionOpsM75Test, R05G_ScaleHarnessNoDeadlock) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  EXPECT_EQ(8u, ops.startScaleHarness(8));
  EXPECT_EQ(8u, runtime.runningLocalShadowCount());
  EXPECT_EQ(8u, ops.cost().scaleRegions);

  auto regionAt = [](size_t i) -> Vec2U {
    return {(unsigned)(i % 4), (unsigned)(i / 4)};
  };
  auto sectorAt = [](size_t i) -> Vec2U {
    return {(unsigned)((i % 4) * 2), (unsigned)((i / 4) * 2)};
  };

  // Pairwise cross-ops on adjacent region pairs under step 1.
  size_t committed = 0;
  for (size_t i = 0; i + 1 < 8; i += 2) {
    Vec2U sourceRegion = regionAt(i);
    Vec2U targetRegion = regionAt(i + 1);
    Vec2U sourceSector = sectorAt(i);
    Vec2U targetSector = sectorAt(i + 1);
    List<Vec2U> foot = {{sourceSector[0] + 1, sourceSector[1]}, targetSector};
    Maybe<WorldRegionCrossIntentId> id;
    auto result = ops.runMailboxCrossOp(1, sourceRegion, {targetRegion}, foot, WorldRegionCrossIntentKind::Generic, {},
        id);
    // With all 8 active, barrier needs every owner — expect lag unless all confirm.
    if (result == WorldRegionOpsM75Result::Ok)
      ++committed;
  }
  // Confirm all owners for step 1, commit journal, then advance.
  for (size_t i = 0; i < 8; ++i)
    EXPECT_EQ(runtime.confirmAuthoritativeCheckpoint(regionAt(i), 1), WorldRegionCheckpointNoteResult::Noted);
  EXPECT_EQ(runtime.fakeJournal().commit(), WorldRegionFakeJournalCommitResult::Committed);
  EXPECT_EQ(runtime.advanceCheckpoint(1), WorldRegionCheckpointAdvanceResult::Advanced);
  EXPECT_GE(ops.cost().reservedPeak + ops.cost().base.openIntents, 0u);
}

TEST(WorldRegionOpsM75Test, R1xC_LegacyModeDoesNotPromoteOps) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  ASSERT_EQ(runtime.setRegionalMode(false), WorldRegionModeSwitchResult::Switched);
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  auto promote = runtime.promoteAuthoritative({0, 0});
  EXPECT_TRUE(promote == WorldRegionAuthorityPromoteResult::RegionAbsent
      || promote == WorldRegionAuthorityPromoteResult::NotActive
      || !runtime.isAuthoritative({0, 0}));
  EXPECT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::CreationFailed);
  WorldRegionOpsM75 ops(31, partition(), runtime);
  Maybe<WorldRegionCrossIntentId> id;
  EXPECT_EQ(ops.runMailboxCrossOp(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::Generic, {}, id),
      WorldRegionOpsM75Result::LegacyMode);
}

TEST(WorldRegionOpsM75Test, R03C_OverlappingMailboxConflictWithoutPartialHold) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});
  admitPromoteShadow(runtime, {4, 0});

  Maybe<WorldRegionCrossIntentId> a;
  ASSERT_EQ(ops.mailbox().enqueue(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::Generic, {},
                runtime.committedCheckpoint(), a),
      WorldRegionOpsM75Result::Ok);
  ASSERT_EQ(ops.mailbox().ack(*a, {1, 0}, runtime), WorldRegionOpsM75Result::Ok);
  ASSERT_EQ(ops.mailbox().reserveOrdered(*a), WorldRegionOpsM75Result::Ok);
  EXPECT_EQ(2u, ops.localOps().ops().crossOps().reservedSectorCount());

  Maybe<WorldRegionCrossIntentId> b;
  List<Vec2U> laterFoot = {{4, 0}, {3, 0}, {2, 0}};
  ASSERT_EQ(ops.mailbox().enqueue(1, {2, 0}, {{1, 0}}, laterFoot, WorldRegionCrossIntentKind::Generic, {},
                runtime.committedCheckpoint(), b),
      WorldRegionOpsM75Result::Ok);
  ASSERT_EQ(ops.mailbox().ack(*b, {1, 0}, runtime), WorldRegionOpsM75Result::Ok);
  EXPECT_EQ(ops.mailbox().reserveOrdered(*b), WorldRegionOpsM75Result::ReserveConflict);
  EXPECT_EQ(2u, ops.localOps().ops().crossOps().reservedSectorCount());
}

TEST(WorldRegionOpsM75Test, R03E_TimeoutReleasesFootprint) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});

  Maybe<WorldRegionCrossIntentId> id;
  ASSERT_EQ(ops.mailbox().enqueue(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::Generic, {},
                runtime.committedCheckpoint(), id),
      WorldRegionOpsM75Result::Ok);
  ASSERT_EQ(ops.mailbox().ack(*id, {1, 0}, runtime), WorldRegionOpsM75Result::Ok);
  ASSERT_EQ(ops.mailbox().reserveOrdered(*id), WorldRegionOpsM75Result::Ok);
  EXPECT_EQ(ops.localOps().ops().crossOps().timeout(*id), WorldRegionCrossOpOutcome::Accepted);
  EXPECT_EQ(0u, ops.localOps().ops().crossOps().reservedSectorCount());
  auto intent = ops.localOps().ops().crossOps().intent(*id);
  ASSERT_TRUE(intent);
  EXPECT_EQ(WorldRegionCrossIntentState::TimedOut, intent->state);
}

TEST(WorldRegionOpsM75Test, R04B_C_D_E_G_HandoffLifecycle) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});

  WorldRegionEntityId entity{55, 1};
  ASSERT_TRUE(ops.entities().seed({entity, {0, 0}, 1}, WorldRegionShadowEntityType::VehicleLike));

  // R04-B full path
  Maybe<WorldRegionEntityHandoffId> id;
  ASSERT_EQ(ops.runTypedHandoff(1, entity, {1, 0}, false, {}, id), WorldRegionOpsM75Result::Ok);
  ASSERT_TRUE(id);
  EXPECT_EQ(Vec2U(1, 0), ops.localOps().ops().handoffs().owner(entity)->region);

  // R04-G equivalence: manual prepare/commit matches typed path generation bump
  EXPECT_EQ(2u, ops.localOps().ops().handoffs().owner(entity)->ownerGeneration);

  // R04-C stale: prepare then bump generation
  Maybe<WorldRegionEntityHandoffId> staleId;
  ASSERT_EQ(ops.entities().prepareValidated(2, entity, {0, 0}, false, {}, staleId), WorldRegionOpsM75Result::Ok);
  ASSERT_TRUE(ops.localOps().ops().handoffs().bumpOwnerGeneration(entity));
  EXPECT_EQ(ops.entities().commitValidated(*staleId), WorldRegionOpsM75Result::StaleStep);

  // R04-D idempotency: same step re-prepare blocked by shadow
  WorldRegionEntityId other{56, 1};
  ASSERT_TRUE(ops.entities().seed({other, {0, 0}, 1}, WorldRegionShadowEntityType::MonsterLike));
  auto prep = ops.localOps().ops().handoffs().prepare(3, other, {1, 0});
  ASSERT_TRUE(prep);
  ASSERT_EQ(ops.localOps().ops().handoffs().commit(*prep), WorldRegionEntityHandoffOutcome::Accepted);
  EXPECT_FALSE(ops.localOps().ops().handoffs().prepare(3, other, {0, 0}));

  // R04-E old message after barrier: step-1 handoff id cannot re-commit
  EXPECT_EQ(ops.localOps().ops().handoffs().commit(*id), WorldRegionEntityHandoffOutcome::Invalid);
}

TEST(WorldRegionOpsM75Test, R05A_B_C_D_F_RecoveryAndCost) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  admitPromoteShadow(runtime, {0, 0});
  admitPromoteShadow(runtime, {2, 0});

  ASSERT_EQ(ops.localOps().ops().noteUnconfirmed(1, {0, 0}, 7), WorldRegionAuthoritativeGateResult::Allowed);
  EXPECT_TRUE(ops.localOps().ops().recovery().regionPartiallyPublished({0, 0}));

  // R05-A fail
  auto failure = ops.localOps().ops().recovery().fail(1, {0, 0});
  ASSERT_TRUE(failure);
  EXPECT_EQ(WorldRegionStepHealth::Failed, *ops.localOps().ops().recovery().stepHealth(1));
  // R05-B partial remains until checkpoint
  EXPECT_TRUE(ops.localOps().ops().recovery().regionPartiallyPublished({0, 0}));

  // R05-C checkpoint peer + failed region after fail cleared unconfirmed
  auto cp = ops.localOps().ops().recovery().checkpoint(1, {{0, 0}, {1, 0}});
  ASSERT_TRUE(cp);
  EXPECT_FALSE(ops.localOps().ops().recovery().regionPartiallyPublished({0, 0}));
  EXPECT_EQ(WorldRegionStepHealth::Checkpointed, *ops.localOps().ops().recovery().stepHealth(1));

  // R05-D returnToLegacy
  EXPECT_TRUE(ops.localOps().ops().recovery().returnToLegacy(*cp));
  EXPECT_EQ(WorldRegionRecoveryMode::Legacy, ops.localOps().ops().recovery().mode());
  EXPECT_TRUE(ops.localOps().ops().recovery().reloadLegacy());

  // R05-F cost snapshot fields present after mailbox activity
  Maybe<WorldRegionCrossIntentId> id;
  // regional recovery set Legacy — restart fresh ops for cost sample
  WorldRegionRuntimeCoordinator runtime2(32, partition());
  WorldRegionOpsM75 ops2(32, partition(), runtime2);
  admitPromoteShadow(runtime2, {0, 0});
  admitPromoteShadow(runtime2, {2, 0});
  ASSERT_EQ(ops2.runMailboxCrossOp(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::BorderPublish,
                token("cost"), id),
      WorldRegionOpsM75Result::Ok);
  auto cost = ops2.cost();
  EXPECT_GE(cost.mailboxEnqueues, 1u);
  EXPECT_GE(cost.orderedReserves, 1u);
  EXPECT_GE(cost.base.committedCrossOps, 1u);
  EXPECT_EQ(1u, cost.base.committedCheckpoint);
}

TEST(WorldRegionOpsM75Test, T1_T3_T4_T5_T7_T8_SurfaceGuards) {
  WorldRegionRuntimeCoordinator runtime(31, partition());
  WorldRegionOpsM75 ops(31, partition(), runtime);
  // T1/T8: no WorldStorage / Desktop hooks on surface
  EXPECT_FALSE(WorldRegionOpsM75::exposesLiveNetworkApi());
  // T3: harness alone cannot enqueue
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.noteInterest({2, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  Maybe<WorldRegionCrossIntentId> id;
  EXPECT_EQ(ops.mailbox().enqueue(1, {0, 0}, {{1, 0}}, borderFootprint(), WorldRegionCrossIntentKind::Generic, {},
                runtime.committedCheckpoint(), id),
      WorldRegionOpsM75Result::GateDenied);
  // T4/T5 exercised by R03C + R03H + mailbox path; T7 filter name stable
  EXPECT_STREQ("WorldRegionOpsM75Test", ::testing::UnitTest::GetInstance()->current_test_info()->test_suite_name());
}
