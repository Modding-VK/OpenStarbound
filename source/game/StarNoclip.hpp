#pragma once

#include "StarLexicalCast.hpp"
#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"

#include <cmath>

namespace Star {

// /noclip speed multiplier. Default 4, hard cap 16. Values <= 0 are rejected.
constexpr float NoclipDefaultSpeedMultiplier = 4.0f;
constexpr float NoclipMaxSpeedMultiplier = 16.0f;
constexpr char const* NoclipUsage = "Usage: /noclip or /noclip speed <valor>";

inline float clampNoclipSpeedMultiplier(float value) {
  if (!std::isfinite(value) || value <= 0.0f)
    return NoclipDefaultSpeedMultiplier;
  if (value > NoclipMaxSpeedMultiplier)
    return NoclipMaxSpeedMultiplier;
  return value;
}

// Plain decimal only. Letters such as inf or nan are rejected even when the
// build uses -ffast-math, which can make std::isfinite unreliable.
inline bool noclipSpeedArgumentIsPlainNumber(String const& argument) {
  char const* cursor = argument.utf8Ptr();
  char const* end = cursor + argument.utf8Size();
  if (cursor == end)
    return false;
  if (*cursor == '+' || *cursor == '-')
    ++cursor;
  bool sawDigit = false;
  bool sawDot = false;
  for (; cursor != end; ++cursor) {
    char c = *cursor;
    if (c >= '0' && c <= '9') {
      sawDigit = true;
      continue;
    }
    if (c == '.' && !sawDot) {
      sawDot = true;
      continue;
    }
    return false;
  }
  return sawDigit;
}

// Finite number greater than 0. Empty, zero, negative, and non-numeric text return nothing.
// Values above 16 are accepted and capped at 16.
inline Maybe<float> noclipSpeedMultiplierFromArgument(String const& argument) {
  if (!noclipSpeedArgumentIsPlainNumber(argument))
    return {};

  float value = 0.0f;
  if (!tryLexicalCast<float>(value, argument))
    return {};
  if (!std::isfinite(value) || value <= 0.0f)
    return {};
  if (value > NoclipMaxSpeedMultiplier)
    return NoclipMaxSpeedMultiplier;
  return value;
}

enum class NoclipParseResult {
  Toggle,
  SetSpeed,
  Invalid
};

struct NoclipParse {
  NoclipParseResult result = NoclipParseResult::Invalid;
  float speed = NoclipDefaultSpeedMultiplier;
};

// /noclip toggles. /noclip speed <valor> sets the multiplier.
// A bare number, a missing value, or any extra argument is invalid.
inline NoclipParse parseNoclipArguments(List<String> const& arguments) {
  if (arguments.empty())
    return {NoclipParseResult::Toggle, NoclipDefaultSpeedMultiplier};

  if (arguments.size() == 2 && arguments[0].equalsIgnoreCase("speed")) {
    if (auto speed = noclipSpeedMultiplierFromArgument(arguments[1]))
      return {NoclipParseResult::SetSpeed, *speed};
  }

  return {NoclipParseResult::Invalid, NoclipDefaultSpeedMultiplier};
}

}
