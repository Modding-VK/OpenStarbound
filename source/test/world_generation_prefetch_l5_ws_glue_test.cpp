#include "StarWorldGenerationPrefetchL5WsGlueHarness.hpp"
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
  scenario.seed = 0x0a1001ULL;
  scenario.configFingerprint = 0xc0ffee11ULL;
  scenario.modsFingerprint = 0x6d0d11ULL;
  scenario.saveFingerprint = 0x5a5e11ULL;
  scenario.label = "g1-prefetch-l5ws-route";
  scenario.route = {
      {0, 0, 0, false},
      {1, 10, 0, false},
      {2, 20, 0, true},
      {3, 30, 2, false},
  };
  return scenario;
}

WorldGenerationComputeRuntime::Options g1BothGatesOn() {
  WorldGenerationComputeRuntime::Options options;
  options.enabled = true;
  options.serverTileMaterializeLimited = true;
  options.liveInstallLimited = true;
  return options;
}

}

TEST(WorldGenerationPrefetchL5WsGlueTest, Flags_NoDense_NoGui_StbcNoLive) {
  EXPECT_FALSE(WorldGenerationPrefetchL5WsGlueFlags::RequiresGui);
  EXPECT_FALSE(WorldGenerationPrefetchL5WsGlueFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationPrefetchL5WsGlueFlags::WritesWorldStorage);
  EXPECT_FALSE(WorldGenerationPrefetchL5WsGlueFlags::OpensPrograms);
  EXPECT_FALSE(WorldGenerationPrefetchL5WsGlueFlags::TouchesStorageInstalaveis);
  EXPECT_FALSE(WorldGenerationPrefetchL5WsGlueFlags::StbcInstallToLive);
  EXPECT_FALSE(WorldGenerationPrefetchServerTileFlags::InstallToLive);
  EXPECT_STREQ(WorldGenerationPrefetchL5WsGlueHarnessTokens::Ok, "HARNESS_OK");
  EXPECT_STREQ(WorldGenerationPrefetchL5WsGlueHarnessTokens::Miss, "HARNESS_MISS");
}

TEST(WorldGenerationPrefetchL5WsGlueTest, G1_HarnessOk_PrefetchOffersThenL5InstallRollback) {
  auto plan = planWorldGenerationPrefetch(Vec2F(0, 0), Vec2F(1, 0), 4, 4, 2, 8, 1);
  ASSERT_GE(plan.sectors.size(), 1u);
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromPrefetchPlan(plan);

  WorldGenerationComputeRuntime runtime;
  runtime.startOnWorldThread(g1BothGatesOn());
  ASSERT_TRUE(runtime.serverTileMaterialize()->enabled());
  ASSERT_TRUE(runtime.liveInstall()->enabled());

  WorldGenerationPrefetchL5WsGlueFakeHost host;
  auto pub = WorldGenerationPrefetchL5WsGlueDriver::makeFakeBiomePublication(9201, 4u);
  auto result = WorldGenerationPrefetchL5WsGlueDriver::runFake(runtime, &host, steps, pub);

  EXPECT_EQ(result.offered, plan.sectors.size());
  EXPECT_EQ(result.installedLive, plan.sectors.size());
  EXPECT_EQ(result.rolledBack, plan.sectors.size());
  EXPECT_EQ(0u, result.refused);
  EXPECT_TRUE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchL5WsGlueHarnessTokens::Ok, result.harnessToken);
  EXPECT_FALSE(result.denseUint32);
  EXPECT_FALSE(result.writesWorldStorage);

  EXPECT_FALSE(runtime.serverTileMaterialize()->lastRecord().installedToLive);
  EXPECT_TRUE(runtime.serverTileMaterialize()->lastRecord().semanticComplete);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationPrefetchL5WsGlueTest, G1_HarnessMiss_GatesOff) {
  auto plan = planWorldGenerationPrefetch(Vec2F(0, 0), Vec2F(1, 0), 4, 4, 2, 4, 1);
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromPrefetchPlan(plan);

  WorldGenerationComputeRuntime runtime;
  WorldGenerationComputeRuntime::Options options;
  options.enabled = true;
  options.serverTileMaterializeLimited = false;
  options.liveInstallLimited = false;
  runtime.startOnWorldThread(options);

  WorldGenerationPrefetchL5WsGlueFakeHost host;
  auto pub = WorldGenerationPrefetchL5WsGlueDriver::makeFakeBiomePublication(9202, 3u);
  auto result = WorldGenerationPrefetchL5WsGlueDriver::runFake(runtime, &host, steps, pub);

  EXPECT_GE(result.offered, 1u);
  EXPECT_EQ(0u, result.installedLive);
  EXPECT_EQ(0u, result.rolledBack);
  EXPECT_FALSE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchL5WsGlueHarnessTokens::Miss, result.harnessToken);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationPrefetchL5WsGlueTest, G1_HarnessMiss_DenseUint32) {
  auto plan = planWorldGenerationPrefetch(Vec2F(0, 0), Vec2F(1, 0), 4, 4, 2, 4, 1);
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromPrefetchPlan(plan);

  WorldGenerationComputeRuntime runtime;
  runtime.startOnWorldThread(g1BothGatesOn());

  WorldGenerationPrefetchL5WsGlueFakeHost host;
  auto pub = WorldGenerationPrefetchL5WsGlueDriver::makeFakeBiomePublication(9203, 3u);
  pub.identity.kernel = WorldGenerationComputeKernel::DenseUint32Xor;
  auto result = WorldGenerationPrefetchL5WsGlueDriver::runFake(runtime, &host, steps, pub);

  EXPECT_TRUE(result.denseUint32);
  EXPECT_FALSE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchL5WsGlueHarnessTokens::Miss, result.harnessToken);
  EXPECT_EQ(0u, result.installedLive);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationPrefetchL5WsGlueTest, G1_HarnessMiss_ShadowDiverged) {
  auto plan = planWorldGenerationPrefetch(Vec2F(0, 0), Vec2F(1, 0), 4, 4, 2, 4, 1);
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromPrefetchPlan(plan);

  WorldGenerationComputeRuntime runtime;
  runtime.startOnWorldThread(g1BothGatesOn());

  WorldGenerationPrefetchL5WsGlueFakeHost host;
  ASSERT_TRUE(host.sectorReady(Vec2I{0, 0}));
  BiomeIndex const beforeEnv = host.liveEnv[0];
  auto pub = WorldGenerationPrefetchL5WsGlueDriver::makeFakeBiomePublication(9204, 5u);
  auto result = WorldGenerationPrefetchL5WsGlueDriver::runWsShaped(runtime, &host, steps, pub,
      WorldGenerationComputeShadowVerdict::Diverged);

  EXPECT_FALSE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchL5WsGlueHarnessTokens::Miss, result.harnessToken);
  EXPECT_EQ(0u, result.installedLive);
  EXPECT_EQ(beforeEnv, host.liveEnv[0]);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationPrefetchL5WsGlueTest, G1_ScenarioSkipsSaved_ThenHarnessOk) {
  auto scenario = makeFixedScenario();
  ASSERT_TRUE(scenario.valid());
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromScenario(scenario);

  WorldGenerationComputeRuntime runtime;
  runtime.startOnWorldThread(g1BothGatesOn());

  WorldGenerationPrefetchL5WsGlueFakeHost host;
  auto pub = WorldGenerationPrefetchL5WsGlueDriver::makeFakeBiomePublication(9205, 2u);
  auto result = WorldGenerationPrefetchL5WsGlueDriver::runFake(runtime, &host, steps, pub);

  EXPECT_GE(result.skippedSaved, 1u);
  EXPECT_GE(result.offered, 1u);
  EXPECT_EQ(result.installedLive, result.offered);
  EXPECT_EQ(result.rolledBack, result.offered);
  EXPECT_TRUE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchL5WsGlueHarnessTokens::Ok, result.harnessToken);

  runtime.stopOnWorldThread();
}

TEST(WorldGenerationPrefetchL5WsGlueTest, Cite_L5BridgeAndWsHostNames) {
  EXPECT_TRUE(std::strstr(WorldGenerationPrefetchL5WsGlueCite::BridgeApi, "LiveInstall") != nullptr);
  EXPECT_TRUE(std::strstr(WorldGenerationPrefetchL5WsGlueCite::BridgeChannelsApi, "bridgeChannels")
      != nullptr);
  EXPECT_TRUE(std::strstr(WorldGenerationPrefetchL5WsGlueCite::RollbackApi, "rollback") != nullptr);
  EXPECT_STREQ(WorldGenerationPrefetchL5WsGlueCite::WsHostType, "WorldStorageComputeLiveInstallHost");
  EXPECT_STREQ(WorldGenerationPrefetchL5WsGlueCite::L5WsProbeTarget,
      "world_generation_l5_ws_live_install_probe");
  EXPECT_TRUE(std::strstr(WorldGenerationPrefetchL5WsGlueCite::L5WsProbeTarget, "l5_ws") != nullptr);
  EXPECT_STREQ("HARNESS_OK", WorldGenerationPrefetchL5WsGlueHarnessTokens::Ok);
  EXPECT_STREQ("HARNESS_MISS", WorldGenerationPrefetchL5WsGlueHarnessTokens::Miss);
}
