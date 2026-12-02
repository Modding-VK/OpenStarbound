#pragma once

#include "StarWorldGenerationStreamingScenario.hpp"
#include "StarWorldRegionPartition.hpp"

#include <set>

// A2 residual R2 — Desktop LiveTerrestrial multi-region probe contract.
// Closes HARNESS_MISS_NO_PROBE for C2/C3/C4 (layout multi-região · usedLive ·
// GQ drain além S2 single sample). Cloud-safe: tokens + fixed route; empty
// liveWork never claims Ok. DenseUint32 off. Does not reopen S2/R1.
// Prefetch/S2/R1 bins alone are never ACEITA R2.

namespace Star {

struct WorldGenerationA2R2TerrestrialFlags {
  static constexpr bool RequiresGui = false;
  static constexpr bool DenseUint32 = false;
  static constexpr bool OpensPrograms = false;
  static constexpr bool TouchesStorageInstalaveis = false;
  static constexpr bool AllowsNoAssetsAdapterForOk = false;
  static constexpr bool AllowsS2CompleteEntitiesAsOk = false;
  static constexpr bool AllowsR1WallclockAsOk = false;
};

struct WorldGenerationA2R2TerrestrialTokens {
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* Miss = "HARNESS_MISS";
  static constexpr char const* MissNoAssets = "HARNESS_MISS_NO_ASSETS";
  static constexpr char const* MissNoLiveWork = "HARNESS_MISS_NO_LIVEWORK";
  static constexpr char const* MissNoProbe = "HARNESS_MISS_NO_PROBE";
  static constexpr char const* Probe = "world_generation_a2_r2_terrestrial_probe";
};

// Multi-region terrestrial route: sectorKeys 0,2,4,6 → four horizontal regions
// under WorldRegionPartition::SectorsPerRegion=2 on a 256×32 strip.
inline WorldGenerationStreamingScenario worldGenerationA2R2FixedScenario() {
  WorldGenerationStreamingScenario scenario;
  scenario.seed = 0x05b02ULL;
  scenario.configFingerprint = 0xc0ffee02ULL;
  scenario.modsFingerprint = 0x6d0d02ULL;
  scenario.saveFingerprint = 0x5a5e02ULL;
  scenario.label = "a2-r2-terrestrial-multiregion";
  scenario.route = {
      {0, 0, 0, false},
      {2, 15, 0, false},
      {4, 30, 0, false},
      {6, 45, 0, false},
      {0, 60, 0, false},
      {2, 75, 0, true},
      {4, 90, 0, false},
      {6, 105, 0, false},
  };
  return scenario;
}

inline unsigned worldGenerationA2R2RegionId(unsigned sectorKey) {
  return sectorKey / WorldRegionPartition::SectorsPerRegion;
}

inline unsigned worldGenerationA2R2CountRegions(
    std::set<unsigned> const& regionIds) {
  return static_cast<unsigned>(regionIds.size());
}

struct WorldGenerationA2R2TerrestrialRunLine {
  unsigned regions = 0;
  bool biomeOrLayoutOk = false;
  bool usedLive = false;
  unsigned gqDrainPasses = 0;
  unsigned liveSectors = 0;
  char const* token = WorldGenerationA2R2TerrestrialTokens::Miss;

  bool aceitaOk() const {
    return biomeOrLayoutOk && usedLive && regions >= 2 && gqDrainPasses >= 2
        && liveSectors >= 2 && token == WorldGenerationA2R2TerrestrialTokens::Ok
        && !WorldGenerationA2R2TerrestrialFlags::DenseUint32;
  }
};

}
