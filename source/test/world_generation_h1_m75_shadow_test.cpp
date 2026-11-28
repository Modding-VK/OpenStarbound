#include "gtest/gtest.h"

#include "StarWorldGenerationDependency.hpp"
#include "StarWorldGenerationExecutiveShadow.hpp"
#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationMemory.hpp"
#include "StarWorldGenerationPreparedSector.hpp"
#include "StarWorldGenerationPrivateComputeContext.hpp"

using namespace Star;

namespace {

List<Vec2U> crossNeighbors(Vec2U const& sector) {
  List<Vec2U> result;
  if (sector[0] > 0)
    result.append(Vec2U(sector[0] - 1, sector[1]));
  result.append(Vec2U(sector[0] + 1, sector[1]));
  if (sector[1] > 0)
    result.append(Vec2U(sector[0], sector[1] - 1));
  result.append(Vec2U(sector[0], sector[1] + 1));
  return result;
}

WorldGenerationPreparedTerrainFieldsPayload sampleTerrain(uint64_t tokenSeed = 1) {
  WorldGenerationPreparedTerrainFieldsPayload payload;
  payload.fieldRevision = 4;
  payload.width = 32;
  payload.height = 32;
  payload.biomeToken = 0x10 + tokenSeed;
  payload.terrainToken = 0x20 + tokenSeed;
  payload.sampleBytes = 96;
  return payload;
}

WorldGenerationSelectorContextIdentity selectorIdentity(uint64_t revision, uint64_t epoch = 1) {
  WorldGenerationSelectorContextIdentity identity;
  identity.worldEpoch = epoch;
  identity.sequence = 1;
  identity.templateRevision = revision;
  identity.worldWidth = 128;
  identity.baseHeight = 16.f;
  identity.regionSeed = 42;
  return identity;
}

WorldGenerationBaseTilesIdentity baseTilesIdentity(uint64_t revision, uint64_t epoch = 1,
    Vec2U sector = {0, 0}) {
  WorldGenerationBaseTilesIdentity identity;
  identity.task = {epoch, 1, sector, {0, 0}, WorldGenerationTaskStage::BaseTiles};
  identity.tileRevision = 5;
  identity.templateRevision = revision;
  identity.worldSize = {128, 128};
  identity.tileRegion = RectI(0, 0, 32, 32);
  return identity;
}

}

// H1 m75 shadow gaps (proposal §13 step 1). Does NOT claim milestone 75%.

TEST(WorldGenerationH1M75ShadowTest, T1PipelineNeverWritesWorldStorage) {
  WorldGenerationMemoryLedger ledger;
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;

  auto context = WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(11), baseTilesIdentity(11), 11, 1, 1);
  ASSERT_TRUE(context.has_value());
  EXPECT_FALSE(context->reachesLiveWorldStorage());

  WorldGenerationPreparedProductIdentity productIdentity{{0, 0}, 11, 0, 0};
  auto id = context->handoffPrepared(store, productIdentity);
  ASSERT_TRUE(id);
  ASSERT_TRUE(store.authorizeBaseTilesInstall(*id));

  auto intent = bridge.stageAndPrepare(store, 1, *id, productIdentity);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::Prepared, intent.outcome);
  EXPECT_FALSE(intent.writesWorldStorage);
  ASSERT_TRUE(bridge.applyShadow(intent));
  auto entry = bridge.journalEntry(intent.path);
  ASSERT_TRUE(entry);
  EXPECT_FALSE(entry->intent.writesWorldStorage);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::AppliedShadow, entry->intent.outcome);
}

TEST(WorldGenerationH1M75ShadowTest, T3StaleAndLiveDeferredNeverJournal) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationPreparedProductIdentity identity{{2, 3}, 11, 12, 13};
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  auto staged = store.stageHandoff(7, id, identity);
  ASSERT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, staged.outcome);

  WorldGenerationPreparedProductIdentity stale = identity;
  stale.templateRevision = 99;
  auto staleIntent = bridge.prepareFromStaged(store, staged.path, stale);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::StaleIdentity, staleIntent.outcome);
  EXPECT_FALSE(staleIntent.writesWorldStorage);
  EXPECT_FALSE(bridge.applyShadow(staleIntent));
  EXPECT_EQ(0u, bridge.journalCount());

  auto live = bridge.prepareFromStaged(
      store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::LiveRefused, live.outcome);
  EXPECT_FALSE(live.writesWorldStorage);
  EXPECT_FALSE(bridge.applyShadow(live));
  EXPECT_EQ(0u, bridge.journalCount());
}

TEST(WorldGenerationH1M75ShadowTest, T4MultiWorldEpochJournalsAreIsolated) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;

  WorldGenerationPreparedProductIdentity a{{1, 1}, 5, 0, 0};
  WorldGenerationPreparedProductIdentity b{{9, 9}, 5, 0, 0};
  auto idA = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(a, sampleTerrain(1)));
  auto idB = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(b, sampleTerrain(2)));

  auto intentA = bridge.stageAndPrepare(store, 10, idA, a);
  auto intentB = bridge.stageAndPrepare(store, 20, idB, b);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intentA.outcome);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intentB.outcome);
  ASSERT_TRUE(bridge.applyShadow(intentA));
  ASSERT_TRUE(bridge.applyShadow(intentB));
  EXPECT_EQ(2u, bridge.journalCount());

  EXPECT_EQ(1u, bridge.discardJournalForSector(a.sector));
  EXPECT_TRUE(bridge.journalEntry(intentB.path));
  EXPECT_FALSE(bridge.journalEntry(intentA.path));
  EXPECT_EQ(1u, bridge.journalCount());
}

TEST(WorldGenerationH1M75ShadowTest, D02PathInterestAttachStageShadowPipeline) {
  auto plan = WorldGenerationDependencyGraph::build({4, 7}, 1, crossNeighbors);
  WorldGenerationExecutiveShadowGraph shadow;
  WorldGenerationExecutiveConsumerId consumer{9, 1};
  Vec2I sector{4, 7};
  EXPECT_EQ(plan.nodes.size(), shadow.applyWorldStoragePathInterest(consumer, 9, sector, plan));

  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationPreparedProductIdentity identity{{4, 7}, 3, 0, 0};
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));

  WorldGenerationDependencyNode root{{4, 7}, 1};
  ASSERT_TRUE(shadow.markPrepared(root));
  WorldGenerationExecutivePreparedAttachment attachment;
  attachment.productId = id;
  attachment.path.worldEpoch = 9;
  attachment.path.sector = sector;
  attachment.path.productId = id;
  attachment.path.kind = WorldGenerationPreparedProductKind::TerrainFields;
  ASSERT_TRUE(shadow.attachPrepared(root, attachment));

  auto intent = bridge.stageAndPrepare(store, 9, id, identity);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::Prepared, intent.outcome);
  EXPECT_FALSE(intent.writesWorldStorage);
  ASSERT_TRUE(bridge.applyShadow(intent));
  EXPECT_FALSE(bridge.journalEntry(intent.path)->intent.writesWorldStorage);

  ASSERT_TRUE(shadow.invalidate(root));
  EXPECT_FALSE(shadow.preparedAttachment(root));
  EXPECT_EQ(1u, shadow.pathInterestCount(9, sector));
}

TEST(WorldGenerationH1M75ShadowTest, C02PublishTokenDeterministicAcrossRuns) {
  WorldGenerationPreparedSectorStore storeA;
  WorldGenerationPreparedSectorStore storeB;
  WorldGenerationLivePublishBridge bridgeA;
  WorldGenerationLivePublishBridge bridgeB;
  WorldGenerationPreparedProductIdentity identity{{2, 3}, 11, 12, 13};

  auto idA = storeA.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  auto idB = storeB.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  auto intentA = bridgeA.stageAndPrepare(storeA, 7, idA, identity);
  auto intentB = bridgeB.stageAndPrepare(storeB, 7, idB, identity);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intentA.outcome);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intentB.outcome);
  EXPECT_EQ(intentA.publishToken, intentB.publishToken);
  EXPECT_FALSE(intentA.writesWorldStorage);
  EXPECT_FALSE(intentB.writesWorldStorage);
}

TEST(WorldGenerationH1M75ShadowTest, C01TwoEpochsDoNotShareShadowAdmission) {
  WorldGenerationMemoryLedger ledger;
  auto a = WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(4, 1), baseTilesIdentity(4, 1), 4, 1, 1);
  auto b = WorldGenerationPrivateComputeContext::tryOpen(
      ledger, selectorIdentity(4, 2), baseTilesIdentity(4, 2), 4, 1, 1);
  ASSERT_TRUE(a.has_value());
  ASSERT_TRUE(b.has_value());
  EXPECT_TRUE(a->active());
  EXPECT_TRUE(b->active());
  EXPECT_FALSE(a->canReuse(2, 4, 1));
  EXPECT_TRUE(b->canReuse(2, 4, 1));
  a->discard();
  EXPECT_FALSE(a->active());
  EXPECT_TRUE(b->active());
}
