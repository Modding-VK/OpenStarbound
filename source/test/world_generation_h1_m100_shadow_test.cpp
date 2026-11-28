#include "gtest/gtest.h"

#include "StarWorldGenerationH1ShadowAdoption.hpp"

using namespace Star;

namespace {

WorldGenerationPreparedTerrainFieldsPayload sampleTerrain() {
  WorldGenerationPreparedTerrainFieldsPayload payload;
  payload.fieldRevision = 4;
  payload.width = 32;
  payload.height = 32;
  payload.biomeToken = 0x11;
  payload.terrainToken = 0x22;
  payload.sampleBytes = 96;
  return payload;
}

}

// H1 m100 cloud-safe adoption gaps. Does NOT claim 100% until CI filter PASS.

TEST(WorldGenerationH1M100ShadowTest, APipePrivateComputeToAdoptedShadow) {
  WorldGenerationH1ShadowAdoptionHarness harness;
  auto record = harness.adoptPrivateBaseTiles(1, {0, 0}, 11, 3);
  EXPECT_EQ(WorldGenerationH1AdoptionDecision::AdoptedShadow, record.decision);
  EXPECT_FALSE(record.writesWorldStorage);
  EXPECT_NE(0u, record.adoptionToken);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::AppliedShadow, record.intent.outcome);
  EXPECT_GE(harness.metrics().sectorsAdopted, 1u);
  EXPECT_TRUE(harness.allRecordsRefuseWorldStorageWrite());
  EXPECT_EQ(1u, harness.shadow().pathInterestCount(1, {0, 0}));
}

TEST(WorldGenerationH1M100ShadowTest, ARefuseLiveDeferredAndStale) {
  WorldGenerationH1ShadowAdoptionHarness harness;
  WorldGenerationPreparedProductIdentity identity{{2, 3}, 11, 12, 13};
  auto live = harness.adoptTerrainShadow(
      7, identity, sampleTerrain(), WorldGenerationLivePublishMode::LiveDeferred);
  EXPECT_EQ(WorldGenerationH1AdoptionDecision::RejectedLiveDeferred, live.decision);
  EXPECT_FALSE(live.writesWorldStorage);
  EXPECT_EQ(0u, harness.adoptionCount());

  auto ok = harness.adoptTerrainShadow(7, identity, sampleTerrain());
  ASSERT_EQ(WorldGenerationH1AdoptionDecision::AdoptedShadow, ok.decision);

  WorldGenerationPreparedProductIdentity stale = identity;
  stale.templateRevision = 99;
  auto staged = harness.store().stageHandoff(7,
      ok.intent.path.productId, identity);
  auto staleIntent = harness.bridge().prepareFromStaged(harness.store(), staged.path, stale);
  // Re-decide through public adopt path shape: prepare then refuse.
  EXPECT_EQ(WorldGenerationLivePublishOutcome::StaleIdentity, staleIntent.outcome);
  EXPECT_FALSE(staleIntent.writesWorldStorage);
}

TEST(WorldGenerationH1M100ShadowTest, ARecovCancelAndReadopt) {
  WorldGenerationH1ShadowAdoptionHarness harness;
  WorldGenerationDependencyNode node{{4, 7}, 1};
  WorldGenerationExecutiveConsumerId consumer{3, 1};
  WorldGenerationPreparedProductIdentity identity{{4, 7}, 9, 0, 0};
  EXPECT_TRUE(harness.cancelRecoverAndReadopt(node, consumer, 3, identity, sampleTerrain()));
  EXPECT_GE(harness.metrics().cancelsRecovered, 1u);
  EXPECT_GE(harness.metrics().sectorsAdopted, 1u);
  EXPECT_TRUE(harness.allRecordsRefuseWorldStorageWrite());
}

TEST(WorldGenerationH1M100ShadowTest, AIsoDualEpoch) {
  WorldGenerationH1ShadowAdoptionHarness harness;
  EXPECT_TRUE(harness.dualEpochIsolationOk());
  EXPECT_EQ(1u, harness.adoptionCount());
  EXPECT_TRUE(harness.metrics().allWritesWorldStorageFalse);
}

TEST(WorldGenerationH1M100ShadowTest, AMetricsAndAdoptionDeterminism) {
  WorldGenerationH1ShadowAdoptionHarness a;
  WorldGenerationH1ShadowAdoptionHarness b;
  WorldGenerationPreparedProductIdentity identity{{5, 5}, 2, 0, 0};
  auto ra = a.adoptTerrainShadow(1, identity, sampleTerrain());
  auto rb = b.adoptTerrainShadow(1, identity, sampleTerrain());
  ASSERT_EQ(WorldGenerationH1AdoptionDecision::AdoptedShadow, ra.decision);
  ASSERT_EQ(WorldGenerationH1AdoptionDecision::AdoptedShadow, rb.decision);
  EXPECT_EQ(ra.adoptionToken, rb.adoptionToken);
  EXPECT_EQ(ra.intent.publishToken, rb.intent.publishToken);
  EXPECT_GE(a.metrics().abstractTicks, 1u);
  EXPECT_FALSE(ra.writesWorldStorage);
}
