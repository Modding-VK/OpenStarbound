#include "StarWorldRegionRuntime.hpp"
#include "StarGameTypes.hpp"
#include "StarThread.hpp"

#include "gtest/gtest.h"

#include <atomic>
#include <cstdio>
#include <cstring>

using namespace Star;

namespace {

WorldRegionPartition partition() {
  return WorldRegionPartition(WorldGeometry(256, 128));
}

ByteArray token(char const* text) {
  return ByteArray(text, strlen(text));
}

struct LifecycleTrace {
  WorldRegionOwnerPhase phase = WorldRegionOwnerPhase::Absent;
  bool authoritative = false;
  WorldRegionLocalShadowPhase shadow = WorldRegionLocalShadowPhase::Absent;
  uint64_t generation = 0;
  uint64_t stubThreadId = 0;
};

LifecycleTrace capture(WorldRegionRuntimeCoordinator const& runtime, Vec2U region) {
  LifecycleTrace trace;
  trace.phase = runtime.owners().phase(region);
  trace.authoritative = runtime.isAuthoritative(region);
  trace.shadow = runtime.localShadowPhase(region);
  if (auto id = runtime.owners().identity(region))
    trace.generation = id->regionGeneration;
  if (auto shadow = runtime.localShadow(region))
    trace.stubThreadId = shadow->stubThreadId;
  return trace;
}

}

// --- REG-01 ---

TEST(WorldRegionM75Test, R01A_FakeInterestQueuedDoesNotCreateOwner) {
  WorldRegionRuntimeCoordinator runtime(11, partition());
  EXPECT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Queued),
      WorldRegionRuntimeInterestResult::IgnoredQueued);
  EXPECT_EQ(0u, runtime.ownerCount());
  EXPECT_EQ(WorldRegionLocalShadowPhase::Absent, runtime.localShadowPhase({0, 0}));

  EXPECT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  EXPECT_EQ(1u, runtime.ownerCount());
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  EXPECT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  EXPECT_EQ(WorldRegionLocalShadowPhase::Running, runtime.localShadowPhase({0, 0}));
}

TEST(WorldRegionM75Test, R01B_UnloadJoinsShadowAndRetires) {
  WorldRegionRuntimeCoordinator runtime(11, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  auto before = runtime.localShadow({0, 0});
  ASSERT_TRUE(before);
  auto oldStub = before->stubThreadId;
  auto oldGen = before->owner.regionGeneration;

  EXPECT_EQ(runtime.releaseInterest({0, 0}), WorldRegionOwnerReleaseResult::DrainStarted);
  EXPECT_EQ(WorldRegionLocalShadowPhase::Stopped, runtime.localShadowPhase({0, 0}));
  EXPECT_EQ(0u, runtime.runningLocalShadowCount());
  EXPECT_FALSE(runtime.isAuthoritative({0, 0}));

  ASSERT_EQ(runtime.completeDrain({0, 0}), WorldRegionOwnerReleaseResult::OwnerRetired);
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  auto id = runtime.owners().identity({0, 0});
  ASSERT_TRUE(id);
  EXPECT_NE(oldGen, id->regionGeneration);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  auto after = runtime.localShadow({0, 0});
  ASSERT_TRUE(after);
  EXPECT_NE(oldStub, after->stubThreadId);
}

TEST(WorldRegionM75Test, R01C_CreationFailureBlocksAuthoritativeWrites) {
  WorldRegionRuntimeCoordinator runtime(11, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  runtime.setLocalShadowCreationAllowed(false);
  EXPECT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
      WorldRegionLocalDeclareResult::OwnerThreadAbsent);
  EXPECT_TRUE(runtime.isAuthoritative({0, 0}));
  EXPECT_EQ(WorldRegionOwnerPhase::Active, runtime.owners().phase({0, 0}));
  EXPECT_GE(runtime.metrics().localShadow.creationFailures, 1u);
}

TEST(WorldRegionM75Test, R01D_RetireAllJoinsAndNewGeneration) {
  WorldRegionRuntimeCoordinator runtime(11, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  auto gen1 = runtime.owners().identity({0, 0})->regionGeneration;
  EXPECT_EQ(1u, runtime.runningLocalShadowCount());

  EXPECT_EQ(1u, runtime.retireAllOwners());
  EXPECT_EQ(0u, runtime.runningLocalShadowCount());
  EXPECT_EQ(0u, runtime.ownerCount());

  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  auto gen2 = runtime.owners().identity({0, 0})->regionGeneration;
  EXPECT_NE(gen1, gen2);
}

TEST(WorldRegionM75Test, R01E_FakeInterestLifecycleMatchesManualApi) {
  WorldRegionRuntimeCoordinator fake(21, partition());
  WorldRegionRuntimeCoordinator manual(21, partition());

  ASSERT_EQ(fake.noteInterest({0, 0}, WorldRegionMemberLevel::Queued),
      WorldRegionRuntimeInterestResult::IgnoredQueued);
  ASSERT_EQ(fake.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(fake.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(fake.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  auto fakeTrace = capture(fake, {0, 0});

  ASSERT_EQ(manual.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(manual.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(manual.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  auto manualTrace = capture(manual, {0, 0});

  EXPECT_EQ(fakeTrace.phase, manualTrace.phase);
  EXPECT_EQ(fakeTrace.authoritative, manualTrace.authoritative);
  EXPECT_EQ(fakeTrace.shadow, manualTrace.shadow);
  EXPECT_EQ(fakeTrace.generation, manualTrace.generation);
  EXPECT_NE(0u, fakeTrace.stubThreadId);
  EXPECT_NE(0u, manualTrace.stubThreadId);

  EXPECT_EQ(fake.releaseInterest({0, 0}), WorldRegionOwnerReleaseResult::DrainStarted);
  EXPECT_EQ(manual.releaseInterest({0, 0}), WorldRegionOwnerReleaseResult::DrainStarted);
  EXPECT_EQ(capture(fake, {0, 0}).shadow, capture(manual, {0, 0}).shadow);
}

TEST(WorldRegionM75Test, R01F_ForceStopThenRestartOrDemote) {
  WorldRegionRuntimeCoordinator runtime(11, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  EXPECT_EQ(runtime.forceStopLocalShadow({0, 0}), WorldRegionLocalShadowStopResult::Failed);
  EXPECT_EQ(WorldRegionLocalShadowPhase::Failed, runtime.localShadowPhase({0, 0}));
  EXPECT_TRUE(runtime.isAuthoritative({0, 0}));

  EXPECT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  EXPECT_EQ(WorldRegionLocalShadowPhase::Running, runtime.localShadowPhase({0, 0}));

  EXPECT_EQ(runtime.forceStopLocalShadow({0, 0}), WorldRegionLocalShadowStopResult::Failed);
  EXPECT_EQ(runtime.demoteAuthoritative({0, 0}), WorldRegionAuthorityDemoteResult::Demoted);
  EXPECT_FALSE(runtime.isAuthoritative({0, 0}));
  EXPECT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::NotAuthoritative);
}

TEST(WorldRegionM75Test, R01G_MetricsCounters) {
  WorldRegionRuntimeCoordinator runtime(11, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  runtime.setLocalShadowCreationAllowed(false);
  EXPECT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::CreationFailed);
  runtime.setLocalShadowCreationAllowed(true);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  ASSERT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
      WorldRegionLocalDeclareResult::Declared);
  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);

  auto m = runtime.metrics().localShadow;
  EXPECT_GE(m.starts, 1u);
  EXPECT_GE(m.joins, 1u);
  EXPECT_GE(m.creationFailures, 1u);
}

// --- REG-02 ---

TEST(WorldRegionM75Test, R02A_PayloadRequiresDeclaredKind) {
  WorldRegionRuntimeCoordinator runtime(12, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  EXPECT_EQ(runtime.putAuthoritativeLocalPayload({0, 0}, WorldRegionLocalKind::Tiles, token("t1")),
      WorldRegionLocalShadowPayloadResult::KindNotDeclared);
  ASSERT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0},
                worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)
                    | worldRegionLocalKindMask(WorldRegionLocalKind::Liquids)
                    | worldRegionLocalKindMask(WorldRegionLocalKind::Collision)),
      WorldRegionLocalDeclareResult::Declared);

  EXPECT_EQ(runtime.putAuthoritativeLocalPayload({0, 0}, WorldRegionLocalKind::Tiles, token("tiles-a")),
      WorldRegionLocalShadowPayloadResult::Ready);
  EXPECT_EQ(runtime.putAuthoritativeLocalPayload({0, 0}, WorldRegionLocalKind::Liquids, token("liq-a")),
      WorldRegionLocalShadowPayloadResult::Ready);
  EXPECT_EQ(runtime.putAuthoritativeLocalPayload({0, 0}, WorldRegionLocalKind::Collision, token("col-a")),
      WorldRegionLocalShadowPayloadResult::Ready);
  EXPECT_EQ(runtime.putAuthoritativeLocalPayload({0, 0}, WorldRegionLocalKind::Tiles, ByteArray()),
      WorldRegionLocalShadowPayloadResult::EmptyToken);

  auto tiles = runtime.localPayload({0, 0}, WorldRegionLocalKind::Tiles);
  ASSERT_TRUE(tiles);
  EXPECT_TRUE(tiles->ready);
  EXPECT_EQ(token("tiles-a"), tiles->contentToken);
}

TEST(WorldRegionM75Test, R02B_ExternalSnapshotMonotonicAfterAck) {
  WorldRegionRuntimeCoordinator runtime(12, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  ASSERT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
      WorldRegionLocalDeclareResult::Declared);
  auto first = runtime.localShadow({0, 0});
  ASSERT_TRUE(first);
  auto rev1 = first->stateRevision;
  auto age1 = first->logicalAge;

  ASSERT_EQ(runtime.putAuthoritativeLocalPayload({0, 0}, WorldRegionLocalKind::Tiles, token("x")),
      WorldRegionLocalShadowPayloadResult::Ready);
  auto second = runtime.localShadow({0, 0});
  ASSERT_TRUE(second);
  EXPECT_GT(second->stateRevision, rev1);
  EXPECT_GT(second->logicalAge, age1);
  auto payload = runtime.localPayload({0, 0}, WorldRegionLocalKind::Tiles);
  ASSERT_TRUE(payload);
  EXPECT_TRUE(payload->ready);
}

TEST(WorldRegionM75Test, R02C_AbsentRegionUnavailable) {
  WorldRegionRuntimeCoordinator runtime(12, partition());
  EXPECT_FALSE(runtime.localInventory({0, 0}));
  EXPECT_FALSE(runtime.border({0, 0}));
  EXPECT_FALSE(runtime.localPayload({0, 0}, WorldRegionLocalKind::Tiles));
  EXPECT_EQ(WorldRegionLocalShadowPhase::Absent, runtime.localShadowPhase({0, 0}));
}

TEST(WorldRegionM75Test, R02D_ForeignCellAndNeighborIsolation) {
  WorldRegionRuntimeCoordinator runtime(12, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.noteInterest({2, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.promoteAuthoritative({1, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({1, 0}), WorldRegionLocalShadowStartResult::Started);

  EXPECT_EQ(runtime.publishAuthoritativeBorder({0, 0}, {{{200, 0}, true, 1}}),
      WorldRegionBorderCaptureResult::ForeignCell);
  EXPECT_EQ(runtime.publishAuthoritativeBorder({0, 0}, {{{0, 0}, true, 1}}), WorldRegionBorderCaptureResult::Captured);

  ASSERT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
      WorldRegionLocalDeclareResult::Declared);
  auto neighborInv = runtime.localInventory({1, 0});
  if (neighborInv)
    EXPECT_EQ(0u, neighborInv->kinds & worldRegionLocalKindMask(WorldRegionLocalKind::Tiles));
}

TEST(WorldRegionM75Test, R02E_ConcurrentSubmitsSerializeOnOwnerThread) {
  WorldRegionRuntimeCoordinator runtime(12, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  ASSERT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
      WorldRegionLocalDeclareResult::Declared);

  constexpr int N = 8;
  List<ThreadFunction<void>> workers;
  std::atomic<int> readyCount{0};
  for (int i = 0; i < N; ++i) {
    workers.append(Thread::invoke(strf("m75-submit-{}", i), [&runtime, &readyCount, i]() {
      char buf[16];
      snprintf(buf, sizeof(buf), "p%d", i);
      auto result = runtime.putAuthoritativeLocalPayload({0, 0}, WorldRegionLocalKind::Tiles, token(buf));
      if (result == WorldRegionLocalShadowPayloadResult::Ready
          || result == WorldRegionLocalShadowPayloadResult::Raised
          || result == WorldRegionLocalShadowPayloadResult::Unchanged)
        readyCount.fetch_add(1);
    }));
  }
  for (auto& worker : workers)
    worker.finish();

  EXPECT_EQ(N, readyCount.load());
  auto shadow = runtime.localShadow({0, 0});
  ASSERT_TRUE(shadow);
  // declare + N payloads
  EXPECT_GE(shadow->appliedCommands, static_cast<uint64_t>(N));
  auto payload = runtime.localPayload({0, 0}, WorldRegionLocalKind::Tiles);
  ASSERT_TRUE(payload);
  EXPECT_TRUE(payload->ready);
  EXPECT_GE(payload->payloadRevision, 1u);
}

TEST(WorldRegionM75Test, R02F_BorderPathEquivalenceOnPositions) {
  WorldRegionRuntimeCoordinator runtime(12, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  auto positions = WorldRegionBorderOutline::perimeterPositions(runtime.owners().partition(), {0, 0});
  ASSERT_TRUE(positions);
  ASSERT_FALSE(positions->empty());

  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  List<WorldRegionBorderCell> cells;
  for (auto const& p : *positions)
    cells.append({p, true, 1});
  EXPECT_EQ(runtime.publishAuthoritativeBorder({0, 0}, cells), WorldRegionBorderCaptureResult::Captured);
  auto authBorder = runtime.border({0, 0});
  ASSERT_TRUE(authBorder);

  WorldRegionRuntimeCoordinator skeleton(12, partition());
  ASSERT_EQ(skeleton.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  EXPECT_EQ(skeleton.publishPerimeterSkeleton({0, 0}), WorldRegionBorderCaptureResult::Captured);
  auto skel = skeleton.border({0, 0});
  ASSERT_TRUE(skel);
  EXPECT_EQ(authBorder->cells.size(), skel->cells.size());
  for (size_t i = 0; i < authBorder->cells.size(); ++i)
    EXPECT_EQ(authBorder->cells[i].position, skel->cells[i].position);
}

TEST(WorldRegionM75Test, R02G_RetireAllDiscardsPayloads) {
  WorldRegionRuntimeCoordinator runtime(12, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
      WorldRegionLocalDeclareResult::Declared);
  ASSERT_EQ(runtime.putAuthoritativeLocalPayload({0, 0}, WorldRegionLocalKind::Tiles, token("keep")),
      WorldRegionLocalShadowPayloadResult::Ready);
  EXPECT_TRUE(runtime.localPayload({0, 0}, WorldRegionLocalKind::Tiles));

  runtime.retireAllOwners();
  EXPECT_FALSE(runtime.localPayload({0, 0}, WorldRegionLocalKind::Tiles));
  EXPECT_EQ(WorldRegionLocalShadowPhase::Absent, runtime.localShadowPhase({0, 0}));
}

// --- WT-05 ---

TEST(WorldRegionM75Test, W05A_BarrierRequiresAllOwnersAndJournalCommit) {
  WorldRegionRuntimeCoordinator runtime(13, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.noteInterest({2, 0}, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.promoteAuthoritative({1, 0}), WorldRegionAuthorityPromoteResult::Promoted);

  EXPECT_EQ(runtime.confirmAuthoritativeCheckpoint({0, 0}, 1), WorldRegionCheckpointNoteResult::Noted);
  EXPECT_EQ(runtime.advanceCheckpoint(1), WorldRegionCheckpointAdvanceResult::WaitingOnOwners);
  EXPECT_EQ(runtime.confirmAuthoritativeCheckpoint({1, 0}, 1), WorldRegionCheckpointNoteResult::Noted);
  // Pending journal blocks advance until commit (I03-R1-C).
  EXPECT_EQ(runtime.advanceCheckpoint(1), WorldRegionCheckpointAdvanceResult::WaitingOnOwners);
  EXPECT_EQ(runtime.fakeJournal().commit(), WorldRegionFakeJournalCommitResult::Committed);
  EXPECT_EQ(runtime.advanceCheckpoint(1), WorldRegionCheckpointAdvanceResult::Advanced);
  EXPECT_EQ(1u, runtime.committedCheckpoint());
}

TEST(WorldRegionM75Test, W05B_AuxiliaryPoolCannotApplyKinds) {
  WorldRegionRuntimeCoordinator runtime(13, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  EXPECT_EQ(runtime.auxiliaryDeclareKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
      WorldRegionAuxiliaryRejectResult::RejectedNotOwnerThread);
  EXPECT_GE(runtime.metrics().auxiliaryRejects, 1u);
}

TEST(WorldRegionM75Test, W05C_LegacyModeBlocksAuthoritativePath) {
  WorldRegionRuntimeCoordinator runtime(13, partition());
  EXPECT_EQ(runtime.setRegionalMode(false), WorldRegionModeSwitchResult::Switched);
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  EXPECT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::NotActive);
  EXPECT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::CreationFailed);
  // Legacy harness still works.
  EXPECT_EQ(runtime.declareLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
      WorldRegionLocalDeclareResult::Declared);
  EXPECT_EQ(runtime.auxiliaryDeclareKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
      WorldRegionAuxiliaryRejectResult::RegionalModeOff);
}

TEST(WorldRegionM75Test, W05D_ModeSwitchOnlyOnStableFrontier) {
  WorldRegionRuntimeCoordinator runtime(13, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  EXPECT_EQ(runtime.setRegionalMode(false), WorldRegionModeSwitchResult::RejectedMidCommand);

  EXPECT_EQ(runtime.demoteAuthoritative({0, 0}), WorldRegionAuthorityDemoteResult::Demoted);
  EXPECT_EQ(runtime.setRegionalMode(false), WorldRegionModeSwitchResult::Switched);
  EXPECT_EQ(runtime.setRegionalMode(true), WorldRegionModeSwitchResult::Switched);
  EXPECT_GE(runtime.metrics().modeSwitches, 2u);
}

TEST(WorldRegionM75Test, W05E_StepInterruptBlocksBarrier) {
  WorldRegionRuntimeCoordinator runtime(13, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.noteInterest({2, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.promoteAuthoritative({1, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.confirmAuthoritativeCheckpoint({0, 0}, 1), WorldRegionCheckpointNoteResult::Noted);
  runtime.interruptStep();
  EXPECT_TRUE(runtime.stepInterrupted());
  EXPECT_EQ(runtime.confirmAuthoritativeCheckpoint({1, 0}, 1), WorldRegionCheckpointNoteResult::RegionDraining);
  EXPECT_EQ(runtime.advanceCheckpoint(1), WorldRegionCheckpointAdvanceResult::WaitingOnOwners);
  EXPECT_GE(runtime.metrics().stepInterruptions, 1u);
}

TEST(WorldRegionM75Test, W05F_MetricsReadyConfirmAndBarrier) {
  WorldRegionRuntimeCoordinator runtime(13, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.confirmAuthoritativeCheckpoint({0, 0}, 1), WorldRegionCheckpointNoteResult::Noted);
  EXPECT_EQ(runtime.advanceCheckpoint(1), WorldRegionCheckpointAdvanceResult::WaitingOnOwners);
  EXPECT_EQ(runtime.fakeJournal().commit(), WorldRegionFakeJournalCommitResult::Committed);
  EXPECT_EQ(runtime.advanceCheckpoint(1), WorldRegionCheckpointAdvanceResult::Advanced);
  auto m = runtime.metrics();
  EXPECT_GE(m.readyToConfirm, 1u);
  EXPECT_GE(m.barrierWaits, 1u);
  EXPECT_GE(m.barrierAdvances, 1u);
}

TEST(WorldRegionM75Test, W05G_MultiEpochIsolation) {
  WorldRegionRuntimeCoordinator a(100, partition());
  WorldRegionRuntimeCoordinator b(200, partition());
  ASSERT_EQ(a.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(b.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(a.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(b.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(a.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  ASSERT_EQ(b.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  EXPECT_EQ(100u, a.worldEpoch());
  EXPECT_EQ(200u, b.worldEpoch());
  a.retireAllOwners();
  EXPECT_EQ(0u, a.runningLocalShadowCount());
  EXPECT_EQ(1u, b.runningLocalShadowCount());
  EXPECT_TRUE(b.isAuthoritative({0, 0}));
}

// --- IO-03 R1 apoio ---

TEST(WorldRegionM75Test, I03R1_FakeJournalCrashRejectReplay) {
  WorldRegionFakeJournal journal;
  WorldRegionOwnerIdentity owner{7, 1, {0, 0}};
  EXPECT_EQ(journal.append(owner, 1), WorldRegionFakeJournalAppendResult::Appended);
  EXPECT_EQ(1u, journal.pendingCount());
  journal.crashBeforeCommit();
  EXPECT_EQ(0u, journal.pendingCount());
  EXPECT_EQ(journal.replayPendingOrReject(), WorldRegionFakeJournalReplayResult::Empty);

  EXPECT_EQ(journal.append(owner, 1), WorldRegionFakeJournalAppendResult::Appended);
  EXPECT_EQ(journal.commit(), WorldRegionFakeJournalCommitResult::Committed);
  EXPECT_EQ(1u, journal.committedStep());
  EXPECT_EQ(journal.append(owner, 0), WorldRegionFakeJournalAppendResult::StepRegression);
}

TEST(WorldRegionM75Test, T3_OpaqueStubIdIsNotIdentity) {
  WorldRegionRuntimeCoordinator runtime(14, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  auto identity = *runtime.owners().identity({0, 0});
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  auto shadow = runtime.localShadow({0, 0});
  ASSERT_TRUE(shadow);
  EXPECT_EQ(identity, shadow->owner);
  EXPECT_NE(0u, shadow->stubThreadId);
  EXPECT_NE(shadow->stubThreadId, identity.regionGeneration);
  EXPECT_NE(shadow->stubThreadId, identity.worldEpoch);
}
