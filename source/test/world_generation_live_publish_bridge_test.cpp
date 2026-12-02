#include "gtest/gtest.h"

#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationPreparedSector.hpp"

using namespace Star;

namespace {

WorldGenerationPreparedProductIdentity sampleIdentity() {
  return WorldGenerationPreparedProductIdentity{{2, 3}, 11, 12, 13};
}

WorldGenerationPreparedTerrainFieldsPayload sampleTerrain() {
  WorldGenerationPreparedTerrainFieldsPayload payload;
  payload.fieldRevision = 4;
  payload.width = 32;
  payload.height = 32;
  payload.biomeToken = 0x10;
  payload.terrainToken = 0x20;
  payload.sampleBytes = 96;
  return payload;
}

}

TEST(WorldGenerationLivePublishBridgeTest, StageAndPrepareShadowNeverWrites) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  auto identity = sampleIdentity();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));

  auto intent = bridge.stageAndPrepare(store, 7, id, identity);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::Prepared, intent.outcome);
  EXPECT_EQ(WorldGenerationLivePublishMode::Shadow, intent.mode);
  EXPECT_FALSE(intent.writesWorldStorage);
  EXPECT_NE(0u, intent.publishToken);
  EXPECT_EQ(7u, intent.path.worldEpoch);
  EXPECT_EQ(96u, intent.payload.payloadBytes);

  ASSERT_TRUE(bridge.applyShadow(intent));
  auto entry = bridge.journalEntry(intent.path);
  ASSERT_TRUE(entry);
  EXPECT_TRUE(entry->appliedShadow);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::AppliedShadow, entry->intent.outcome);
  EXPECT_FALSE(entry->intent.writesWorldStorage);
  EXPECT_EQ(1u, bridge.journalCount());
}

TEST(WorldGenerationLivePublishBridgeTest, LiveDeferredIsRefusedWithoutWrite) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  auto identity = sampleIdentity();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  auto staged = store.stageHandoff(7, id, identity);
  ASSERT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, staged.outcome);

  auto intent = bridge.prepareFromStaged(
      store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::LiveRefused, intent.outcome);
  EXPECT_FALSE(intent.writesWorldStorage);
  EXPECT_FALSE(bridge.applyShadow(intent));
  EXPECT_EQ(0u, bridge.journalCount());
}

TEST(WorldGenerationLivePublishBridgeTest, LiveDeferredAuthorizedSandboxIntent) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  auto identity = sampleIdentity();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  ASSERT_TRUE(store.authorizeLiveInstall(id));
  auto staged = store.stageHandoff(7, id, identity);
  ASSERT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, staged.outcome);

  auto intent = bridge.prepareFromStaged(
      store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::AuthorizedSandbox, intent.outcome);
  EXPECT_TRUE(intent.writesWorldStorage);
  EXPECT_TRUE(intent.payload.installAuthorized);
  EXPECT_FALSE(bridge.applyShadow(intent));
  EXPECT_TRUE(bridge.recordAuthorizedSandbox(intent));
  auto entry = bridge.journalEntry(intent.path);
  ASSERT_TRUE(entry);
  EXPECT_TRUE(entry->appliedAuthorizedSandbox);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::AppliedAuthorizedSandbox, entry->intent.outcome);
  EXPECT_TRUE(entry->intent.writesWorldStorage);
}

TEST(WorldGenerationLivePublishBridgeTest, BaseTilesRequiresAuthorizeBeforePrepare) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationPreparedProductIdentity identity{{0, 0}, 7, 0, 0};
  WorldGenerationBaseTilesIdentity ticket{
      {1, 1, {0, 0}, {0, 0}, WorldGenerationTaskStage::BaseTiles},
      5,
      7,
      {128, 128},
      RectI(0, 0, 32, 32)};
  auto id = store.put(WorldGenerationPreparedSectorStore::makeBaseTilesPrivate(
      identity, ticket, 2048));

  auto denied = bridge.stageAndPrepare(store, 1, id, identity);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::NotAuthorized, denied.outcome);
  EXPECT_FALSE(denied.writesWorldStorage);

  ASSERT_TRUE(store.authorizeBaseTilesInstall(id));
  auto ready = bridge.stageAndPrepare(store, 1, id, identity);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::Prepared, ready.outcome);
  EXPECT_TRUE(ready.payload.installAuthorized);
  EXPECT_FALSE(ready.writesWorldStorage);
  ASSERT_TRUE(bridge.applyShadow(ready));
  EXPECT_FALSE(bridge.journalEntry(ready.path)->intent.writesWorldStorage);
}

TEST(WorldGenerationLivePublishBridgeTest, StaleAndMissingStayCloudSafe) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  auto identity = sampleIdentity();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  auto staged = store.stageHandoff(3, id, identity);
  ASSERT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, staged.outcome);

  WorldGenerationPreparedProductIdentity stale = identity;
  stale.templateRevision = 99;
  auto staleIntent = bridge.prepareFromStaged(store, staged.path, stale);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::StaleIdentity, staleIntent.outcome);
  EXPECT_FALSE(staleIntent.writesWorldStorage);

  WorldGenerationPreparedWorldStoragePath missing = staged.path;
  missing.productId = 999;
  auto missingIntent = bridge.prepareFromStaged(store, missing, identity);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::MissingStaged, missingIntent.outcome);
  EXPECT_FALSE(missingIntent.writesWorldStorage);

  auto prepared = bridge.prepareFromStaged(store, staged.path, identity);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, prepared.outcome);
  ASSERT_TRUE(bridge.applyShadow(prepared));
  EXPECT_EQ(1u, bridge.discardJournalForSector(identity.sector));
  EXPECT_EQ(0u, bridge.journalCount());
}
