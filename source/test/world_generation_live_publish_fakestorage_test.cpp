#include "gtest/gtest.h"

#include "StarWorldGenerationFakeStorage.hpp"
#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationLivePublishFakeStorage.hpp"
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

TEST(WorldGenerationLivePublishFakeStorageTest, ApplyAndCommitRoundTripTokens) {
  EXPECT_FALSE(WorldGenerationFakeStorage::WritesWorldStorage);
  EXPECT_FALSE(WorldGenerationFakeStorage::InstallsTiles);

  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationFakeStorage fake;
  auto identity = sampleIdentity();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));

  auto intent = bridge.stageAndPrepare(store, 7, id, identity);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intent.outcome);
  EXPECT_FALSE(intent.writesWorldStorage);

  auto committed = WorldGenerationLivePublishFakeStorageBridge::applyAndCommit(bridge, fake, intent);
  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Committed, committed.outcome);
  EXPECT_FALSE(committed.writesWorldStorage);
  EXPECT_EQ(intent.payload.contentToken, committed.contentToken);
  EXPECT_EQ(intent.publishToken, committed.publishToken);
  EXPECT_GT(committed.storedBytes, 0u);
  EXPECT_EQ(1u, fake.writes());
  EXPECT_EQ(1u, fake.size());

  auto verified = WorldGenerationLivePublishFakeStorageBridge::loadAndVerify(
      fake, 7, identity.sector, intent.payload.contentToken);
  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Verified, verified.outcome);
  EXPECT_FALSE(verified.writesWorldStorage);
  EXPECT_EQ(intent.payload.contentToken, verified.contentToken);
  EXPECT_EQ(intent.publishToken, verified.publishToken);

  auto env = WorldGenerationLivePublishFakeStorageBridge::decodeTypedTokenBytes(
      *fake.get(7, WorldGenerationLivePublishFakeStorageBridge::sectorKey(identity.sector)));
  ASSERT_TRUE(env);
  EXPECT_EQ(WorldGenerationPreparedProductKind::TerrainFields, env->kind);
  EXPECT_EQ(intent.payload.contentToken, env->contentToken);
  EXPECT_EQ(96u, env->payloadBytes);
  EXPECT_EQ(identity.templateRevision, env->identity.templateRevision);
}

TEST(WorldGenerationLivePublishFakeStorageTest, RefuseLiveDeferredAndEmpty) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationFakeStorage fake;
  auto identity = sampleIdentity();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  auto staged = store.stageHandoff(3, id, identity);
  ASSERT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, staged.outcome);

  auto live = bridge.prepareFromStaged(
      store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
  auto refused = WorldGenerationLivePublishFakeStorageBridge::applyAndCommit(bridge, fake, live);
  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::RefusedLiveWrite, refused.outcome);
  EXPECT_FALSE(refused.writesWorldStorage);
  EXPECT_EQ(0u, fake.writes());

  WorldGenerationLivePublishJournalEntry missing;
  missing.appliedShadow = false;
  missing.intent.outcome = WorldGenerationLivePublishOutcome::Prepared;
  auto notApplied = WorldGenerationLivePublishFakeStorageBridge::commitJournalEntry(fake, missing);
  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::NotAppliedShadow, notApplied.outcome);
}

TEST(WorldGenerationLivePublishFakeStorageTest, EpochBumpMissAndTokenMismatch) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationFakeStorage fake;
  auto identity = sampleIdentity();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  auto intent = bridge.stageAndPrepare(store, 9, id, identity);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intent.outcome);
  ASSERT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Committed,
      WorldGenerationLivePublishFakeStorageBridge::applyAndCommit(bridge, fake, intent).outcome);

  fake.bumpStorageEpoch();
  auto miss = WorldGenerationLivePublishFakeStorageBridge::loadAndVerify(
      fake, 9, identity.sector, intent.payload.contentToken);
  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::MissingBytes, miss.outcome);
  EXPECT_FALSE(miss.writesWorldStorage);

  // Re-commit under new storage epoch and force token mismatch check.
  WorldGenerationLivePublishBridge bridge2;
  auto intent2 = bridge2.stageAndPrepare(store, 9, id, identity);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intent2.outcome);
  ASSERT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Committed,
      WorldGenerationLivePublishFakeStorageBridge::applyAndCommit(bridge2, fake, intent2).outcome);
  auto mismatch = WorldGenerationLivePublishFakeStorageBridge::loadAndVerify(
      fake, 9, identity.sector, intent2.payload.contentToken ^ 0xdeadull);
  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::TokenMismatch, mismatch.outcome);
  EXPECT_FALSE(mismatch.writesWorldStorage);
}

TEST(WorldGenerationLivePublishFakeStorageTest, LiveDeferredAuthorizedSandboxToFakeStorage) {
  EXPECT_FALSE(WorldGenerationFakeStorage::WritesWorldStorage);

  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationFakeStorage fake;
  auto identity = sampleIdentity();
  auto terrain = sampleTerrain();
  terrain.sampleBody = ByteArray("terra-sample-bytes-32pad!!!!!", 32);
  terrain.sampleBytes = 32;
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, terrain));
  ASSERT_TRUE(store.authorizeLiveInstall(id));
  auto staged = store.stageHandoff(8, id, identity);
  ASSERT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, staged.outcome);

  auto intent = bridge.prepareFromStaged(
      store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::AuthorizedSandbox, intent.outcome);
  EXPECT_TRUE(intent.writesWorldStorage);

  auto committed = WorldGenerationLivePublishFakeStorageBridge::applyAuthorizedSandbox(
      bridge, fake, intent, &store);
  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Committed, committed.outcome);
  EXPECT_FALSE(committed.writesWorldStorage);
  EXPECT_EQ(1u, fake.writes());
  EXPECT_EQ(WorldGenerationLivePublishOutcome::AppliedAuthorizedSandbox,
      bridge.journalEntry(intent.path)->intent.outcome);
}

TEST(WorldGenerationLivePublishFakeStorageTest, TerrainSampleBodyRoundTripFakeStorage) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationFakeStorage fake;

  auto identity = sampleIdentity();
  auto terrain = sampleTerrain();
  terrain.sampleBody = ByteArray("terra-sample-bytes-32pad!!!!!", 32);
  terrain.sampleBytes = 32;
  ASSERT_TRUE(terrain.valid());
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, terrain));

  auto intent = bridge.stageAndPrepare(store, 11, id, identity);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intent.outcome);
  EXPECT_EQ(terrain.contentToken(), intent.payload.contentToken);
  EXPECT_EQ(32u, intent.payload.payloadBytes);

  auto committed = WorldGenerationLivePublishFakeStorageBridge::applyAndCommit(
      bridge, fake, intent, &store);
  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Committed, committed.outcome);
  EXPECT_FALSE(committed.writesWorldStorage);
  EXPECT_EQ(32u, committed.bodyBytes);
  EXPECT_GT(committed.storedBytes, 32u);

  auto verified = WorldGenerationLivePublishFakeStorageBridge::loadAndVerify(
      fake, 11, identity.sector, intent.payload.contentToken, &terrain.sampleBody);
  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Verified, verified.outcome);
  EXPECT_EQ(32u, verified.bodyBytes);
  EXPECT_FALSE(verified.writesWorldStorage);

  ByteArray wrong("xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", 32);
  auto mismatch = WorldGenerationLivePublishFakeStorageBridge::loadAndVerify(
      fake, 11, identity.sector, intent.payload.contentToken, &wrong);
  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::BodyMismatch, mismatch.outcome);
  EXPECT_FALSE(mismatch.writesWorldStorage);
}

TEST(WorldGenerationLivePublishFakeStorageTest, DualSectorIsolation) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationFakeStorage fake;

  WorldGenerationPreparedProductIdentity a{{1, 1}, 1, 1, 1};
  WorldGenerationPreparedProductIdentity b{{4, 5}, 2, 2, 2};
  auto idA = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(a, sampleTerrain()));
  auto idB = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(b, sampleTerrain()));

  auto intentA = bridge.stageAndPrepare(store, 1, idA, a);
  auto intentB = bridge.stageAndPrepare(store, 1, idB, b);
  ASSERT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Committed,
      WorldGenerationLivePublishFakeStorageBridge::applyAndCommit(bridge, fake, intentA).outcome);
  ASSERT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Committed,
      WorldGenerationLivePublishFakeStorageBridge::applyAndCommit(bridge, fake, intentB).outcome);
  EXPECT_EQ(2u, fake.size());

  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Verified,
      WorldGenerationLivePublishFakeStorageBridge::loadAndVerify(
          fake, 1, a.sector, intentA.payload.contentToken)
          .outcome);
  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Verified,
      WorldGenerationLivePublishFakeStorageBridge::loadAndVerify(
          fake, 1, b.sector, intentB.payload.contentToken)
          .outcome);

  fake.eraseWorld(1);
  EXPECT_EQ(0u, fake.size());
  EXPECT_EQ(WorldGenerationLivePublishFakeStorageOutcome::MissingBytes,
      WorldGenerationLivePublishFakeStorageBridge::loadAndVerify(fake, 1, a.sector).outcome);
}
