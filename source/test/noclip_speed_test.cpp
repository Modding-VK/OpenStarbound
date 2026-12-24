#include "gtest/gtest.h"

#include "StarNoclip.hpp"

using namespace Star;

TEST(NoclipSpeedTest, EmptyArgumentUsesDefaultFour) {
  auto speed = noclipSpeedMultiplierFromArgument("");
  ASSERT_TRUE(speed);
  EXPECT_FLOAT_EQ(*speed, 4.0f);
  EXPECT_FLOAT_EQ(NoclipDefaultSpeedMultiplier, 4.0f);
}

TEST(NoclipSpeedTest, AcceptsPositiveSpeedAndCapsAtSixteen) {
  auto eight = noclipSpeedMultiplierFromArgument("8");
  ASSERT_TRUE(eight);
  EXPECT_FLOAT_EQ(*eight, 8.0f);

  auto capped = noclipSpeedMultiplierFromArgument("32");
  ASSERT_TRUE(capped);
  EXPECT_FLOAT_EQ(*capped, 16.0f);

  auto exact = noclipSpeedMultiplierFromArgument("16");
  ASSERT_TRUE(exact);
  EXPECT_FLOAT_EQ(*exact, 16.0f);
}

TEST(NoclipSpeedTest, RejectsNonPositiveAndGarbage) {
  EXPECT_FALSE(noclipSpeedMultiplierFromArgument("0"));
  EXPECT_FALSE(noclipSpeedMultiplierFromArgument("-2"));
  EXPECT_FALSE(noclipSpeedMultiplierFromArgument("fast"));
  EXPECT_FLOAT_EQ(clampNoclipSpeedMultiplier(0.0f), 4.0f);
  EXPECT_FLOAT_EQ(clampNoclipSpeedMultiplier(20.0f), 16.0f);
}
