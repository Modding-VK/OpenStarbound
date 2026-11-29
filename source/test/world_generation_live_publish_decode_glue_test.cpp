#include "gtest/gtest.h"

#include "StarWorldGenerationDecodePromotion.hpp"
#include "StarWorldGenerationFakeStorage.hpp"
#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationLivePublishDecodeGlue.hpp"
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
  payload.sampleBytes = 32;
  payload.sampleBody = ByteArray("terra-sample-bytes-32pad!!!!!", 32);
  return payload;
}

}

TEST(WorldGenerationLivePublishDecodeGlueTest, EnvelopeToCompleteDecodeAndPromote) {
  EXPECT_FALSE(WorldGenerationFakeStorage::WritesWorldStorage);

  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationFakeStorage fake;
  WorldGenerationDecodePromotionRegistry registry;

  auto identity = sampleIdentity();
  auto terrain = sampleTerrain();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, terrain));
  auto intent = bridge.stageAndPrepare(store, 7, id, identity);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intent.outcome);
  ASSERT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Committed,
      WorldGenerationLivePublishFakeStorageBridge::applyAndCommit(bridge, fake, intent, &store)
          .outcome);

  auto promoted = WorldGenerationLivePublishDecodeGlue::decodeAndPromote(
      fake, registry, 7, identity.sector, intent.payload.contentToken);
  EXPECT_EQ(WorldGenerationLivePublishDecodeGlueOutcome::Promoted, promoted.outcome);
  EXPECT_FALSE(promoted.writesWorldStorage);
  EXPECT_FALSE(promoted.reusedExistingTicket);
  EXPECT_EQ(intent.payload.contentToken, promoted.contentToken);
  EXPECT_GT(promoted.decodedBytes, 0u);
  EXPECT_EQ(1u, registry.size());
  EXPECT_EQ(1u, registry.completionCount());
}

TEST(WorldGenerationLivePublishDecodeGlueTest, ReuseSameDecodeWorkNoSecondProducer) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationFakeStorage fake;
  WorldGenerationDecodePromotionRegistry registry;

  auto identity = sampleIdentity();
  auto terrain = sampleTerrain();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, terrain));
  auto intent = bridge.stageAndPrepare(store, 9, id, identity);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intent.outcome);
  ASSERT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Committed,
      WorldGenerationLivePublishFakeStorageBridge::applyAndCommit(bridge, fake, intent, &store)
          .outcome);

  // Mid-flight: Prefetch + completeDecode, then glue reuses ticket for Visible.
  auto bytes = fake.get(9, WorldGenerationLivePublishFakeStorageBridge::sectorKey(identity.sector));
  ASSERT_TRUE(bytes);
  auto env = WorldGenerationLivePublishFakeStorageBridge::decodeTypedTokenBytes(*bytes);
  ASSERT_TRUE(env);
  auto idy = WorldGenerationLivePublishDecodeGlue::makeIdentity(*env, fake.storageEpoch());
  auto& ticket = registry.request(idy, WorldGenerationDecodeTargetLoad::Prefetch);
  ASSERT_TRUE(ticket.completeDecode(bytes->size(), env->contentToken));
  EXPECT_EQ(1u, registry.size());

  auto reused = WorldGenerationLivePublishDecodeGlue::decodeAndPromote(
      fake, registry, 9, identity.sector, env->contentToken);
  EXPECT_EQ(WorldGenerationLivePublishDecodeGlueOutcome::Promoted, reused.outcome);
  EXPECT_TRUE(reused.reusedExistingTicket);
  EXPECT_EQ(1u, registry.size());
  EXPECT_EQ(1u, registry.completionCount());
  EXPECT_FALSE(reused.writesWorldStorage);
}

TEST(WorldGenerationLivePublishDecodeGlueTest, StorageEpochBumpYieldsMissingOrStale) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationFakeStorage fake;
  WorldGenerationDecodePromotionRegistry registry;

  auto identity = sampleIdentity();
  auto terrain = sampleTerrain();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, terrain));
  auto intent = bridge.stageAndPrepare(store, 3, id, identity);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::Prepared, intent.outcome);
  ASSERT_EQ(WorldGenerationLivePublishFakeStorageOutcome::Committed,
      WorldGenerationLivePublishFakeStorageBridge::applyAndCommit(bridge, fake, intent, &store)
          .outcome);

  fake.bumpStorageEpoch();
  auto miss = WorldGenerationLivePublishDecodeGlue::decodeAndPromote(
      fake, registry, 3, identity.sector, intent.payload.contentToken);
  EXPECT_EQ(WorldGenerationLivePublishDecodeGlueOutcome::MissingBytes, miss.outcome);
  EXPECT_FALSE(miss.writesWorldStorage);
}
