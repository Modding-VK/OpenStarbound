#include "StarWorldGenerationA2R2TerrestrialHarness.hpp"
#include "StarWorldGenerationMemory.hpp"
#include "StarWorldGenerationStreamingScenario.hpp"

#include "gtest/gtest.h"

#include <cstring>
#include <set>

using namespace Star;

TEST(WorldGenerationA2R2TerrestrialTest, Flags_NoGui_NoDense_NoPrograms_NoInstalaveis) {
  EXPECT_FALSE(WorldGenerationA2R2TerrestrialFlags::RequiresGui);
  EXPECT_FALSE(WorldGenerationA2R2TerrestrialFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationA2R2TerrestrialFlags::OpensPrograms);
  EXPECT_FALSE(WorldGenerationA2R2TerrestrialFlags::TouchesStorageInstalaveis);
  EXPECT_FALSE(WorldGenerationA2R2TerrestrialFlags::AllowsNoAssetsAdapterForOk);
  EXPECT_FALSE(WorldGenerationA2R2TerrestrialFlags::AllowsS2CompleteEntitiesAsOk);
  EXPECT_FALSE(WorldGenerationA2R2TerrestrialFlags::AllowsR1WallclockAsOk);
  EXPECT_STREQ(WorldGenerationA2R2TerrestrialTokens::Probe, "world_generation_a2_r2_terrestrial_probe");
}

TEST(WorldGenerationA2R2TerrestrialTest, TokensStable) {
  EXPECT_STREQ(WorldGenerationA2R2TerrestrialTokens::Ok, "HARNESS_OK");
  EXPECT_STREQ(WorldGenerationA2R2TerrestrialTokens::MissNoAssets, "HARNESS_MISS_NO_ASSETS");
  EXPECT_STREQ(WorldGenerationA2R2TerrestrialTokens::MissNoLiveWork, "HARNESS_MISS_NO_LIVEWORK");
  EXPECT_STREQ(WorldGenerationA2R2TerrestrialTokens::MissNoProbe, "HARNESS_MISS_NO_PROBE");
}

TEST(WorldGenerationA2R2TerrestrialTest, FixedScenarioMultiRegionShape) {
  auto scenario = worldGenerationA2R2FixedScenario();
  ASSERT_TRUE(scenario.valid());
  EXPECT_GE(scenario.route.size(), 4u);

  std::set<unsigned> regions;
  for (auto const& wp : scenario.route)
    regions.insert(worldGenerationA2R2RegionId(wp.sectorKey));
  EXPECT_GE(regions.size(), 2u);
}

TEST(WorldGenerationA2R2TerrestrialTest, PassWindowsDrainBeyondSingleSample) {
  auto scenario = worldGenerationA2R2FixedScenario();
  auto windows = worldGenerationStreamingPassWindows(scenario, 40);
  EXPECT_GE(windows.size(), 2u);
}

TEST(WorldGenerationA2R2TerrestrialTest, EmptyLiveWorkNeverClaimsOk) {
  auto scenario = worldGenerationA2R2FixedScenario();
  WorldGenerationMemoryLedger ledger;
  auto sample = worldGenerationStreamingWallClockSample(scenario, 40, 4, &ledger, {});
  EXPECT_FALSE(sample.valid);
  EXPECT_FALSE(sample.usedLiveGeneration);

  WorldGenerationA2R2TerrestrialRunLine line;
  line.token = WorldGenerationA2R2TerrestrialTokens::MissNoProbe;
  EXPECT_FALSE(line.aceitaOk());
}

TEST(WorldGenerationA2R2TerrestrialTest, MockLiveWorkMultiRegionAceita) {
  auto scenario = worldGenerationA2R2FixedScenario();
  WorldGenerationMemoryLedger ledger;
  std::set<unsigned> liveRegions;
  auto work = [&](unsigned sectorKey, WorldGenerationStreamingSectorOrigin) {
    liveRegions.insert(worldGenerationA2R2RegionId(sectorKey));
    return true;
  };
  auto sample = worldGenerationStreamingWallClockSample(scenario, 40, 4, &ledger, work);
  ASSERT_TRUE(sample.valid);
  ASSERT_TRUE(sample.usedLiveGeneration);

  auto windows = worldGenerationStreamingPassWindows(scenario, 40);
  WorldGenerationA2R2TerrestrialRunLine line;
  line.regions = worldGenerationA2R2CountRegions(liveRegions);
  line.biomeOrLayoutOk = line.regions >= 2;
  line.usedLive = true;
  line.gqDrainPasses = static_cast<unsigned>(windows.size());
  line.liveSectors = sample.liveSectorsGenerated;
  line.token = WorldGenerationA2R2TerrestrialTokens::Ok;
  EXPECT_TRUE(line.aceitaOk());

  line.regions = 1;
  line.biomeOrLayoutOk = false;
  EXPECT_FALSE(line.aceitaOk());
}
