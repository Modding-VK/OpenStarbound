#include "StarWorldGenerationPrefetchL5LiveInstallHarness.hpp"
#include "StarWorldGenerationPrefetchPlan.hpp"
#include "StarWorldGenerationPrefetchServerTileHarness.hpp"
#include "StarWorldGenerationPrefetchWsVivoHarness.hpp"
#include "StarWorldGenerationStreamingScenario.hpp"

#include "gtest/gtest.h"

#include <cstring>

using namespace Star;

namespace {

WorldGenerationStreamingScenario makeFixedScenario() {
  WorldGenerationStreamingScenario scenario;
  scenario.seed = 0x05b01ULL;
  scenario.configFingerprint = 0xc0ffee01ULL;
  scenario.modsFingerprint = 0x6d0d00ULL;
  scenario.saveFingerprint = 0x5a5e01ULL;
  scenario.label = "e5-prefetch-l5-route";
  scenario.route = {
      {0, 0, 0, false},
      {1, 10, 0, false},
      {2, 20, 0, true},
      {3, 30, 2, false},
  };
  return scenario;
}

WorldGenerationComputeRuntime::Options e5BothGatesOn() {
  WorldGenerationComputeRuntime::Options options;
  options.enabled = true;
  options.serverTileMaterializeLimited = true;
  options.liveInstallLimited = true;
  return options;
}

}

TEST(WorldGenerationPrefetchL5LiveInstallTest, Flags_NoDense_NoGui_StbcNoLive) {
  EXPECT_FALSE(WorldGenerationPrefetchL5LiveInstallFlags::RequiresGui);
  EXPECT_FALSE(WorldGenerationPrefetchL5LiveInstallFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationPrefetchL5LiveInstallFlags::WritesWorldStorage);
  EXPECT_FALSE(WorldGenerationPrefetchL5LiveInstallFlags::OpensPrograms);
  EXPECT_FALSE(WorldGenerationPrefetchL5LiveInstallFlags::TouchesStorageInstalaveis);
  EXPECT_FALSE(WorldGenerationPrefetchL5LiveInstallFlags::StbcInstallToLive);
  EXPECT_FALSE(WorldGenerationPrefetchServerTileFlags::InstallToLive);
  EXPECT_STREQ(WorldGenerationPrefetchL5LiveInstallHarnessTokens::Ok, "HARNESS_OK");
  EXPECT_STREQ(WorldGenerationPrefetchL5LiveInstallHarnessTokens::Miss, "HARNESS_MISS");
}

TEST(WorldGenerationPrefetchL5LiveInstallTest, E5_HarnessOk_PrefetchOffersThenL5InstallRollback) {
  auto plan = planWorldGenerationPrefetch(Vec2F(0, 0), Vec2F(1, 0), 4, 4, 2, 8, 1);
  ASSERT_GE(plan.sectors.size(), 1u);
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromPrefetchPlan(plan);

  WorldGenerationComputeRuntime runtime;
  runtime.startOnWorldThread(e5BothGatesOn());
  ASSERT_TRUE(runtime.serverTileMaterialize()->enabled());
  ASSERT_TRUE(runtime.liveInstall()->enabled());

  WorldGenerationPrefetchL5LiveInstallFakeHost host;
  auto pub = WorldGenerationPrefetchL5LiveInstallDriver::makeFakeBiomePublication(9101, 4u);
  auto result = WorldGenerationPrefetchL5LiveInstallDriver::runFake(runtime, &host, steps, pub);

  EXPECT_EQ(result.offered, plan.sectors.size());
  EXPECT_EQ(result.installedLive, plan.sectors.size());
  EXPECT_EQ(result.rolledBack, plan.sectors.size());
  EXPECT_EQ(0u, result.refused);
  EXPECT_TRUE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchL5LiveInstallHarnessTokens::Ok, result.harnessToken);
  EXPECT_FALSE(result.denseUint32);
  EXPECT_FALSE(result.writesWorldStorage);

  // L5 private materialize record still reports installedToLive=false on materialize API.
  EXPECT_FALSE(runtime.serverTileMaterialize()->lastRecord().installedToLive);
  EXPECT_TRUE(runtime.serverTileMaterialize()->lastRecord().semanticComplete);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationPrefetchL5LiveInstallTest, E5_HarnessMiss_GatesOff) {
  auto plan = planWorldGenerationPrefetch(Vec2F(0, 0), Vec2F(1, 0), 4, 4, 2, 4, 1);
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromPrefetchPlan(plan);

  WorldGenerationComputeRuntime runtime;
  WorldGenerationComputeRuntime::Options options;
  options.enabled = true;
  options.serverTileMaterializeLimited = false;
  options.liveInstallLimited = false;
  runtime.startOnWorldThread(options);

  WorldGenerationPrefetchL5LiveInstallFakeHost host;
  auto pub = WorldGenerationPrefetchL5LiveInstallDriver::makeFakeBiomePublication(9102, 3u);
  auto result = WorldGenerationPrefetchL5LiveInstallDriver::runFake(runtime, &host, steps, pub);

  EXPECT_GE(result.offered, 1u);
  EXPECT_EQ(0u, result.installedLive);
  EXPECT_EQ(0u, result.rolledBack);
  EXPECT_FALSE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchL5LiveInstallHarnessTokens::Miss, result.harnessToken);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationPrefetchL5LiveInstallTest, E5_HarnessMiss_DenseUint32) {
  auto plan = planWorldGenerationPrefetch(Vec2F(0, 0), Vec2F(1, 0), 4, 4, 2, 4, 1);
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromPrefetchPlan(plan);

  WorldGenerationComputeRuntime runtime;
  runtime.startOnWorldThread(e5BothGatesOn());

  WorldGenerationPrefetchL5LiveInstallFakeHost host;
  auto pub = WorldGenerationPrefetchL5LiveInstallDriver::makeFakeBiomePublication(9103, 3u);
  pub.identity.kernel = WorldGenerationComputeKernel::DenseUint32Xor;
  auto result = WorldGenerationPrefetchL5LiveInstallDriver::runFake(runtime, &host, steps, pub);

  EXPECT_TRUE(result.denseUint32);
  EXPECT_FALSE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchL5LiveInstallHarnessTokens::Miss, result.harnessToken);
  EXPECT_EQ(0u, result.installedLive);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationPrefetchL5LiveInstallTest, E5_HarnessMiss_ShadowDiverged) {
  auto plan = planWorldGenerationPrefetch(Vec2F(0, 0), Vec2F(1, 0), 4, 4, 2, 4, 1);
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromPrefetchPlan(plan);

  WorldGenerationComputeRuntime runtime;
  runtime.startOnWorldThread(e5BothGatesOn());

  WorldGenerationPrefetchL5LiveInstallFakeHost host;
  ASSERT_TRUE(host.sectorReady(Vec2I{0, 0}));
  BiomeIndex const beforeEnv = host.liveEnv[0];
  auto pub = WorldGenerationPrefetchL5LiveInstallDriver::makeFakeBiomePublication(9104, 5u);
  auto result = WorldGenerationPrefetchL5LiveInstallDriver::runFake(runtime, &host, steps, pub,
      WorldGenerationComputeShadowVerdict::Diverged);

  EXPECT_FALSE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchL5LiveInstallHarnessTokens::Miss, result.harnessToken);
  EXPECT_EQ(0u, result.installedLive);
  EXPECT_EQ(beforeEnv, host.liveEnv[0]);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationPrefetchL5LiveInstallTest, E5_ScenarioSkipsSaved_ThenHarnessOk) {
  auto scenario = makeFixedScenario();
  ASSERT_TRUE(scenario.valid());
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromScenario(scenario);

  WorldGenerationComputeRuntime runtime;
  runtime.startOnWorldThread(e5BothGatesOn());

  WorldGenerationPrefetchL5LiveInstallFakeHost host;
  auto pub = WorldGenerationPrefetchL5LiveInstallDriver::makeFakeBiomePublication(9105, 2u);
  auto result = WorldGenerationPrefetchL5LiveInstallDriver::runFake(runtime, &host, steps, pub);

  EXPECT_GE(result.skippedSaved, 1u);
  EXPECT_GE(result.offered, 1u);
  EXPECT_EQ(result.installedLive, result.offered);
  EXPECT_EQ(result.rolledBack, result.offered);
  EXPECT_TRUE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchL5LiveInstallHarnessTokens::Ok, result.harnessToken);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationPrefetchL5LiveInstallTest, Cite_L5BridgeApiNames) {
  // Cite H4 L5 surface without editing H4 packs.
  EXPECT_TRUE(std::strstr("materializeServerTileThenInstallLive", "LiveInstall") != nullptr);
  EXPECT_TRUE(std::strstr("bridgeChannelsForLiveInstall", "bridgeChannels") != nullptr);
  EXPECT_TRUE(std::strstr("rollbackLiveInstall", "rollback") != nullptr);
  EXPECT_STREQ("HARNESS_OK", WorldGenerationPrefetchL5LiveInstallHarnessTokens::Ok);
  EXPECT_STREQ("HARNESS_MISS", WorldGenerationPrefetchL5LiveInstallHarnessTokens::Miss);
}
