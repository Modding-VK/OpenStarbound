#include "gtest/gtest.h"

#include "StarGameTypes.hpp"
#include "StarSectorObjectTick.hpp"
#include "StarWorldRegionRuntime.hpp"

#include <atomic>
#include <thread>

using namespace Star;

namespace {

WorldRegionPartition harnessPartition() {
  return WorldRegionPartition(WorldGeometry(256, 128));
}

} // namespace

// ≥10 ladder — admit vivo harness: carga (FakeStorage install) → create owner.
// Path-free vs F5e/f/g · ¬WS · ¬StarObject · ¬etapa12 · dual Cap flip.
TEST(SectorAdmitVivoTest, F10AdmitVivoCargaCreateOwnerDualKeep) {
  // OT-493 Cap flip: omitted packaged keys default ON.
  syncWiringGatesFromWorldThreadingJson(JsonObject{});
  EXPECT_TRUE(wiringAdmissionEnabled());
  EXPECT_TRUE(wiringRegionStepHandoffEnabled());

  // --- Off / creation denied: no owner mint ---
  {
    WorldRegionRuntimeCoordinator denied(10, harnessPartition(), /*creationAllowed=*/false,
        /*regionalMode=*/true, /*requireInstalledSectors=*/true);
    ASSERT_EQ(denied.fakeStorage().installSector({0, 0}), WorldRegionFakeStorageInstallResult::Installed);
    EXPECT_EQ(denied.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles),
        WorldRegionRuntimeInterestResult::CreationFailed);
    EXPECT_EQ(0u, denied.ownerCount());
  }

  // --- On path: Queued ≠ create · ¬carga ⇒ not installed · carga⇒Created ---
  WorldRegionRuntimeCoordinator runtime(10, harnessPartition(), /*creationAllowed=*/true,
      /*regionalMode=*/true, /*requireInstalledSectors=*/true);

  EXPECT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Queued),
      WorldRegionRuntimeInterestResult::IgnoredQueued);
  EXPECT_EQ(0u, runtime.ownerCount());

  EXPECT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles),
      WorldRegionRuntimeInterestResult::SectorNotInstalled);
  EXPECT_EQ(0u, runtime.ownerCount());

  ASSERT_EQ(runtime.fakeStorage().installSector({0, 0}), WorldRegionFakeStorageInstallResult::Installed);
  EXPECT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Tiles),
      WorldRegionRuntimeInterestResult::Noted);
  EXPECT_EQ(1u, runtime.ownerCount());
  auto owner = runtime.activeOwner({0, 0});
  ASSERT_TRUE(owner);
  EXPECT_EQ(Vec2U(0, 0), owner->region);
  EXPECT_EQ(10u, owner->worldEpoch);

  // Entities raise on same region — still one owner (enqueue≠second create).
  EXPECT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  EXPECT_EQ(1u, runtime.ownerCount());

  // Product LocalShadow owner thread runs a step (vivo ≠ unit registry alone).
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto wtId = std::this_thread::get_id();
  std::atomic<bool> ranOnOwner{false};
  auto stepResult = runtime.runAuthoritativeSectorStep({0, 0}, [&] {
    ranOnOwner = (std::this_thread::get_id() != wtId);
  });
  EXPECT_EQ(stepResult, WorldRegionSectorStepResult::Applied);
  EXPECT_TRUE(ranOnOwner.load());
  EXPECT_TRUE(runtime.isAuthoritative({0, 0}));

  // --- Re-off: new runtime with creation denied · explicit gate opt-out ---
  WorldRegionRuntimeCoordinator reOff(11, harnessPartition(), /*creationAllowed=*/false,
      /*regionalMode=*/true, /*requireInstalledSectors=*/true);
  ASSERT_EQ(reOff.fakeStorage().installSector({2, 0}), WorldRegionFakeStorageInstallResult::Installed);
  EXPECT_EQ(reOff.noteInterest({2, 0}, WorldRegionMemberLevel::Tiles),
      WorldRegionRuntimeInterestResult::CreationFailed);
  EXPECT_EQ(0u, reOff.ownerCount());

  syncWiringGatesFromWorldThreadingJson(JsonObject{
      {"wiringAdmission", false},
      {"wiringRegionStepHandoff", false},
      {"wiringRegionStepAsyncBarrier", false},
      {"wiringOwnerPhaseAB", false},
      {"wiringResidualSectorOwned", false}});
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
}

TEST(SectorAdmitVivoTest, F10QueuedNeverCreatesEvenWithoutInstallGate) {
  WorldRegionRuntimeCoordinator runtime(12, harnessPartition());
  EXPECT_EQ(runtime.noteInterest({1, 0}, WorldRegionMemberLevel::Queued),
      WorldRegionRuntimeInterestResult::IgnoredQueued);
  EXPECT_EQ(0u, runtime.ownerCount());
  EXPECT_FALSE(runtime.activeOwner({0, 0}));
}
