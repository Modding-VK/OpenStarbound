#include "StarWorldGenerationPrefetchL5ContinuousHarness.hpp"
#include "StarWorldGenerationPrefetchPlan.hpp"
#include "StarWorldGenerationPrefetchWsVivoHarness.hpp"

#include "gtest/gtest.h"

#include <cstring>

using namespace Star;

namespace {

WorldGenerationComputeRuntime::Options bothGatesOn() {
  WorldGenerationComputeRuntime::Options options;
  options.enabled = true;
  options.serverTileMaterializeLimited = true;
  options.liveInstallLimited = true;
  return options;
}

}

TEST(WorldGenerationPrefetchL5ContinuousTest, Flags_NoDense_NoGui) {
  EXPECT_FALSE(WorldGenerationPrefetchL5ContinuousFlags::RequiresGui);
  EXPECT_FALSE(WorldGenerationPrefetchL5ContinuousFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationPrefetchL5ContinuousFlags::OpensPrograms);
  EXPECT_FALSE(WorldGenerationPrefetchL5ContinuousFlags::TouchesStorageInstalaveis);
  EXPECT_FALSE(WorldGenerationPrefetchL5ContinuousFlags::StbcInstallToLive);
  EXPECT_STREQ(WorldGenerationPrefetchL5ContinuousTokens::Ok, "HARNESS_OK");
  EXPECT_STREQ(WorldGenerationPrefetchL5ContinuousTokens::Miss, "HARNESS_MISS");
  EXPECT_STREQ(WorldGenerationPrefetchL5ContinuousCite::WsHostType,
      "WorldStorageComputeLiveInstallHost");
  EXPECT_STREQ(WorldGenerationPrefetchL5ContinuousCite::ContinuousProbe,
      "world_generation_prefetch_l5_continuous_probe");
}

TEST(WorldGenerationPrefetchL5ContinuousTest, Continuous_FakeHost_HarnessOk_NoMidWipe) {
  auto plan = planWorldGenerationPrefetch(Vec2F(0, 0), Vec2F(1, 0), 4, 4, 2, 8, 1);
  ASSERT_GE(plan.sectors.size(), 1u);
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromPrefetchPlan(plan);

  WorldGenerationComputeRuntime runtime;
  runtime.startOnWorldThread(bothGatesOn());

  WorldGenerationPrefetchL5ContinuousFakeHost host;
  auto pub = WorldGenerationPrefetchL5ContinuousDriver::makeFakeBiomePublication(9301, 5u);
  auto result = WorldGenerationPrefetchL5ContinuousDriver::runFakeContinuous(
      runtime, host, steps, pub, false);

  EXPECT_EQ(result.prefetched, plan.sectors.size());
  EXPECT_EQ(result.offeredL5, plan.sectors.size());
  EXPECT_EQ(result.basetilesBeforeL5, plan.sectors.size());
  EXPECT_EQ(result.basetilesAfterL5, plan.sectors.size());
  EXPECT_EQ(result.installedLive, plan.sectors.size());
  EXPECT_EQ(result.rolledBack, plan.sectors.size());
  EXPECT_EQ(0u, result.refused);
  EXPECT_FALSE(result.wipedMid);
  EXPECT_TRUE(result.continuous);
  EXPECT_TRUE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchL5ContinuousTokens::Ok, result.harnessToken);
  EXPECT_FALSE(result.denseUint32);

  runtime.stopOnWorldThread();
}

// Desktop scenario contract: Prefetch seeds NewTerrain/StartupWarmup; L5 also offers HotRevisit.
TEST(WorldGenerationPrefetchL5ContinuousTest, HotRevisit_OfferedL5_ExceedsPrefetch_StillOk) {
  List<WorldGenerationPrefetchWsVivoStep> steps;
  steps.append({Vec2U(0, 0), WorldGenerationStreamSectorKind::NewTerrain});
  steps.append({Vec2U(1, 0), WorldGenerationStreamSectorKind::NewTerrain});
  steps.append({Vec2U(0, 0), WorldGenerationStreamSectorKind::HotRevisit});

  WorldGenerationComputeRuntime runtime;
  runtime.startOnWorldThread(bothGatesOn());

  WorldGenerationPrefetchL5ContinuousFakeHost host;
  auto pub = WorldGenerationPrefetchL5ContinuousDriver::makeFakeBiomePublication(9304, 6u);
  auto result = WorldGenerationPrefetchL5ContinuousDriver::runFakeContinuous(
      runtime, host, steps, pub, false);

  EXPECT_EQ(2u, result.prefetched);
  EXPECT_EQ(3u, result.offeredL5);
  EXPECT_EQ(2u, result.basetilesBeforeL5);
  EXPECT_EQ(2u, result.basetilesAfterL5);
  EXPECT_EQ(3u, result.installedLive);
  EXPECT_EQ(3u, result.rolledBack);
  EXPECT_TRUE(result.continuous);
  EXPECT_TRUE(result.harnessOk());
  EXPECT_FALSE(result.denseUint32);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationPrefetchL5ContinuousTest, MidWipe_Miss_NotContinuous) {
  auto plan = planWorldGenerationPrefetch(Vec2F(0, 0), Vec2F(1, 0), 4, 4, 2, 4, 1);
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromPrefetchPlan(plan);

  WorldGenerationComputeRuntime runtime;
  runtime.startOnWorldThread(bothGatesOn());

  WorldGenerationPrefetchL5ContinuousFakeHost host;
  auto pub = WorldGenerationPrefetchL5ContinuousDriver::makeFakeBiomePublication(9302, 4u);
  auto result = WorldGenerationPrefetchL5ContinuousDriver::runFakeContinuous(
      runtime, host, steps, pub, true);

  EXPECT_TRUE(result.wipedMid);
  EXPECT_GE(result.basetilesBeforeL5, 1u);
  EXPECT_EQ(0u, result.basetilesAfterL5);
  EXPECT_FALSE(result.continuous);
  EXPECT_FALSE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchL5ContinuousTokens::Miss, result.harnessToken);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationPrefetchL5ContinuousTest, DenseUint32_Miss) {
  auto plan = planWorldGenerationPrefetch(Vec2F(0, 0), Vec2F(1, 0), 4, 4, 2, 4, 1);
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromPrefetchPlan(plan);

  WorldGenerationComputeRuntime runtime;
  runtime.startOnWorldThread(bothGatesOn());

  WorldGenerationPrefetchL5ContinuousFakeHost host;
  auto pub = WorldGenerationPrefetchL5ContinuousDriver::makeFakeBiomePublication(9303, 3u);
  pub.identity.kernel = WorldGenerationComputeKernel::DenseUint32Xor;

  auto result = WorldGenerationPrefetchL5ContinuousDriver::runFakeContinuous(
      runtime, host, steps, pub, false);

  EXPECT_TRUE(result.denseUint32);
  EXPECT_FALSE(result.harnessOk());
  EXPECT_GE(result.refused, 1u);

  runtime.stopOnWorldThread();
}
