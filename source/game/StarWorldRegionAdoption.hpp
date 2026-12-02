#pragma once

#include <cstdint>
#include <cstring>

namespace Star {

// WT-05 / MOD-01 m100: decisão de adoção opt-in + classificação de efeitos.
// Sem WorldServer vivo. regionalMode recomendado default-off via adoptionDefaults().

enum class WorldRegionAdoptionResult {
  Adopted,
  Unchanged,
  RejectedUnstableFrontier,
  RejectedMidCommand
};

enum class WorldRegionEffectClass {
  LegacySafe = 0,
  RegionalOnly = 1,
  Forbidden = 2
};

struct WorldRegionAdoptionRecord {
  bool regionalEnabled = false;
  uint64_t decisionCount = 0;
  uint64_t lastDecisionClock = 0;
  bool decided = false;
};

struct WorldRegionAdoptionPolicy {
  // Production recommendation for cloud-safe / live rollout: opt-in.
  static constexpr bool RecommendedDefaultRegionalMode = false;
  static constexpr bool RecommendedRequireInstalledSectors = true;
};

inline WorldRegionEffectClass classifyRegionalEffect(char const* name) {
  if (!name)
    return WorldRegionEffectClass::Forbidden;
  if (std::strcmp(name, "legacyDeclareKinds") == 0 || std::strcmp(name, "legacyConfirmCheckpoint") == 0
      || std::strcmp(name, "legacyInterest") == 0)
    return WorldRegionEffectClass::LegacySafe;
  if (std::strcmp(name, "authoritativePayload") == 0 || std::strcmp(name, "authoritativeBorder") == 0
      || std::strcmp(name, "localShadowStart") == 0)
    return WorldRegionEffectClass::RegionalOnly;
  return WorldRegionEffectClass::Forbidden;
}

inline bool regionalEffectAllowed(WorldRegionEffectClass effectClass, bool regionalMode) {
  switch (effectClass) {
    case WorldRegionEffectClass::LegacySafe:
      return true;
    case WorldRegionEffectClass::RegionalOnly:
      return regionalMode;
    case WorldRegionEffectClass::Forbidden:
      return false;
  }
  return false;
}

}
