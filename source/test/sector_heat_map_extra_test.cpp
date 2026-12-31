#include "gtest/gtest.h"

#include "StarSectorHeatMapExtra.hpp"

#include <atomic>
#include <thread>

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
  for (size_t i = 0; i < snap->gridN * snap->gridN; ++i) {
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
  for (size_t i = 0; i < snap->gridN * snap->gridN; ++i) {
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

TEST_F(SectorHeatMapExtraTest, ConfigurableGridNPublishBounds) {
  EXPECT_EQ(SectorHeatMapExtra::gridN(), SectorHeatMapExtra::StubGridN);
  EXPECT_EQ(SectorHeatMapExtra::MaxCells, SectorHeatMapExtra::MaxGridN * SectorHeatMapExtra::MaxGridN);
  EXPECT_GE(SectorHeatMapExtra::MaxCells, SectorHeatMapExtra::StubGridN * SectorHeatMapExtra::StubGridN);

  SectorHeatMapExtra::setGridN(0);
  EXPECT_EQ(SectorHeatMapExtra::gridN(), SectorHeatMapExtra::MinGridN);
  SectorHeatMapExtra::setGridN(99);
  EXPECT_EQ(SectorHeatMapExtra::gridN(), SectorHeatMapExtra::MaxGridN);

  SectorHeatMapExtra::setEnabled(true);
  SectorHeatMapExtra::setGridN(12);
  EXPECT_EQ(SectorHeatMapExtra::gridN(), 12u);

  SectorHeatMapExtra::noteWorldThreadLoad(0.3f);
  SectorHeatMapExtra::noteSectorLoaded(0, 0);
  SectorHeatMapExtra::noteSectorCpuTick(0, 0, 0.01f);
  SectorHeatMapExtra::publishViewport(0, 0);

  auto snap = SectorHeatMapExtra::latest();
  ASSERT_TRUE(snap);
  EXPECT_EQ(snap->gridN, 12u);
  EXPECT_LE(snap->gridN * snap->gridN, SectorHeatMapExtra::MaxCells);

  size_t filled = 0;
  for (size_t i = 0; i < snap->gridN * snap->gridN; ++i) {
    EXPECT_EQ(snap->cells[i].sx, snap->anchorX - static_cast<int32_t>(snap->gridN / 2) + static_cast<int32_t>(i % snap->gridN));
    ++filled;
  }
  EXPECT_EQ(filled, 144u);

  // View switch must not force StubGridN.
  SectorHeatMapExtra::setView(SectorHeatMapView::Queue);
  SectorHeatMapExtra::noteSectorQueueLoad(1, 0, 2.0f);
  SectorHeatMapExtra::publishViewport(0, 0);
  snap = SectorHeatMapExtra::latest();
  ASSERT_TRUE(snap);
  EXPECT_EQ(snap->gridN, 12u);

  // OFF/clear resets N to StubGridN (D4).
  SectorHeatMapExtra::setEnabled(false);
  EXPECT_EQ(SectorHeatMapExtra::gridN(), SectorHeatMapExtra::StubGridN);
}

TEST_F(SectorHeatMapExtraTest, PaintPercentileSpanEmptyAndSingle) {
  auto empty = SectorHeatMapExtra::paintPercentileSpan(nullptr, 0);
  EXPECT_FALSE(empty.have);

  float one[] = {0.42f};
  auto single = SectorHeatMapExtra::paintPercentileSpan(one, 1);
  ASSERT_TRUE(single.have);
  EXPECT_FLOAT_EQ(single.lo, 0.42f);
  EXPECT_FLOAT_EQ(single.hi, 0.42f);
}

TEST_F(SectorHeatMapExtraTest, PaintPercentileSpanRejectsOutliers) {
  // Extra1 P3: p5–p95 ignores extreme min/max so one hot cell does not collapse contrast.
  float values[] = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 100.0f};
  auto span = SectorHeatMapExtra::paintPercentileSpan(values, sizeof(values) / sizeof(values[0]));
  ASSERT_TRUE(span.have);
  EXPECT_LT(span.lo, span.hi);
  EXPECT_GE(span.lo, 1.0f);
  EXPECT_LE(span.hi, 9.0f); // p95 lands on 9 for n=10 (index floor(0.95*9)=8 → 9)
  EXPECT_LT(span.hi, 100.0f);

  // Outlier maps to saturated hot after clamp against hi.
  float denom = span.hi - span.lo;
  if (denom < 1e-9f)
    denom = 1e-9f;
  float tHot = (100.0f - span.lo) / denom;
  EXPECT_GT(tHot, 1.0f);
}

// clear and setEnabled(false) run on the client thread, including shutdown.
// Notes run on the world thread and, for phases, on region owner threads.
// This only checks that the concurrent calls return. It is not a sanitizer run.
TEST_F(SectorHeatMapExtraTest, ClearConcurrentWithNotes) {
  SectorHeatMapExtra::setEnabled(true);
  std::atomic<bool> stop{false};
  std::thread noter([&] {
    int i = 0;
    while (!stop.load(std::memory_order_relaxed)) {
      int sx = i & 7;
      SectorHeatMapExtra::noteSectorLoaded(sx, 0);
      SectorHeatMapExtra::noteSectorCpuTick(sx, 0, 0.001f);
      SectorHeatMapExtra::noteSectorQueueLoad(sx, 1, 1.0f);
      SectorHeatMapExtra::noteSectorPhase(sx, 0, SectorPhaseKind::ObjectTick, 0.001);
      SectorHeatMapExtra::noteWorldThreadLoad(0.25f);
      SectorHeatMapExtra::publishViewport(0, 0);
      ++i;
    }
  });
  for (int n = 0; n < 400; ++n) {
    SectorHeatMapExtra::clear();
    SectorHeatMapExtra::setEnabled(true);
    if ((n & 1) == 0)
      SectorHeatMapExtra::setEnabled(false);
    SectorHeatMapExtra::setEnabled(true);
  }
  stop.store(true, std::memory_order_relaxed);
  noter.join();
  SectorHeatMapExtra::setEnabled(false);
  EXPECT_FALSE(SectorHeatMapExtra::enabled());
  EXPECT_FALSE(SectorHeatMapExtra::latest());
}
