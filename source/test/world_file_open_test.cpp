#include "StarFile.hpp"
#include "StarThread.hpp"
#include "StarUnixIoFault.hpp"
#include "StarWorldFileRecovery.hpp"
#include "StarWorldGenerationTestDirectory.hpp"

#include "gtest/gtest.h"

#ifdef STAR_SYSTEM_WINDOWS
#include "StarString_windows.hpp"
#else
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

using namespace Star;

// A world that cannot be opened for a moment must stay where it is. Only one
// with damaged content may be replaced. These tests need no Root.

namespace {

// The file can be renamed or deleted, but nobody else can open it. An antivirus
// or a backup program does this for a short time.
class LockedFile {
public:
#ifdef STAR_SYSTEM_WINDOWS
  explicit LockedFile(String const& file)
    : m_handle(CreateFileW(stringToUtf16(file).get(), GENERIC_READ, FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL)) {}
  ~LockedFile() {
    CloseHandle(m_handle);
  }
  bool active() const {
    return m_handle != INVALID_HANDLE_VALUE;
  }

private:
  HANDLE m_handle;
#else
  explicit LockedFile(String const& file) : m_file(file) {
    ::chmod(m_file.utf8Ptr(), 0);
  }
  ~LockedFile() {
    ::chmod(m_file.utf8Ptr(), 0600);
  }
  // The administrator can always open it.
  bool active() const {
    return ::access(m_file.utf8Ptr(), R_OK) != 0;
  }

private:
  String m_file;
#endif
};

// The file can be opened and read, but every write fails, like on a full disk.
class WriteProtectedFile {
public:
#ifdef STAR_SYSTEM_WINDOWS
  explicit WriteProtectedFile(String const& file)
    : m_handle(CreateFileW(stringToUtf16(file).get(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
          OPEN_EXISTING, 0, NULL)) {
    OVERLAPPED start = {};
    m_active = LockFileEx(m_handle, LOCKFILE_FAIL_IMMEDIATELY, 0, MAXDWORD, MAXDWORD, &start) != 0;
  }
  ~WriteProtectedFile() {
    CloseHandle(m_handle);
  }

private:
  HANDLE m_handle;
#else
  explicit WriteProtectedFile(String const&) {
    m_oldHandler = signal(SIGXFSZ, SIG_IGN);
    getrlimit(RLIMIT_FSIZE, &m_oldLimit);
    rlimit limit = m_oldLimit;
    limit.rlim_cur = 0;
    m_active = setrlimit(RLIMIT_FSIZE, &limit) == 0;
  }
  ~WriteProtectedFile() {
    setrlimit(RLIMIT_FSIZE, &m_oldLimit);
    signal(SIGXFSZ, m_oldHandler);
  }

private:
  void (*m_oldHandler)(int);
  rlimit m_oldLimit;
#endif

public:
  bool active() const {
    return m_active;
  }

private:
  bool m_active;
};

WorldChunks fixtureChunks(uint8_t count) {
  WorldChunks chunks;
  for (uint8_t i = 0; i < count; ++i) {
    char key[5] = {1, 0, (char)i, 0, 0};
    chunks[ByteArray(key, sizeof(key))] = ByteArray(500, (char)i);
  }
  return chunks;
}

class WorldFileOpenTest : public testing::Test {
protected:
  Star::Test::GenerationTestDirectory directory;
  String file = File::relativeTo(directory.path(), "fixture.world");
  WorldChunks stored = fixtureChunks(80);
  unsigned opened = 0;
  WorldChunks content;

  void SetUp() override {
    WorldStorage::applyWorldChunksUpdateToFile(file, stored);
  }

  bool openWorld() {
    return openWorldFile(file, [&](IODevicePtr const& device) {
        ++opened;
        content = WorldStorage::getWorldChunks(device);
      });
  }

  bool saveWorld() {
    return openWorldFile(file, [&](IODevicePtr const& device) {
        ++opened;
        WorldStorage::applyWorldChunksUpdate(device, fixtureChunks(100));
      });
  }

  void damageHeader() {
    auto data = File::readFile(file);
    data[0] = 'X';
    File::writeFile(data, file);
  }

  void expectUntouched() {
    EXPECT_EQ(File::dirList(directory.path()).size(), 1u);
    EXPECT_EQ(WorldStorage::getWorldChunksFromFile(file), stored);
  }
};

class ArmedIoFault {
public:
  ~ArmedIoFault() {
    Star::Test::UnixIoFault::clear();
  }
};

}

TEST_F(WorldFileOpenTest, ReadableWorldIsOpenedOnce) {
  EXPECT_TRUE(openWorld());
  EXPECT_EQ(opened, 1u);
  EXPECT_EQ(content, stored);
  EXPECT_TRUE(saveWorld());
  EXPECT_EQ(WorldStorage::getWorldChunksFromFile(file), fixtureChunks(100));
}

TEST_F(WorldFileOpenTest, LockedWorldIsLeftAlone) {
  {
    LockedFile lock(file);
    if (!lock.active())
      GTEST_SKIP() << "this user can open every file";
    EXPECT_THROW(openWorld(), WorldStorageException);
    EXPECT_EQ(opened, 0u);
  }
  expectUntouched();
}

TEST_F(WorldFileOpenTest, WorldThatIsUnlockedInTimeIsOpened) {
  auto lock = make_unique<LockedFile>(file);
  if (!lock->active())
    GTEST_SKIP() << "this user can open every file";
  auto other = Thread::invoke("fixtureLock", [&]() {
    Thread::sleep(100);
    lock.reset();
  });
  EXPECT_TRUE(openWorld());
  other.finish();
  EXPECT_EQ(content, stored);
  expectUntouched();
}

TEST_F(WorldFileOpenTest, WorldThatCannotBeWrittenIsLeftAlone) {
  {
    WriteProtectedFile protection(file);
    ASSERT_TRUE(protection.active());
    // Reading does not need to write, even though opening tries to.
    EXPECT_TRUE(openWorld());
    EXPECT_EQ(content, stored);
    EXPECT_THROW(saveWorld(), WorldStorageException);
  }
  expectUntouched();
}

TEST_F(WorldFileOpenTest, InterruptedReadStillOpensTheWorld) {
  if (!Star::Test::UnixIoFault::available())
    GTEST_SKIP() << "this build cannot interrupt file reads";

  ArmedIoFault armed;
  Star::Test::UnixIoFault::interruptReads(file, 8);
  EXPECT_TRUE(openWorld());
  EXPECT_EQ(content, stored);
  EXPECT_EQ(Star::Test::UnixIoFault::injected(), 8u);
  expectUntouched();
}

TEST_F(WorldFileOpenTest, ShortReadLeavesTheWorldInPlace) {
  if (!Star::Test::UnixIoFault::available())
    GTEST_SKIP() << "this build cannot shorten file reads";

  ArmedIoFault armed;
  Star::Test::UnixIoFault::shortenReads(file);
  EXPECT_THROW(openWorld(), WorldStorageException);
  EXPECT_GT(Star::Test::UnixIoFault::injected(), 0u);
  Star::Test::UnixIoFault::clear();
  expectUntouched();
}

TEST_F(WorldFileOpenTest, ShortShipReadLeavesTheShipInPlace) {
  if (!Star::Test::UnixIoFault::available())
    GTEST_SKIP() << "this build cannot shorten file reads";

  ArmedIoFault armed;
  Star::Test::UnixIoFault::shortenReads(file);
  EXPECT_THROW(loadWorldFileOrKeep(file), WorldStorageException);
  EXPECT_GT(Star::Test::UnixIoFault::injected(), 0u);
  Star::Test::UnixIoFault::clear();
  expectUntouched();
  EXPECT_EQ(loadWorldFileOrKeep(file).chunks, stored);
}

TEST_F(WorldFileOpenTest, DamagedWorldCanBeReplaced) {
  damageHeader();
  EXPECT_FALSE(openWorld());
}

TEST_F(WorldFileOpenTest, IncompleteWorldCanBeReplaced) {
  auto data = File::readFile(file);
  data.resize(data.size() / 2);
  File::writeFile(data, file);
  EXPECT_FALSE(openWorld());
}

// Damage is still found when writing fails too.
TEST_F(WorldFileOpenTest, DamagedWorldThatCannotBeWrittenCanBeReplaced) {
  auto data = File::readFile(file);
  data.resize(data.size() / 2);
  File::writeFile(data, file);
  WriteProtectedFile protection(file);
  ASSERT_TRUE(protection.active());
  EXPECT_FALSE(openWorld());
}

TEST_F(WorldFileOpenTest, LockedShipIsLeftAlone) {
  {
    LockedFile lock(file);
    if (!lock.active())
      GTEST_SKIP() << "this user can open every file";
    EXPECT_THROW(loadWorldFileOrKeep(file), WorldStorageException);
  }
  expectUntouched();
  EXPECT_EQ(loadWorldFileOrKeep(file).chunks, stored);
}

TEST_F(WorldFileOpenTest, DamagedShipIsStillRenamed) {
  damageHeader();
  auto loaded = loadWorldFileOrKeep(file);
  EXPECT_TRUE(loaded.chunks.empty());
  EXPECT_TRUE(loaded.keptAs);
  EXPECT_FALSE(File::exists(file));
}

#ifdef STAR_SYSTEM_WINDOWS
// The server opens a ship from a temporary file, and keeps the old one in the
// folder of the universe, which can be on another disk.
TEST_F(WorldFileOpenTest, ShipIsNotReplacedWithoutTemporaryFiles) {
  wchar_t old[MAX_PATH] = {};
  ASSERT_NE(GetEnvironmentVariableW(L"TMP", old, MAX_PATH), 0u);
  SetEnvironmentVariableW(L"TMP", stringToUtf16(File::relativeTo(directory.path(), "missing")).get());
  auto ship = File::relativeTo(directory.path(), "uuid.shipworld");
  EXPECT_THROW(openWorldOrKeepChunks(ship, stored, [&]() { WorldStorage::applyWorldChunksUpdate(File::ephemeralFile(), stored); }),
      WorldStorageException);
  SetEnvironmentVariableW(L"TMP", old);
  EXPECT_TRUE(failedWorldCopies(ship).empty());
  expectUntouched();
}
#endif
