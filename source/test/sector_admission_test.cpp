#include "gtest/gtest.h"

#include "StarSectorObjectTick.hpp"
#include "StarRegionalSim.hpp"

using namespace Star;

class SectorAdmissionTest : public ::testing::Test {
protected:
  void SetUp() override { setWiringAdmissionEnabled(false); }
  void TearDown() override { setWiringAdmissionEnabled(false); }
};

TEST_F(SectorAdmissionTest, DefaultFlagOff) {
  EXPECT_FALSE(wiringAdmissionEnabled());
}

// D3 — Unsupported (harness maps liquidAlongLine → BindingId::Unsupported). No name branch.
TEST_F(SectorAdmissionTest, D3UnsupportedResidual) {
  ScriptBindingUse use;
  use.entityId = 99;
  use.used = {BindingId::GetInputLevel, BindingId::Unsupported};
  auto d = admitOpen(true, true, EntityType::Object, use);
  EXPECT_FALSE(d.sectorOwned);
  EXPECT_TRUE(d.residual);
}

// D4 — protocol-only use → sectorOwned. admitOpen never consults isHardDenied.
// Direct isHardDenied probe uses the same name constant as regional_sim_p4_test / O2.
TEST_F(SectorAdmissionTest, D4ProtocolOwnedIgnoresHardDeniedName) {
  static char const* const kDeniedName = "network_router";
  EXPECT_TRUE(ObjectSimAllowlist::isHardDenied(kDeniedName));

  ScriptBindingUse use;
  use.entityId = 1;
  use.used = {BindingId::GetInputLevel, BindingId::GetOutputLevel};
  auto d = admitOpen(true, true, EntityType::Object, use);
  EXPECT_TRUE(d.sectorOwned);
  EXPECT_FALSE(d.residual);
}

TEST_F(SectorAdmissionTest, EmptyUsedFirstStepOwned) {
  ScriptBindingUse use;
  use.entityId = 2;
  auto d = admitOpen(true, true, EntityType::Object, use);
  EXPECT_TRUE(d.sectorOwned);
  EXPECT_FALSE(d.residual);
}

TEST_F(SectorAdmissionTest, ModeOffBothFalse) {
  ScriptBindingUse use;
  use.used = {BindingId::GetInputLevel};
  auto d = admitOpen(false, true, EntityType::Object, use);
  EXPECT_FALSE(d.sectorOwned);
  EXPECT_FALSE(d.residual);
}

TEST_F(SectorAdmissionTest, SlaveNotOwned) {
  ScriptBindingUse use;
  use.used = {BindingId::SpawnItem};
  auto d = admitOpen(true, false, EntityType::Object, use);
  EXPECT_FALSE(d.sectorOwned);
  EXPECT_FALSE(d.residual);
}

TEST_F(SectorAdmissionTest, NonObjectNotOwned) {
  ScriptBindingUse use;
  use.used = {BindingId::Query};
  auto d = admitOpen(true, true, EntityType::Npc, use);
  EXPECT_FALSE(d.sectorOwned);
  EXPECT_FALSE(d.residual);
}

TEST_F(SectorAdmissionTest, HarnessFlagToggle) {
  EXPECT_FALSE(wiringAdmissionEnabled());
  setWiringAdmissionEnabled(true);
  EXPECT_TRUE(wiringAdmissionEnabled());
  setWiringAdmissionEnabled(false);
  EXPECT_FALSE(wiringAdmissionEnabled());
}

// D1/D2/D5/D6 need etapa 11 graph.json + composition harness — blocked until #11 green.
TEST_F(SectorAdmissionTest, BlockedOnEtapa11FixtureDocumented) {
  SUCCEED() << "D1/D2/D5/D6 deferred: source/test/fixtures/sector_mod_load/graph.json "
                "not in tip; ¬W-admit-2 / ¬W-ws-4 until etapa 11 accept";
}
