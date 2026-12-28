#include "gtest/gtest.h"

#include "StarNoclip.hpp"

using namespace Star;

TEST(NoclipSpeedTest, ToggleHasNoArgumentsAndEnablingUsesFour) {
  auto parsed = parseNoclipArguments({});
  EXPECT_EQ(parsed.result, NoclipParseResult::Toggle);
  EXPECT_FLOAT_EQ(parsed.speed, 4.0f);
  EXPECT_FLOAT_EQ(NoclipDefaultSpeedMultiplier, 4.0f);
}

TEST(NoclipSpeedTest, SpeedKeywordAcceptsPositiveValueAndCapsAtSixtyFour) {
  auto eight = parseNoclipArguments({"speed", "8"});
  EXPECT_EQ(eight.result, NoclipParseResult::SetSpeed);
  EXPECT_FLOAT_EQ(eight.speed, 8.0f);

  auto sixteen = parseNoclipArguments({"SPEED", "16"});
  EXPECT_EQ(sixteen.result, NoclipParseResult::SetSpeed);
  EXPECT_FLOAT_EQ(sixteen.speed, 16.0f);

  auto thirtyTwo = parseNoclipArguments({"speed", "32"});
  EXPECT_EQ(thirtyTwo.result, NoclipParseResult::SetSpeed);
  EXPECT_FLOAT_EQ(thirtyTwo.speed, 32.0f);

  auto exact = parseNoclipArguments({"speed", "64"});
  EXPECT_EQ(exact.result, NoclipParseResult::SetSpeed);
  EXPECT_FLOAT_EQ(exact.speed, 64.0f);

  auto capped = parseNoclipArguments({"speed", "65"});
  EXPECT_EQ(capped.result, NoclipParseResult::SetSpeed);
  EXPECT_FLOAT_EQ(capped.speed, 64.0f);

  auto half = parseNoclipArguments({"speed", "0.5"});
  EXPECT_EQ(half.result, NoclipParseResult::SetSpeed);
  EXPECT_FLOAT_EQ(half.speed, 0.5f);

  auto four = parseNoclipArguments({"speed", "4"});
  EXPECT_EQ(four.result, NoclipParseResult::SetSpeed);
  EXPECT_FLOAT_EQ(four.speed, 4.0f);

  EXPECT_FLOAT_EQ(NoclipMaxSpeedMultiplier, 64.0f);
  EXPECT_FLOAT_EQ(clampNoclipSpeedMultiplier(0.5f), 0.5f);
  EXPECT_FLOAT_EQ(clampNoclipSpeedMultiplier(4.0f), 4.0f);
  EXPECT_FLOAT_EQ(clampNoclipSpeedMultiplier(8.0f), 8.0f);
  EXPECT_FLOAT_EQ(clampNoclipSpeedMultiplier(16.0f), 16.0f);
  EXPECT_FLOAT_EQ(clampNoclipSpeedMultiplier(32.0f), 32.0f);
  EXPECT_FLOAT_EQ(clampNoclipSpeedMultiplier(64.0f), 64.0f);
  EXPECT_FLOAT_EQ(clampNoclipSpeedMultiplier(128.0f), 64.0f);
  EXPECT_FLOAT_EQ(clampNoclipSpeedMultiplier(0.0f), 4.0f);
}

TEST(NoclipSpeedTest, RejectsBareNumberInvalidValueAndExtraArgument) {
  EXPECT_EQ(parseNoclipArguments({"8"}).result, NoclipParseResult::Invalid);
  EXPECT_EQ(parseNoclipArguments({"speed"}).result, NoclipParseResult::Invalid);
  EXPECT_EQ(parseNoclipArguments({"speed", "0"}).result, NoclipParseResult::Invalid);
  EXPECT_EQ(parseNoclipArguments({"speed", "-2"}).result, NoclipParseResult::Invalid);
  EXPECT_EQ(parseNoclipArguments({"speed", "fast"}).result, NoclipParseResult::Invalid);
  EXPECT_EQ(parseNoclipArguments({"speed", "4", "extra"}).result, NoclipParseResult::Invalid);
  EXPECT_EQ(parseNoclipArguments({"speed", "inf"}).result, NoclipParseResult::Invalid);
  EXPECT_FALSE(noclipSpeedMultiplierFromArgument(""));
  EXPECT_FALSE(noclipSpeedMultiplierFromArgument("inf"));
  EXPECT_FALSE(noclipSpeedMultiplierFromArgument("nan"));
  EXPECT_STREQ(NoclipUsage, "Usage: /noclip or /noclip speed <valor>");
}
