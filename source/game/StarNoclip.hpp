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

// Finite number greater than 0. Empty, zero, negative, and non-numeric text return nothing.
// Values above 16 are accepted and capped at 16.
inline Maybe<float> noclipSpeedMultiplierFromArgument(String const& argument) {
  if (argument.empty())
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
