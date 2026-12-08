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

TEST_F(SectorAdmissionTest, NoteBindingUseDedupes) {
  ScriptBindingUse use;
  use.entityId = 7;
  noteBindingUse(use, BindingId::GetInputLevel);
  noteBindingUse(use, BindingId::GetInputLevel);
  noteBindingUse(use, BindingId::ConnectWire);
  ASSERT_EQ(use.used.size(), 2u);
  EXPECT_EQ(use.used[0], BindingId::GetInputLevel);
  EXPECT_EQ(use.used[1], BindingId::ConnectWire);
}

TEST_F(SectorAdmissionTest, ClassifyPartitionsAndResidualDenied) {
  List<AdmissionClassifyInput> inputs;

  AdmissionClassifyInput owned;
  owned.use.entityId = 1;
  owned.use.used = {BindingId::GetInputLevel, BindingId::ExportPublic};
  inputs.append(owned);

  AdmissionClassifyInput residual;
  residual.use.entityId = 2;
  // Harness maps liquidAlongLine → Unsupported (no name branch in admitOpen).
  noteBindingUse(residual.use, BindingId::Unsupported);
  inputs.append(residual);

  AdmissionClassifyInput slave;
  slave.master = false;
  slave.use.entityId = 3;
  slave.use.used = {BindingId::SpawnItem};
  inputs.append(slave);

  auto off = classifyOpenAdmissions(false, inputs);
  EXPECT_EQ(off.sectorOwnedIds.size(), 0u);
  EXPECT_EQ(off.residualIds.size(), 0u);
  EXPECT_EQ(off.residualDenied, 0u);

  auto on = classifyOpenAdmissions(true, inputs);
  ASSERT_EQ(on.sectorOwnedIds.size(), 1u);
  EXPECT_EQ(on.sectorOwnedIds[0], 1);
  ASSERT_EQ(on.residualIds.size(), 1u);
  EXPECT_EQ(on.residualIds[0], 2);
  EXPECT_EQ(on.residualDenied, 1u);
}

// D1/D2/D5/D6 need etapa 11 graph.json + composition harness — blocked until #11 green.
TEST_F(SectorAdmissionTest, BlockedOnEtapa11FixtureDocumented) {
  SUCCEED() << "D1/D2/D5/D6 deferred: source/test/fixtures/sector_mod_load/graph.json "
                "not in tip; ¬W-admit-2 / ¬W-ws-4 until etapa 11 accept";
}
