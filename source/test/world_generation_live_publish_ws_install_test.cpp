#include "gtest/gtest.h"

#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationLivePublishWorldStorage.hpp"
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

WorldGenerationLivePublishIntent authorizedIntent(WorldGenerationPreparedSectorStore& store,
    WorldGenerationLivePublishBridge& bridge) {
  auto identity = sampleIdentity();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  EXPECT_TRUE(store.authorizeLiveInstall(id));
  auto staged = store.stageHandoff(7, id, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, staged.outcome);
  return bridge.prepareFromStaged(
      store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
}

}

TEST(WorldGenerationLivePublishWsInstallTest, UnauthorizedLiveDeferredRefused) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationLivePublishWsInstall install;
  WorldGenerationLivePublishWsFakeHost host;

  auto identity = sampleIdentity();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  auto staged = store.stageHandoff(7, id, identity);
  auto intent = bridge.prepareFromStaged(
      store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::LiveRefused, intent.outcome);

  WorldGenerationLivePublishWsOffer offer;
  offer.backupPath = "fake-backup";
  offer.backupCopyVerified = true;
  auto rec = install.apply(&bridge, &host, intent, offer);
  EXPECT_EQ(WorldGenerationLivePublishWsVerdict::RefusedUnauthorized, rec.verdict);
  EXPECT_FALSE(rec.installedToLive);
  EXPECT_FALSE(rec.writesWorldStorage);
  EXPECT_FALSE(host.markerAt(intent.path.sector));
}

TEST(WorldGenerationLivePublishWsInstallTest, AuthorizedWithoutBackupRefused) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationLivePublishWsInstall install;
  WorldGenerationLivePublishWsFakeHost host;

  auto intent = authorizedIntent(store, bridge);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::AuthorizedSandbox, intent.outcome);

  WorldGenerationLivePublishWsOffer emptyPath;
  emptyPath.backupCopyVerified = true;
  auto noPath = install.apply(&bridge, &host, intent, emptyPath);
  EXPECT_EQ(WorldGenerationLivePublishWsVerdict::RefusedNoBackupPath, noPath.verdict);

  WorldGenerationLivePublishWsOffer unverified;
  unverified.backupPath = "fake-backup";
  unverified.backupCopyVerified = false;
  auto noVerify = install.apply(&bridge, &host, intent, unverified);
  EXPECT_EQ(WorldGenerationLivePublishWsVerdict::RefusedBackupNotVerified, noVerify.verdict);
  EXPECT_FALSE(host.markerAt(intent.path.sector));
}

TEST(WorldGenerationLivePublishWsInstallTest, AuthorizedBackupInstallAndRollback) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationLivePublishWsInstall install;
  WorldGenerationLivePublishWsFakeHost host;

  auto intent = authorizedIntent(store, bridge);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::AuthorizedSandbox, intent.outcome);
  host.seedMarker(intent.path.sector, 42);

  WorldGenerationLivePublishWsOffer offer;
  offer.backupPath = "fake-backup";
  offer.backupCopyVerified = true;
  auto rec = install.apply(&bridge, &host, intent, offer);
  EXPECT_EQ(WorldGenerationLivePublishWsVerdict::InstalledLive, rec.verdict);
  EXPECT_TRUE(rec.installedToLive);
  EXPECT_TRUE(rec.writesWorldStorage);
  EXPECT_EQ(42u, rec.markerSnapshot);
  auto after = host.markerAt(intent.path.sector);
  ASSERT_TRUE(after);
  EXPECT_EQ(intent.payload.contentToken, *after);
  EXPECT_NE(42u, *after);

  auto journal = bridge.journalEntry(intent.path);
  ASSERT_TRUE(journal);
  EXPECT_TRUE(journal->appliedAuthorizedSandbox);

  auto rolled = install.rollback(&host);
  EXPECT_EQ(WorldGenerationLivePublishWsVerdict::RolledBack, rolled.verdict);
  EXPECT_TRUE(rolled.rolledBack);
  auto restored = host.markerAt(intent.path.sector);
  ASSERT_TRUE(restored);
  EXPECT_EQ(42u, *restored);
  EXPECT_FALSE(install.hasSnapshot());
}
