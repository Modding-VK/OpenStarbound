#include "gtest/gtest.h"

#include "StarNoclip.hpp"

using namespace Star;

TEST(NoclipSpeedTest, ToggleHasNoArgumentsAndEnablingUsesFour) {
  auto parsed = parseNoclipArguments({});
  EXPECT_EQ(parsed.result, NoclipParseResult::Toggle);
  EXPECT_FLOAT_EQ(parsed.speed, 4.0f);
  EXPECT_FLOAT_EQ(NoclipDefaultSpeedMultiplier, 4.0f);
}

TEST(NoclipSpeedTest, SpeedKeywordAcceptsPositiveValueAndCapsAtSixteen) {
  auto eight = parseNoclipArguments({"speed", "8"});
  EXPECT_EQ(eight.result, NoclipParseResult::SetSpeed);
  EXPECT_FLOAT_EQ(eight.speed, 8.0f);

  auto capped = parseNoclipArguments({"speed", "32"});
  EXPECT_EQ(capped.result, NoclipParseResult::SetSpeed);
  EXPECT_FLOAT_EQ(capped.speed, 16.0f);

  auto exact = parseNoclipArguments({"SPEED", "16"});
  EXPECT_EQ(exact.result, NoclipParseResult::SetSpeed);
  EXPECT_FLOAT_EQ(exact.speed, 16.0f);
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
