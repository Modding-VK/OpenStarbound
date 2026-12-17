#include "gtest/gtest.h"

#include "StarActionBarCycle.hpp"

using namespace Star;

namespace {

SelectedActionBarLocation custom(uint8_t index) {
  return SelectedActionBarLocation((CustomBarIndex)index);
}

SelectedActionBarLocation essential(EssentialItem item) {
  return SelectedActionBarLocation(item);
}

}

TEST(ActionBarCycleTest, InterleavedForwardIncludesEssentials) {
  // 0,1,2 → E0..E3 → 3,4,5 → 0
  auto abl = custom(0);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)1);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)2);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  ASSERT_TRUE(abl.is<EssentialItem>());
  EXPECT_EQ(abl.get<EssentialItem>(), EssentialItem::BeamAxe);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  EXPECT_EQ(abl.get<EssentialItem>(), EssentialItem::WireTool);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  EXPECT_EQ(abl.get<EssentialItem>(), EssentialItem::PaintTool);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  EXPECT_EQ(abl.get<EssentialItem>(), EssentialItem::InspectionTool);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  ASSERT_TRUE(abl.is<CustomBarIndex>());
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)3);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)4);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)5);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)0);
}

TEST(ActionBarCycleTest, InterleavedBackwardFromZero) {
  auto abl = custom(0);
  abl = cycleCustomBarIndexes(abl, -1, 6);
  ASSERT_TRUE(abl.is<CustomBarIndex>());
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)5);
}

TEST(ActionBarCycleTest, LeftHalfNextEntersEssentials) {
  auto abl = custom(2);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  ASSERT_TRUE(abl.is<EssentialItem>());
  EXPECT_EQ(abl.get<EssentialItem>(), EssentialItem::BeamAxe);
}

TEST(ActionBarCycleTest, LastEssentialNextEntersRightHalf) {
  auto abl = essential(EssentialItem::InspectionTool);
  abl = cycleCustomBarIndexes(abl, +1, 6);
  ASSERT_TRUE(abl.is<CustomBarIndex>());
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)3);
}

TEST(ActionBarCycleTest, EmptySelectionStartsAtEdge) {
  auto abl = cycleCustomBarIndexes(SelectedActionBarLocation(), +1, 6);
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)0);
  abl = cycleCustomBarIndexes(SelectedActionBarLocation(), -1, 6);
  EXPECT_EQ(abl.get<CustomBarIndex>(), (CustomBarIndex)5);
}
