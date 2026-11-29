#include "StarWorldRegionStorageLoadShadow.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

TEST(WorldRegionStorageLoadShadowTest, BR01A_PromoteWithoutInstallRejected) {
  WorldRegionFakeStorage storage;
  WorldRegionStorageLoadShadow shadow(storage);
  EXPECT_FALSE(WorldRegionStorageLoadShadow::WritesWorldStorage);
  EXPECT_FALSE(WorldRegionStorageLoadShadow::OpensSqlite);
  EXPECT_FALSE(WorldRegionStorageLoadShadow::LoadsWorldStorageTiles);
  EXPECT_FALSE(WorldRegionStorageLoadShadow::InstallsTiles);

  EXPECT_EQ(shadow.loadLevel({0, 0}), WorldRegionSectorLoadLevel::None);
  EXPECT_EQ(shadow.promoteTo({0, 0}, WorldRegionSectorLoadLevel::Tiles),
      WorldRegionStorageLoadResult::SectorNotInstalled);
  EXPECT_EQ(1u, shadow.metrics().rejectedNotInstalled);
  EXPECT_EQ(0u, shadow.metrics().promotes);
}

TEST(WorldRegionStorageLoadShadowTest, BR01B_InstallThenPromoteDemoteLadder) {
  WorldRegionFakeStorage storage;
  WorldRegionStorageLoadShadow shadow(storage);

  ASSERT_EQ(shadow.installSector({1, 2}), WorldRegionFakeStorageInstallResult::Installed);
  EXPECT_EQ(shadow.loadLevel({1, 2}), WorldRegionSectorLoadLevel::None);

  EXPECT_EQ(shadow.promoteTo({1, 2}, WorldRegionSectorLoadLevel::Tiles),
      WorldRegionStorageLoadResult::Applied);
  EXPECT_EQ(shadow.loadLevel({1, 2}), WorldRegionSectorLoadLevel::Tiles);
  EXPECT_EQ(shadow.promoteTo({1, 2}, WorldRegionSectorLoadLevel::Tiles),
      WorldRegionStorageLoadResult::AlreadyAtLevel);

  EXPECT_EQ(shadow.promoteTo({1, 2}, WorldRegionSectorLoadLevel::Entities),
      WorldRegionStorageLoadResult::Applied);
  EXPECT_EQ(shadow.loadLevel({1, 2}), WorldRegionSectorLoadLevel::Entities);
  EXPECT_EQ(shadow.promoteTo({1, 2}, WorldRegionSectorLoadLevel::Loaded),
      WorldRegionStorageLoadResult::AlreadyAtLevel);

  EXPECT_EQ(shadow.demoteTo({1, 2}, WorldRegionSectorLoadLevel::Tiles),
      WorldRegionStorageLoadResult::Applied);
  EXPECT_EQ(shadow.loadLevel({1, 2}), WorldRegionSectorLoadLevel::Tiles);
  EXPECT_EQ(shadow.demoteTo({1, 2}, WorldRegionSectorLoadLevel::None),
      WorldRegionStorageLoadResult::Applied);
  EXPECT_EQ(shadow.loadLevel({1, 2}), WorldRegionSectorLoadLevel::None);
  EXPECT_EQ(0u, shadow.trackedCount());

  EXPECT_EQ(2u, shadow.metrics().promotes);
  EXPECT_EQ(2u, shadow.metrics().demotes);
}

TEST(WorldRegionStorageLoadShadowTest, BR01C_InvalidDirectionAndSeal) {
  WorldRegionFakeStorage storage;
  WorldRegionStorageLoadShadow shadow(storage);
  ASSERT_EQ(shadow.installSector({0, 0}), WorldRegionFakeStorageInstallResult::Installed);
  ASSERT_EQ(shadow.promoteTo({0, 0}, WorldRegionSectorLoadLevel::Entities),
      WorldRegionStorageLoadResult::Applied);

  EXPECT_EQ(shadow.promoteTo({0, 0}, WorldRegionSectorLoadLevel::None),
      WorldRegionStorageLoadResult::InvalidTarget);
  EXPECT_EQ(shadow.demoteTo({0, 0}, WorldRegionSectorLoadLevel::Loaded),
      WorldRegionStorageLoadResult::InvalidTarget);

  shadow.seal();
  EXPECT_TRUE(shadow.sealed());
  EXPECT_EQ(shadow.promoteTo({0, 0}, WorldRegionSectorLoadLevel::Loaded),
      WorldRegionStorageLoadResult::Sealed);
  EXPECT_EQ(shadow.demoteTo({0, 0}, WorldRegionSectorLoadLevel::Tiles),
      WorldRegionStorageLoadResult::Sealed);
  EXPECT_EQ(shadow.installSector({3, 3}), WorldRegionFakeStorageInstallResult::Sealed);
}

TEST(WorldRegionStorageLoadShadowTest, BR01D_UninstallClearsLoadToken) {
  WorldRegionFakeStorage storage;
  WorldRegionStorageLoadShadow shadow(storage);
  ASSERT_EQ(shadow.installSector({4, 5}), WorldRegionFakeStorageInstallResult::Installed);
  ASSERT_EQ(shadow.promoteTo({4, 5}, WorldRegionSectorLoadLevel::Tiles),
      WorldRegionStorageLoadResult::Applied);
  EXPECT_EQ(1u, shadow.trackedCount());

  ASSERT_EQ(shadow.uninstallSector({4, 5}), WorldRegionFakeStorageInstallResult::Uninstalled);
  EXPECT_FALSE(storage.isInstalled({4, 5}));
  EXPECT_EQ(shadow.loadLevel({4, 5}), WorldRegionSectorLoadLevel::None);
  EXPECT_EQ(0u, shadow.trackedCount());
  EXPECT_EQ(shadow.promoteTo({4, 5}, WorldRegionSectorLoadLevel::Tiles),
      WorldRegionStorageLoadResult::SectorNotInstalled);
}

TEST(WorldRegionStorageLoadShadowTest, BR01E_NumericParityWithSectorLoadLevel) {
  // Keep bridge tokens aligned with StarWorldStorage.hpp SectorLoadLevel.
  EXPECT_EQ(static_cast<uint8_t>(WorldRegionSectorLoadLevel::None), 0u);
  EXPECT_EQ(static_cast<uint8_t>(WorldRegionSectorLoadLevel::Tiles), 1u);
  EXPECT_EQ(static_cast<uint8_t>(WorldRegionSectorLoadLevel::Entities), 2u);
  EXPECT_EQ(static_cast<uint8_t>(WorldRegionSectorLoadLevel::Loaded), 2u);
  EXPECT_EQ(static_cast<uint8_t>(WorldRegionSectorLoadLevel::Entities),
      static_cast<uint8_t>(WorldRegionSectorLoadLevel::Loaded));
}

}
