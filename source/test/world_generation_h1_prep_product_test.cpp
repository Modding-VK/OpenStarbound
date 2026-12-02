#include "gtest/gtest.h"

#include "StarWorldGenerationPreparedSector.hpp"

using namespace Star;

namespace {
WorldGenerationPreparedProductIdentity sampleIdentity() {
  return WorldGenerationPreparedProductIdentity{{1, 0}, 3, 5, 7};
}

List<String> sampleCatalog() {
  return List<String>{String("apexapartments"), String("humanbunker"), String("floranhut")};
}
}

// G1 PREP-PRODUCT · DenseUint32 OFF · writesWorldStorage=false · LivePublish D4 boundary

TEST(H1PrepProductTest, D1_CoordsInSectorBounds) {
  auto const identity = sampleIdentity();
  auto candidates = WorldGenerationPreparedSectorStore::selectOrderedCandidates(
      identity, 0xc0ffee, sampleCatalog(), 42, 2);
  ASSERT_EQ(2u, candidates.size());
  int const W = 32;
  for (auto const& c : candidates) {
    EXPECT_GE(c.position[0], identity.sector[0] * W);
    EXPECT_LT(c.position[0], identity.sector[0] * W + W);
    EXPECT_GE(c.position[1], identity.sector[1] * W);
    EXPECT_LT(c.position[1], identity.sector[1] * W + W);
  }
  auto again = WorldGenerationPreparedSectorStore::selectOrderedCandidates(
      identity, 0xc0ffee, sampleCatalog(), 42, 2);
  ASSERT_EQ(candidates.size(), again.size());
  for (size_t i = 0; i < candidates.size(); ++i) {
    EXPECT_EQ(candidates[i].position, again[i].position);
    EXPECT_EQ(candidates[i].dungeonName, again[i].dungeonName);
    EXPECT_EQ(candidates[i].seed, again[i].seed);
  }
}

TEST(H1PrepProductTest, D2_PlacementIdStableOrdered) {
  auto candidates = WorldGenerationPreparedSectorStore::selectOrderedCandidates(
      sampleIdentity(), 0xc0ffee, sampleCatalog(), 42, 3);
  ASSERT_EQ(3u, candidates.size());
  for (size_t i = 0; i < candidates.size(); ++i)
    EXPECT_EQ((WorldGenerationPlacementId)(i + 1), candidates[i].placementId);
}

TEST(H1PrepProductTest, D3_EpochStaleVsMatches) {
  auto const identity = sampleIdentity();
  auto candidates = WorldGenerationPreparedSectorStore::selectOrderedCandidates(
      identity, 0xdeadbeef, sampleCatalog(), 99, 1);
  auto product = WorldGenerationPreparedSectorStore::makeOrderedCandidates(identity, candidates);
  EXPECT_FALSE(WorldGenerationPreparedSectorStore::placementEpochStale(product, identity.placementEpoch));
  EXPECT_TRUE(product.matches(identity));

  WorldGenerationPreparedProductIdentity templateBump = identity;
  templateBump.templateRevision = identity.templateRevision + 1;
  EXPECT_FALSE(WorldGenerationPreparedSectorStore::placementEpochStale(product, identity.placementEpoch));
  EXPECT_FALSE(product.matches(templateBump));

  EXPECT_TRUE(WorldGenerationPreparedSectorStore::placementEpochStale(
      product, identity.placementEpoch + 1));
}

TEST(H1PrepProductTest, D4_AuthorizeLiveInstallNoWsWrite) {
  WorldGenerationPreparedSectorStore store;
  auto const identity = sampleIdentity();
  auto candidates = WorldGenerationPreparedSectorStore::selectOrderedCandidates(
      identity, 0xc0ffee, sampleCatalog(), 7, 1);
  auto id = store.put(WorldGenerationPreparedSectorStore::makeOrderedCandidates(identity, candidates));

  auto before = store.probeHandoff(1, id, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, before.outcome);
  EXPECT_FALSE(before.writesWorldStorage);

  ASSERT_TRUE(store.authorizeLiveInstall(id));
  auto product = store.get(id);
  ASSERT_TRUE(product);
  EXPECT_FALSE(product->canInstall());

  auto view = store.payloadView(id);
  ASSERT_TRUE(view);
  EXPECT_TRUE(view->installAuthorized);

  auto after = store.probeHandoff(1, id, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, after.outcome);
  EXPECT_FALSE(after.writesWorldStorage);
}

TEST(H1PrepProductTest, D5_ProbeHandoffPathToken) {
  WorldGenerationPreparedSectorStore store;
  auto const identity = sampleIdentity();
  auto candidates = WorldGenerationPreparedSectorStore::selectOrderedCandidates(
      identity, 0xc0ffee, sampleCatalog(), 11, 1);
  auto id = store.put(WorldGenerationPreparedSectorStore::makeOrderedCandidates(identity, candidates));

  auto path = store.worldStoragePath(1, id);
  EXPECT_EQ(id, path.productId);
  EXPECT_EQ(1u, path.worldEpoch);
  EXPECT_EQ(identity.sector, path.sector);
  EXPECT_EQ(WorldGenerationPreparedProductKind::OrderedCandidates, path.kind);

  auto handoff = store.probeHandoff(1, id, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, handoff.outcome);
  EXPECT_FALSE(handoff.writesWorldStorage);
  EXPECT_EQ(path.productId, handoff.path.productId);
  EXPECT_EQ(path.sector, handoff.path.sector);
}

TEST(H1PrepProductTest, D6_ContentTokenStableNotShadowOk) {
  WorldGenerationPreparedSectorStore store;
  auto const identity = sampleIdentity();
  auto candidates = WorldGenerationPreparedSectorStore::selectOrderedCandidates(
      identity, 0xc0ffee, sampleCatalog(), 13, 2);
  auto id = store.put(WorldGenerationPreparedSectorStore::makeOrderedCandidates(identity, candidates));

  auto a = store.payloadView(id);
  auto b = store.payloadView(id);
  ASSERT_TRUE(a);
  ASSERT_TRUE(b);
  EXPECT_NE(0u, a->contentToken);
  EXPECT_EQ(a->contentToken, b->contentToken);
  EXPECT_EQ(WorldGenerationPreparedProductKind::OrderedCandidates, a->kind);
}

// 2º caso local — D2 external ids + D4 Empty ban (DenseUint32 OFF · ¬push)
TEST(H1PrepProductTest, D2_MakeOrderedPreservesExternalIds_D4_EmptyAuthorizeRejected) {
  WorldGenerationPreparedSectorStore store;
  auto const identity = sampleIdentity();

  List<WorldGenerationMicroDungeonCandidate> external{
      {7, String("apexapartments"), {8, 9}, 42},
      {8, String("humanbunker"), {10, 11}, 43}};
  auto ordered = WorldGenerationPreparedSectorStore::makeOrderedCandidates(identity, external);
  ASSERT_EQ(2u, ordered.candidates.size());
  EXPECT_EQ(7u, ordered.candidates[0].placementId);
  EXPECT_EQ(8u, ordered.candidates[1].placementId);
  EXPECT_FALSE(ordered.mutatesPersistedLevel());

  auto emptyId = store.put(WorldGenerationPreparedSectorStore::makeEmpty(identity));
  EXPECT_FALSE(store.authorizeLiveInstall(emptyId));
  auto emptyView = store.payloadView(emptyId);
  ASSERT_TRUE(emptyView);
  EXPECT_FALSE(emptyView->installAuthorized);
  auto emptyProbe = store.probeHandoff(1, emptyId, identity);
  EXPECT_FALSE(emptyProbe.writesWorldStorage);
}

// 3º caso local — D1 empty catalog + D3 distribution bump invalidate (tippable=false · ¬push)
TEST(H1PrepProductTest, D1_EmptyCatalogZero_D3_DistributionBumpInvalidateStale) {
  auto const identity = sampleIdentity();
  auto emptyCatalog = WorldGenerationPreparedSectorStore::selectOrderedCandidates(
      identity, 0xc0ffee, List<String>{}, 42, 2);
  EXPECT_TRUE(emptyCatalog.empty());

  WorldGenerationPreparedSectorStore store;
  auto candidates = WorldGenerationPreparedSectorStore::selectOrderedCandidates(
      identity, 0xc0ffee, sampleCatalog(), 42, 1);
  auto id = store.put(WorldGenerationPreparedSectorStore::makeOrderedCandidates(identity, candidates));
  EXPECT_EQ(1u, store.size());

  WorldGenerationPreparedProductIdentity live = identity;
  live.distributionRevision = identity.distributionRevision + 1;
  EXPECT_EQ(1u, store.invalidateStale(live));
  EXPECT_FALSE(store.contains(id));
  EXPECT_EQ(0u, store.size());
}
