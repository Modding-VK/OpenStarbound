#include "StarFile.hpp"
#include "StarFileSizeLimit.hpp"
#include "StarThread.hpp"
#include "StarTime.hpp"

#include "gtest/gtest.h"

#ifdef STAR_SYSTEM_FAMILY_WINDOWS
#include "StarString_windows.hpp"
#include <windows.h>
#endif

using namespace Star;

// Saves replace a file with overwriteFileWithRename, and backups rotate with
// backupFileInSequence. Whatever fails, the previous file has to stay whole.

namespace {

class FileReplaceTest : public testing::Test {
protected:
  ~FileReplaceTest() {
    File::removeDirectoryRecursive(directory);
  }

  String path(String const& name) const {
    return File::relativeTo(directory, name);
  }

  StringList names() const {
    StringList names;
    for (auto const& entry : File::dirList(directory))
      names.append(entry.first);
    names.sort();
    return names;
  }

  String directory = File::temporaryDirectory();
  String previous = String('a', 5000);
  String next = String('b', 9000);
};

}

TEST_F(FileReplaceTest, ReplacesTheFileAndLeavesNothingElse) {
  File::overwriteFileWithRename(previous, path("save"));
  EXPECT_EQ(File::readFileString(path("save")), previous);
  File::overwriteFileWithRename(next, path("save"));
  EXPECT_EQ(File::readFileString(path("save")), next);
  EXPECT_EQ(names(), StringList{"save"});
}

TEST_F(FileReplaceTest, BackupsRotate) {
  for (auto content : {"1", "2", "3", "4"}) {
    File::writeFile(String(content), path("save"));
    File::backupFileInSequence(path("save"), path("save"), 2, ".bak");
  }
  EXPECT_EQ(File::readFileString(path("save")), "4");
  EXPECT_EQ(File::readFileString(path("save.bak1")), "4");
  EXPECT_EQ(File::readFileString(path("save.bak2")), "3");
  EXPECT_EQ(names(), (StringList{"save", "save.bak1", "save.bak2"}));
}

TEST_F(FileReplaceTest, BackupsOnlyMoveIntoTheFirstGap) {
  File::writeFile(String("new"), path("save"));
  File::writeFile(String("b"), path("save.bak2"));
  File::writeFile(String("c"), path("save.bak3"));
  File::backupFileInSequence(path("save"), path("save"), 3, ".bak");
  EXPECT_EQ(File::readFileString(path("save.bak1")), "new");
  EXPECT_EQ(File::readFileString(path("save.bak2")), "b");
  EXPECT_EQ(File::readFileString(path("save.bak3")), "c");
  EXPECT_EQ(names(), (StringList{"save", "save.bak1", "save.bak2", "save.bak3"}));
}

#ifdef STAR_SYSTEM_FAMILY_UNIX
TEST_F(FileReplaceTest, FailedWriteLeavesNoUnfinishedFile) {
  File::writeFile(previous, path("save"));
  {
    Star::Test::FileSizeLimit limit(6000);
    ASSERT_TRUE(limit.active());
    EXPECT_THROW(File::overwriteFileWithRename(next, path("save")), IOException);
  }
  EXPECT_EQ(File::readFileString(path("save")), previous);
  EXPECT_EQ(names(), StringList{"save"});
}

TEST_F(FileReplaceTest, FullDiskKeepsTheFileAndItsBackups) {
  File::writeFile(next, path("save"));
  File::writeFile(previous, path("save.bak1"));
  File::writeFile(previous, path("save.bak2"));
  {
    Star::Test::FileSizeLimit limit(6000);
    ASSERT_TRUE(limit.active());
    EXPECT_THROW(File::overwriteFileWithRename(next, path("save")), IOException);
    EXPECT_THROW(File::backupFileInSequence(path("save"), path("save"), 2, ".bak"), IOException);
  }
  EXPECT_EQ(File::readFileString(path("save")), next);
  EXPECT_EQ(File::readFileString(path("save.bak1")), previous);
  EXPECT_EQ(File::readFileString(path("save.bak2")), previous);
}
#endif

#ifdef STAR_SYSTEM_FAMILY_WINDOWS
namespace {

// Another program that has the file open, like an antivirus or a cloud client.
class OtherProgram {
public:
  OtherProgram(String const& path, DWORD sharing)
    : m_file(CreateFileW(stringToUtf16(path).get(), GENERIC_READ, sharing, nullptr, OPEN_EXISTING, 0, nullptr)) {}
  ~OtherProgram() {
    close();
  }
  OtherProgram(OtherProgram const&) = delete;
  OtherProgram& operator=(OtherProgram const&) = delete;

  bool active() const {
    return m_file != INVALID_HANDLE_VALUE;
  }

  void close() {
    if (active())
      CloseHandle(m_file);
    m_file = INVALID_HANDLE_VALUE;
  }

private:
  HANDLE m_file = INVALID_HANDLE_VALUE;};

DWORD const ShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

}

// A buffer that the system cannot read makes every write fail, like a full disk.
TEST_F(FileReplaceTest, FailedWriteKeepsThePreviousFile) {
  File::writeFile(previous, path("save"));
  auto unreadable = (char const*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_NOACCESS);
  ASSERT_TRUE(unreadable);
  EXPECT_THROW(File::overwriteFileWithRename(unreadable, 4096, path("save")), IOException);
  VirtualFree((void*)unreadable, 0, MEM_RELEASE);
  EXPECT_EQ(File::readFileString(path("save")), previous);
  EXPECT_EQ(names(), StringList{"save"});
}

TEST_F(FileReplaceTest, FileHeldByAnotherProgramIsLeftAlone) {
  for (DWORD sharing : {(DWORD)0, (DWORD)FILE_SHARE_READ, (DWORD)(FILE_SHARE_READ | FILE_SHARE_WRITE)}) {
    SCOPED_TRACE(sharing);
    File::writeFile(previous, path("save"));
    OtherProgram other(path("save"), sharing);
    ASSERT_TRUE(other.active());
    auto start = Time::monotonicMilliseconds();
    EXPECT_THROW(File::overwriteFileWithRename(next, path("save")), IOException);
    EXPECT_LT(Time::monotonicMilliseconds() - start, 2000);
    other.close();
    EXPECT_EQ(File::readFileString(path("save")), previous);
    EXPECT_EQ(names(), StringList{"save"});
  }
}

TEST_F(FileReplaceTest, FileHeldForAMomentIsReplaced) {
  File::writeFile(previous, path("save"));
  OtherProgram other(path("save"), FILE_SHARE_READ);
  ASSERT_TRUE(other.active());
  auto release = Thread::invoke("release", [&]() {
      Thread::sleep(60);
      other.close();
    });
  EXPECT_NO_THROW(File::overwriteFileWithRename(next, path("save")));
  release.finish();
  EXPECT_EQ(File::readFileString(path("save")), next);
  EXPECT_EQ(names(), StringList{"save"});
}

TEST_F(FileReplaceTest, FileOpenWithFullSharingIsReplaced) {
  File::writeFile(previous, path("save"));
  OtherProgram other(path("save"), ShareAll);
  ASSERT_TRUE(other.active());
  EXPECT_NO_THROW(File::overwriteFileWithRename(next, path("save")));
  EXPECT_EQ(File::readFileString(path("save")), next);
  other.close();
  EXPECT_EQ(names(), StringList{"save"});
}

TEST_F(FileReplaceTest, ReadOnlyFileIsReplaced) {
  File::writeFile(previous, path("save"));
  ASSERT_TRUE(SetFileAttributesW(stringToUtf16(path("save")).get(), FILE_ATTRIBUTE_READONLY));
  EXPECT_NO_THROW(File::overwriteFileWithRename(next, path("save")));
  EXPECT_EQ(File::readFileString(path("save")), next);
  EXPECT_EQ(names(), StringList{"save"});
}

TEST_F(FileReplaceTest, BackupHeldByAnotherProgramIsLeftAlone) {
  File::writeFile(next, path("save"));
  File::writeFile(previous, path("save.bak1"));
  OtherProgram other(path("save.bak1"), FILE_SHARE_READ | FILE_SHARE_WRITE);
  ASSERT_TRUE(other.active());
  EXPECT_THROW(File::backupFileInSequence(path("save"), path("save"), 1, ".bak"), IOException);
  other.close();
  EXPECT_EQ(File::readFileString(path("save.bak1")), previous);
  EXPECT_EQ(names(), (StringList{"save", "save.bak1"}));
}

// Saves go on failing for as long as the other program holds one of the files.
TEST_F(FileReplaceTest, FailedRotationKeepsEveryBackup) {
  for (String held : {"save.bak1", "save.bak2", "save.bak3", "save.bak1.new"}) {
    SCOPED_TRACE(held.utf8());
    File::writeFile(String("new"), path("save"));
    for (auto i : {"1", "2", "3"})
      File::writeFile(String(i), path(strf("save.bak{}", i)));
    if (!File::exists(path(held)))
      File::writeFile(String("unfinished"), path(held));

    // This mode allows writing, so even a held copy can be prepared.
    OtherProgram other(path(held), FILE_SHARE_READ | FILE_SHARE_WRITE);
    ASSERT_TRUE(other.active());
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
      EXPECT_THROW(File::backupFileInSequence(path("save"), path("save"), 3, ".bak"), IOException);
      for (auto i : {"1", "2", "3"})
        ASSERT_EQ(File::readFileString(path(strf("save.bak{}", i))), i);
    }
    other.close();

    File::backupFileInSequence(path("save"), path("save"), 3, ".bak");
    EXPECT_EQ(File::readFileString(path("save.bak1")), "new");
    EXPECT_EQ(File::readFileString(path("save.bak2")), "1");
    EXPECT_EQ(File::readFileString(path("save.bak3")), "2");
    EXPECT_EQ(names(), (StringList{"save", "save.bak1", "save.bak2", "save.bak3"}));
  }
}
#endif
