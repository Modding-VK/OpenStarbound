#include "gtest/gtest.h"

#include "StarSectorHeatMapExtra.hpp"

using namespace Star;

class SectorHeatWireTest : public ::testing::Test {
protected:
  void SetUp() override {
    SectorHeatMapExtra::setEnabled(false);
    SectorHeatMapExtra::clear();
  }

  void TearDown() override {
    SectorHeatMapExtra::setEnabled(false);
    SectorHeatMapExtra::clear();
  }
};

TEST_F(SectorHeatWireTest, H1_FlagOffNoPhaseSample) {
  EXPECT_FALSE(SectorHeatMapExtra::enabled());
  SectorHeatMapExtra::noteSectorPhase(1, 2, SectorPhaseKind::ObjectTick, 1.0);
  EXPECT_EQ(SectorHeatMapExtra::sampleCount(), 0u);
  EXPECT_EQ(SectorHeatMapExtra::negativeIgnoredCount(), 0u);
  SectorHeatMapExtra::publishViewport(1, 2);
  EXPECT_FALSE(SectorHeatMapExtra::latest());
  EXPECT_FALSE(SectorHeatMapExtra::latestPhaseSeconds(1, 2, SectorPhaseKind::ObjectTick));
}

TEST_F(SectorHeatWireTest, H2_OnlyTargetCellGetsPhase) {
  SectorHeatMapExtra::setEnabled(true);
  SectorHeatMapExtra::noteSectorPhase(1, 2, SectorPhaseKind::ObjectTick, 1.0);
  SectorHeatMapExtra::publishViewport(1, 2);

  auto phase = SectorHeatMapExtra::latestPhaseSeconds(1, 2, SectorPhaseKind::ObjectTick);
  ASSERT_TRUE(phase);
  EXPECT_NEAR(*phase, 1.0f, 1e-5f);

  auto other = SectorHeatMapExtra::latestPhaseSeconds(0, 0, SectorPhaseKind::ObjectTick);
  ASSERT_TRUE(other); // inside stub viewport around (1,2)
  EXPECT_NEAR(*other, 0.0f, 1e-5f);

  auto otherY = SectorHeatMapExtra::latestPhaseSeconds(1, 3, SectorPhaseKind::ObjectTick);
  ASSERT_TRUE(otherY);
  EXPECT_NEAR(*otherY, 0.0f, 1e-5f);
}

TEST_F(SectorHeatWireTest, H3_DistinctSectorsRemainDistinct) {
  SectorHeatMapExtra::setEnabled(true);
  SectorHeatMapExtra::noteSectorPhase(0, 0, SectorPhaseKind::PhaseB, 0.2);
  SectorHeatMapExtra::noteSectorPhase(1, 0, SectorPhaseKind::PhaseB, 0.9);
  SectorHeatMapExtra::publishViewport(0, 0);

  auto a = SectorHeatMapExtra::latestPhaseSeconds(0, 0, SectorPhaseKind::PhaseB);
  auto b = SectorHeatMapExtra::latestPhaseSeconds(1, 0, SectorPhaseKind::PhaseB);
  ASSERT_TRUE(a);
  ASSERT_TRUE(b);
  EXPECT_NEAR(*a, 0.2f, 1e-5f);
  EXPECT_NEAR(*b, 0.9f, 1e-5f);
  EXPECT_NE(*a, *b);
}

TEST_F(SectorHeatWireTest, H4_PhaseLayerSeparateFromWorldThreadLoad) {
  SectorHeatMapExtra::setEnabled(true);
  SectorHeatMapExtra::noteWorldThreadLoad(5.0f); // clamped to 1.0 by existing API
  SectorHeatMapExtra::noteSectorPhase(1, 2, SectorPhaseKind::ObjectTick, 1.0);
  SectorHeatMapExtra::publishViewport(1, 2);

  auto phase = SectorHeatMapExtra::latestPhaseSeconds(1, 2, SectorPhaseKind::ObjectTick);
  ASSERT_TRUE(phase);
  EXPECT_NEAR(*phase, 1.0f, 1e-5f);

  auto snap = SectorHeatMapExtra::latest();
  ASSERT_TRUE(snap);
  // noteWorldThreadLoad clamps to [0,1]; layer stays separate from phase.
  EXPECT_NEAR(snap->worldThreadLoad, 1.0f, 1e-5f);
  EXPECT_NE(snap->worldThreadLoad + *phase, *phase); // thread layer present and distinct
}

TEST_F(SectorHeatWireTest, H4b_WorldThreadLoadNotAddedIntoPhase) {
  // Doc H4 uses noteWorldThreadLoad(5) conceptually; API clamps. Verify phase != thread+phase.
  SectorHeatMapExtra::setEnabled(true);
  SectorHeatMapExtra::noteWorldThreadLoad(0.5f);
  SectorHeatMapExtra::noteSectorPhase(1, 2, SectorPhaseKind::ObjectTick, 1.0);
  SectorHeatMapExtra::publishViewport(1, 2);
  auto phase = SectorHeatMapExtra::latestPhaseSeconds(1, 2, SectorPhaseKind::ObjectTick);
  ASSERT_TRUE(phase);
  EXPECT_NEAR(*phase, 1.0f, 1e-5f);
  auto snap = SectorHeatMapExtra::latest();
  ASSERT_TRUE(snap);
  EXPECT_NEAR(snap->worldThreadLoad, 0.5f, 1e-5f);
}

TEST_F(SectorHeatWireTest, H5_NegativeSecondsIgnored) {
  SectorHeatMapExtra::setEnabled(true);
  SectorHeatMapExtra::noteSectorPhase(1, 2, SectorPhaseKind::ObjectTick, 0.25);
  SectorHeatMapExtra::noteSectorPhase(1, 2, SectorPhaseKind::ObjectTick, -1.0);
  EXPECT_EQ(SectorHeatMapExtra::negativeIgnoredCount(), 1u);
  SectorHeatMapExtra::publishViewport(1, 2);
  auto phase = SectorHeatMapExtra::latestPhaseSeconds(1, 2, SectorPhaseKind::ObjectTick);
  ASSERT_TRUE(phase);
  EXPECT_NEAR(*phase, 0.25f, 1e-5f);
}

TEST_F(SectorHeatWireTest, DefaultEnabledUnchanged) {
  EXPECT_FALSE(SectorHeatMapExtra::enabled());
}
