#include "StarWorldGenerationA2R1WallclockHarness.hpp"
#include "StarWorldGenerationMemory.hpp"
#include "StarWorldGenerationStreamingScenario.hpp"

#include "gtest/gtest.h"

#include <cstring>

using namespace Star;

TEST(WorldGenerationA2R1WallclockTest, Flags_NoGui_NoDense_NoPrograms_NoInstalaveis) {
  EXPECT_FALSE(WorldGenerationA2R1WallclockFlags::RequiresGui);
  EXPECT_FALSE(WorldGenerationA2R1WallclockFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationA2R1WallclockFlags::OpensPrograms);
  EXPECT_FALSE(WorldGenerationA2R1WallclockFlags::TouchesStorageInstalaveis);
  EXPECT_FALSE(WorldGenerationA2R1WallclockFlags::AllowsNoAssetsAdapterForOk);
  EXPECT_STREQ(WorldGenerationA2R1WallclockTokens::Probe, "world_generation_a2_r1_wallclock_probe");
}

TEST(WorldGenerationA2R1WallclockTest, TokensStable) {
  EXPECT_STREQ(WorldGenerationA2R1WallclockTokens::Ok, "HARNESS_OK");
  EXPECT_STREQ(WorldGenerationA2R1WallclockTokens::MissNoAssets, "HARNESS_MISS_NO_ASSETS");
  EXPECT_STREQ(WorldGenerationA2R1WallclockTokens::MissNoLiveWork, "HARNESS_MISS_NO_LIVEWORK");
  EXPECT_STREQ(WorldGenerationA2R1WallclockTokens::MissNoProbe, "HARNESS_MISS_NO_PROBE");
}

TEST(WorldGenerationA2R1WallclockTest, FixedScenarioValidVal01Shape) {
  auto scenario = worldGenerationA2R1FixedScenario();
  ASSERT_TRUE(scenario.valid());
  EXPECT_EQ(scenario.route.size(), 9u);
}

TEST(WorldGenerationA2R1WallclockTest, EmptyLiveWorkNeverClaimsOk) {
  auto scenario = worldGenerationA2R1FixedScenario();
  WorldGenerationMemoryLedger ledger;
  auto sample = worldGenerationStreamingWallClockSample(scenario, 40, 4, &ledger, {});
  EXPECT_FALSE(sample.valid);
  EXPECT_FALSE(sample.usedLiveGeneration);
  EXPECT_EQ(sample.sectorsPerSecond(), 0.0);

  WorldGenerationA2R1WallclockRunLine line;
  line.token = WorldGenerationA2R1WallclockTokens::MissNoLiveWork;
  line.runs = 2;
  EXPECT_FALSE(line.aceitaOk());
}

TEST(WorldGenerationA2R1WallclockTest, MockLiveWorkBothLiveButAceitaNeedsRunsToken) {
  auto scenario = worldGenerationA2R1FixedScenario();
  WorldGenerationMemoryLedger ledgerA;
  WorldGenerationMemoryLedger ledgerB;
  auto work = [](unsigned, WorldGenerationStreamingSectorOrigin) { return true; };
  auto a = worldGenerationStreamingWallClockSample(scenario, 40, 4, &ledgerA, work);
  auto b = worldGenerationStreamingWallClockSample(scenario, 40, 4, &ledgerB, work);
  auto ab = compareWorldGenerationStreamingWallClockAB(a, b);
  ASSERT_TRUE(ab.bothLive());

  WorldGenerationA2R1WallclockRunLine line;
  line.bothLive = true;
  line.usedLive = true;
  line.runs = 2;
  line.spsA = a.sectorsPerSecond();
  line.spsB = b.sectorsPerSecond();
  line.token = WorldGenerationA2R1WallclockTokens::Ok;
  EXPECT_TRUE(line.aceitaOk());

  // NoAssets-shaped mock must not be treated as Desktop ACEITA without Ok+runs.
  line.token = WorldGenerationA2R1WallclockTokens::MissNoProbe;
  EXPECT_FALSE(line.aceitaOk());
}
