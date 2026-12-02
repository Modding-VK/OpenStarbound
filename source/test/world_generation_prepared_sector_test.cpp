#include "gtest/gtest.h"

#include "StarWorldGenerationPreparedSector.hpp"

using namespace Star;

TEST(WorldGenerationPreparedSectorTest, EmptyProductMatchesIdentityWithoutPersistedMutation) {
  WorldGenerationPreparedProductIdentity identity{{3, 4}, 10, 20, 30};
  auto empty = WorldGenerationPreparedSectorStore::makeEmpty(identity);
  EXPECT_EQ(WorldGenerationPreparedProductKind::Empty, empty.kind);
  EXPECT_TRUE(empty.candidates.empty());
  EXPECT_TRUE(empty.matches(identity));
  EXPECT_FALSE(empty.mutatesPersistedLevel());

  WorldGenerationPreparedProductIdentity bumped = identity;
  bumped.distributionRevision = 21;
  EXPECT_FALSE(empty.matches(bumped));
}

TEST(WorldGenerationPreparedSectorTest, OrderedCandidatesCarryPlacementIdsWithoutHalo) {
  WorldGenerationPreparedProductIdentity identity{{1, 2}, 1, 2, 3};
  List<WorldGenerationMicroDungeonCandidate> candidates{
      {7, String("apexapartments"), {8, 9}, 42},
      {8, String("humanbunker"), {10, 11}, 43}};
  auto product = WorldGenerationPreparedSectorStore::makeOrderedCandidates(identity, candidates);
  EXPECT_EQ(WorldGenerationPreparedProductKind::OrderedCandidates, product.kind);
  ASSERT_EQ(2u, product.candidates.size());
  EXPECT_EQ(7u, product.candidates[0].placementId);
  EXPECT_EQ(String("apexapartments"), product.candidates[0].dungeonName);
  // Selection product holds IDs/names/seeds only — no tile halo payload field exists.
  EXPECT_FALSE(product.mutatesPersistedLevel());
}

TEST(WorldGenerationPreparedSectorTest, StoreSharesMatchingIdentityAndInvalidatesStale) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationPreparedProductIdentity identity{{0, 0}, 5, 6, 7};
  auto first = store.shareOrPut(WorldGenerationPreparedSectorStore::makeEmpty(identity));
  auto second = store.shareOrPut(WorldGenerationPreparedSectorStore::makeEmpty(identity));
  EXPECT_EQ(first, second);
  EXPECT_EQ(1u, store.size());

  WorldGenerationPreparedProductIdentity live = identity;
  live.templateRevision = 99;
  EXPECT_EQ(1u, store.invalidateStale(live));
  EXPECT_FALSE(store.contains(first));
  EXPECT_EQ(0u, store.size());
}

TEST(WorldGenerationPreparedSectorTest, BaseTilesPrivateHoldsTicketWithoutInstall) {
  WorldGenerationPreparedProductIdentity identity{{0, 0}, 7, 0, 0};
  WorldGenerationBaseTilesIdentity ticket{
      {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles},
      5,
      7,
      {128, 128},
      RectI(0, 0, 32, 32)};
  ASSERT_TRUE(ticket.valid());
  auto product = WorldGenerationPreparedSectorStore::makeBaseTilesPrivate(
      identity, ticket, sizeof(ServerTileSectorArray::Array));
  EXPECT_EQ(WorldGenerationPreparedProductKind::BaseTilesPrivate, product.kind);
  ASSERT_TRUE(product.baseTiles);
  EXPECT_TRUE(product.baseTiles->ticket.matches(ticket));
  EXPECT_EQ(sizeof(ServerTileSectorArray::Array), product.baseTiles->retainedBytes);
  EXPECT_FALSE(product.baseTiles->installAuthorized);
  EXPECT_FALSE(product.canInstall());
  EXPECT_FALSE(product.mutatesPersistedLevel());
}

TEST(WorldGenerationPreparedSectorTest, PayloadViewAndWorldStoragePathNeverWrite) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationPreparedProductIdentity identity{{2, 3}, 11, 12, 13};
  auto id = store.put(WorldGenerationPreparedSectorStore::makeEmpty(identity));

  auto view = store.payloadView(id);
  ASSERT_TRUE(view);
  EXPECT_EQ(id, view->productId);
  EXPECT_EQ(WorldGenerationPreparedProductKind::Empty, view->kind);
  EXPECT_EQ(0u, view->payloadBytes);
  EXPECT_NE(0u, view->contentToken);
  EXPECT_FALSE(view->installAuthorized);

  auto path = store.worldStoragePath(9, id);
  EXPECT_EQ(9u, path.worldEpoch);
  EXPECT_EQ((Vec2I{2, 3}), path.sector);
  EXPECT_EQ(id, path.productId);
  EXPECT_EQ(WorldGenerationPreparedProductKind::Empty, path.kind);

  auto handoff = store.probeHandoff(9, id, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, handoff.outcome);
  EXPECT_FALSE(handoff.writesWorldStorage);
  EXPECT_EQ(path, handoff.path);
}

TEST(WorldGenerationPreparedSectorTest, HandoffReportsStaleAndBaseTilesNotAuthorized) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationPreparedProductIdentity identity{{0, 0}, 7, 0, 0};
  WorldGenerationBaseTilesIdentity ticket{
      {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles},
      5,
      7,
      {128, 128},
      RectI(0, 0, 32, 32)};
  auto id = store.put(WorldGenerationPreparedSectorStore::makeBaseTilesPrivate(
      identity, ticket, 1024));

  WorldGenerationPreparedProductIdentity stale = identity;
  stale.templateRevision = 99;
  auto staleHandoff = store.probeHandoff(1, id, stale);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::StaleIdentity, staleHandoff.outcome);
  EXPECT_FALSE(staleHandoff.writesWorldStorage);

  auto denied = store.probeHandoff(1, id, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::NotAuthorized, denied.outcome);
  EXPECT_FALSE(denied.writesWorldStorage);
  ASSERT_TRUE(store.payloadView(id));
  EXPECT_EQ(1024u, store.payloadView(id)->payloadBytes);
}

TEST(WorldGenerationPreparedSectorTest, TerrainFieldsAndStepDeltaExposeTypedPayload) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationPreparedProductIdentity identity{{4, 5}, 1, 2, 3};
  WorldGenerationPreparedTerrainFieldsPayload terrainPayload;
  terrainPayload.fieldRevision = 9;
  terrainPayload.width = 32;
  terrainPayload.height = 32;
  terrainPayload.biomeToken = 0xabc;
  terrainPayload.terrainToken = 0x123;
  terrainPayload.sampleBytes = 64;
  auto terrainId = store.put(
      WorldGenerationPreparedSectorStore::makeTerrainFields(identity, terrainPayload));

  WorldGenerationPreparedStepDeltaPayload deltaPayload;
  deltaPayload.stageCode = 2;
  deltaPayload.readSetToken = 0x11;
  deltaPayload.writeSetToken = 0x22;
  deltaPayload.semanticVersion = 7;
  deltaPayload.deltaBytes = 128;
  auto deltaId = store.put(
      WorldGenerationPreparedSectorStore::makeStepDelta(identity, deltaPayload));

  auto terrain = store.payloadView(terrainId);
  ASSERT_TRUE(terrain);
  EXPECT_EQ(WorldGenerationPreparedProductKind::TerrainFields, terrain->kind);
  EXPECT_EQ(64u, terrain->payloadBytes);
  EXPECT_EQ(terrainPayload.contentToken(), terrain->contentToken);

  auto product = store.get(terrainId);
  ASSERT_TRUE(product);
  ASSERT_TRUE(product->terrainFields);
  EXPECT_TRUE(product->terrainFields->valid());
  EXPECT_EQ(0xabcu, product->terrainFields->biomeToken);

  auto deltaHandoff = store.probeHandoff(3, deltaId, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, deltaHandoff.outcome);
  EXPECT_EQ(128u, deltaHandoff.payload.payloadBytes);
  EXPECT_EQ(deltaPayload.contentToken(), deltaHandoff.payload.contentToken);
  EXPECT_FALSE(deltaHandoff.writesWorldStorage);
}

TEST(WorldGenerationPreparedSectorTest, TerrainSampleBodyMixesContentToken) {
  WorldGenerationPreparedTerrainFieldsPayload payload;
  payload.fieldRevision = 2;
  payload.width = 8;
  payload.height = 8;
  payload.biomeToken = 1;
  payload.terrainToken = 2;
  payload.sampleBytes = 4;
  auto tokenWithout = payload.contentToken();
  payload.sampleBody = ByteArray("abcd", 4);
  ASSERT_TRUE(payload.valid());
  EXPECT_NE(tokenWithout, payload.contentToken());

  payload.sampleBody = ByteArray("ab", 2);
  EXPECT_FALSE(payload.valid());
}

TEST(WorldGenerationPreparedSectorTest, StageHandoffBeyondProbeWithoutWorldStorageWrite) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationPreparedProductIdentity identity{{6, 7}, 3, 4, 5};
  WorldGenerationPreparedTerrainFieldsPayload payload;
  payload.fieldRevision = 1;
  payload.width = 16;
  payload.height = 16;
  payload.biomeToken = 1;
  payload.terrainToken = 2;
  payload.sampleBytes = 48;
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, payload));

  auto staged = store.stageHandoff(4, id, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, staged.outcome);
  EXPECT_FALSE(staged.writesWorldStorage);
  EXPECT_EQ(1u, store.stagedCount());

  auto entry = store.staged(staged.path);
  ASSERT_TRUE(entry);
  EXPECT_EQ(WorldGenerationPreparedStageState::Staged, entry->state);
  EXPECT_EQ(id, entry->productId);
  EXPECT_FALSE(entry->writesWorldStorage);

  auto revalidated = store.revalidateStaged(staged.path, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, revalidated.outcome);
  EXPECT_FALSE(revalidated.writesWorldStorage);
  auto after = store.staged(staged.path);
  ASSERT_TRUE(after);
  EXPECT_EQ(WorldGenerationPreparedStageState::Revalidated, after->state);

  WorldGenerationPreparedProductIdentity stale = identity;
  stale.placementEpoch = 99;
  auto staleRevalidate = store.revalidateStaged(staged.path, stale);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::StaleIdentity, staleRevalidate.outcome);
  EXPECT_FALSE(staleRevalidate.writesWorldStorage);

  EXPECT_TRUE(store.discardStaged(staged.path));
  EXPECT_EQ(0u, store.stagedCount());
  EXPECT_FALSE(store.staged(staged.path));
}

TEST(WorldGenerationPreparedSectorTest, SelectOrderedCandidatesFromPrivateTemplate) {
  WorldGenerationPreparedProductIdentity identity{{2, 3}, 5, 6, 7};
  List<String> catalog{String("apexapartments"), String("humanbunker"), String("floranhut")};
  auto candidates = WorldGenerationPreparedSectorStore::selectOrderedCandidates(
      identity, 0xdeadbeef, catalog, 99, 2);
  ASSERT_EQ(2u, candidates.size());
  EXPECT_NE(candidates[0].dungeonName, candidates[1].dungeonName);
  EXPECT_FALSE(candidates[0].dungeonName.empty());
  auto product = WorldGenerationPreparedSectorStore::makeOrderedCandidates(identity, candidates);
  EXPECT_FALSE(WorldGenerationPreparedSectorStore::placementEpochStale(product, 7));
  EXPECT_TRUE(WorldGenerationPreparedSectorStore::placementEpochStale(product, 8));
  EXPECT_FALSE(product.mutatesPersistedLevel());
}

TEST(WorldGenerationPreparedSectorTest, OpaqueTerrainAndDeltaFactoriesRemainCompatible) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationPreparedProductIdentity identity{{8, 9}, 1, 1, 1};
  auto terrainId = store.put(
      WorldGenerationPreparedSectorStore::makeTerrainFields(identity, 0xabc, 64));
  auto deltaId = store.put(
      WorldGenerationPreparedSectorStore::makeStepDelta(identity, 0xdef, 128));
  auto terrain = store.payloadView(terrainId);
  ASSERT_TRUE(terrain);
  EXPECT_EQ(64u, terrain->payloadBytes);
  EXPECT_EQ(0xabcu, terrain->contentToken);
  auto delta = store.probeHandoff(2, deltaId, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, delta.outcome);
  EXPECT_EQ(128u, delta.payload.payloadBytes);
  EXPECT_FALSE(delta.writesWorldStorage);
}

TEST(WorldGenerationPreparedSectorTest, AuthorizeBaseTilesThenStageStillNeverWrites) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationPreparedProductIdentity identity{{0, 0}, 7, 0, 0};
  WorldGenerationBaseTilesIdentity ticket{
      {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles},
      5,
      7,
      {128, 128},
      RectI(0, 0, 32, 32)};
  auto id = store.put(WorldGenerationPreparedSectorStore::makeBaseTilesPrivate(
      identity, ticket, 1024));

  auto denied = store.probeHandoff(1, id, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::NotAuthorized, denied.outcome);

  ASSERT_TRUE(store.authorizeBaseTilesInstall(id));
  auto ready = store.probeHandoff(1, id, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, ready.outcome);
  EXPECT_TRUE(ready.payload.installAuthorized);
  EXPECT_FALSE(ready.writesWorldStorage);

  auto staged = store.stageHandoff(1, id, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, staged.outcome);
  EXPECT_FALSE(staged.writesWorldStorage);
  auto entry = store.staged(staged.path);
  ASSERT_TRUE(entry);
  EXPECT_FALSE(entry->writesWorldStorage);

  auto product = store.get(id);
  ASSERT_TRUE(product);
  EXPECT_TRUE(product->canInstall());
  EXPECT_FALSE(product->mutatesPersistedLevel());
}
