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
  SectorHeatMapExtra::noteWorldThreadLoad(0.5f);
  SectorHeatMapExtra::noteSectorCpuTick(1, 2, 0.01f);
  SectorHeatMapExtra::noteSectorLoaded(3, 4);
  SectorHeatMapExtra::publishViewport(0, 0);
  EXPECT_EQ(SectorHeatMapExtra::sampleCount(), 0u);
  EXPECT_FALSE(SectorHeatMapExtra::latest());
}

TEST_F(SectorHeatMapExtraTest, OnSamplesWorldAndCpuOffClears) {
  SectorHeatMapExtra::setEnabled(true);
  EXPECT_TRUE(SectorHeatMapExtra::enabled());
  EXPECT_TRUE(SectorHeatMapExtra::trySample());

  SectorHeatMapExtra::noteWorldThreadLoad(0.4f);
  SectorHeatMapExtra::noteSectorLoaded(10, 20);
  SectorHeatMapExtra::noteSectorCpuTick(10, 20, 0.002f);
  SectorHeatMapExtra::publishViewport(10, 20);

  EXPECT_GT(SectorHeatMapExtra::sampleCount(), 0u);
  auto snap = SectorHeatMapExtra::latest();
  ASSERT_TRUE(snap);
  EXPECT_NEAR(snap->worldThreadLoad, 0.4f, 1e-4f);
  EXPECT_EQ(snap->anchorX, 10);
  EXPECT_EQ(snap->anchorY, 20);
  EXPECT_EQ(snap->gridN, SectorHeatMapExtra::StubGridN);

  bool foundLoaded = false;
  for (size_t i = 0; i < SectorHeatMapExtra::MaxCells; ++i) {
    auto const& cell = snap->cells[i];
    if (cell.sx == 10 && cell.sy == 20) {
      EXPECT_EQ(cell.state, SectorHeatMapCellState::Loaded);
      EXPECT_GT(cell.cpuTick, 0.0f);
      foundLoaded = true;
    }
  }
  EXPECT_TRUE(foundLoaded);

  SectorHeatMapExtra::setEnabled(false);
  EXPECT_FALSE(SectorHeatMapExtra::enabled());
  EXPECT_EQ(SectorHeatMapExtra::sampleCount(), 0u);
  EXPECT_FALSE(SectorHeatMapExtra::latest());
  EXPECT_FALSE(SectorHeatMapExtra::trySample());
}

TEST_F(SectorHeatMapExtraTest, SetViewIgnoredWhenOff) {
  EXPECT_FALSE(SectorHeatMapExtra::enabled());
  SectorHeatMapExtra::setView(SectorHeatMapView::Queue);
  EXPECT_EQ(SectorHeatMapExtra::view(), SectorHeatMapView::CpuTick);
}

TEST_F(SectorHeatMapExtraTest, QueueLoadSamplesAndViewSwitch) {
  SectorHeatMapExtra::setEnabled(true);
  SectorHeatMapExtra::setView(SectorHeatMapView::Queue);
  EXPECT_EQ(SectorHeatMapExtra::view(), SectorHeatMapView::Queue);

  SectorHeatMapExtra::noteWorldThreadLoad(0.2f);
  SectorHeatMapExtra::noteSectorLoaded(5, 5);
  SectorHeatMapExtra::noteSectorQueueLoad(5, 5, 3.0f);
  SectorHeatMapExtra::noteSectorQueueLoad(6, 5, 1.5f); // queued, not marked loaded
  SectorHeatMapExtra::publishViewport(5, 5);

  auto snap = SectorHeatMapExtra::latest();
  ASSERT_TRUE(snap);
  bool foundQueued = false;
  bool foundLoadedQueue = false;
  for (size_t i = 0; i < SectorHeatMapExtra::MaxCells; ++i) {
    auto const& cell = snap->cells[i];
    if (cell.sx == 5 && cell.sy == 5) {
      EXPECT_EQ(cell.state, SectorHeatMapCellState::Loaded);
      EXPECT_NEAR(cell.queueLoad, 3.0f, 1e-4f);
      foundLoadedQueue = true;
    }
    if (cell.sx == 6 && cell.sy == 5) {
      EXPECT_EQ(cell.state, SectorHeatMapCellState::Unloaded);
      EXPECT_NEAR(cell.queueLoad, 1.5f, 1e-4f);
      foundQueued = true;
    }
  }
  EXPECT_TRUE(foundLoadedQueue);
  EXPECT_TRUE(foundQueued);

  SectorHeatMapExtra::setView(SectorHeatMapView::CpuTick);
  EXPECT_EQ(SectorHeatMapExtra::view(), SectorHeatMapView::CpuTick);
  // View switch keeps published snapshot; OFF clears.
  SectorHeatMapExtra::setEnabled(false);
  EXPECT_FALSE(SectorHeatMapExtra::latest());
  EXPECT_EQ(SectorHeatMapExtra::sampleCount(), 0u);
}
