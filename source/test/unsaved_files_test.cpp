#include "StarFile.hpp"
#include "StarFileSizeLimit.hpp"
#include "StarUnsavedFiles.hpp"

#include "gtest/gtest.h"

using namespace Star;

// PlayerStorage saves the player files with this. A real player needs the game
// assets, so these tests use plain content.
#ifdef STAR_SYSTEM_FAMILY_UNIX
class UnsavedFilesTest : public testing::Test {
protected:
  void SetUp() override {
    unsaved.add(first, content('a', 5000));
    unsaved.save();
    ASSERT_EQ(File::readFile(first), content('a', 5000));

    // The first player changed, but the disk is full.
    unsaved.add(first, content('b', 5000));
    Star::Test::FileSizeLimit limit(1000);
    ASSERT_TRUE(limit.active());
    EXPECT_NO_THROW(unsaved.save());
    ASSERT_TRUE(unsaved.contains(first));
    ASSERT_EQ(File::readFile(first), content('a', 5000));
  }
  void TearDown() override {
    File::removeDirectoryRecursive(directory);
  }

  static ByteArray content(char value, size_t size) {
    return ByteArray(size, value);
  }

  String directory = File::temporaryDirectory();
  String first = File::relativeTo(directory, "first.player");
  String second = File::relativeTo(directory, "second.player");
  UnsavedFiles unsaved;
};

TEST_F(UnsavedFilesTest, SavingAnotherFileAlsoSavesTheEarlierFailure) {
  unsaved.add(second, content('c', 10));
  unsaved.save();
  EXPECT_EQ(File::readFile(first), content('b', 5000));
  EXPECT_EQ(File::readFile(second), content('c', 10));
  EXPECT_FALSE(unsaved.contains(first));
}

TEST_F(UnsavedFilesTest, OneFailureDoesNotStopTheOtherFiles) {
  unsaved.add(second, content('c', 10));
  {
    Star::Test::FileSizeLimit limit(1000);
    ASSERT_TRUE(limit.active());
    unsaved.save();
  }
  EXPECT_EQ(File::readFile(second), content('c', 10));
  EXPECT_FALSE(unsaved.contains(second));
  EXPECT_TRUE(unsaved.contains(first));
}

TEST_F(UnsavedFilesTest, OnlyTheLastContentIsSaved) {
  unsaved.add(first, content('d', 20));
  unsaved.save();
  EXPECT_EQ(File::readFile(first), content('d', 20));
}

TEST_F(UnsavedFilesTest, DeletedFileDoesNotComeBack) {
  File::remove(first);
  unsaved.forget(first);
  unsaved.add(second, content('c', 10));
  unsaved.save();
  EXPECT_FALSE(File::exists(first));
  EXPECT_TRUE(File::exists(second));
}
#endif
