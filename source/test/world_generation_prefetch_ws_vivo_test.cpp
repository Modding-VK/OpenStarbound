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
  req.targetLevel = WorldGenerationPrefetchWsSectorLevel::BaseTiles;

  auto result = WorldGenerationPrefetchWsVivoDriver::run(host, req);
  EXPECT_EQ(WorldGenerationPrefetchWsVivoSurface::FakeHost, result.surface);
  EXPECT_TRUE(result.opened);
  EXPECT_TRUE(result.drained);
  EXPECT_EQ(result.queuedPrefetch, plan.sectors.size());
  EXPECT_EQ(result.basetilesReached, plan.sectors.size());
  EXPECT_EQ(0u, result.completeReached);
  EXPECT_EQ(0u, result.skippedSaved);
  EXPECT_EQ(0u, result.refusedQueue);
  EXPECT_EQ(0u, result.entitiesSeen);
  EXPECT_TRUE(result.planInstallMatchesSeedable());
  EXPECT_TRUE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchWsVivoHarnessTokens::Ok, result.harnessToken);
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
  EXPECT_TRUE(result.planInstallMatchesSeedable());
  EXPECT_EQ(7u, result.seedableExpected);
  EXPECT_EQ(7u, result.basetilesReached);
  EXPECT_EQ(0u, result.refusedQueue);
  EXPECT_TRUE(result.harnessOk());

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
  EXPECT_FALSE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchWsVivoHarnessTokens::Miss, result.harnessToken);
}

TEST(WorldGenerationPrefetchWsVivoTest, Complete_FakeHost_ScenarioHarnessOk_EntitiesZero) {
  auto scenario = makeFixedScenario();
  ASSERT_TRUE(scenario.valid());

  WorldGenerationPrefetchWsVivoFakeHost host;
  WorldGenerationPrefetchWsVivoRequest req;
  req.scratchPath = "scratch-prefetch-ws-complete.world";
  req.steps = WorldGenerationPrefetchWsVivoDriver::stepsFromScenario(scenario);
  req.wipeAfter = true;
  req.targetLevel = WorldGenerationPrefetchWsSectorLevel::Complete;

  auto result = WorldGenerationPrefetchWsVivoDriver::runToLevel(host, req,
      WorldGenerationPrefetchWsSectorLevel::Complete);
  EXPECT_TRUE(result.opened);
  EXPECT_TRUE(result.drained);
  EXPECT_EQ(1u, result.skippedSaved);
  EXPECT_EQ(7u, result.seedableExpected);
  EXPECT_EQ(7u, result.queuedActivation);
  EXPECT_EQ(0u, result.queuedPrefetch);
  EXPECT_EQ(7u, result.basetilesReached);
  EXPECT_EQ(7u, result.completeReached);
  EXPECT_EQ(0u, result.entitiesSeen);
  EXPECT_TRUE(result.completeMatchesSeedable());
  EXPECT_TRUE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchWsVivoHarnessTokens::Ok, result.harnessToken);
  EXPECT_FALSE(host.scratchOpen());
}

TEST(WorldGenerationPrefetchWsVivoTest, Complete_Miss_DenseUint32) {
  WorldGenerationPrefetchWsVivoFakeHost host;
  WorldGenerationPrefetchWsVivoRequest req;
  req.scratchPath = "scratch-prefetch-ws-dense.world";
  req.steps = {{{0, 0}, WorldGenerationStreamSectorKind::NewTerrain}};
  req.targetLevel = WorldGenerationPrefetchWsSectorLevel::Complete;
  req.forceDenseUint32Miss = true;

  auto result = WorldGenerationPrefetchWsVivoDriver::runToLevel(host, req,
      WorldGenerationPrefetchWsSectorLevel::Complete);
  EXPECT_FALSE(result.opened);
  EXPECT_TRUE(result.denseUint32);
  EXPECT_EQ(0u, result.completeReached);
  EXPECT_FALSE(result.harnessOk());
  EXPECT_STREQ(WorldGenerationPrefetchWsVivoHarnessTokens::Miss, result.harnessToken);
}

TEST(WorldGenerationPrefetchWsVivoTest, SeedComplete_HotSkipAfterComplete) {
  WorldGenerationPrefetchWsVivoFakeHost host;
  ASSERT_TRUE(host.openScratch("scratch-prefetch-ws-seed-complete.world"));
  host.seedComplete({1, 1});
  auto level = host.generationLevel({1, 1});
  ASSERT_TRUE(level);
  EXPECT_EQ(WorldGenerationPrefetchWsSectorLevel::Complete, *level);
  EXPECT_FALSE(host.queueActivation({1, 1}));
  EXPECT_FALSE(host.queuePrefetch({1, 1}));
  host.wipeScratch();
}

TEST(WorldGenerationPrefetchWsVivoTest, SamePass_FakeHost_EntitiesSkip) {
  EXPECT_FALSE(WorldGenerationPrefetchWsVivoFlags::DenseUint32);
  char const* token = worldGenerationPrefetchSamePassToken(/*complete*/ 7, /*entities*/ 0,
      /*wipedMid*/ false, /*splitPass*/ false, /*facadeOnly*/ false,
      WorldGenerationPrefetchWsVivoSurface::FakeHost, /*dense*/ false);
  EXPECT_STREQ(WorldGenerationPrefetchWsVivoHarnessTokens::EntitiesSkip, token);

  WorldGenerationPrefetchWsVivoResult result;
  result.surface = WorldGenerationPrefetchWsVivoSurface::FakeHost;
  result.completeReached = 7;
  result.entitiesSeen = 0;
  result.samePass = false;
  result.harnessToken = token;
  EXPECT_FALSE(result.samePassOk());
  EXPECT_FALSE(result.harnessOk());
}

TEST(WorldGenerationPrefetchWsVivoTest, SamePass_MissEntities_And_OkPredicate) {
  char const* miss = worldGenerationPrefetchSamePassToken(3, 0, false, false, false,
      WorldGenerationPrefetchWsVivoSurface::LiveWorldStorage, false);
  EXPECT_STREQ(WorldGenerationPrefetchWsVivoHarnessTokens::MissEntities, miss);

  char const* ok = worldGenerationPrefetchSamePassToken(3, 12, false, false, false,
      WorldGenerationPrefetchWsVivoSurface::LiveWorldStorage, false);
  EXPECT_STREQ(WorldGenerationPrefetchWsVivoHarnessTokens::Ok, ok);

  WorldGenerationPrefetchWsVivoResult pass;
  pass.surface = WorldGenerationPrefetchWsVivoSurface::LiveWorldStorage;
  pass.completeReached = 3;
  pass.entitiesSeen = 12;
  pass.samePass = true;
  pass.wipedMid = false;
  pass.denseUint32 = false;
  pass.harnessToken = ok;
  EXPECT_TRUE(pass.samePassOk());
  EXPECT_TRUE(pass.harnessOk());

  // Complete-only rule unchanged: entities must be 0.
  WorldGenerationPrefetchWsVivoResult completeOnly;
  completeOnly.opened = true;
  completeOnly.drained = true;
  completeOnly.seedableExpected = 3;
  completeOnly.completeReached = 3;
  completeOnly.entitiesSeen = 0;
  EXPECT_TRUE(completeOnly.completeMatchesSeedable());
}

TEST(WorldGenerationPrefetchWsVivoTest, SamePass_DenseUint32_And_FacadeFraud) {
  EXPECT_STREQ(WorldGenerationPrefetchWsVivoHarnessTokens::Miss,
      worldGenerationPrefetchSamePassToken(1, 1, false, false, false,
          WorldGenerationPrefetchWsVivoSurface::LiveWorldStorage, /*dense*/ true));
  EXPECT_STREQ(WorldGenerationPrefetchWsVivoHarnessTokens::MissFacadeFraud,
      worldGenerationPrefetchSamePassToken(1, 5, false, false, /*facadeOnly*/ true,
          WorldGenerationPrefetchWsVivoSurface::LiveWorldStorage, false));
  EXPECT_STREQ(WorldGenerationPrefetchWsVivoHarnessTokens::MissSplitPass,
      worldGenerationPrefetchSamePassToken(1, 5, /*wipedMid*/ true, false, false,
          WorldGenerationPrefetchWsVivoSurface::LiveWorldStorage, false));
}

// OT-173: Adopt Complete-from-facade leaves 0 entities → adapter must seed.
TEST(WorldGenerationPrefetchWsVivoTest, SamePass_AdoptNeedsEntitySeedPredicate) {
  EXPECT_FALSE(WorldGenerationPrefetchWsVivoFlags::DenseUint32);
  EXPECT_TRUE(worldGenerationPrefetchAdoptNeedsEntitySeed(0));
  EXPECT_FALSE(worldGenerationPrefetchAdoptNeedsEntitySeed(1));
  EXPECT_FALSE(worldGenerationPrefetchAdoptNeedsEntitySeed(12));
}
