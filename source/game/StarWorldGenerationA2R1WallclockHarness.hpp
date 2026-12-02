#pragma once

#include "StarWorldGenerationStreamingScenario.hpp"

// A2 residual R1 — Desktop wall-clock continuous A/B probe contract.
// Cloud-safe: tokens + fixed VAL-01 route; empty liveWork never claims sps.
// Desktop ACEITA requires Root+assets liveWork (worldGenerationLookupSources).
// DenseUint32 off. Does not reopen A2 S2. NoAssets adapter must never yield Ok.

namespace Star {

struct WorldGenerationA2R1WallclockFlags {
  static constexpr bool RequiresGui = false;
  static constexpr bool DenseUint32 = false;
  static constexpr bool OpensPrograms = false;
  static constexpr bool TouchesStorageInstalaveis = false;
  static constexpr bool AllowsNoAssetsAdapterForOk = false;
};

struct WorldGenerationA2R1WallclockTokens {
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* Miss = "HARNESS_MISS";
  static constexpr char const* MissNoAssets = "HARNESS_MISS_NO_ASSETS";
  static constexpr char const* MissNoLiveWork = "HARNESS_MISS_NO_LIVEWORK";
  static constexpr char const* MissNoProbe = "HARNESS_MISS_NO_PROBE";
  static constexpr char const* Probe = "world_generation_a2_r1_wallclock_probe";
};

inline WorldGenerationStreamingScenario worldGenerationA2R1FixedScenario() {
  WorldGenerationStreamingScenario scenario;
  scenario.seed = 0x05b01ULL;
  scenario.configFingerprint = 0xc0ffee01ULL;
  scenario.modsFingerprint = 0x6d0d00ULL;
  scenario.saveFingerprint = 0x5a5e01ULL;
  scenario.label = "a2-r1-val01-route";
  scenario.route = {
      {0, 0, 0, false},
      {1, 10, 0, false},
      {2, 20, 0, true},
      {3, 30, 2, false},
      {4, 40, 0, false},
      {5, 50, 0, false},
      {6, 60, 0, false},
      {7, 70, 0, false},
      {1, 80, 0, false},
  };
  return scenario;
}

struct WorldGenerationA2R1WallclockRunLine {
  bool bothLive = false;
  bool usedLive = false;
  double spsA = 0.0;
  double spsB = 0.0;
  unsigned liveSectorsA = 0;
  unsigned liveSectorsB = 0;
  unsigned runs = 0;
  char const* token = WorldGenerationA2R1WallclockTokens::Miss;

  bool aceitaOk() const {
    return bothLive && usedLive && runs >= 2
        && token == WorldGenerationA2R1WallclockTokens::Ok
        && !WorldGenerationA2R1WallclockFlags::DenseUint32;
  }
};

}
