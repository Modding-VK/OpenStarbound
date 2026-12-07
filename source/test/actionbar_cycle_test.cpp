#include "gtest/gtest.h"

#include "StarActionBarCycle.hpp"

using namespace Star;

namespace {

SelectedActionBarLocation custom(uint8_t index) {
  return SelectedActionBarLocation((CustomBarIndex)index);
}

}

TEST(ActionBarCycleTest, ContiguousSixIndexesForward) {
  auto abl = custom(0);
  for (int expected = 1; expected < 6; ++expected) {
    abl = cycleCustomBarIndexes(abl, +1, 6);
    ASSERT_TRUE(abl.is<CustomBarIndex>());
    EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)expected);
  }
  abl = cycleCustomBarIndexes(abl, +1, 6);
  ASSERT_TRUE(abl.is<CustomBarIndex>());
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)0);
}

TEST(ActionBarCycleTest, ContiguousSixIndexesBackward) {
  auto abl = custom(0);
  abl = cycleCustomBarIndexes(abl, -1, 6);
  ASSERT_TRUE(abl.is<CustomBarIndex>());
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)5);
  for (int expected = 4; expected >= 0; --expected) {
    abl = cycleCustomBarIndexes(abl, -1, 6);
    ASSERT_TRUE(abl.is<CustomBarIndex>());
    EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)expected);
  }
}

TEST(ActionBarCycleTest, RightHalfDoesNotWrapEarly) {
  // LIVE FAIL pattern was period-3 on indexes 3,4,5 — contiguous path must leave 5→0.
  auto abl = custom(3);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)4);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)5);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)0);
}

TEST(ActionBarCycleTest, FromEssentialEntersCustomHalfEdge) {
  auto abl = SelectedActionBarLocation(EssentialItem::BeamAxe);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  ASSERT_TRUE(abl.is<CustomBarIndex>());
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)3);
  abl = SelectedActionBarLocation(EssentialItem::WireTool);
  abl = cycleCustomBarIndexes(abl, -1, 6);
  ASSERT_TRUE(abl.is<CustomBarIndex>());
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)2);
}

TEST(ActionBarCycleTest, EmptySelectionStartsAtEdge) {
  auto abl = cycleCustomBarIndexes(SelectedActionBarLocation(), +1, 6);
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)0);
  abl = cycleCustomBarIndexes(SelectedActionBarLocation(), -1, 6);
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)5);
}
