#include "gtest/gtest.h"

#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationLivePublishRuntimeWire.hpp"
#include "StarWorldGenerationLivePublishWorldStorage.hpp"
#include "StarWorldGenerationPreparedSector.hpp"

using namespace Star;

namespace {

WorldGenerationPreparedProductIdentity sampleIdentity() {
  return WorldGenerationPreparedProductIdentity{{2, 3}, 21, 22, 23};
}

WorldGenerationPreparedTerrainFieldsPayload sampleTerrain() {
  WorldGenerationPreparedTerrainFieldsPayload payload;
  payload.fieldRevision = 5;
  payload.width = 32;
  payload.height = 32;
  payload.biomeToken = 0x11;
  payload.terrainToken = 0x22;
  payload.sampleBytes = 64;
  return payload;
}

WorldGenerationLivePublishIntent authorizedIntent(WorldGenerationPreparedSectorStore& store,
    WorldGenerationLivePublishBridge& bridge) {
  auto identity = sampleIdentity();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  EXPECT_TRUE(store.authorizeLiveInstall(id));
  auto staged = store.stageHandoff(9, id, identity);
  EXPECT_EQ(WorldGenerationPreparedHandoffOutcome::Ready, staged.outcome);
  return bridge.prepareFromStaged(
      store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
}

}

TEST(WorldGenerationLivePublishRuntimeWireTest, FlagDefaultOnAppliesWhenAuthorized) {
  // H1-RW-1-a: default Options.enabled=true → authorized tryApply may install.
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationLivePublishWsFakeHost host;
  WorldGenerationLivePublishRuntimeWire wire; // default enabled=true (RW1-a)

  auto intent = authorizedIntent(store, bridge);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::AuthorizedSandbox, intent.outcome);
  host.seedMarker(intent.path.sector, 7);

  WorldGenerationLivePublishWsOffer offer;
  offer.backupPath = "fake-backup";
  offer.backupCopyVerified = true;

  auto out = wire.tryApply(&bridge, &host, intent, offer);
  EXPECT_TRUE(out.flagEnabled);
  EXPECT_EQ(WorldGenerationLivePublishRuntimeWireDecision::Applied, out.decision);
  EXPECT_EQ(WorldGenerationLivePublishWsVerdict::InstalledLive, out.record.verdict);
  EXPECT_TRUE(out.record.installedToLive);
  auto marker = host.markerAt(intent.path.sector);
  ASSERT_TRUE(marker);
  EXPECT_NE(7u, *marker);
}

TEST(WorldGenerationLivePublishRuntimeWireTest, FlagDefaultOnUnauthorizedRefusedIntact) {
  // H1-RW-1-a 2º caso: default ON ainda respeita authorize≠install (LiveRefused).
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationLivePublishWsFakeHost host;
  WorldGenerationLivePublishRuntimeWire wire; // default enabled=true · ¬explicit opts

  auto identity = sampleIdentity();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  // no authorizeLiveInstall
  auto staged = store.stageHandoff(9, id, identity);
  auto intent = bridge.prepareFromStaged(
      store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::LiveRefused, intent.outcome);
  host.seedMarker(Vec2I{2, 3}, 11);

  WorldGenerationLivePublishWsOffer offer;
  offer.backupPath = "fake-backup";
  offer.backupCopyVerified = true;
  auto out = wire.tryApply(&bridge, &host, intent, offer);
  EXPECT_TRUE(out.flagEnabled);
  EXPECT_EQ(WorldGenerationLivePublishRuntimeWireDecision::Refused, out.decision);
  EXPECT_EQ(WorldGenerationLivePublishWsVerdict::RefusedUnauthorized, out.record.verdict);
  EXPECT_FALSE(out.record.installedToLive);
  auto marker = host.markerAt(Vec2I{2, 3});
  ASSERT_TRUE(marker);
  EXPECT_EQ(11u, *marker);
}

TEST(WorldGenerationLivePublishRuntimeWireTest, FlagExplicitOffSkipsApply) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationLivePublishWsFakeHost host;
  WorldGenerationLivePublishRuntimeWireOptions opts;
  opts.enabled = false;
  WorldGenerationLivePublishRuntimeWire wire(opts);

  auto intent = authorizedIntent(store, bridge);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::AuthorizedSandbox, intent.outcome);
  host.seedMarker(intent.path.sector, 7);

  WorldGenerationLivePublishWsOffer offer;
  offer.backupPath = "fake-backup";
  offer.backupCopyVerified = true;

  auto out = wire.tryApply(&bridge, &host, intent, offer);
  EXPECT_EQ(WorldGenerationLivePublishRuntimeWireDecision::Disabled, out.decision);
  EXPECT_FALSE(out.flagEnabled);
  EXPECT_FALSE(out.record.installedToLive);
  EXPECT_FALSE(out.record.writesWorldStorage);
  auto marker = host.markerAt(intent.path.sector);
  ASSERT_TRUE(marker);
  EXPECT_EQ(7u, *marker);
}

TEST(WorldGenerationLivePublishRuntimeWireTest, FlagOnUnauthorizedRefusedIntact) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationLivePublishWsFakeHost host;
  WorldGenerationLivePublishRuntimeWireOptions opts;
  opts.enabled = true;
  WorldGenerationLivePublishRuntimeWire wire(opts);

  auto identity = sampleIdentity();
  auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, sampleTerrain()));
  auto staged = store.stageHandoff(9, id, identity);
  auto intent = bridge.prepareFromStaged(
      store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::LiveRefused, intent.outcome);
  host.seedMarker(Vec2I{2, 3}, 3);

  WorldGenerationLivePublishWsOffer offer;
  offer.backupPath = "fake-backup";
  offer.backupCopyVerified = true;
  auto out = wire.tryApply(&bridge, &host, intent, offer);
  EXPECT_TRUE(out.flagEnabled);
  EXPECT_EQ(WorldGenerationLivePublishRuntimeWireDecision::Refused, out.decision);
  EXPECT_EQ(WorldGenerationLivePublishWsVerdict::RefusedUnauthorized, out.record.verdict);
  auto marker = host.markerAt(Vec2I{2, 3});
  ASSERT_TRUE(marker);
  EXPECT_EQ(3u, *marker);
}

TEST(WorldGenerationLivePublishRuntimeWireTest, FlagOnInstallAndRollback) {
  WorldGenerationPreparedSectorStore store;
  WorldGenerationLivePublishBridge bridge;
  WorldGenerationLivePublishWsFakeHost host;
  WorldGenerationLivePublishRuntimeWireOptions opts;
  opts.enabled = true;
  WorldGenerationLivePublishRuntimeWire wire(opts);

  auto intent = authorizedIntent(store, bridge);
  ASSERT_EQ(WorldGenerationLivePublishOutcome::AuthorizedSandbox, intent.outcome);
  host.seedMarker(intent.path.sector, 99);

  WorldGenerationLivePublishWsOffer offer;
  offer.backupPath = "fake-backup";
  offer.backupCopyVerified = true;
  auto out = wire.tryApply(&bridge, &host, intent, offer);
  EXPECT_EQ(WorldGenerationLivePublishRuntimeWireDecision::Applied, out.decision);
  EXPECT_EQ(WorldGenerationLivePublishWsVerdict::InstalledLive, out.record.verdict);
  EXPECT_TRUE(out.record.installedToLive);
  auto after = host.markerAt(intent.path.sector);
  ASSERT_TRUE(after);
  EXPECT_NE(99u, *after);

  auto rb = wire.tryRollback(&host);
  EXPECT_EQ(WorldGenerationLivePublishRuntimeWireDecision::RolledBack, rb.decision);
  auto restored = host.markerAt(intent.path.sector);
  ASSERT_TRUE(restored);
  EXPECT_EQ(99u, *restored);
}

TEST(WorldGenerationLivePublishRuntimeWireTest, DecisionNameGreppable) {
  EXPECT_STREQ("Disabled",
      WorldGenerationLivePublishRuntimeWire::decisionName(
          WorldGenerationLivePublishRuntimeWireDecision::Disabled));
  EXPECT_STREQ("Applied",
      WorldGenerationLivePublishRuntimeWire::decisionName(
          WorldGenerationLivePublishRuntimeWireDecision::Applied));
}
