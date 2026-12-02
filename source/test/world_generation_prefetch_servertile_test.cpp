#include "StarWorldGenerationPrefetchPlan.hpp"
#include "StarWorldGenerationPrefetchServerTileHarness.hpp"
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

TEST(WorldGenerationPrefetchServerTileTest, Flags_NoDense_NoLive_NoGui) {
  EXPECT_FALSE(WorldGenerationPrefetchServerTileFlags::RequiresGui);
  EXPECT_FALSE(WorldGenerationPrefetchServerTileFlags::DenseUint32);
  EXPECT_FALSE(WorldGenerationPrefetchServerTileFlags::WritesWorldStorage);
  EXPECT_FALSE(WorldGenerationPrefetchServerTileFlags::InstallToLive);
  EXPECT_FALSE(WorldGenerationPrefetchServerTileFlags::OpensPrograms);
  EXPECT_FALSE(WorldGenerationPrefetchServerTileFlags::TouchesStorageInstalaveis);
}

TEST(WorldGenerationPrefetchServerTileTest, STB_PrefetchPlanOffersMatchNewTerrain) {
  auto plan = planWorldGenerationPrefetch(Vec2F(0, 0), Vec2F(1, 0), 4, 4, 2, 8, 1);
  ASSERT_GE(plan.sectors.size(), 1u);
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromPrefetchPlan(plan);
  ASSERT_EQ(steps.size(), plan.sectors.size());

  auto result = WorldGenerationPrefetchServerTileDriver::planOffersOnly(steps);
  EXPECT_EQ(result.offered, plan.sectors.size());
  EXPECT_EQ(0u, result.skippedSaved);
  EXPECT_TRUE(result.stbPlanOffersOk(plan.sectors.size()));
  EXPECT_FALSE(result.writesWorldStorage);
}

TEST(WorldGenerationPrefetchServerTileTest, STB_ScenarioSkipsSaved) {
  auto scenario = makeFixedScenario();
  ASSERT_TRUE(scenario.valid());
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromScenario(scenario);
  ASSERT_GE(steps.size(), 9u);

  auto result = WorldGenerationPrefetchServerTileDriver::planOffersOnly(steps);
  EXPECT_GE(result.skippedSaved, 1u);
  EXPECT_EQ(1u, result.skippedSaved);
  // 7 NewTerrain/Startup + 1 Hot (first pass) = 8 offers; Saved skipped.
  EXPECT_EQ(8u, result.offered);
  EXPECT_FALSE(result.writesWorldStorage);
  EXPECT_FALSE(result.denseUint32);
}

TEST(WorldGenerationPrefetchServerTileTest, STC_MaterializePrivateFromPrefetchBaseTiles) {
  // Compose Prefetch FakeHost BaseTiles (PW) then ST-C private ServerTile.
  WorldGenerationPrefetchWsVivoFakeHost host;
  auto plan = planWorldGenerationPrefetch(Vec2F(0, 0), Vec2F(1, 0), 4, 4, 2, 8, 1);
  WorldGenerationPrefetchWsVivoRequest req;
  req.scratchPath = "scratch-stbc-fake.world";
  req.steps = WorldGenerationPrefetchWsVivoDriver::stepsFromPrefetchPlan(plan);
  req.wipeAfter = false;
  auto pw = WorldGenerationPrefetchWsVivoDriver::run(host, req);
  ASSERT_TRUE(pw.planInstallMatchesSeedable());

  auto pub = WorldGenerationPrefetchServerTileDriver::makeFakeBiomePublication(9001, 4u);
  WorldGenerationComputeServerTileMaterialize mat;
  mat.setEnabled(true);
  WorldGenerationPrefetchServerTileSectorSet materialized;
  auto result = WorldGenerationPrefetchServerTileDriver::runFakeMaterialize(
      mat, req.steps, pub, &materialized, false);

  EXPECT_TRUE(result.stcPrivateMaterializeOk(plan.sectors.size()));
  EXPECT_EQ(result.materializedPrivate, plan.sectors.size());
  EXPECT_FALSE(result.installToLive);
  ASSERT_NE(nullptr, mat.privateSector());
  EXPECT_EQ((BiomeIndex)4, (*mat.privateSector())(0, 0).blockBiomeIndex);
  EXPECT_FALSE(mat.lastRecord().installedToLive);
  EXPECT_TRUE(mat.lastRecord().privateServerTileArray);
  host.wipeScratch();
}

TEST(WorldGenerationPrefetchServerTileTest, STC_HotIdempotentNoRematerialize) {
  auto scenario = makeFixedScenario();
  ASSERT_TRUE(scenario.valid());
  auto steps = WorldGenerationPrefetchWsVivoDriver::stepsFromScenario(scenario);

  auto pub = WorldGenerationPrefetchServerTileDriver::makeFakeBiomePublication(9002, 5u);
  WorldGenerationComputeServerTileMaterialize mat;
  mat.setEnabled(true);
  WorldGenerationPrefetchServerTileSectorSet materialized;

  auto first = WorldGenerationPrefetchServerTileDriver::runFakeMaterialize(
      mat, steps, pub, &materialized, false);
  EXPECT_GE(first.materializedPrivate, 1u);
  EXPECT_EQ(1u, first.skippedSaved);
  uint64_t firstMat = first.materializedPrivate;

  auto second = WorldGenerationPrefetchServerTileDriver::runFakeMaterialize(
      mat, steps, pub, &materialized, false);
  EXPECT_GE(second.skippedHot, 1u);
  EXPECT_EQ(1u, second.skippedSaved);
  // Hot + already-materialized NewTerrain paths skip; no additional materialize required.
  EXPECT_EQ(0u, second.materializedPrivate);
  EXPECT_EQ(firstMat, (uint64_t)materialized.size());
}

TEST(WorldGenerationPrefetchServerTileTest, RefuseInstallToLive) {
  List<WorldGenerationPrefetchWsVivoStep> steps = {
      {{0, 0}, WorldGenerationStreamSectorKind::NewTerrain}};
  auto pub = WorldGenerationPrefetchServerTileDriver::makeFakeBiomePublication(9003, 1u);
  WorldGenerationComputeServerTileMaterialize mat;
  mat.setEnabled(true);
  auto result = WorldGenerationPrefetchServerTileDriver::runFakeMaterialize(
      mat, steps, pub, nullptr, true);
  EXPECT_EQ(1u, result.offered);
  EXPECT_EQ(1u, result.refusedInstallToLive);
  EXPECT_EQ(0u, result.materializedPrivate);
  EXPECT_EQ(WorldGenerationComputeServerTileMaterializeVerdict::RefusedInstallToLive,
      mat.lastRecord().verdict);
}

// ST-A cite: existing Compute ServerTileMaterialize* gtests remain authoritative.
TEST(WorldGenerationPrefetchServerTileTest, STA_CitePrivateVerdictName) {
  EXPECT_STREQ("MaterializedPrivateServerTileSector",
      WorldGenerationComputeServerTileMaterialize::verdictName(
          WorldGenerationComputeServerTileMaterializeVerdict::MaterializedPrivateServerTileSector));
  EXPECT_STREQ("RefusedInstallToLive",
      WorldGenerationComputeServerTileMaterialize::verdictName(
          WorldGenerationComputeServerTileMaterializeVerdict::RefusedInstallToLive));
}
