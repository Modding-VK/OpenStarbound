#include "gtest/gtest.h"

#include "StarJson.hpp"
#include "StarSectorObjectTick.hpp"
#include "StarWorldRegionRuntime.hpp"

#include <thread>

using namespace Star;

namespace {

WorldRegionPartition harnessPartition() {
  return WorldRegionPartition(WorldGeometry(128, 128));
}

Json tipFirePlateThreading() {
  // Mirrors doc/sector-runtime/tipfire-plate-objects-vivo.json worldThreading.
  return JsonObject{
      {"sectorWorkers", 2},
      {"npcShadowWorkers", 0},
      {"regionalSim", "on"},
      {"wiringAdmission", true},
      {"wiringRegionStepHandoff", true},
      {"objectSimAllowlist", JsonArray{}},
      {"regionalSimIntentCap", 64}};
}

} // namespace

class SectorObjectsVivoTipfireTest : public ::testing::Test {
protected:
  void SetUp() override {
    setWiringAdmissionEnabled(false);
    setWiringRegionStepHandoffEnabled(false);
    setWiringRegionStepHandoff({});
  }
  void TearDown() override {
    setWiringAdmissionEnabled(false);
    setWiringRegionStepHandoffEnabled(false);
    setWiringRegionStepHandoff({});
  }
};

// Cap KEEP packaged: omitted keys stay false · tipFIRE plate ON sync · LocalShadow
// BindingId admitOpen fatia #1 (LWV ¬blocker) · dual OFF restore.
TEST_F(SectorObjectsVivoTipfireTest, TipfirePlateJsonOnDualCapKeep) {
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  EXPECT_FALSE((bool)wiringRegionStepHandoff());

  // --- OFF1: empty / packaged worldThreading ---
  syncWiringGatesFromWorldThreadingJson(JsonObject{});
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());

  // --- ON: tipFIRE plate fragment ---
  syncWiringGatesFromWorldThreadingJson(tipFirePlateThreading());
  EXPECT_TRUE(wiringAdmissionEnabled());
  EXPECT_TRUE(wiringRegionStepHandoffEnabled());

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

  // --- OFF2 Cap KEEP restore ---
  syncWiringGatesFromWorldThreadingJson(JsonObject{});
  EXPECT_FALSE(wiringAdmissionEnabled());
  EXPECT_FALSE(wiringRegionStepHandoffEnabled());
  setWiringRegionStepHandoff({});
  EXPECT_FALSE((bool)wiringRegionStepHandoff());
}
