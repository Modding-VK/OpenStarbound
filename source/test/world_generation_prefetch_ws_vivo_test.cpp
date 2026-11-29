#include "StarWorldGenerationPrefetchPlan.hpp"
#include "StarWorldGenerationPrefetchWsVivoHarness.hpp"
#include "StarWorldGenerationStreamingScenario.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldGenerationStreamingScenario makeFixedScenario() {
  WorldGenerationStreamingScenario scenario;
  scenario.seed = 0x05b01ULL;
  scenario.configFingerprint = 0xc0ffee01ULL;
  scenario.modsFingerprint = 0x6d0d00ULL;
  scenario.saveFingerprint = 0x5a5e01ULL;
  scenario.label = "val01-route-save-cloud";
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

}

TEST(WorldGenerationPrefetchWsVivoTest, Flags_NoGui_NoDense_NoPrograms) {
  EXPECT_FALSE(WorldGenerationPrefetchWsVivoFlags::RequiresGui);
  EXPECT_FALSE(WorldGenerationPrefetchWsVivoFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationPrefetchWsVivoFlags::OpensPrograms);
  EXPECT_FALSE(WorldGenerationPrefetchWsVivoFlags::TouchesStorageInstalaveis);
  EXPECT_FALSE(WorldGenerationPrefetchWsVivoFakeHost::WritesWorldStorage);
  EXPECT_FALSE(WorldGenerationPrefetchWsVivoFakeHost::OpensSqlite);
}

TEST(WorldGenerationPrefetchWsVivoTest, PrefetchPlanSeedsAllNewTerrainToBaseTiles) {
  WorldGenerationPrefetchWsVivoFakeHost host;
  auto plan = planWorldGenerationPrefetch(Vec2F(0, 0), Vec2F(1, 0), 4, 4, 2, 8, 1);
  ASSERT_GE(plan.sectors.size(), 1u);

  WorldGenerationPrefetchWsVivoRequest req;
  req.scratchPath = "scratch-prefetch-ws-fake.world";
  req.steps = WorldGenerationPrefetchWsVivoDriver::stepsFromPrefetchPlan(plan);
  req.wipeAfter = true;

  auto result = WorldGenerationPrefetchWsVivoDriver::run(host, req);
  EXPECT_EQ(WorldGenerationPrefetchWsVivoSurface::FakeHost, result.surface);
  EXPECT_TRUE(result.opened);
  EXPECT_TRUE(result.drained);
  EXPECT_EQ(result.queuedPrefetch, plan.sectors.size());
  EXPECT_EQ(result.basetilesReached, plan.sectors.size());
  EXPECT_EQ(0u, result.skippedSaved);
  EXPECT_EQ(0u, result.refusedQueue);
  EXPECT_TRUE(result.planInstallMatchesSeedable());
  EXPECT_TRUE(result.closed);
  EXPECT_TRUE(result.wiped);
  EXPECT_FALSE(host.scratchOpen());
}

TEST(WorldGenerationPrefetchWsVivoTest, ScenarioOriginsSkipSavedAndHotComplete) {
  auto scenario = makeFixedScenario();
  ASSERT_TRUE(scenario.valid());
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromScenario(scenario);
  ASSERT_GE(steps.size(), 9u);

  WorldGenerationPrefetchWsVivoFakeHost host;
  WorldGenerationPrefetchWsVivoRequest req;
  req.scratchPath = "scratch-prefetch-ws-scenario.world";
  req.steps = steps;
  req.wipeAfter = false;
  auto result = WorldGenerationPrefetchWsVivoDriver::run(host, req);
  ASSERT_TRUE(result.opened);
  ASSERT_TRUE(result.drained);
  EXPECT_EQ(1u, result.skippedSaved);
  // Hot arrives before drain in one-shot driver; reopen path asserts skip.
  EXPECT_TRUE(result.planInstallMatchesSeedable());
  EXPECT_EQ(7u, result.seedableExpected);
  EXPECT_EQ(7u, result.basetilesReached);
  EXPECT_EQ(0u, result.refusedQueue);

  // PW-C: after BaseTiles, HotRevisit must not re-queue.
  ASSERT_TRUE(host.scratchOpen() || host.openScratch("scratch-prefetch-ws-scenario.world"));
  // Driver closed scratch; re-open and re-seed levels from first pass via seedBaseTiles.
  ASSERT_TRUE(host.openScratch("scratch-prefetch-ws-hot.world"));
  for (auto const& step : steps) {
    if (step.kind == WorldGenerationStreamSectorKind::NewTerrain
        || step.kind == WorldGenerationStreamSectorKind::StartupWarmup
        || step.kind == WorldGenerationStreamSectorKind::HotRevisit)
      host.seedBaseTiles(step.sector);
  }
  uint64_t skippedHot = 0;
  for (auto const& step : steps) {
    if (step.kind != WorldGenerationStreamSectorKind::HotRevisit)
      continue;
    auto level = host.generationLevel(step.sector);
    ASSERT_TRUE(level);
    EXPECT_GE(*level, WorldGenerationPrefetchWsSectorLevel::BaseTiles);
    EXPECT_FALSE(host.queuePrefetch(step.sector));
    ++skippedHot;
  }
  EXPECT_EQ(1u, skippedHot);
  host.wipeScratch();
}

TEST(WorldGenerationPrefetchWsVivoTest, EmptyScratchPathRefused) {
  WorldGenerationPrefetchWsVivoFakeHost host;
  WorldGenerationPrefetchWsVivoRequest req;
  req.scratchPath = "";
  req.steps = {{{0, 0}, WorldGenerationStreamSectorKind::NewTerrain}};
  auto result = WorldGenerationPrefetchWsVivoDriver::run(host, req);
  EXPECT_FALSE(result.opened);
  EXPECT_FALSE(result.planInstallMatchesSeedable());
}
