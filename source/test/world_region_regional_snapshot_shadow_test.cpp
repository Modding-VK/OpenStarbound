#include "StarWorldRegionRegionalSnapshotShadow.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldRegionPartition partition() {
  return WorldRegionPartition(WorldGeometry(256, 128));
}

}

TEST(WorldRegionRegionalSnapshotShadowTest, BR03A_CloudSafeFlags) {
  WorldRegionFakeStorage storage;
  WorldRegionRegionalSnapshotShadow shadow(partition(), storage);
  EXPECT_FALSE(WorldRegionRegionalSnapshotShadow::WritesWorldStorage);
  EXPECT_FALSE(WorldRegionRegionalSnapshotShadow::OpensSqlite);
  EXPECT_FALSE(WorldRegionRegionalSnapshotShadow::TouchesWorldServer);
  EXPECT_FALSE(WorldRegionRegionalSnapshotShadow::LoadsWorldStorageTiles);
}

TEST(WorldRegionRegionalSnapshotShadowTest, BR03B_CaptureRegionFromFakeStorageAndLoadShadow) {
  WorldRegionFakeStorage storage;
  WorldRegionStorageLoadShadow loadShadow(storage);
  WorldRegionRegionalSnapshotShadow shadow(partition(), storage, &loadShadow);

  ASSERT_EQ(loadShadow.installSector({0, 0}), WorldRegionFakeStorageInstallResult::Installed);
  ASSERT_EQ(loadShadow.installSector({1, 0}), WorldRegionFakeStorageInstallResult::Installed);
  ASSERT_EQ(loadShadow.promoteTo({0, 0}, WorldRegionSectorLoadLevel::Tiles),
      WorldRegionStorageLoadResult::Applied);
  ASSERT_EQ(loadShadow.promoteTo({1, 0}, WorldRegionSectorLoadLevel::Entities),
      WorldRegionStorageLoadResult::Applied);

  auto snap = shadow.captureRegion({0, 0}, /*step*/ 9);
  ASSERT_TRUE(snap.isValid());
  EXPECT_EQ(snap->region, Vec2U(0, 0));
  EXPECT_EQ(snap->captureStep, 9u);
  ASSERT_EQ(4u, snap->sectors.size());

  Maybe<WorldRegionSectorState> s00;
  Maybe<WorldRegionSectorState> s10;
  for (auto const& s : snap->sectors) {
    if (s.sector == Vec2U(0, 0))
      s00 = s;
    if (s.sector == Vec2U(1, 0))
      s10 = s;
  }
  ASSERT_TRUE(s00.isValid());
  ASSERT_TRUE(s10.isValid());
  EXPECT_TRUE(s00->loaded);
  EXPECT_EQ(s00->loadLevel, static_cast<uint8_t>(WorldRegionSectorLoadLevel::Tiles));
  EXPECT_TRUE(s10->loaded);
  EXPECT_EQ(s10->loadLevel, static_cast<uint8_t>(WorldRegionSectorLoadLevel::Entities));
  EXPECT_GT(s00->incarnation, 0u);
}

TEST(WorldRegionRegionalSnapshotShadowTest, BR03C_CaptureRegionalSnapshotsFrame) {
  WorldRegionFakeStorage storage;
  WorldRegionRegionalSnapshotShadow shadow(partition(), storage);

  ASSERT_EQ(storage.installSector({0, 0}), WorldRegionFakeStorageInstallResult::Installed);
  ASSERT_EQ(storage.installSector({2, 0}), WorldRegionFakeStorageInstallResult::Installed);
  // Glue: installedSectors() discovers regions — noteInstalled not required.
  EXPECT_EQ(2u, storage.installedSectors().size());

  auto frame = shadow.captureRegionalSnapshots(/*step*/ 3);
  ASSERT_TRUE(frame.isValid());
  ASSERT_EQ(2u, frame->size());
  EXPECT_EQ(1u, shadow.metrics().captureFrames);

  bool saw00 = false;
  bool saw10 = false;
  for (auto const& snap : *frame) {
    if (snap.region == Vec2U(0, 0))
      saw00 = true;
    if (snap.region == Vec2U(1, 0))
      saw10 = true;
    EXPECT_EQ(snap.captureStep, 3u);
    EXPECT_EQ(4u, snap.sectors.size());
  }
  EXPECT_TRUE(saw00);
  EXPECT_TRUE(saw10);
}

TEST(WorldRegionRegionalSnapshotShadowTest, BR03D_VersionedStoreConsumeByOwner) {
  WorldRegionFakeStorage storage;
  WorldRegionRegionalSnapshotShadow shadow(partition(), storage);
  ASSERT_EQ(storage.installSector({0, 0}), WorldRegionFakeStorageInstallResult::Installed);

  auto snap = shadow.captureRegion({0, 0}, 5);
  ASSERT_TRUE(snap.isValid());
  auto version = shadow.storeVersioned(/*worldEpoch*/ 42, *snap);
  ASSERT_TRUE(version.isValid());

  WorldRegionOwnerIdentity owner;
  owner.worldEpoch = 42;
  owner.regionGeneration = 1;
  owner.region = {0, 0};

  auto consumed = shadow.consumeReadOnly(owner, *version);
  ASSERT_TRUE(consumed.isValid());
  EXPECT_EQ(consumed->region, Vec2U(0, 0));
  EXPECT_EQ(consumed->captureStep, 5u);
  EXPECT_EQ(1u, shadow.metrics().consumed);

  owner.region = {1, 0};
  EXPECT_FALSE(shadow.consumeReadOnly(owner, *version).isValid());
  EXPECT_EQ(1u, shadow.metrics().consumeRejected);

  owner.region = {0, 0};
  owner.worldEpoch = 99;
  EXPECT_FALSE(shadow.consumeReadOnly(owner, *version).isValid());
}

TEST(WorldRegionRegionalSnapshotShadowTest, BR03E_EmptyFrameAndLatestForRegion) {
  WorldRegionFakeStorage storage;
  WorldRegionRegionalSnapshotShadow shadow(partition(), storage);
  auto empty = shadow.captureRegionalSnapshots(1);
  ASSERT_TRUE(empty.isValid());
  EXPECT_TRUE(empty->empty());

  ASSERT_EQ(storage.installSector({0, 1}), WorldRegionFakeStorageInstallResult::Installed);
  auto snap = shadow.captureRegion({0, 0}, 8);
  ASSERT_TRUE(snap.isValid());
  auto v1 = shadow.storeVersioned(7, *snap);
  auto snap2 = shadow.captureRegion({0, 0}, 9);
  ASSERT_TRUE(snap2.isValid());
  auto v2 = shadow.storeVersioned(7, *snap2);
  ASSERT_TRUE(v1.isValid());
  ASSERT_TRUE(v2.isValid());
  EXPECT_GT(*v2, *v1);

  auto latest = shadow.latestForRegion({0, 0});
  ASSERT_TRUE(latest.isValid());
  EXPECT_EQ(latest->version, *v2);
  EXPECT_EQ(latest->snapshot.captureStep, 9u);
}

TEST(WorldRegionRegionalSnapshotShadowTest, BR03F_CoordinatorAcceptsShadowSnapshot) {
  WorldRegionFakeStorage storage;
  WorldRegionRegionalSnapshotShadow shadow(partition(), storage);
  ASSERT_EQ(storage.installSector({0, 0}), WorldRegionFakeStorageInstallResult::Installed);
  auto snap = shadow.captureRegion({0, 0}, 1);
  ASSERT_TRUE(snap.isValid());

  WorldRegionCoordinator coordinator(7, partition(), 2);
  auto turns = coordinator.schedule(1, {*snap});
  ASSERT_EQ(1u, turns.size());
  EXPECT_EQ(turns[0]->snapshot.region, Vec2U(0, 0));
  EXPECT_EQ(coordinator.finish(turns[0], *snap), WorldRegionTurnOutcome::Accepted);
}

TEST(WorldRegionRegionalSnapshotShadowTest, BR03G_InstalledSectorsDiscoverWithoutNoteIndex) {
  WorldRegionFakeStorage storage;
  WorldRegionRegionalSnapshotShadow shadow(partition(), storage);
  ASSERT_EQ(storage.installSector({4, 0}), WorldRegionFakeStorageInstallResult::Installed);
  ASSERT_EQ(storage.installSector({5, 0}), WorldRegionFakeStorageInstallResult::Installed);
  // Uninstall one — frame must drop that region occupancy path cleanly.
  ASSERT_EQ(storage.uninstallSector({5, 0}), WorldRegionFakeStorageInstallResult::Uninstalled);
  EXPECT_EQ(1u, storage.installedSectors().size());
  EXPECT_EQ(Vec2U(4, 0), storage.installedSectors()[0]);

  auto frame = shadow.captureRegionalSnapshots(11);
  ASSERT_TRUE(frame.isValid());
  ASSERT_EQ(1u, frame->size());
  EXPECT_EQ(Vec2U(2, 0), (*frame)[0].region); // sector (4,0) → region (2,0) with 2x2
  shadow.noteInstalled({4, 0}); // no-op compat
  EXPECT_EQ(1u, shadow.noteInstalledFromStorage({{4, 0}, {5, 0}, {9, 9}}));
}
