#include "StarWorldRegionPersistedConfig.hpp"
#include "StarGameTypes.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

WorldGeometry geometry() {
  return WorldGeometry(256, 128);
}

WorldRegionPartition partition() {
  return WorldRegionPartition(geometry());
}

}

TEST(WorldRegionPersistedConfigTest, C4_StaticCloudSafeFlags) {
  EXPECT_FALSE(WorldRegionPersistedConfigShadow::WritesWorldStorage);
  EXPECT_FALSE(WorldRegionPersistedConfigShadow::OpensSqlite);
  EXPECT_FALSE(WorldRegionPersistedConfigShadow::RenamesPerformanceMode);
  EXPECT_FALSE(WorldRegionPersistedConfigShadow::ActivatesFromPerformanceModeString);
}

TEST(WorldRegionPersistedConfigTest, C1_C5_CaptureFromRuntime) {
  WorldRegionRuntimeCoordinator runtime(77, partition(), true, true, true);
  ASSERT_EQ(runtime.fakeStorage().installSector({0, 0}), WorldRegionFakeStorageInstallResult::Installed);
  ASSERT_EQ(runtime.adoptRegional(true), WorldRegionAdoptionResult::Adopted);

  WorldRegionPersistedConfigShadow shadow;
  EXPECT_EQ(shadow.capture(runtime, geometry()), WorldRegionPersistedConfigResult::Ok);
  auto held = shadow.held();
  ASSERT_TRUE(held);
  EXPECT_EQ(77u, held->worldEpoch);
  EXPECT_EQ(256u, held->partitionWidth);
  EXPECT_EQ(128u, held->partitionHeight);
  EXPECT_EQ(WorldRegionPartition::SectorsPerRegion, held->sectorsPerRegion);
  EXPECT_TRUE(held->regionalMode);
  EXPECT_TRUE(held->requireInstalledSectors);
  EXPECT_TRUE(held->adoptionDecided);
  EXPECT_TRUE(held->adoptionRegionalEnabled);
  EXPECT_EQ(0u, held->committedCheckpoint);
  EXPECT_FALSE(held->fakeStorageSealed);
  EXPECT_EQ(1u, held->fakeStorageInstalledCount);
}

TEST(WorldRegionPersistedConfigTest, C2_SerializeClearLoadRoundTrip) {
  WorldRegionRuntimeCoordinator runtime(88, partition(), true, false, true);
  runtime.fakeStorage().seal();
  WorldRegionPersistedConfigShadow shadow;
  ASSERT_EQ(shadow.capture(runtime, geometry()), WorldRegionPersistedConfigResult::Ok);
  auto original = *shadow.held();
  auto bytes = shadow.serialize();
  EXPECT_FALSE(bytes.empty());

  shadow.clear();
  EXPECT_TRUE(shadow.empty());
  EXPECT_EQ(shadow.loadSerialized(bytes), WorldRegionPersistedConfigResult::Ok);
  ASSERT_TRUE(shadow.held());
  EXPECT_EQ(original, *shadow.held());
}

TEST(WorldRegionPersistedConfigTest, C3_RestoreRefusesWithoutCheckpointBoundary) {
  WorldRegionRuntimeCoordinator source(91, partition(), true, true, false);
  ASSERT_EQ(source.adoptRegional(true), WorldRegionAdoptionResult::Adopted);
  WorldRegionPersistedConfigShadow shadow;
  ASSERT_EQ(shadow.capture(source, geometry()), WorldRegionPersistedConfigResult::Ok);

  // Target starts legacy-off; restore wants regionalMode=true but boundary not ready.
  WorldRegionRuntimeCoordinator target(91, partition(), true, false, false);
  EXPECT_EQ(shadow.restore(target, geometry(), false),
      WorldRegionPersistedConfigResult::CheckpointReloadRequired);
  EXPECT_FALSE(target.regionalMode());
}

TEST(WorldRegionPersistedConfigTest, C3_RestoreRefusesUnstableFrontier) {
  // Snapshot wants regionalMode=false; target is regional with a running shadow.
  WorldRegionRuntimeCoordinator source(92, partition(), true, false, false);
  WorldRegionPersistedConfigShadow shadow;
  ASSERT_EQ(shadow.capture(source, geometry()), WorldRegionPersistedConfigResult::Ok);
  EXPECT_FALSE(shadow.held()->regionalMode);

  WorldRegionRuntimeCoordinator target(92, partition(), true, true, false);
  ASSERT_EQ(target.noteInterest({0, 0}, WorldRegionMemberLevel::Entities),
      WorldRegionRuntimeInterestResult::Noted);
  ASSERT_EQ(target.promoteAuthoritative({0, 0}), WorldRegionAuthorityPromoteResult::Promoted);
  ASSERT_EQ(target.startAuthoritativeLocalShadow({0, 0}), WorldRegionLocalShadowStartResult::Started);

  EXPECT_EQ(shadow.restore(target, geometry(), true),
      WorldRegionPersistedConfigResult::RejectedUnstableFrontier);
  EXPECT_TRUE(target.regionalMode());
}

TEST(WorldRegionPersistedConfigTest, C2_C5_RestoreAppliesKnobsWhenStable) {
  WorldRegionRuntimeCoordinator source(93, partition(), true, true, true);
  ASSERT_EQ(source.fakeStorage().installSector({1, 0}), WorldRegionFakeStorageInstallResult::Installed);
  ASSERT_EQ(source.adoptRegional(true), WorldRegionAdoptionResult::Adopted);
  WorldRegionPersistedConfigShadow shadow;
  ASSERT_EQ(shadow.capture(source, geometry()), WorldRegionPersistedConfigResult::Ok);
  auto bytes = shadow.serialize();
  shadow.clear();
  ASSERT_EQ(shadow.loadSerialized(bytes), WorldRegionPersistedConfigResult::Ok);

  WorldRegionRuntimeCoordinator target(93, partition(), true, false, false);
  EXPECT_EQ(shadow.restore(target, geometry(), true), WorldRegionPersistedConfigResult::Ok);
  EXPECT_TRUE(target.regionalMode());
  EXPECT_TRUE(target.requireInstalledSectors());
  EXPECT_TRUE(target.adoptionRecord().decided);
  EXPECT_TRUE(target.adoptionRecord().regionalEnabled);
}

TEST(WorldRegionPersistedConfigTest, C6_NoOpsM75IncludeSurface) {
  // Compile-time / link surface: this TU includes only PersistedConfig + Runtime.
  // OpsM75 must not be required for m25 residual tip.
  WorldRegionPersistedConfigShadow shadow;
  EXPECT_TRUE(shadow.empty());
  EXPECT_EQ(shadow.loadSerialized({}), WorldRegionPersistedConfigResult::Empty);
}
