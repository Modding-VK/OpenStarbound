#include "StarWorldRegionInterestStreamingHarness.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldRegionPartition partition() {
  return WorldRegionPartition(WorldGeometry(256, 128));
}

List<WorldRegionInterestRequest> requestsFor(Vec2U origin, Vec2U size, WorldRegionMemberLevel level) {
  List<WorldRegionInterestRequest> out;
  for (unsigned y = 0; y < size[1]; ++y) {
    for (unsigned x = 0; x < size[0]; ++x)
      out.append(WorldRegionInterestRequest{{origin[0] + x, origin[1] + y}, level});
  }
  return out;
}

}

TEST(WorldRegionInterestStreamingHarnessTest, BR02A_CloudSafeFlagsAndEmptyBatch) {
  WorldRegionRuntimeCoordinator runtime(31, partition(), true, true, false);
  WorldRegionInterestStreamingHarness harness(runtime);
  EXPECT_FALSE(WorldRegionInterestStreamingHarness::WritesWorldStorage);
  EXPECT_FALSE(WorldRegionInterestStreamingHarness::OpensSqlite);
  EXPECT_FALSE(WorldRegionInterestStreamingHarness::TouchesWorldServer);
  EXPECT_FALSE(WorldRegionInterestStreamingHarness::RunsLiveStreaming);

  List<WorldRegionInterestRequest> empty;
  auto m = harness.applyBatch(empty);
  EXPECT_EQ(1u, m.batchApplies);
  EXPECT_EQ(0u, m.noted);
  EXPECT_EQ(0u, runtime.ownerCount());
}

TEST(WorldRegionInterestStreamingHarnessTest, BR02B_QueuedThenTilesBatchCreatesOwners) {
  WorldRegionRuntimeCoordinator runtime(31, partition(), true, true, false);
  WorldRegionInterestStreamingHarness harness(runtime);

  auto queued = requestsFor({0, 0}, {2, 2}, WorldRegionMemberLevel::Queued);
  auto m1 = harness.applyBatch(queued);
  EXPECT_EQ(4u, m1.ignoredQueued);
  EXPECT_EQ(0u, runtime.ownerCount());

  auto tiles = requestsFor({0, 0}, {2, 2}, WorldRegionMemberLevel::Tiles);
  auto m2 = harness.applyBatch(tiles);
  EXPECT_EQ(4u, m2.noted - m1.noted);
  EXPECT_EQ(1u, runtime.ownerCount());
}

TEST(WorldRegionInterestStreamingHarnessTest, BR02C_DemandBatchReadyToNoteInterest) {
  WorldRegionRuntimeCoordinator runtime(31, partition(), true, true, true);
  WorldRegionInterestStreamingHarness harness(runtime);

  WorldGenerationRegionDemandBatch batch({0, 0}, {2, 2}, /*templateRevision*/ 7, /*worldId*/ 31);
  ASSERT_EQ(4u, batch.planRegion());
  ASSERT_EQ(4u, batch.admitAllPlanned());
  ASSERT_EQ(4u, batch.markAllAdmittedReady());
  EXPECT_TRUE(batch.allReady());

  auto m = harness.applyDemandBatch(batch, WorldRegionMemberLevel::Entities,
      WorldRegionInterestStreamingApplyMode::ReadyOnly, /*installMissing*/ true);
  EXPECT_EQ(4u, m.installs);
  EXPECT_EQ(4u, m.noted);
  EXPECT_EQ(0u, m.sectorNotInstalled);
  EXPECT_EQ(1u, runtime.ownerCount());
  EXPECT_TRUE(runtime.fakeStorage().isInstalled({0, 0}));
  EXPECT_TRUE(runtime.fakeStorage().isInstalled({1, 1}));
}

TEST(WorldRegionInterestStreamingHarnessTest, BR02D_ReleaseBatchDrainsOwners) {
  WorldRegionRuntimeCoordinator runtime(31, partition(), true, true, true);
  WorldRegionInterestStreamingHarness harness(runtime);

  auto tiles = requestsFor({0, 0}, {2, 2}, WorldRegionMemberLevel::Tiles);
  ASSERT_EQ(4u, harness.applyBatch(tiles).noted);
  EXPECT_EQ(1u, runtime.ownerCount());

  List<Vec2U> sectors;
  for (auto const& req : tiles)
    sectors.append(req.sector);
  auto m = harness.releaseBatch(sectors);
  EXPECT_EQ(1u, m.batchReleases);
  // Last release of the region's members starts drain / retires owner.
  EXPECT_GE(m.drainStarted + m.ownerRetired + m.memberRemoved, 1u);
  EXPECT_EQ(runtime.completeDrain({0, 0}), WorldRegionOwnerReleaseResult::OwnerRetired);
  EXPECT_EQ(0u, runtime.ownerCount());
}

TEST(WorldRegionInterestStreamingHarnessTest, BR02E_WithoutInstallGateRejects) {
  WorldRegionRuntimeCoordinator runtime(31, partition(), true, true, true);
  WorldRegionInterestStreamingHarness harness(runtime);

  WorldGenerationRegionDemandBatch batch({0, 0}, {1, 1}, 1, 31);
  ASSERT_EQ(1u, batch.planRegion());
  ASSERT_TRUE(batch.admit({0, 0}));
  ASSERT_TRUE(batch.markReady({0, 0}));

  auto m = harness.applyDemandBatch(batch, WorldRegionMemberLevel::Tiles,
      WorldRegionInterestStreamingApplyMode::ReadyOnly, /*installMissing*/ false);
  EXPECT_EQ(0u, m.installs);
  EXPECT_EQ(1u, m.sectorNotInstalled);
  EXPECT_EQ(0u, runtime.ownerCount());
}

TEST(WorldRegionInterestStreamingHarnessTest, BR02F_AdmittedOrReadyModeSkipsPlanned) {
  WorldRegionRuntimeCoordinator runtime(31, partition(), true, true, false);
  WorldRegionInterestStreamingHarness harness(runtime);

  WorldGenerationRegionDemandBatch batch({0, 0}, {2, 1}, 3, 31);
  ASSERT_EQ(2u, batch.planRegion());
  ASSERT_TRUE(batch.admit({0, 0}));
  // {1,0} stays Planned — must not note.

  auto m = harness.applyDemandBatch(batch, WorldRegionMemberLevel::Tiles,
      WorldRegionInterestStreamingApplyMode::AdmittedOrReady, /*installMissing*/ false);
  EXPECT_EQ(1u, m.noted);
  EXPECT_EQ(0u, m.ignoredQueued);
  EXPECT_EQ(1u, runtime.ownerCount());
}

TEST(WorldRegionInterestStreamingHarnessTest, BR02G_NoteInterestAutoPromotesLoadShadow) {
  WorldRegionRuntimeCoordinator runtime(31, partition(), true, true, true);
  WorldRegionStorageLoadShadow loadShadow(runtime.fakeStorage());
  WorldRegionInterestStreamingHarness harness(runtime, &loadShadow);

  auto tiles = requestsFor({0, 0}, {1, 1}, WorldRegionMemberLevel::Tiles);
  auto m = harness.applyBatch(tiles, /*installMissing*/ true);
  EXPECT_EQ(1u, m.noted);
  EXPECT_EQ(1u, m.installs);
  EXPECT_EQ(1u, m.loadPromotes);
  EXPECT_EQ(WorldRegionSectorLoadLevel::Tiles, loadShadow.loadLevel({0, 0}));

  auto entities = requestsFor({0, 0}, {1, 1}, WorldRegionMemberLevel::Entities);
  auto m2 = harness.applyBatch(entities, /*installMissing*/ false);
  EXPECT_EQ(1u, m2.noted - m.noted);
  EXPECT_EQ(WorldRegionSectorLoadLevel::Entities, loadShadow.loadLevel({0, 0}));
  EXPECT_GE(m2.loadPromotes, 2u);

  auto queued = requestsFor({0, 0}, {1, 1}, WorldRegionMemberLevel::Queued);
  auto beforeSkip = harness.metrics().loadPromoteSkipped;
  harness.applyBatch(queued, false);
  // Queued notes are IgnoredQueued — no promote path from Noted.
  EXPECT_EQ(beforeSkip, harness.metrics().loadPromoteSkipped);
}

TEST(WorldRegionInterestStreamingHarnessTest, BR02H_ReleaseDemotesLoadShadow) {
  WorldRegionRuntimeCoordinator runtime(31, partition(), true, true, true);
  WorldRegionStorageLoadShadow loadShadow(runtime.fakeStorage());
  WorldRegionInterestStreamingHarness harness(runtime, &loadShadow);

  auto tiles = requestsFor({0, 0}, {2, 2}, WorldRegionMemberLevel::Tiles);
  ASSERT_EQ(4u, harness.applyBatch(tiles).noted);
  EXPECT_EQ(WorldRegionSectorLoadLevel::Tiles, loadShadow.loadLevel({0, 0}));

  List<Vec2U> sectors;
  for (auto const& req : tiles)
    sectors.append(req.sector);
  auto m = harness.releaseBatch(sectors);
  EXPECT_GE(m.loadDemotes, 1u);
  EXPECT_EQ(WorldRegionSectorLoadLevel::None, loadShadow.loadLevel({0, 0}));
  EXPECT_EQ(runtime.completeDrain({0, 0}), WorldRegionOwnerReleaseResult::OwnerRetired);
}
