#include "gtest/gtest.h"

#include "StarSectorHeatMapExtra.hpp"

using namespace Star;

class SectorHeatMapExtraTest : public ::testing::Test {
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

TEST_F(SectorHeatMapExtraTest, DefaultOffNoSamples) {
  EXPECT_FALSE(SectorHeatMapExtra::enabled());
  EXPECT_EQ(SectorHeatMapExtra::sampleCount(), 0u);
  EXPECT_FALSE(SectorHeatMapExtra::trySample());
  EXPECT_EQ(SectorHeatMapExtra::sampleCount(), 0u);
}

TEST_F(SectorHeatMapExtraTest, OnOpensGateOffClears) {
  SectorHeatMapExtra::setEnabled(true);
  EXPECT_TRUE(SectorHeatMapExtra::enabled());
  EXPECT_EQ(SectorHeatMapExtra::view(), SectorHeatMapView::CpuTick);

  SectorHeatMapExtra::setView(SectorHeatMapView::Queue);
  EXPECT_EQ(SectorHeatMapExtra::view(), SectorHeatMapView::Queue);

  // S0: ON still has zero sampling hooks.
  EXPECT_FALSE(SectorHeatMapExtra::trySample());
  EXPECT_EQ(SectorHeatMapExtra::sampleCount(), 0u);

  SectorHeatMapExtra::setEnabled(false);
  EXPECT_FALSE(SectorHeatMapExtra::enabled());
  EXPECT_EQ(SectorHeatMapExtra::sampleCount(), 0u);
  // View resets on clear (OFF path).
  EXPECT_EQ(SectorHeatMapExtra::view(), SectorHeatMapView::CpuTick);
}

TEST_F(SectorHeatMapExtraTest, SetViewIgnoredWhenOff) {
  EXPECT_FALSE(SectorHeatMapExtra::enabled());
  SectorHeatMapExtra::setView(SectorHeatMapView::Queue);
  EXPECT_EQ(SectorHeatMapExtra::view(), SectorHeatMapView::CpuTick);
}
