#pragma once

#include "StarLexicalCast.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"

#include <cmath>

namespace Star {

// /noclip speed multiplier. Default 4, hard cap 16. Values <= 0 are rejected.
constexpr float NoclipDefaultSpeedMultiplier = 4.0f;
constexpr float NoclipMaxSpeedMultiplier = 16.0f;

inline float clampNoclipSpeedMultiplier(float value) {
  if (!std::isfinite(value) || value <= 0.0f)
    return NoclipDefaultSpeedMultiplier;
  if (value > NoclipMaxSpeedMultiplier)
    return NoclipMaxSpeedMultiplier;
  return value;
}

// Empty text selects the default. Invalid or non-positive text returns nothing.
inline Maybe<float> noclipSpeedMultiplierFromArgument(String const& argument) {
  if (argument.empty())
    return NoclipDefaultSpeedMultiplier;

  float value = 0.0f;
  if (!tryLexicalCast<float>(value, argument))
    return {};
  if (!std::isfinite(value) || value <= 0.0f)
    return {};
  if (value > NoclipMaxSpeedMultiplier)
    return NoclipMaxSpeedMultiplier;
  return value;
}

}
