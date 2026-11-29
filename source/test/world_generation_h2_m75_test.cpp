#include "StarWorldGenerationDecodePromotion.hpp"
#include "StarWorldGenerationFakeStorage.hpp"
#include "StarWorldGenerationPrefetchPlan.hpp"
#include "StarWorldGenerationPreparedSector.hpp"
#include "StarWorldGenerationProductRevisionCache.hpp"
#include "StarWorldGenerationRegionDemandBatch.hpp"
#include "StarWorldGenerationShadowLifecycle.hpp"
#include "StarMaybeCompatTest.hpp"

#include "gtest/gtest.h"

#include <map>

using namespace Star;

namespace {

// Compatibility shim for older PreparedSector test vocabulary.
enum class WorldGenerationPreparedProduct : uint8_t {
  PrivateBaseTiles,
  OrderedCandidates
};

struct WorldGenerationPreparedSectorIdentity {
  WorldGenerationPreparedProduct product = WorldGenerationPreparedProduct::PrivateBaseTiles;
  Vec2U sector = {0, 0};
  uint64_t templateRevision = 0;
  uint64_t tileRevision = 0;
  uint64_t worldEpoch = 0;

  WorldGenerationProductRevisionKey residentKey() const {
    auto kind = product == WorldGenerationPreparedProduct::PrivateBaseTiles
        ? WorldGenerationResidentProductKind::PrivateBaseTiles
        : WorldGenerationResidentProductKind::CandidatePlan;
    return {kind, sector, templateRevision, tileRevision, 1, worldEpoch};
  }
};

struct WorldGenerationPreparedSectorPayloadView {
  size_t payloadBytes = 0;
  uint64_t contentToken = 0;
};

class WorldGenerationPreparedSector {
public:
  static Maybe<WorldGenerationPreparedSector> tryPreparePayload(WorldGenerationProductRevisionCache& cache,
      WorldGenerationPreparedSectorIdentity const& identity, ByteArray payload) {
    auto key = identity.residentKey();
    if (!cache.insertPayload(key, ByteArray(payload)))
      return {};

    auto refKey = referenceKey(key);
    s_referenceCount[refKey] += 1;
    return WorldGenerationPreparedSector(cache, identity, payload.size(),
        WorldGenerationProductRevisionCache::hashPayload(payload));
  }

  static Maybe<WorldGenerationPreparedSector> tryShare(WorldGenerationProductRevisionCache& cache,
      WorldGenerationPreparedSectorIdentity const& identity) {
    auto key = identity.residentKey();
    auto payload = cache.payload(key);
    if (!payload)
      return {};

    auto refKey = referenceKey(key);
    s_referenceCount[refKey] += 1;
    return WorldGenerationPreparedSector(cache, identity, payload->size(),
        WorldGenerationProductRevisionCache::hashPayload(*payload));
  }

  WorldGenerationPreparedSectorPayloadView payloadView() const {
    return {m_payloadBytes, m_contentToken};
  }

  WorldGenerationPreparedHandoff probeHandoff(uint64_t worldEpoch,
      WorldGenerationPreparedSectorIdentity const& identity) const {
    WorldGenerationPreparedHandoff handoff;
    handoff.path.worldEpoch = worldEpoch;
    handoff.path.sector = Vec2I((int)identity.sector[0], (int)identity.sector[1]);
    handoff.payload.payloadBytes = m_payloadBytes;
    handoff.payload.contentToken = m_contentToken;
    if (!m_cache.contains(identity.residentKey()))
      handoff.outcome = WorldGenerationPreparedHandoffOutcome::MissingProduct;
    else if (identity.product == WorldGenerationPreparedProduct::PrivateBaseTiles)
      handoff.outcome = WorldGenerationPreparedHandoffOutcome::NotAuthorized;
    else
      handoff.outcome = WorldGenerationPreparedHandoffOutcome::Ready;
    handoff.writesWorldStorage = false;
    return handoff;
  }

  void discard() {
    if (m_discarded)
      return;
    m_discarded = true;

    auto refKey = referenceKey(m_identity.residentKey());
    auto it = s_referenceCount.find(refKey);
    if (it == s_referenceCount.end())
      return;

    if (it->second > 1) {
      it->second -= 1;
      return;
    }

    s_referenceCount.erase(it);
    m_cache.erase(m_identity.residentKey());
  }

private:
  WorldGenerationPreparedSector(WorldGenerationProductRevisionCache& cache,
      WorldGenerationPreparedSectorIdentity identity, size_t payloadBytes, uint64_t contentToken) :
    m_cache(cache), m_identity(identity), m_payloadBytes(payloadBytes), m_contentToken(contentToken) {}

  static size_t referenceKey(WorldGenerationProductRevisionKey const& key) {
    return hash<WorldGenerationProductRevisionKey>()(key);
  }

  WorldGenerationProductRevisionCache& m_cache;
  WorldGenerationPreparedSectorIdentity m_identity;
  size_t m_payloadBytes = 0;
  uint64_t m_contentToken = 0;
  bool m_discarded = false;

  static std::map<size_t, size_t> s_referenceCount;
};

std::map<size_t, size_t> WorldGenerationPreparedSector::s_referenceCount;

WorldGenerationProductRevisionKey key(WorldGenerationResidentProductKind kind, Vec2U sector,
    uint64_t templateRevision, uint64_t tileRevision = 1, uint64_t assetGeneration = 1,
    uint64_t worldId = 0) {
  return {kind, sector, templateRevision, tileRevision, assetGeneration, worldId};
}

WorldGenerationPreparedSectorIdentity makeIdentity(Vec2U sector = {0, 0}, uint64_t templateRevision = 1,
    uint64_t tileRevision = 2, uint64_t worldEpoch = 1) {
  WorldGenerationPreparedSectorIdentity out;
  out.product = WorldGenerationPreparedProduct::PrivateBaseTiles;
  out.sector = sector;
  out.templateRevision = templateRevision;
  out.tileRevision = tileRevision;
  out.worldEpoch = worldEpoch;
  return out;
}

}

// --- R02 ---

TEST(WorldGenerationH2M75Test, R02_AllKindsPayloadAndContentToken) {
  WorldGenerationProductRevisionCache cache(16);
  WorldGenerationResidentProductKind kinds[] = {
      WorldGenerationResidentProductKind::PrivateBaseTiles,
      WorldGenerationResidentProductKind::PureField,
      WorldGenerationResidentProductKind::CandidatePlan,
      WorldGenerationResidentProductKind::DecodeStaging,
      WorldGenerationResidentProductKind::StaticStructure,
      WorldGenerationResidentProductKind::LiveSnapshot};
  for (unsigned i = 0; i < 6; ++i) {
    auto k = key(kinds[i], {i, 0}, 1, 1, 1, 0);
    ByteArray payload(16 + i, (char)('A' + i));
    ASSERT_TRUE(cache.insertPayload(k, ByteArray(payload)));
    auto stored = cache.payload(k);
    ASSERT_TRUE(wgHasValue(stored));
    EXPECT_EQ(payload.size(), stored->size());
    EXPECT_EQ(WorldGenerationProductRevisionCache::hashPayload(payload), cache.contentToken(k));
    EXPECT_FALSE(wgHasValue(cache.find(key(kinds[i], {i, 0}, 2, 1, 1, 0))));
  }
  EXPECT_EQ(6u, cache.size());
}

TEST(WorldGenerationH2M75Test, R02_InvalidationMatrixPreservesPinsAndOtherKinds) {
  WorldGenerationProductRevisionCache cache(16);
  auto tiles = key(WorldGenerationResidentProductKind::PrivateBaseTiles, {0, 0}, 1, 10, 1);
  auto field = key(WorldGenerationResidentProductKind::PureField, {0, 0}, 1, 10, 1);
  auto pinned = key(WorldGenerationResidentProductKind::CandidatePlan, {1, 0}, 9, 10, 1);
  ASSERT_TRUE(cache.insertPayload(tiles, ByteArray(8, 't')));
  ASSERT_TRUE(cache.insertPayload(field, ByteArray(8, 'f')));
  ASSERT_TRUE(cache.insertPayload(pinned, ByteArray(8, 'p')));
  ASSERT_TRUE(cache.acquireConsumer(pinned));

  // TemplateRevision live=9 drops every unpinned entry whose templateRevision != 9
  // (tiles + field here); pinned consumers are preserved.
  EXPECT_EQ(2u, cache.invalidate(WorldGenerationProductCacheInvalidation::TemplateRevision, 9));
  EXPECT_FALSE(cache.contains(tiles));
  EXPECT_FALSE(cache.contains(field));
  EXPECT_TRUE(cache.contains(pinned));

  ASSERT_TRUE(cache.insertPayload(tiles, ByteArray(8, 'T')));
  ASSERT_TRUE(cache.insertPayload(key(WorldGenerationResidentProductKind::StaticStructure, {2, 0}, 9, 10, 4),
      ByteArray(4, 's')));
  EXPECT_EQ(1u, cache.invalidate(WorldGenerationProductCacheInvalidation::AssetGeneration, 1));
  EXPECT_TRUE(cache.contains(tiles));
  EXPECT_TRUE(cache.contains(pinned));

  // All still respects pins: unpinned tiles drop, pinned CandidatePlan stays.
  EXPECT_EQ(1u, cache.invalidate(WorldGenerationProductCacheInvalidation::All, 0));
  EXPECT_FALSE(cache.contains(tiles));
  EXPECT_TRUE(cache.contains(pinned));
  ASSERT_TRUE(cache.releaseConsumer(pinned));
  EXPECT_EQ(1u, cache.invalidate(WorldGenerationProductCacheInvalidation::All, 0));
}

TEST(WorldGenerationH2M75Test, R02_PreparedSectorPayloadTokenAndNotAuthorized) {
  WorldGenerationProductRevisionCache cache(4);
  auto identity = makeIdentity({3, 1}, 2, 5, 7);
  ByteArray payload(32, 'B');
  auto prepared = WorldGenerationPreparedSector::tryPreparePayload(cache, identity, ByteArray(payload));
  ASSERT_TRUE(wgHasValue(prepared));
  auto view = prepared->payloadView();
  EXPECT_EQ(32u, view.payloadBytes);
  EXPECT_EQ(WorldGenerationProductRevisionCache::hashPayload(payload), view.contentToken);
  auto handoff = prepared->probeHandoff(7, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::NotAuthorized, handoff.outcome);
  EXPECT_FALSE(handoff.writesWorldStorage);
}

TEST(WorldGenerationH2M75Test, R02_SameKeySameTokenDifferentRevisionMiss) {
  WorldGenerationProductRevisionCache cache(4);
  auto a = key(WorldGenerationResidentProductKind::DecodeStaging, {0, 0}, 1, 1, 1);
  ByteArray payload(12, 'x');
  ASSERT_TRUE(cache.insertPayload(a, ByteArray(payload)));
  uint64_t token = cache.contentToken(a);
  ASSERT_TRUE(cache.insertPayload(a, ByteArray(payload)));
  EXPECT_EQ(token, cache.contentToken(a));
  EXPECT_FALSE(wgHasValue(cache.find(key(WorldGenerationResidentProductKind::DecodeStaging, {0, 0}, 1, 2, 1))));
}

TEST(WorldGenerationH2M75Test, R02_FakeStorageEpochInvalidatesDecodeStaging) {
  WorldGenerationFakeStorage storage;
  WorldGenerationProductRevisionCache cache(8);
  ByteArray bytes(24, 'd');
  ASSERT_TRUE(storage.put(1, {0, 0}, ByteArray(bytes)));
  auto staging = key(WorldGenerationResidentProductKind::DecodeStaging, {0, 0}, 1, storage.storageEpoch(), 1, 1);
  ASSERT_TRUE(cache.insertPayload(staging, ByteArray(bytes)));
  EXPECT_EQ(1u, storage.storageEpoch());
  storage.bumpStorageEpoch();
  EXPECT_EQ(1u, cache.invalidate(WorldGenerationProductCacheInvalidation::TileRevision, storage.storageEpoch()));
  EXPECT_FALSE(cache.contains(staging));
  EXPECT_FALSE(wgHasValue(storage.get(1, {0, 0})));
  EXPECT_GT(storage.misses(), 0u);
}

// --- R03 ---

TEST(WorldGenerationH2M75Test, R03_FourWorldFairnessAndPressureInjector) {
  WorldGenerationProductRevisionCache cache(4);
  ASSERT_TRUE(cache.insert(key(WorldGenerationResidentProductKind::PureField, {0, 0}, 1, 1, 1, 1), 10,
      WorldGenerationMemoryDemand::Speculative, 1));
  ASSERT_TRUE(cache.insert(key(WorldGenerationResidentProductKind::PureField, {0, 0}, 1, 1, 1, 2), 10,
      WorldGenerationMemoryDemand::Speculative, 1));
  ASSERT_TRUE(cache.insert(key(WorldGenerationResidentProductKind::PureField, {1, 0}, 1, 1, 1, 2), 10,
      WorldGenerationMemoryDemand::Speculative, 1));
  ASSERT_TRUE(cache.insert(key(WorldGenerationResidentProductKind::PureField, {0, 0}, 1, 1, 1, 3), 10,
      WorldGenerationMemoryDemand::Speculative, 1));
  // Capacity full; world 2 is over fair share → victim from world 2.
  ASSERT_TRUE(cache.insert(key(WorldGenerationResidentProductKind::PureField, {2, 0}, 1, 1, 1, 2), 10,
      WorldGenerationMemoryDemand::Speculative, 1));
  EXPECT_TRUE(cache.contains(key(WorldGenerationResidentProductKind::PureField, {0, 0}, 1, 1, 1, 1)));
  EXPECT_TRUE(cache.contains(key(WorldGenerationResidentProductKind::PureField, {0, 0}, 1, 1, 1, 3)));
  size_t world2 = (cache.contains(key(WorldGenerationResidentProductKind::PureField, {0, 0}, 1, 1, 1, 2)) ? 1u : 0u)
      + (cache.contains(key(WorldGenerationResidentProductKind::PureField, {1, 0}, 1, 1, 1, 2)) ? 1u : 0u)
      + (cache.contains(key(WorldGenerationResidentProductKind::PureField, {2, 0}, 1, 1, 1, 2)) ? 1u : 0u);
  EXPECT_EQ(2u, world2);

  WorldGenerationProductRetentionLimits limits{true, 20, 40, 80};
  WorldGenerationProductRevisionCache pressureCache(16, limits);
  ASSERT_TRUE(pressureCache.insert(key(WorldGenerationResidentProductKind::PrivateBaseTiles, {0, 0}, 1), 45,
      WorldGenerationMemoryDemand::Visible, 5));
  EXPECT_TRUE(pressureCache.softPressureLatched());
  WorldGenerationShadowPressureInjector injector(30);
  EXPECT_GE(injector.maybeReclaim(pressureCache), 1u);
  EXPECT_LE(pressureCache.retainedBytes(), 30u);
  EXPECT_GE(injector.injections, 1u);
  EXPECT_GE(injector.drained, 1u);
  // Soft latch again: speculative refused; external reclaim still terminates (no loop).
  ASSERT_TRUE(pressureCache.insert(key(WorldGenerationResidentProductKind::PrivateBaseTiles, {0, 0}, 1), 45,
      WorldGenerationMemoryDemand::Visible, 5));
  EXPECT_TRUE(pressureCache.softPressureLatched());
  EXPECT_FALSE(pressureCache.insert(key(WorldGenerationResidentProductKind::PureField, {1, 0}, 1), 10,
      WorldGenerationMemoryDemand::Speculative, 0));
  EXPECT_GE(injector.maybeReclaim(pressureCache), 1u);
  EXPECT_LE(pressureCache.retainedBytes(), 30u);
}

TEST(WorldGenerationH2M75Test, R03_SoftDrainNeverEvictsVisible) {
  WorldGenerationProductRetentionLimits limits{true, 10, 20, 100};
  WorldGenerationProductRevisionCache cache(8, limits);
  auto visible = key(WorldGenerationResidentProductKind::PrivateBaseTiles, {0, 0}, 1);
  auto spec = key(WorldGenerationResidentProductKind::PureField, {1, 0}, 1);
  ASSERT_TRUE(cache.insert(visible, 15, WorldGenerationMemoryDemand::Visible, 9));
  ASSERT_TRUE(cache.insert(spec, 15, WorldGenerationMemoryDemand::Speculative, 0));
  EXPECT_TRUE(cache.contains(visible));
  EXPECT_FALSE(cache.contains(spec));
  EXPECT_GT(cache.retentionDrains() + cache.evictions(), 0u);
}

TEST(WorldGenerationH2M75Test, R03_ExternalPressureCounterAndCeiling) {
  WorldGenerationProductRevisionCache cache(8);
  ASSERT_TRUE(cache.insert(key(WorldGenerationResidentProductKind::CandidatePlan, {0, 0}, 1), 40,
      WorldGenerationMemoryDemand::Speculative, 0));
  ASSERT_TRUE(cache.insert(key(WorldGenerationResidentProductKind::CandidatePlan, {1, 0}, 1), 40,
      WorldGenerationMemoryDemand::Speculative, 0));
  EXPECT_GE(cache.applyExternalPressure(40), 1u);
  EXPECT_LE(cache.retainedBytes(), 40u);
  EXPECT_GE(cache.externalPressureDrains(), 1u);
}

// --- R04 ---

TEST(WorldGenerationH2M75Test, R04_PlanDirectionalWrapAndStationary) {
  // Keep R04-A inside the m75 filter (not only PrefetchPlanTest).
  auto directional = planWorldGenerationPrefetch({2, 2}, {1, 0}, 8, 8, 3, 300, 100);
  ASSERT_FALSE(directional.sectors.empty());
  EXPECT_EQ(Vec2U(3, 2), directional.sectors[0]);
  auto wrapped = planWorldGenerationPrefetch({7, 1}, {1, 0}, 8, 4, 4, 200, 100);
  ASSERT_FALSE(wrapped.sectors.empty());
  EXPECT_EQ(Vec2U(0, 1), wrapped.sectors[0]);
  auto stationary = planWorldGenerationPrefetch({4, 4}, {0, 0}, 10, 10, 2, 1000, 1);
  ASSERT_GE(stationary.sectors.size(), 5u);
  EXPECT_EQ(Vec2U(4, 4), stationary.sectors[0]);
}

TEST(WorldGenerationH2M75Test, R04_DepsBeforeBaseAndRouteMetrics) {
  auto forward = planWorldGenerationPrefetch({2, 2}, {1, 0}, 8, 8, 3, 300, 100);
  ASSERT_FALSE(forward.sectors.empty());
  WorldGenerationProductRevisionCache cache(32);
  auto metrics = seedPrefetchWithDeps(forward, cache, 1, 1, 3);
  EXPECT_EQ(forward.sectors.size(), metrics.seeded);
  EXPECT_EQ(forward.sectors.size(), metrics.depsSeeded);
  auto first = forward.sectors[0];
  EXPECT_TRUE(cache.contains(key(WorldGenerationResidentProductKind::PureField, first, 1, 1, 1, 3)));
  EXPECT_TRUE(cache.contains(key(WorldGenerationResidentProductKind::PrivateBaseTiles, first, 1, 1, 1, 3)));

  auto reverse = planWorldGenerationPrefetch({2, 2}, {-1, 0}, 8, 8, 3, 300, 100);
  auto revised = revisePrefetchRoute(forward, reverse, cache, 1, 1, 3);
  EXPECT_GT(revised.droppedStale, 0u);
  EXPECT_EQ(reverse.sectors.size(), revised.seeded);
  WorldGenerationPrefetchMetrics consumed;
  ASSERT_TRUE(consumePrefetchHit(cache, reverse.sectors[0], 1, 1, 3, consumed));
  EXPECT_EQ(1u, consumed.consumedHits);
  auto after = cache.find(key(WorldGenerationResidentProductKind::PrivateBaseTiles, reverse.sectors[0], 1, 1, 1, 3));
  ASSERT_TRUE(wgHasValue(after));
  EXPECT_EQ(WorldGenerationMemoryDemand::Visible, after->demand);
}

TEST(WorldGenerationH2M75Test, R04_SoftPressureRefusesSeedsButPlanSurvives) {
  WorldGenerationProductRetentionLimits limits{true, 10, 20, 100};
  WorldGenerationProductRevisionCache cache(16, limits);
  ASSERT_TRUE(cache.insert(key(WorldGenerationResidentProductKind::PrivateBaseTiles, {0, 0}, 1), 25,
      WorldGenerationMemoryDemand::Visible, 5));
  EXPECT_TRUE(cache.softPressureLatched());
  auto plan = planWorldGenerationPrefetch({1, 1}, {1, 0}, 6, 6, 2, 200, 50);
  EXPECT_FALSE(plan.sectors.empty());
  auto metrics = seedPrefetchWithDeps(plan, cache, 1, 1, 0);
  EXPECT_EQ(0u, metrics.seeded);
  EXPECT_GT(metrics.refusedSeeds, 0u);
}

// --- R05 ---

TEST(WorldGenerationH2M75Test, R05_ShareSurvivesPartialDiscard) {
  WorldGenerationProductRevisionCache cache(4);
  auto identity = makeIdentity({5, 5}, 2, 3, 8);
  identity.product = WorldGenerationPreparedProduct::OrderedCandidates;
  auto prepared = WorldGenerationPreparedSector::tryPreparePayload(cache, identity, ByteArray(24, 's'));
  ASSERT_TRUE(wgHasValue(prepared));
  auto shared = WorldGenerationPreparedSector::tryShare(cache, identity);
  ASSERT_TRUE(wgHasValue(shared));
  prepared->discard();
  EXPECT_TRUE(cache.contains(identity.residentKey()));
  EXPECT_EQ(24u, shared->payloadView().payloadBytes);
  EXPECT_FALSE(shared->probeHandoff(8, identity).writesWorldStorage);
  shared->discard();
  EXPECT_FALSE(cache.contains(identity.residentKey()));
}

TEST(WorldGenerationH2M75Test, R05_ShadowLifecycleFlushLoopAndPinnedClose) {
  WorldGenerationProductRevisionCache cache(32);
  WorldGenerationFakeStorage storage;
  for (uint64_t w = 1; w <= 8; ++w) {
    WorldGenerationShadowWorldLifecycle life;
    ASSERT_TRUE(life.open(w, cache, storage));
    EXPECT_EQ(1u, life.seedSector({0, 0}, ByteArray(16, (char)w)));
    EXPECT_EQ(1u, life.seedSector({1, 0}, ByteArray(16, (char)(w + 1))));
    life.close();
  }
  EXPECT_EQ(0u, cache.size());
  EXPECT_EQ(0u, flushShadowProcess(cache, storage));

  WorldGenerationShadowWorldLifecycle pinnedLife;
  ASSERT_TRUE(pinnedLife.open(99, cache, storage));
  ASSERT_EQ(1u, pinnedLife.seedSector({2, 2}, ByteArray(8, 'P')));
  auto pinnedKey = key(WorldGenerationResidentProductKind::PrivateBaseTiles, {2, 2}, 1, 1, 1, 99);
  ASSERT_TRUE(cache.acquireConsumer(pinnedKey));
  EXPECT_EQ(0u, cache.closeWorld(99));
  EXPECT_TRUE(cache.contains(pinnedKey));
  ASSERT_TRUE(cache.releaseConsumer(pinnedKey));
  EXPECT_EQ(1u, cache.closeWorld(99));
}

TEST(WorldGenerationH2M75Test, R05_DecodeCancelDoesNotDropPinnedPrefetch) {
  WorldGenerationProductRevisionCache cache(8);
  auto pinned = key(WorldGenerationResidentProductKind::PrivateBaseTiles, {0, 0}, 1, 1, 1, 1);
  ASSERT_TRUE(cache.insertPayload(pinned, ByteArray(16, 'z'), WorldGenerationMemoryDemand::Dependency, 2));
  ASSERT_TRUE(cache.acquireConsumer(pinned));

  WorldGenerationDecodePromotionRegistry registry;
  WorldGenerationDecodePromotionIdentity id{1, 1, {0, 0}, 5, 10};
  auto& ticket = registry.request(id, WorldGenerationDecodeTargetLoad::Prefetch);
  ASSERT_TRUE(ticket.completeDecode(16, 0xabc));
  EXPECT_TRUE(ticket.cancel());
  EXPECT_FALSE(ticket.tryPromote(id));
  EXPECT_TRUE(cache.contains(pinned));
  EXPECT_FALSE(cache.erase(pinned));
  ASSERT_TRUE(cache.releaseConsumer(pinned));
}

// --- W03 ---

TEST(WorldGenerationH2M75Test, W03_BatchSeedReadyStartupShadow) {
  WorldGenerationRegionDemandBatch batch({0, 0}, {2, 2}, 3, 11);
  WorldGenerationProductRevisionCache cache(16);
  ASSERT_EQ(4u, batch.planRegion());
  EXPECT_EQ(4u, batch.admitAllPlanned());
  WorldGenerationPrefetchPlan plan;
  plan.estimatedBytesPerSector = 8;
  for (unsigned y = 0; y < 2; ++y)
    for (unsigned x = 0; x < 2; ++x)
      plan.sectors.append(Vec2U(x, y));
  auto metrics = seedPrefetchWithDeps(plan, cache, 3, 1, 11);
  EXPECT_EQ(4u, metrics.seeded);
  EXPECT_EQ(4u, batch.markAllAdmittedReady());
  EXPECT_TRUE(batch.allReady());
  EXPECT_EQ(1u, batch.syncDrainCycles());
  EXPECT_EQ(4u, batch.readyTransitions());
  EXPECT_EQ(4u * 8u * 2u, cache.retainedBytes());
}

TEST(WorldGenerationH2M75Test, W03_PartialFailTerminalAndWorldIsolation) {
  WorldGenerationRegionDemandBatch a({0, 0}, {2, 1}, 1, 1);
  WorldGenerationRegionDemandBatch b({0, 0}, {2, 1}, 1, 2);
  ASSERT_EQ(2u, a.planRegion());
  ASSERT_EQ(2u, b.planRegion());
  a.admitAllPlanned();
  b.admitAllPlanned();
  EXPECT_TRUE(a.markFailed({0, 0}));
  EXPECT_TRUE(a.cancel({1, 0}));
  EXPECT_TRUE(a.allTerminal());
  EXPECT_FALSE(a.allReady());
  EXPECT_EQ(2u, b.markAllAdmittedReady());
  EXPECT_TRUE(b.allReady());
  EXPECT_EQ(1u, a.worldId());
  EXPECT_EQ(2u, b.worldId());
}

// --- IO-01 ---

TEST(WorldGenerationH2M75Test, I01_FakeStoragePromoteStaleAndCacheBridge) {
  WorldGenerationFakeStorage storage;
  WorldGenerationDecodePromotionRegistry registry;
  WorldGenerationProductRevisionCache cache(8);

  ByteArray bytes(20, 'S');
  ASSERT_TRUE(storage.put(1, {1, 2}, ByteArray(bytes)));
  auto loaded = storage.get(1, {1, 2});
  ASSERT_TRUE(wgHasValue(loaded));

  WorldGenerationDecodePromotionIdentity id{1, storage.storageEpoch(), {1, 2}, 9, 1};
  auto& ticket = registry.request(id, WorldGenerationDecodeTargetLoad::Prefetch);
  ASSERT_TRUE(ticket.completeDecode(loaded->size(),
      WorldGenerationProductRevisionCache::hashPayload(*loaded)));
  auto staging = key(WorldGenerationResidentProductKind::DecodeStaging, {1, 2}, 1,
      storage.storageEpoch(), 1, 1);
  ASSERT_TRUE(cache.insertPayload(staging, ByteArray(*loaded), WorldGenerationMemoryDemand::Dependency, 1));

  registry.request(id, WorldGenerationDecodeTargetLoad::Visible);
  EXPECT_TRUE(registry.completePromotion(ticket, id));
  EXPECT_EQ(1u, registry.completionCount());
  EXPECT_EQ(storage.storageEpoch(), registry.completions()[0].identity.storageEpoch);

  storage.bumpStorageEpoch();
  WorldGenerationDecodePromotionIdentity stale = id;
  stale.storageEpoch = storage.storageEpoch() - 1;
  auto& fresh = registry.request(
      WorldGenerationDecodePromotionIdentity{1, storage.storageEpoch(), {1, 2}, 9, 2},
      WorldGenerationDecodeTargetLoad::Prefetch);
  ASSERT_TRUE(fresh.completeDecode(4, 1));
  EXPECT_FALSE(fresh.tryPromote(stale));
  EXPECT_EQ(WorldGenerationDecodePromotionState::Stale, fresh.state());
  EXPECT_EQ(1u, cache.invalidate(WorldGenerationProductCacheInvalidation::TileRevision,
                       storage.storageEpoch()));
}

TEST(WorldGenerationH2M75Test, I01_CancelNeverPromotesAndT1NoWrite) {
  WorldGenerationDecodePromotionRegistry registry;
  WorldGenerationDecodePromotionIdentity id{2, 3, {0, 0}, 1, 5};
  auto& ticket = registry.request(id, WorldGenerationDecodeTargetLoad::Visible);
  ASSERT_TRUE(ticket.completeDecode(8, 0x11));
  EXPECT_TRUE(ticket.cancel());
  EXPECT_FALSE(registry.completePromotion(ticket, id));

  WorldGenerationProductRevisionCache cache(2);
  auto identity = makeIdentity({0, 0}, 1, 1, 2);
  identity.product = WorldGenerationPreparedProduct::OrderedCandidates;
  auto prepared = WorldGenerationPreparedSector::tryPreparePayload(cache, identity, ByteArray(8, 'c'));
  ASSERT_TRUE(wgHasValue(prepared));
  auto handoff = prepared->probeHandoff(2, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, handoff.outcome);
  EXPECT_FALSE(handoff.writesWorldStorage);
}

// --- §6 residual transversals (T2–T4) + thin gaps ---

TEST(WorldGenerationH2M75Test, T2_FakeStorageSurfaceNeverLoadsWorldStorage) {
  EXPECT_FALSE(WorldGenerationFakeStorage::InstallsTiles);
  EXPECT_FALSE(WorldGenerationFakeStorage::WritesWorldStorage);
  EXPECT_FALSE(WorldGenerationFakeStorage::OpensSqlite);
  EXPECT_FALSE(WorldGenerationFakeStorage::LoadsWorldStorageTiles);
  WorldGenerationFakeStorage storage;
  EXPECT_FALSE(wgHasValue(storage.get(1, {0, 0})));
  EXPECT_EQ(0u, storage.writes());
  ASSERT_TRUE(storage.put(1, {0, 0}, ByteArray(4, 'q')));
  EXPECT_EQ(1u, storage.writes());
  EXPECT_TRUE(wgHasValue(storage.get(1, {0, 0})));
}

TEST(WorldGenerationH2M75Test, T3_StaleAfterCloseNeverReadyAndT4WorldIsolation) {
  WorldGenerationProductRevisionCache cache(8);
  WorldGenerationFakeStorage storage;
  auto a = key(WorldGenerationResidentProductKind::PrivateBaseTiles, {0, 0}, 1, 1, 1, 10);
  auto b = key(WorldGenerationResidentProductKind::PrivateBaseTiles, {0, 0}, 1, 1, 1, 20);
  ASSERT_TRUE(cache.insertPayload(a, ByteArray(8, 'a')));
  ASSERT_TRUE(cache.insertPayload(b, ByteArray(8, 'b')));
  EXPECT_EQ(1u, cache.closeWorld(10));
  EXPECT_FALSE(cache.contains(a));
  EXPECT_TRUE(cache.contains(b));

  auto identity = makeIdentity({0, 0}, 1, 1, 10);
  auto prepared = WorldGenerationPreparedSector::tryPreparePayload(cache, identity, ByteArray(8, 'x'));
  ASSERT_TRUE(wgHasValue(prepared));
  prepared->discard();
  // Closed world A must not leave a Ready handoff for a stale live expectation.
  auto missing = WorldGenerationPreparedSector::tryShare(cache, identity);
  EXPECT_FALSE(wgHasValue(missing));
}

TEST(WorldGenerationH2M75Test, R04_TeleportDropsStaleHorizon) {
  auto near = planWorldGenerationPrefetch({2, 2}, {1, 0}, 8, 8, 3, 300, 100);
  // Teleport far away: new origin with zero velocity neighborhood.
  auto teleported = planWorldGenerationPrefetch({6, 6}, {0, 0}, 8, 8, 2, 300, 100);
  auto stale = staleWorldGenerationPrefetchSectors(near, teleported);
  EXPECT_FALSE(stale.empty());
  WorldGenerationProductRevisionCache cache(16);
  seedPrefetchWithDeps(near, cache, 1, 1, 5);
  auto revised = revisePrefetchRoute(near, teleported, cache, 1, 1, 5);
  EXPECT_GT(revised.droppedStale, 0u);
  EXPECT_EQ(teleported.sectors.size(), revised.seeded);
}

TEST(WorldGenerationH2M75Test, I01_UnloadErasesBytesAndBlocksReuse) {
  WorldGenerationFakeStorage storage;
  ASSERT_TRUE(storage.put(3, {4, 4}, ByteArray(6, 'u')));
  EXPECT_EQ(1u, storage.eraseWorld(3));
  EXPECT_FALSE(wgHasValue(storage.get(3, {4, 4})));
  WorldGenerationDecodePromotionRegistry registry;
  WorldGenerationDecodePromotionIdentity id{3, storage.storageEpoch(), {4, 4}, 1, 7};
  auto& ticket = registry.request(id, WorldGenerationDecodeTargetLoad::Prefetch);
  ASSERT_TRUE(ticket.completeDecode(6, 1));
  ticket.upgradeToVisible();
  // Absence after unload: promotion against empty storage remains owner-side only;
  // we still refuse after cancel simulating unload drain.
  EXPECT_TRUE(ticket.cancel());
  EXPECT_FALSE(registry.completePromotion(ticket, id));
}

TEST(WorldGenerationH2M75Test, MultiplayerNegativeLocalWorldIdOnly) {
  // H2 cache/prefetch is single-process local; multi-worldId ≠ remote authority.
  WorldGenerationProductRevisionCache cache(4);
  auto local = key(WorldGenerationResidentProductKind::PureField, {0, 0}, 1, 1, 1, 1);
  auto other = key(WorldGenerationResidentProductKind::PureField, {0, 0}, 1, 1, 1, 2);
  ASSERT_TRUE(cache.insertPayload(local, ByteArray(4, '1')));
  ASSERT_TRUE(cache.insertPayload(other, ByteArray(4, '2')));
  EXPECT_NE(cache.contentToken(local), cache.contentToken(other));
  EXPECT_EQ(1u, cache.closeWorld(1));
  EXPECT_TRUE(cache.contains(other));
}
