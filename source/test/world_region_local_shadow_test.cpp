#include "StarWorldRegionRuntime.hpp"
#include "StarWorldPerformance.hpp"
#include "StarGameTypes.hpp"
#include "StarSectorObjectTick.hpp"

#include "gtest/gtest.h"

#include <atomic>
#include <chrono>
#include <stdexcept>
#include <thread>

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

// F3/OT-457 — product G4: RunSectorStep on LocalShadow owner OS thread (≠ WT).
TEST(WorldRegionLocalShadowTest, F3RunSectorStepOnOwnerThread) {
  EXPECT_EQ(WorldRegionPartition::SectorsPerRegion, 2u);
  WorldRegionRuntimeCoordinator runtime(7, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto wtId = std::this_thread::get_id();
  bool offWt = false;
  uint32_t ticks = 0;
  auto result = runtime.runAuthoritativeSectorStep({0, 0}, [&] {
    offWt = (std::this_thread::get_id() != wtId);
    ++ticks;
    // Ensure busy µs sample is measurable on coarse clocks.
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  });
  EXPECT_EQ(result, WorldRegionSectorStepResult::Applied);
  EXPECT_TRUE(offWt);
  EXPECT_EQ(ticks, 1u);

  auto shadow = runtime.localShadow({0, 0});
  ASSERT_TRUE(shadow);
  EXPECT_GE(shadow->appliedCommands, 1u);

  // OT-479 / sector-perf-parity: owner loop records busy ticks for HUD/LogMap.
  auto samples = runtime.ownerThreadSamples();
  ASSERT_EQ(samples.size(), 1u);
  EXPECT_EQ(samples[0].region, Vec2U(0, 0));
  EXPECT_EQ(samples[0].phase, WorldRegionLocalShadowPhase::Running);
  EXPECT_GE(samples[0].tickCount, 1u);
  EXPECT_GE(samples[0].busyMicroseconds, 1000u);
  EXPECT_EQ(String(worldRegionLocalShadowPhaseName(samples[0].phase)), String("Running"));

  RegionOwnerThreadSnapshot overlayRow;
  overlayRow.name = "RegionLocalShadow-0-0";
  overlayRow.worldId = "test-world";
  overlayRow.phase = worldRegionLocalShadowPhaseName(samples[0].phase);
  overlayRow.busyMicroseconds = samples[0].busyMicroseconds;
  overlayRow.tickCount = samples[0].tickCount;
  overlayRow.busySeconds = 0.01;
  overlayRow.idleSeconds = 0.49;
  RegionOwnerThreadOverlay::publish("test-world", {overlayRow});
  auto published = RegionOwnerThreadOverlay::latest("test-world");
  ASSERT_EQ(published.size(), 1u);
  EXPECT_EQ(published[0].name, String("RegionLocalShadow-0-0"));
  EXPECT_GE(published[0].tickCount, 1u);

  EXPECT_EQ(runtime.runAuthoritativeSectorStep({0, 0}, {}), WorldRegionSectorStepResult::EmptyStep);
  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}

TEST(WorldRegionLocalShadowTest, F3RunSectorStepRequiresOwnerThread) {
  WorldRegionRuntimeCoordinator runtime(7, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  // No startAuthoritativeLocalShadow — ensureLocalShadow will start on demand.
  uint32_t ticks = 0;
  EXPECT_EQ(runtime.runAuthoritativeSectorStep({0, 0}, [&] { ++ticks; }), WorldRegionSectorStepResult::Applied);
  EXPECT_EQ(ticks, 1u);
  EXPECT_EQ(runtime.localShadowPhase({0, 0}), WorldRegionLocalShadowPhase::Running);

  runtime.setLocalShadowCreationAllowed(false);
  WorldRegionRuntimeCoordinator blocked(8, partition());
  ASSERT_EQ(blocked.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(blocked.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  blocked.setLocalShadowCreationAllowed(false);
  EXPECT_EQ(blocked.runAuthoritativeSectorStep({0, 0}, [&] {}), WorldRegionSectorStepResult::OwnerThreadAbsent);
}

// F2 tick-substituta: enqueue async then barrier — caller continues before owner finishes.
TEST(WorldRegionLocalShadowTest, F2AsyncSectorStepBarrierOverlapsCaller) {
  WorldRegionRuntimeCoordinator runtime(9, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto wtId = std::this_thread::get_id();
  std::atomic<bool> ownerStarted{false};
  std::atomic<bool> ownerFinished{false};
  std::atomic<bool> offWt{false};

  auto fence = runtime.enqueueAuthoritativeSectorStep({0, 0}, [&] {
    offWt.store(std::this_thread::get_id() != wtId, std::memory_order_release);
    ownerStarted.store(true, std::memory_order_release);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    ownerFinished.store(true, std::memory_order_release);
  });
  ASSERT_TRUE(fence);

  // Caller must observe progress without having joined yet (≠ enqueueAndWait).
  for (int i = 0; i < 200 && !ownerStarted.load(std::memory_order_acquire); ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  EXPECT_TRUE(ownerStarted.load(std::memory_order_acquire));
  EXPECT_FALSE(ownerFinished.load(std::memory_order_acquire));

  auto result = runtime.waitAuthoritativeSectorStepFence(*fence);
  EXPECT_EQ(result, WorldRegionSectorStepResult::Applied);
  EXPECT_TRUE(ownerFinished.load(std::memory_order_acquire));
  EXPECT_TRUE(offWt.load(std::memory_order_acquire));

  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}

// applyCommand catches a throwing stepFn and leaves the owner able to run the next command.
TEST(WorldRegionLocalShadowTest, ThrowingStepBecomesStepFailedAndOwnerStaysUp) {
  WorldRegionRuntimeCoordinator runtime(11, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  EXPECT_EQ(runtime.runAuthoritativeSectorStep({0, 0}, [] { throw std::runtime_error("step"); }),
      WorldRegionSectorStepResult::StepFailed);

  int saw = 0;
  auto alive = std::make_shared<int>(7);
  EXPECT_EQ(runtime.runAuthoritativeSectorStep({0, 0}, [&] {
    ASSERT_TRUE(alive);
    saw = *alive;
  }), WorldRegionSectorStepResult::Applied);
  EXPECT_EQ(saw, 7);

  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}

// Two region owners run at once. Caller state captured by the step stays live
// until both fences return — applyCommand does not drop the stepFn early.
TEST(WorldRegionLocalShadowTest, AsyncStepsOnTwoRegionsKeepCallerStateUntilFence) {
  WorldRegionRuntimeCoordinator runtime(12, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.noteInterest({2, 0}, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.promoteAuthoritative({1, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({1, 0}), WorldRegionLocalShadowStartResult::Started);

  auto kept = std::make_shared<int>(3);
  std::atomic<int> reads{0};
  auto step = [&] {
    if (kept && *kept == 3)
      reads.fetch_add(1, std::memory_order_relaxed);
  };
  auto left = runtime.enqueueAuthoritativeSectorStep({0, 0}, step);
  auto right = runtime.enqueueAuthoritativeSectorStep({1, 0}, step);
  ASSERT_TRUE(left);
  ASSERT_TRUE(right);
  EXPECT_EQ(runtime.waitAuthoritativeSectorStepFence(*left), WorldRegionSectorStepResult::Applied);
  EXPECT_EQ(runtime.waitAuthoritativeSectorStepFence(*right), WorldRegionSectorStepResult::Applied);
  EXPECT_EQ(reads.load(std::memory_order_relaxed), 2);
  EXPECT_EQ(*kept, 3);

  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({1, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({1, 0}), WorldRegionLocalShadowStopResult::Stopped);
}

// applyCommand keeps the queued std::function, not the caller's object.
// Dropping the caller copy after enqueue must not clear the step.
TEST(WorldRegionLocalShadowTest, AsyncStepSurvivesDroppingCallerFunctor) {
  WorldRegionRuntimeCoordinator runtime(13, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  std::atomic<int> saw{0};
  std::function<void()> caller;
  {
    auto owned = std::make_shared<int>(4);
    caller = [owned, &saw] {
      if (owned && *owned == 4)
        saw.fetch_add(1, std::memory_order_relaxed);
    };
  }
  auto fence = runtime.enqueueAuthoritativeSectorStep({0, 0}, caller);
  ASSERT_TRUE(fence);
  caller = {};
  EXPECT_EQ(runtime.waitAuthoritativeSectorStepFence(*fence), WorldRegionSectorStepResult::Applied);
  EXPECT_EQ(saw.load(std::memory_order_relaxed), 1);

  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}

// A throwing step is caught in applyCommand. The fence stays readable.
TEST(WorldRegionLocalShadowTest, AsyncThrowingStepFenceStillWaits) {
  WorldRegionRuntimeCoordinator runtime(14, partition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities), WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto fence = runtime.enqueueAuthoritativeSectorStep({0, 0}, [] { throw std::runtime_error("lua"); });
  ASSERT_TRUE(fence);
  EXPECT_EQ(runtime.waitAuthoritativeSectorStepFence(*fence), WorldRegionSectorStepResult::StepFailed);

  EXPECT_EQ(runtime.beginAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Joining);
  EXPECT_EQ(runtime.completeAuthoritativeLocalShadowJoin({0, 0}), WorldRegionLocalShadowStopResult::Stopped);
}

// Two worlds must keep two callbacks. The process-global setter is one slot.
TEST(WorldRegionLocalShadowTest, TwoHandoffSlotsDoNotShareCalls) {
  WiringRegionStepHandoffFn ship;
  WiringRegionStepHandoffFn protectorate;
  int shipCalls = 0;
  int protectorateCalls = 0;
  ship = [&](Vec2U const&, std::function<void()>) {
    ++shipCalls;
    return true;
  };
  protectorate = [&](Vec2U const&, std::function<void()>) {
    ++protectorateCalls;
    return true;
  };
  ASSERT_TRUE((bool)ship);
  ASSERT_TRUE((bool)protectorate);
  EXPECT_TRUE(ship(Vec2U(0, 0), [] {}));
  EXPECT_EQ(shipCalls, 1);
  EXPECT_EQ(protectorateCalls, 0);
  EXPECT_TRUE(protectorate(Vec2U(1, 0), [] {}));
  EXPECT_EQ(shipCalls, 1);
  EXPECT_EQ(protectorateCalls, 1);
}
