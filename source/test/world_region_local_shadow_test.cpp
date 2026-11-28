#include "StarWorldRegionRuntime.hpp"
#include "StarGameTypes.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldRegionPartition partition() {
  return WorldRegionPartition(WorldGeometry(256, 128));
}

}

TEST(WorldRegionLocalShadowTest, AuthoritativeWritesRequireOwnerThread) {
  WorldRegionRuntimeCoordinator runtime(5, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  runtime.setLocalShadowCreationAllowed(false);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  EXPECT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
      WorldRegionLocalDeclareResult::OwnerThreadAbsent);
  EXPECT_EQ(WorldRegionLocalShadowPhase::Absent, runtime.localShadowPhase({0, 0}));
}

TEST(WorldRegionLocalShadowTest, OwnerThreadAppliesLocalKindsAndBorder) {
  WorldRegionRuntimeCoordinator runtime(5, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  EXPECT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  EXPECT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::AlreadyRunning);
  EXPECT_EQ(1u, runtime.runningLocalShadowCount());

  EXPECT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0},
                worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)
                    | worldRegionLocalKindMask(WorldRegionLocalKind::Liquids)),
      WorldRegionLocalDeclareResult::Declared);
  EXPECT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Liquids)),
      WorldRegionLocalDeclareResult::Unchanged);
  EXPECT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Collision)),
      WorldRegionLocalDeclareResult::Raised);

  EXPECT_EQ(runtime.publishAuthoritativeBorder({0, 0}, {{{0, 0}, true, 3}}), WorldRegionBorderCaptureResult::Captured);
  EXPECT_EQ(runtime.publishAuthoritativeBorder({0, 0}, {{{200, 0}, true, 1}}),
      WorldRegionBorderCaptureResult::ForeignCell);

  auto shadow = runtime.localShadow({0, 0});
  ASSERT_TRUE(shadow);
  EXPECT_EQ(WorldRegionLocalShadowPhase::Running, shadow->phase);
  EXPECT_NE(0u, shadow->stubThreadId);
  EXPECT_EQ(worldRegionLocalKindMask(WorldRegionLocalKind::Tiles) | worldRegionLocalKindMask(WorldRegionLocalKind::Liquids)
          | worldRegionLocalKindMask(WorldRegionLocalKind::Collision),
      shadow->kinds);
  EXPECT_GE(shadow->stateRevision, 2u);
  EXPECT_GE(shadow->appliedCommands, 3u);
  ASSERT_TRUE(shadow->border);
  EXPECT_EQ(1u, shadow->border->cells.size());
  EXPECT_EQ(Vec2I(0, 0), shadow->border->cells[0].position);

  auto inventory = runtime.localInventory({0, 0});
  ASSERT_TRUE(inventory);
  EXPECT_EQ(shadow->kinds, inventory->kinds);
  auto border = runtime.border({0, 0});
  ASSERT_TRUE(border);
  EXPECT_EQ(1u, border->cells.size());
}

TEST(WorldRegionLocalShadowTest, CheckpointAckThenBarrierAdvance) {
  WorldRegionRuntimeCoordinator runtime(5, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.noteInterest({2, 0}, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.promoteAuthoritative({1, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({1, 0}), WorldRegionLocalShadowStartResult::Started);

  EXPECT_EQ(runtime.confirmAuthoritativeCheckpoint({0, 0}, 1), WorldRegionCheckpointNoteResult::Noted);
  EXPECT_EQ(runtime.advanceCheckpoint(1), WorldRegionCheckpointAdvanceResult::WaitingOnOwners);
  EXPECT_EQ(runtime.confirmAuthoritativeCheckpoint({1, 0}, 1), WorldRegionCheckpointNoteResult::Noted);
  // Pending journal blocks advance until commit (I03-R1-C), matching W05A.
  EXPECT_EQ(runtime.advanceCheckpoint(1), WorldRegionCheckpointAdvanceResult::WaitingOnOwners);
  EXPECT_EQ(runtime.fakeJournal().commit(), WorldRegionFakeJournalCommitResult::Committed);
  EXPECT_EQ(runtime.advanceCheckpoint(1), WorldRegionCheckpointAdvanceResult::Advanced);
  EXPECT_EQ(1u, runtime.committedCheckpoint());

  auto left = runtime.localShadow({0, 0});
  ASSERT_TRUE(left);
  ASSERT_TRUE(left->lastCheckpointStep);
  EXPECT_EQ(1u, *left->lastCheckpointStep);
}

TEST(WorldRegionLocalShadowTest, DrainJoinsLocalShadowWorker) {
  WorldRegionRuntimeCoordinator runtime(5, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  ASSERT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
      WorldRegionLocalDeclareResult::Declared);

  EXPECT_EQ(runtime.releaseInterest({0, 0}), WorldRegionOwnerReleaseResult::DrainStarted);
  EXPECT_FALSE(runtime.isAuthoritative({0, 0}));
  EXPECT_EQ(WorldRegionLocalShadowPhase::Stopped, runtime.localShadowPhase({0, 0}));
  EXPECT_EQ(0u, runtime.runningLocalShadowCount());
}

TEST(WorldRegionLocalShadowTest, OpaqueThreadIdIsNotOwnerIdentity) {
  WorldRegionOwnerRegistry owners(5, partition());
  WorldRegionAuthoritativeOwnerLedger authority(owners);
  WorldRegionOwnerLocalShadowLedger shadows(authority, owners);
  ASSERT_EQ(owners.admit({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionOwnerAdmitResult::Created);
  auto identity = *owners.identity({0, 0});
  ASSERT_EQ(authority.promote(identity), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(shadows.start(identity), WorldRegionLocalShadowStartResult::Started);
  ASSERT_EQ(shadows.submitDeclareKinds(identity, worldRegionLocalKindMask(WorldRegionLocalKind::Wires)),
      WorldRegionLocalDeclareResult::Declared);
  auto snap = shadows.snapshot({0, 0});
  ASSERT_TRUE(snap);
  EXPECT_EQ(identity, snap->owner);
  EXPECT_NE(0u, snap->stubThreadId);
  EXPECT_EQ(shadows.beginJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(shadows.completeJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}
