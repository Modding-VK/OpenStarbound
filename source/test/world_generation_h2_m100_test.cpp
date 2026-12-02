#include <gtest/gtest.h>

#include "StarWorldGenerationAcceptance.hpp"
#include "StarMaybeCompatTest.hpp"

using namespace Star;

namespace {

WorldGenerationProductRevisionKey baseKey(Vec2U sector, uint64_t worldId = 1) {
  return {WorldGenerationResidentProductKind::PrivateBaseTiles, sector, 1, 1, 1, worldId};
}

}

TEST(WorldGenerationH2M100Test, T1_BridgeNeverUsesLiveWorldStorage) {
  EXPECT_FALSE(WorldGenerationAuthorizedInstallBridge::UsesLiveWorldStorage);
  EXPECT_FALSE(WorldGenerationAuthorizedInstallBridge::OpensSqlite);
  EXPECT_FALSE(WorldGenerationFakeStorage::WritesWorldStorage);
  EXPECT_FALSE(WorldGenerationFakeStorage::OpensSqlite);
}

TEST(WorldGenerationH2M100Test, A02_AuthorizedInstallTokenAndStale) {
  WorldGenerationFakeStorage storage;
  WorldGenerationAuthorizedInstallBridge bridge;
  ByteArray bytes(32, 'I');
  auto unauthorized = bridge.tryApply(storage, 1, {2, 2}, bytes, 9, 9, /*authorized*/ false);
  EXPECT_EQ(WorldGenerationAuthorizedInstallOutcome::NotAuthorized, unauthorized.outcome);
  EXPECT_FALSE(unauthorized.appliedToFakeStorage);
  EXPECT_FALSE(unauthorized.usesLiveWorldStorage);

  auto stale = bridge.tryApply(storage, 1, {2, 2}, bytes, 9, 8, true);
  EXPECT_EQ(WorldGenerationAuthorizedInstallOutcome::StaleToken, stale.outcome);
  EXPECT_EQ(1u, bridge.staleRefused);

  auto ok = bridge.tryApply(storage, 1, {2, 2}, bytes, 9, 9, true);
  EXPECT_EQ(WorldGenerationAuthorizedInstallOutcome::Applied, ok.outcome);
  EXPECT_TRUE(ok.appliedToFakeStorage);
  ASSERT_TRUE(wgHasValue(storage.get(1, {2, 2})));
  EXPECT_EQ(32u, storage.get(1, {2, 2})->size());
}

TEST(WorldGenerationH2M100Test, I01_PromoteApplyOnceBlocksDuplicateDecode) {
  WorldGenerationFakeStorage storage;
  WorldGenerationDecodePromotionRegistry registry;
  WorldGenerationDecodePromotionIdentity id{1, 1, {4, 1}, 3, 10};
  auto& ticket = registry.request(id, WorldGenerationDecodeTargetLoad::Prefetch);
  WorldGenerationAuthorizedInstallBridge bridge;
  ByteArray bytes(16, 'D');
  auto first = bridge.promoteAndApplyOnce(storage, registry, ticket, id, 1, {4, 1}, bytes, true);
  EXPECT_EQ(WorldGenerationAuthorizedInstallOutcome::Applied, first.outcome);
  EXPECT_EQ(1u, registry.completionCount());
  EXPECT_GE(bridge.duplicateDecodeBlocked, 1u);
  EXPECT_TRUE(wgHasValue(storage.get(1, {4, 1})));
}

TEST(WorldGenerationH2M100Test, W03_ProducersCompleteBeforeWait) {
  WorldGenerationRegionDemandBatch batch({0, 0}, {2, 2}, 1, /*world*/ 7);
  EXPECT_EQ(4u, batch.planRegion());
  EXPECT_EQ(4u, batch.admitAllPlanned());
  WorldGenerationSyncBatchStartup startup;
  ASSERT_TRUE(startup.run(batch, [](Vec2U) { return true; }));
  EXPECT_EQ(4u, startup.producersCompletedBeforeWait);
  EXPECT_EQ(1u, startup.waitInvocations);
  EXPECT_EQ(4u, startup.readyOnReturn);
  EXPECT_TRUE(batch.allReady());
  EXPECT_EQ(1u, batch.syncDrainCycles());
}

TEST(WorldGenerationH2M100Test, A04_PrefetchRevisitGain) {
  WorldGenerationProductRevisionCache cache(64);
  auto plan = planWorldGenerationPrefetch({4, 4}, {1, 0}, 16, 16, 3, 200, 50);
  ASSERT_FALSE(plan.sectors.empty());
  WorldGenerationAcceptanceMetrics metrics;
  metrics.measurePrefetchGain(cache, plan, /*world*/ 3);
  EXPECT_TRUE(metrics.prefetchGain());
  EXPECT_GE(metrics.revisitHits, plan.sectors.size());
}

TEST(WorldGenerationH2M100Test, A03_A05_MultiWorldCycleNoGrowth) {
  WorldGenerationProductRevisionCache cache(32);
  WorldGenerationFakeStorage storage;
  WorldGenerationAcceptanceMetrics metrics;
  EXPECT_EQ(8u, metrics.cycleWorlds(cache, storage, 8, 2));
  EXPECT_TRUE(metrics.noPersistentGrowth());
  EXPECT_EQ(0u, cache.retainedBytes());
  EXPECT_EQ(0u, storage.size());
}

TEST(WorldGenerationH2M100Test, A02_CacheSurvivesAuthorizedInstallWithoutStaleReady) {
  WorldGenerationProductRevisionCache cache(8);
  WorldGenerationFakeStorage storage;
  auto key = baseKey({1, 1}, 2);
  ByteArray payload(24, 'p');
  ASSERT_TRUE(cache.insertPayload(key, ByteArray(payload), WorldGenerationMemoryDemand::Visible, 1));
  WorldGenerationAuthorizedInstallBridge bridge;
  auto applied = bridge.tryApply(storage, 2, {1, 1}, payload, cache.contentToken(key), cache.contentToken(key), true);
  EXPECT_EQ(WorldGenerationAuthorizedInstallOutcome::Applied, applied.outcome);
  // Bump storage epoch simulates later write; decode identity must miss.
  storage.bumpStorageEpoch();
  EXPECT_FALSE(wgHasValue(storage.get(2, {1, 1})));
  EXPECT_TRUE(cache.contains(key));
}
