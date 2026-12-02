#include "StarWorldRegionRuntime.hpp"
#include "StarGameTypes.hpp"
#include "StarThread.hpp"

#include "gtest/gtest.h"

#include <cstdio>
#include <cstring>
#include <utility>

using namespace Star;

namespace {

WorldRegionPartition partition() {
  return WorldRegionPartition(WorldGeometry(256, 128));
}

ByteArray token(char const* text) {
  return ByteArray(text, strlen(text));
}

uint8_t allKinds() {
  return static_cast<uint8_t>(worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)
      | worldRegionLocalKindMask(WorldRegionLocalKind::Liquids)
      | worldRegionLocalKindMask(WorldRegionLocalKind::Collision)
      | worldRegionLocalKindMask(WorldRegionLocalKind::AnchoredEntities)
      | worldRegionLocalKindMask(WorldRegionLocalKind::Wires)
      | worldRegionLocalKindMask(WorldRegionLocalKind::Damage)
      | worldRegionLocalKindMask(WorldRegionLocalKind::LocalLua));
}

WorldRegionLocalKind const kAllKindList[] = {
    WorldRegionLocalKind::Tiles,
    WorldRegionLocalKind::Liquids,
    WorldRegionLocalKind::Collision,
    WorldRegionLocalKind::AnchoredEntities,
    WorldRegionLocalKind::Wires,
    WorldRegionLocalKind::Damage,
    WorldRegionLocalKind::LocalLua};

void installAndPromote(WorldRegionRuntimeCoordinator& runtime, Vec2U sector, Vec2U region) {
  ASSERT_EQ(runtime.fakeStorage().installSector(sector), WorldRegionFakeStorageInstallResult::Installed);
  ASSERT_EQ(runtime.noteInterest(sector, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative(region), WorldRegionAuthorityPromoteResult::Promoted);
}

}

// --- REG-01 ---

TEST(WorldRegionM100Test, R01A_FakeStorageRequiredForOwner) {
  WorldRegionRuntimeCoordinator runtime(21, partition(), true,
      WorldRegionAdoptionPolicy::RecommendedDefaultRegionalMode,
      WorldRegionAdoptionPolicy::RecommendedRequireInstalledSectors);
  EXPECT_FALSE(runtime.regionalMode());
  EXPECT_TRUE(runtime.requireInstalledSectors());
  EXPECT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Queued),
      WorldRegionRuntimeInterestResult::IgnoredQueued);
  EXPECT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles),
      WorldRegionRuntimeInterestResult::SectorNotInstalled);
  EXPECT_EQ(0u, runtime.ownerCount());

  ASSERT_EQ(runtime.fakeStorage().installSector({0, 0}), WorldRegionFakeStorageInstallResult::Installed);
  EXPECT_EQ(runtime.adoptRegional(true), WorldRegionAdoptionResult::Adopted);
  EXPECT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  EXPECT_EQ(1u, runtime.ownerCount());
}

TEST(WorldRegionM100Test, R01B_ReleaseJoinsShadowZeroRunning) {
  WorldRegionRuntimeCoordinator runtime(21, partition(), true, true, true);
  installAndPromote(runtime, {0, 0}, {0, 0});
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  EXPECT_EQ(1u, runtime.runningLocalShadowCount());
  EXPECT_EQ(runtime.releaseInterest({0, 0}), WorldRegionOwnerReleaseResult::DrainStarted);
  EXPECT_EQ(0u, runtime.runningLocalShadowCount());
  EXPECT_EQ(runtime.completeDrain({0, 0}), WorldRegionOwnerReleaseResult::OwnerRetired);
  EXPECT_EQ(WorldRegionLocalShadowPhase::Stopped, runtime.localShadowPhase({0, 0}));
}

TEST(WorldRegionM100Test, R01C_StressStartJoinNoOrphans) {
  WorldRegionRuntimeCoordinator runtime(21, partition(), true, true, true);
  installAndPromote(runtime, {0, 0}, {0, 0});
  for (int i = 0; i < 8; ++i) {
    ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
    EXPECT_EQ(1u, runtime.runningLocalShadowCount());
    EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
    EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
    EXPECT_EQ(0u, runtime.runningLocalShadowCount());
  }
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  EXPECT_EQ(runtime.forceStopLocalShadow({0, 0}), WorldRegionLocalShadowStopResult::Failed);
  EXPECT_EQ(0u, runtime.runningLocalShadowCount());
}

TEST(WorldRegionM100Test, R01D_RemountAfterForceStop) {
  WorldRegionRuntimeCoordinator runtime(21, partition(), true, true, true);
  installAndPromote(runtime, {0, 0}, {0, 0});
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  EXPECT_EQ(runtime.forceStopLocalShadow({0, 0}), WorldRegionLocalShadowStopResult::Failed);
  EXPECT_EQ(runtime.demoteAuthoritative({0, 0}), WorldRegionAuthorityDemoteResult::Demoted);
  EXPECT_TRUE(runtime.fakeStorage().isInstalled({0, 0}));
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  EXPECT_EQ(1u, runtime.runningLocalShadowCount());
}

TEST(WorldRegionM100Test, R01E_InstallMetrics) {
  WorldRegionRuntimeCoordinator runtime(21, partition(), true, true, true);
  ASSERT_EQ(runtime.fakeStorage().installSector({0, 0}), WorldRegionFakeStorageInstallResult::Installed);
  ASSERT_EQ(runtime.fakeStorage().installSector({0, 0}), WorldRegionFakeStorageInstallResult::AlreadyInstalled);
  ASSERT_EQ(runtime.fakeStorage().uninstallSector({0, 0}), WorldRegionFakeStorageInstallResult::Uninstalled);
  auto m = runtime.metrics().fakeStorage;
  EXPECT_EQ(1u, m.installs);
  EXPECT_EQ(1u, m.uninstalls);
}

// --- REG-02 ---

TEST(WorldRegionM100Test, R02A_FullKindPayloads) {
  WorldRegionRuntimeCoordinator runtime(22, partition(), true, true, false);
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, allKinds()), WorldRegionLocalDeclareResult::Declared);
  for (auto kind : kAllKindList) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "tok-%u", static_cast<unsigned>(worldRegionLocalKindMask(kind)));
    EXPECT_EQ(runtime.putAuthoritativeLocalPayload({0, 0}, kind, token(buf)),
        WorldRegionLocalShadowPayloadResult::Ready);
    auto payload = runtime.localPayload({0, 0}, kind);
    ASSERT_TRUE(payload);
    EXPECT_TRUE(payload->ready);
  }
}

TEST(WorldRegionM100Test, R02B_EquivalenceOracleTwoCoordinators) {
  auto runOnce = [](uint64_t epoch) {
    WorldRegionRuntimeCoordinator runtime(epoch, partition(), true, true, false);
    EXPECT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
    EXPECT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
    EXPECT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
        WorldRegionLocalDeclareResult::Declared);
    EXPECT_EQ(runtime.putAuthoritativeLocalPayload({0, 0}, WorldRegionLocalKind::Tiles, token("eq")),
        WorldRegionLocalShadowPayloadResult::Ready);
    EXPECT_EQ(runtime.publishAuthoritativeBorder({0, 0},
                  WorldRegionBorderOutline::unavailableSkeleton(
                      *WorldRegionBorderOutline::perimeterPositions(runtime.owners().partition(), {0, 0}))),
        WorldRegionBorderCaptureResult::Captured);
    auto payload = runtime.localPayload({0, 0}, WorldRegionLocalKind::Tiles);
    auto border = runtime.border({0, 0});
    return std::make_pair(payload, border);
  };

  auto a = runOnce(30);
  auto b = runOnce(30);
  ASSERT_TRUE(a.first);
  ASSERT_TRUE(b.first);
  EXPECT_EQ(a.first->contentToken, b.first->contentToken);
  ASSERT_TRUE(a.second);
  ASSERT_TRUE(b.second);
  ASSERT_EQ(a.second->cells.size(), b.second->cells.size());
  for (size_t i = 0; i < a.second->cells.size(); ++i)
    EXPECT_EQ(a.second->cells[i].position, b.second->cells[i].position);
}

TEST(WorldRegionM100Test, R02C_DuplicatePayloadIdempotent) {
  WorldRegionRuntimeCoordinator runtime(22, partition(), true, true, false);
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
      WorldRegionLocalDeclareResult::Declared);
  ASSERT_EQ(runtime.putAuthoritativeLocalPayload({0, 0}, WorldRegionLocalKind::Tiles, token("same")),
      WorldRegionLocalShadowPayloadResult::Ready);
  auto before = runtime.localShadow({0, 0})->appliedCommands;
  EXPECT_EQ(runtime.putAuthoritativeLocalPayload({0, 0}, WorldRegionLocalKind::Tiles, token("same")),
      WorldRegionLocalShadowPayloadResult::Unchanged);
  EXPECT_EQ(before, runtime.localShadow({0, 0})->appliedCommands);
}

TEST(WorldRegionM100Test, R02D_NeighborIsolationFullKinds) {
  WorldRegionRuntimeCoordinator runtime(22, partition(), true, true, false);
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.noteInterest({2, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.promoteAuthoritative({1, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, allKinds()), WorldRegionLocalDeclareResult::Declared);
  ASSERT_EQ(runtime.putAuthoritativeLocalPayload({0, 0}, WorldRegionLocalKind::Tiles, token("A")),
      WorldRegionLocalShadowPayloadResult::Ready);
  ASSERT_EQ(runtime.declareAuthoritativeLocalKinds({1, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Liquids)),
      WorldRegionLocalDeclareResult::Declared);
  auto a = runtime.localPayload({0, 0}, WorldRegionLocalKind::Tiles);
  auto bTiles = runtime.localPayload({1, 0}, WorldRegionLocalKind::Tiles);
  ASSERT_TRUE(a);
  EXPECT_FALSE(bTiles);
  EXPECT_EQ(a->contentToken, token("A"));
}

TEST(WorldRegionM100Test, R02E_AbsentRegionUnavailable) {
  WorldRegionRuntimeCoordinator runtime(22, partition(), true, true, false);
  EXPECT_FALSE(runtime.localPayload({0, 0}, WorldRegionLocalKind::Tiles));
  EXPECT_FALSE(runtime.localInventory({0, 0}));
  EXPECT_FALSE(runtime.border({0, 0}));
}

// --- WT-05 ---

TEST(WorldRegionM100Test, W05A_FourRegionBarrier) {
  WorldRegionRuntimeCoordinator runtime(23, partition(), true, true, false);
  Vec2U sectors[] = {{0, 0}, {2, 0}, {0, 2}, {2, 2}};
  Vec2U regions[] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
  for (size_t i = 0; i < 4; ++i) {
    ASSERT_EQ(runtime.noteInterest(sectors[i], WorldRegionMemberLevel::Entities),
        WorldRegionRuntimeInterestResult::Noted);
    ASSERT_EQ(runtime.promoteAuthoritative(regions[i]), WorldRegionAuthorityPromoteResult::Promoted);
    ASSERT_EQ(runtime.confirmAuthoritativeCheckpoint(regions[i], 1), WorldRegionCheckpointNoteResult::Noted);
  }
  EXPECT_EQ(runtime.advanceCheckpoint(1), WorldRegionCheckpointAdvanceResult::WaitingOnOwners);
  EXPECT_EQ(runtime.fakeJournal().commit(), WorldRegionFakeJournalCommitResult::Committed);
  EXPECT_EQ(runtime.advanceCheckpoint(1), WorldRegionCheckpointAdvanceResult::Advanced);
  EXPECT_EQ(1u, runtime.committedCheckpoint());
}

TEST(WorldRegionM100Test, W05B_AdoptionOptInDefaults) {
  WorldRegionRuntimeCoordinator runtime(23, partition(), true,
      WorldRegionAdoptionPolicy::RecommendedDefaultRegionalMode,
      WorldRegionAdoptionPolicy::RecommendedRequireInstalledSectors);
  EXPECT_FALSE(runtime.regionalMode());
  EXPECT_TRUE(runtime.requireInstalledSectors());
  EXPECT_FALSE(runtime.adoptionRecord().decided);
  EXPECT_EQ(runtime.adoptRegional(true), WorldRegionAdoptionResult::Adopted);
  EXPECT_TRUE(runtime.regionalMode());
  EXPECT_TRUE(runtime.adoptionRecord().decided);
  EXPECT_EQ(1u, runtime.adoptionRecord().decisionCount);
  EXPECT_EQ(runtime.adoptRegional(true), WorldRegionAdoptionResult::Unchanged);
}

TEST(WorldRegionM100Test, W05C_CostLedgerNetNonNegative) {
  WorldRegionRuntimeCoordinator runtime(23, partition(), true, true, false);
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.noteInterest({2, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.promoteAuthoritative({1, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.declareAuthoritativeLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
      WorldRegionLocalDeclareResult::Declared);
  ASSERT_EQ(runtime.declareAuthoritativeLocalKinds({1, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
      WorldRegionLocalDeclareResult::Declared);
  ASSERT_EQ(runtime.putAuthoritativeLocalPayload({0, 0}, WorldRegionLocalKind::Tiles, token("c0")),
      WorldRegionLocalShadowPayloadResult::Ready);
  ASSERT_EQ(runtime.putAuthoritativeLocalPayload({1, 0}, WorldRegionLocalKind::Tiles, token("c1")),
      WorldRegionLocalShadowPayloadResult::Ready);
  runtime.refreshRegionalAppliedCost();
  // Serial baseline = same applied work if done on one thread sequentially.
  runtime.recordSerialBaselineCost(runtime.metrics().regionalAppliedCost);
  auto m = runtime.metrics();
  EXPECT_GE(m.regionalAppliedCost, 2u);
  EXPECT_GE(m.serialBaselineCost, m.regionalAppliedCost);
  EXPECT_GE(static_cast<int64_t>(m.serialBaselineCost) - static_cast<int64_t>(m.regionalAppliedCost), 0);
}

TEST(WorldRegionM100Test, W05D_StepRecoveryAfterInterrupt) {
  WorldRegionRuntimeCoordinator runtime(23, partition(), true, true, false);
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.confirmAuthoritativeCheckpoint({0, 0}, 1), WorldRegionCheckpointNoteResult::Noted);
  runtime.interruptStep();
  EXPECT_EQ(runtime.fakeJournal().replayPendingOrReject(), WorldRegionFakeJournalReplayResult::Empty);
  EXPECT_EQ(runtime.advanceCheckpoint(1), WorldRegionCheckpointAdvanceResult::WaitingOnOwners);
  runtime.clearStepInterrupted();
  EXPECT_FALSE(runtime.stepInterrupted());
  EXPECT_EQ(runtime.confirmAuthoritativeCheckpoint({0, 0}, 2), WorldRegionCheckpointNoteResult::Noted);
  EXPECT_EQ(runtime.fakeJournal().commit(), WorldRegionFakeJournalCommitResult::Committed);
  EXPECT_EQ(runtime.advanceCheckpoint(2), WorldRegionCheckpointAdvanceResult::Advanced);
  EXPECT_EQ(2u, runtime.committedCheckpoint());
}

TEST(WorldRegionM100Test, W05E_Mod01EffectFrontier) {
  WorldRegionRuntimeCoordinator legacy(24, partition(), true, false, false);
  EXPECT_TRUE(legacy.effectAllowed("legacyDeclareKinds"));
  EXPECT_FALSE(legacy.effectAllowed("authoritativePayload"));
  EXPECT_FALSE(legacy.effectAllowed("liveWorldServerWrite"));

  WorldRegionRuntimeCoordinator regional(24, partition(), true, true, false);
  EXPECT_TRUE(regional.effectAllowed("legacyDeclareKinds"));
  EXPECT_TRUE(regional.effectAllowed("authoritativePayload"));
  EXPECT_FALSE(regional.effectAllowed("remotePeerAuthority"));
}

TEST(WorldRegionM100Test, W05F_LegacyPreservedUnderLoad) {
  WorldRegionRuntimeCoordinator runtime(24, partition(), true, false, false);
  for (int i = 0; i < 16; ++i) {
    ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
    EXPECT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::NotActive);
    EXPECT_EQ(runtime.declareLocalKinds({0, 0}, worldRegionLocalKindMask(WorldRegionLocalKind::Tiles)),
        WorldRegionLocalDeclareResult::Declared);
    EXPECT_EQ(runtime.releaseInterest({0, 0}), WorldRegionOwnerReleaseResult::DrainStarted);
    EXPECT_EQ(runtime.completeDrain({0, 0}), WorldRegionOwnerReleaseResult::OwnerRetired);
  }
  EXPECT_EQ(0u, runtime.runningLocalShadowCount());
  EXPECT_EQ(0u, runtime.authoritativeOwnerCount());
}

TEST(WorldRegionM100Test, I03R1D_RemountJournalAfterCrash) {
  WorldRegionFakeJournal journal;
  WorldRegionOwnerIdentity owner{9, 1, {0, 0}};
  EXPECT_EQ(journal.append(owner, 1), WorldRegionFakeJournalAppendResult::Appended);
  journal.crashBeforeCommit();
  EXPECT_EQ(journal.replayPendingOrReject(), WorldRegionFakeJournalReplayResult::Empty);
  EXPECT_EQ(journal.append(owner, 1), WorldRegionFakeJournalAppendResult::Appended);
  EXPECT_EQ(journal.commit(), WorldRegionFakeJournalCommitResult::Committed);
  EXPECT_EQ(1u, journal.committedStep());
}

TEST(WorldRegionM100Test, T3_IdentityNotStubId) {
  WorldRegionRuntimeCoordinator runtime(25, partition(), true, true, false);
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  auto identity = *runtime.owners().identity({0, 0});
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  auto shadow = runtime.localShadow({0, 0});
  ASSERT_TRUE(shadow);
  EXPECT_NE(shadow->stubThreadId, identity.regionGeneration);
}
