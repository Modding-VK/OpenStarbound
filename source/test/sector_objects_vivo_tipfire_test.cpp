#include "gtest/gtest.h"

#include "StarJson.hpp"
#include "StarMap.hpp"
#include "StarSectorObjectTick.hpp"
#include "StarThread.hpp"
#include "StarWorldRegionRuntime.hpp"

#include <atomic>
#include <chrono>
#include <thread>

using namespace Star;

namespace {

WorldRegionPartition harnessPartition() {
  return WorldRegionPartition(WorldGeometry(128, 128));
}

Json tipFirePlateThreading() {
  // Mirrors doc/sector-runtime/tipfire-plate-objects-vivo.json worldThreading.
  // OT-493: omitted gate keys also default ON (packaged Cap flip).
  return JsonObject{
      {"sectorWorkers", 2},
      {"npcShadowWorkers", 0},
      {"regionalSim", "on"},
      {"wiringAdmission", true},
      {"wiringRegionStepHandoff", true},
      {"objectSimAllowlist", JsonArray{}},
      {"regionalSimIntentCap", 64}};
}

// Explicit opt-out for oráculo / dual-restore (Cap flip packaged empty = ON).
Json packagedWiringGatesOff() {
  return JsonObject{
      {"wiringAdmission", false},
      {"wiringRegionStepHandoff", false},
      {"wiringRegionStepAsyncBarrier", false},
      {"wiringOwnerPhaseAB", false},
      {"wiringResidualSectorOwned", false}};
}

} // namespace

class SectorObjectsVivoTipfireTest : public ::testing::Test {
protected:
  void SetUp() override {
    setWiringAdmissionEnabled(false);
    setWiringRegionStepHandoffEnabled(false);
    setWiringRegionStepAsyncBarrierEnabled(false);
    setWiringOwnerPhaseABEnabled(false);
    setWiringRegionStepHandoff({});
  }
  void TearDown() override {
    setWiringAdmissionEnabled(false);
    setWiringRegionStepHandoffEnabled(false);
    setWiringRegionStepAsyncBarrierEnabled(false);
    setWiringOwnerPhaseABEnabled(false);
    setWiringRegionStepHandoff({});
  }
};

// OT-493 Cap flip: empty packaged worldThreading → gates ON · tipFIRE plate ON ·
// LocalShadow BindingId admitOpen fatia #1 · dual explicit-off restore.
TEST_F(SectorObjectsVivoTipfireTest, TipfirePlateJsonOnDualPackagedOn) {
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE((bool)wiringRegionStepHandoff());

  // --- ON1: empty / packaged worldThreading (Cap flip defaults) ---
  syncWiringGatesFromWorldThreadingJson(JsonObject{});
  EXPECT_TRUE(wiringAdmissionEnabled());
  EXPECT_TRUE(wiringRegionStepHandoffEnabled());
  EXPECT_TRUE(wiringRegionStepAsyncBarrierEnabled());
  EXPECT_TRUE(wiringOwnerPhaseABEnabled());

  // --- ON2: tipFIRE plate fragment (omitted async/F4 keys also ON) ---
  syncWiringGatesFromWorldThreadingJson(tipFirePlateThreading());
  EXPECT_TRUE(wiringAdmissionEnabled());
  EXPECT_TRUE(wiringRegionStepHandoffEnabled());
  EXPECT_TRUE(wiringRegionStepAsyncBarrierEnabled());
  EXPECT_TRUE(wiringOwnerPhaseABEnabled());

  WorldRegionRuntimeCoordinator runtime(31, harnessPartition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto wtId = std::this_thread::get_id();
  bool offWt = false;
  uint32_t handoffCalls = 0;

  setWiringRegionStepHandoff([&](Vec2U const& region, std::function<void()> step) {
    ++handoffCalls;
    auto result = runtime.runAuthoritativeSectorStep(region, std::move(step));
    return result == WorldRegionSectorStepResult::Applied;
  });
  ASSERT_TRUE((bool)wiringRegionStepHandoff());

  // BindingId admitOpen fatia #1: empty prior use ⇒ sectorOwned.
  ScriptBindingUse emptyUse;
  emptyUse.entityId = 42;
  auto admit = admitOpen(/*modeOn=*/true, /*master=*/true, EntityType::Object, emptyUse);
  EXPECT_TRUE(admit.sectorOwned);
  EXPECT_FALSE(admit.residual);

  bool handedOff = wiringRegionStepHandoff()(Vec2U(0, 0), [&] {
    offWt = (std::this_thread::get_id() != wtId);
  });
  EXPECT_TRUE(handedOff);
  EXPECT_EQ(handoffCalls, 1u);
  EXPECT_TRUE(offWt);

  // --- OFF restore: explicit false keys (empty would stay packaged ON) ---
  syncWiringGatesFromWorldThreadingJson(packagedWiringGatesOff());
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE(wiringRegionStepAsyncBarrierEnabled());
  EXPECT_FALSE(wiringOwnerPhaseABEnabled());
  setWiringRegionStepHandoff({});
  EXPECT_FALSE((bool)wiringRegionStepHandoff());
}

// F2 Cap KEEP: wiringRegionStepAsyncBarrier opt-in; enqueue+barrier overlaps caller.
TEST_F(SectorObjectsVivoTipfireTest, F2AsyncBarrierJsonAndEnqueueOverlap) {
  syncWiringGatesFromWorldThreadingJson(JsonObject{
      {"wiringAdmission", true},
      {"wiringRegionStepHandoff", true},
      {"wiringRegionStepAsyncBarrier", true}});
  EXPECT_TRUE(wiringAdmissionEnabled());
  EXPECT_TRUE(wiringRegionStepHandoffEnabled());
  EXPECT_TRUE(wiringRegionStepAsyncBarrierEnabled());

  WorldRegionRuntimeCoordinator runtime(32, harnessPartition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  std::atomic<bool> ownerStarted{false};
  std::atomic<bool> ownerFinished{false};
  Maybe<WorldRegionOwnerLocalShadowLedger::SectorStepFence> pending;

  setWiringRegionStepHandoff([&](Vec2U const& region, std::function<void()> step) {
    if (!wiringRegionStepAsyncBarrierEnabled())
      return false;
    auto fence = runtime.enqueueAuthoritativeSectorStep(region, std::move(step));
    if (!fence)
      return false;
    pending = *fence;
    return true;
  });

  bool handedOff = wiringRegionStepHandoff()(Vec2U(0, 0), [&] {
    ownerStarted.store(true, std::memory_order_release);
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
    ownerFinished.store(true, std::memory_order_release);
  });
  EXPECT_TRUE(handedOff);
  ASSERT_TRUE(pending);

  for (int i = 0; i < 200 && !ownerStarted.load(std::memory_order_acquire); ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  EXPECT_TRUE(ownerStarted.load(std::memory_order_acquire));
  EXPECT_FALSE(ownerFinished.load(std::memory_order_acquire));

  EXPECT_EQ(runtime.waitAuthoritativeSectorStepFence(*pending), WorldRegionSectorStepResult::Applied);
  EXPECT_TRUE(ownerFinished.load(std::memory_order_acquire));

  syncWiringGatesFromWorldThreadingJson(packagedWiringGatesOff());
  EXPECT_FALSE(wiringRegionStepAsyncBarrierEnabled());
  setWiringRegionStepHandoff({});
}

// F3: handoff fan-out is per logical region (2×2), not first-hit only.
TEST_F(SectorObjectsVivoTipfireTest, F3MultiRegionHandoffPartitionsOwners) {
  syncWiringGatesFromWorldThreadingJson(JsonObject{
      {"wiringAdmission", true},
      {"wiringRegionStepHandoff", true},
      {"wiringRegionStepAsyncBarrier", true}});

  WorldRegionRuntimeCoordinator runtime(33, harnessPartition());
  // Two distinct logical regions: physical sectors (0,0) and (2,0) → regions (0,0)/(1,0).
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.noteInterest({2, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.promoteAuthoritative({1, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({1, 0}), WorldRegionLocalShadowStartResult::Started);

  HashMap<Vec2U, uint32_t> handoffCounts;
  List<WorldRegionOwnerLocalShadowLedger::SectorStepFence> fences;
  Mutex fenceMutex;

  setWiringRegionStepHandoff([&](Vec2U const& region, std::function<void()> step) {
    {
      MutexLocker lock(fenceMutex);
      handoffCounts[region] += 1;
    }
    auto fence = runtime.enqueueAuthoritativeSectorStep(region, std::move(step));
    if (!fence)
      return false;
    MutexLocker lock(fenceMutex);
    fences.append(*fence);
    return true;
  });

  // Simulate F3 WorldServer fan-out: one handoff per region.
  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(0, 0), [] {}));
  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(1, 0), [] {}));
  EXPECT_EQ(handoffCounts.size(), 2u);
  EXPECT_EQ(handoffCounts[Vec2U(0, 0)], 1u);
  EXPECT_EQ(handoffCounts[Vec2U(1, 0)], 1u);
  ASSERT_EQ(fences.size(), 2u);
  for (auto const& fence : fences)
    EXPECT_EQ(runtime.waitAuthoritativeSectorStepFence(fence), WorldRegionSectorStepResult::Applied);

  syncWiringGatesFromWorldThreadingJson(packagedWiringGatesOff());
  setWiringRegionStepHandoff({});
}

// F4: wiringOwnerPhaseAB packaged ON (OT-493); owner step may run phaseAB off-WT.
TEST_F(SectorObjectsVivoTipfireTest, F4OwnerPhaseABJsonGate) {
  syncWiringGatesFromWorldThreadingJson(packagedWiringGatesOff());
  EXPECT_FALSE(wiringOwnerPhaseABEnabled());

  syncWiringGatesFromWorldThreadingJson(JsonObject{
      {"wiringAdmission", true},
      {"wiringRegionStepHandoff", true},
      {"wiringRegionStepAsyncBarrier", true},
      {"wiringOwnerPhaseAB", true}});
  EXPECT_TRUE(wiringAdmissionEnabled());
  EXPECT_TRUE(wiringRegionStepHandoffEnabled());
  EXPECT_TRUE(wiringRegionStepAsyncBarrierEnabled());
  EXPECT_TRUE(wiringOwnerPhaseABEnabled());

  WorldRegionRuntimeCoordinator runtime(34, harnessPartition());
  ASSERT_EQ(runtime.noteInterest({0, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(runtime.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(runtime.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  auto wtId = std::this_thread::get_id();
  std::atomic<bool> phaseOffWt{false};
  Maybe<WorldRegionOwnerLocalShadowLedger::SectorStepFence> pending;

  setWiringRegionStepHandoff([&](Vec2U const& region, std::function<void()> step) {
    auto fence = runtime.enqueueAuthoritativeSectorStep(region, std::move(step));
    if (!fence)
      return false;
    pending = *fence;
    return true;
  });

  EXPECT_TRUE(wiringRegionStepHandoff()(Vec2U(0, 0), [&] {
    // Stand-in for RegionOwner phaseAB body (product hooks run inside WS).
    phaseOffWt.store(std::this_thread::get_id() != wtId, std::memory_order_release);
  }));
  ASSERT_TRUE(pending);
  EXPECT_EQ(runtime.waitAuthoritativeSectorStepFence(*pending), WorldRegionSectorStepResult::Applied);
  EXPECT_TRUE(phaseOffWt.load(std::memory_order_acquire));

  syncWiringGatesFromWorldThreadingJson(packagedWiringGatesOff());
  EXPECT_FALSE(wiringOwnerPhaseABEnabled());
  setWiringRegionStepHandoff({});
}
