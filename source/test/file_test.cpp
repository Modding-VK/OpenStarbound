#include "StarBTreeDatabase.hpp"
#include "StarFile.hpp"
#include "StarString.hpp"
#include "StarFormat.hpp"
#include "StarUnixIoFault.hpp"

#include "gtest/gtest.h"

#ifdef STAR_SYSTEM_FAMILY_UNIX
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifdef STAR_SYSTEM_LINUX
#include <sys/syscall.h>
#endif

using namespace Star;

TEST(FileTest, All) {
  auto file = File::ephemeralFile();
  file->resize(1000);
  file->resize(0);
  file->resize(500);
  EXPECT_EQ(file->size(), 500);

  auto dir = File::temporaryDirectory();
  File::makeDirectory(File::relativeTo(dir, "inner"));
  EXPECT_TRUE(File::isDirectory(File::relativeTo(dir, "inner") + "/"));
  File::removeDirectoryRecursive(dir);

#ifdef STAR_SYSTEM_FAMILY_WINDOWS
  EXPECT_EQ(File::baseName("/foo/bar"), "bar");
  EXPECT_EQ(File::baseName("\\foo\\bar\\"), "bar");
  EXPECT_EQ(File::baseName("/foo/bar/baz"), "baz");
  EXPECT_EQ(File::dirName("\\foo\\bar"), "\\foo");
  EXPECT_EQ(File::dirName("/foo\\bar/"), "/foo");
  EXPECT_EQ(File::dirName("/foo/bar\\baz"), "/foo/bar");
  EXPECT_EQ(File::dirName("foo/bar/baz"), "foo/bar");

  EXPECT_EQ(File::relativeTo("c:\\foo\\", "bar"), "c:\\foo\\bar");
  EXPECT_EQ(File::relativeTo("c:\\foo", "bar"), "c:\\foo\\bar");
  EXPECT_EQ(File::relativeTo("c:\\foo\\", "\\bar"), "\\bar");
  EXPECT_EQ(File::relativeTo("c:\\foo\\", ".\\bar"), "c:\\foo\\bar");
  EXPECT_EQ(File::relativeTo("c:\\foo\\.", ".\\bar"), "c:\\foo\\bar");
  EXPECT_EQ(File::relativeTo("c:\\foo\\.", "c:\\bar"), "c:\\bar");
  EXPECT_EQ(File::relativeTo("c:\\foo\\.", "c:bar\\"), "c:bar\\");
  EXPECT_EQ(File::relativeTo("c:\\foo.", "bar"), "c:\\foo.\\bar");
#else
  EXPECT_EQ(File::baseName("/foo/bar"), "bar");
  EXPECT_EQ(File::baseName("/foo/bar/"), "bar");
  EXPECT_EQ(File::baseName("/foo/bar/baz"), "baz");
  EXPECT_EQ(File::dirName("/foo/bar"), "/foo");
  EXPECT_EQ(File::dirName("/foo/bar/"), "/foo");
  EXPECT_EQ(File::dirName("/foo/bar/baz"), "/foo/bar");
  EXPECT_EQ(File::dirName("foo/bar/baz"), "foo/bar");

  EXPECT_EQ(File::relativeTo("/foo", "bar"), "/foo/bar");
  EXPECT_EQ(File::relativeTo("/foo", "bar/"), "/foo/bar/");
  EXPECT_EQ(File::relativeTo("/foo", "/bar/"), "/bar/");
#endif
}

#ifdef STAR_SYSTEM_FAMILY_UNIX
// The absolute reads and writes are retried until complete, so an error returned
// as a size instead of thrown would repeat forever.
TEST(FileTest, FailedAbsoluteReadAndWriteThrow) {
  auto dir = File::temporaryDirectory();
  auto path = File::relativeTo(dir, "file");
  File::writeFile(String("data"), path);
  {
    char buffer[4] = {};
    auto readOnly = File::open(path, IOMode::Read);
    EXPECT_THROW(readOnly->writeAbsolute(0, "lost", 4), IOException);
    EXPECT_EQ(readOnly->readAbsolute(0, buffer, 4), 4u);
    EXPECT_EQ(readOnly->readAbsolute(4, buffer, 4), 0u);
    EXPECT_THROW(readOnly->readFullAbsolute(2, buffer, 4), IOException);

    auto writeOnly = File::open(path, IOMode::Write);
    EXPECT_THROW(writeOnly->readAbsolute(0, buffer, 4), IOException);
  }
  EXPECT_EQ(File::readFileString(path), "data");
  File::removeDirectoryRecursive(dir);
}

namespace {

// Makes writes past a size fail like on a full disk: the first one is cut short
// and the next one returns an error.
class FileSizeLimit {
public:
  explicit FileSizeLimit(rlim_t bytes) {
    m_oldHandler = signal(SIGXFSZ, SIG_IGN);
    getrlimit(RLIMIT_FSIZE, &m_oldLimit);
    rlimit limit = m_oldLimit;
    limit.rlim_cur = bytes;
    m_active = setrlimit(RLIMIT_FSIZE, &limit) == 0;
  }
  ~FileSizeLimit() {
    setrlimit(RLIMIT_FSIZE, &m_oldLimit);
    signal(SIGXFSZ, m_oldHandler);
  }

  bool active() const {
    return m_active;
  }

private:
  void (*m_oldHandler)(int);
  rlimit m_oldLimit;
  bool m_active;
};

}

TEST(FileTest, InterruptedSequentialIoRetries) {
  if (!Star::Test::UnixIoFault::available())
    GTEST_SKIP() << "this build cannot interrupt file reads";

  auto dir = File::temporaryDirectory();
  auto path = File::relativeTo(dir, "file");
  File::writeFile(String("abcdef"), path);

  Star::Test::UnixIoFault::interruptReads(path, 3);
  EXPECT_EQ(File::readFileString(path), "abcdef");
  EXPECT_EQ(Star::Test::UnixIoFault::injected(), 3u);
  Star::Test::UnixIoFault::clear();

  Star::Test::UnixIoFault::interruptWrites(path, 3);
  File::writeFile(String("xyz"), path);
  EXPECT_EQ(Star::Test::UnixIoFault::injected(), 3u);
  Star::Test::UnixIoFault::clear();
  EXPECT_EQ(File::readFileString(path), "xyz");

  File::removeDirectoryRecursive(dir);
}

TEST(FileTest, ShortSequentialReadIsReturned) {
  if (!Star::Test::UnixIoFault::available())
    GTEST_SKIP() << "this build cannot shorten file reads";

  auto dir = File::temporaryDirectory();
  auto path = File::relativeTo(dir, "file");
  File::writeFile(String("abcdef"), path);

  Star::Test::UnixIoFault::shortenReads(path);
  auto file = File::open(path, IOMode::Read);
  char buffer[4] = {};
  EXPECT_EQ(file->read(buffer, 4), 1u);
  EXPECT_EQ(buffer[0], 'a');
  EXPECT_EQ(Star::Test::UnixIoFault::injected(), 1u);
  Star::Test::UnixIoFault::clear();

  file->close();
  File::removeDirectoryRecursive(dir);
}

TEST(FileTest, WritePastTheAvailableSpaceStops) {
  auto dir = File::temporaryDirectory();
  auto path = File::relativeTo(dir, "file");
  auto file = File::open(path, IOMode::ReadWrite);
  ByteArray data(4096, 'x');
  {
    FileSizeLimit limit(1024);
    ASSERT_TRUE(limit.active());
    EXPECT_EQ(file->writeAbsolute(0, data.ptr(), data.size()), 1024u);
    // Without an exception here the full write below would never return.
    ASSERT_THROW(file->writeAbsolute(1024, data.ptr(), data.size()), IOException);
    EXPECT_THROW(file->writeFullAbsolute(0, data.ptr(), data.size()), IOException);
  }

  EXPECT_NO_THROW(file->writeFullAbsolute(0, data.ptr(), data.size()));
  EXPECT_EQ(file->readBytesAbsolute(0, data.size()), data);
  file->close();
  File::removeDirectoryRecursive(dir);
}

TEST(FileTest, SyncOfAPipeIsNotAnError) {
  auto dir = File::temporaryDirectory();
  auto path = File::relativeTo(dir, "pipe");
  ASSERT_EQ(::mkfifo(path.utf8Ptr(), 0600), 0);
  {
    auto pipe = File::open(path, IOMode::ReadWrite);
    EXPECT_NO_THROW(pipe->sync());
  }
  File::removeDirectoryRecursive(dir);
}

TEST(FileTest, FailedSyncThrows) {
  auto dir = File::temporaryDirectory();
  auto path = File::relativeTo(dir, "file");
  File::writeFile(String("data"), path);

  // A new descriptor always gets the lowest free number, so this is the one that
  // the file will use.
  int descriptor = ::open(path.utf8Ptr(), O_RDONLY);
  ASSERT_GE(descriptor, 0);
  ::close(descriptor);
  auto file = File::open(path, IOMode::ReadWrite);
  EXPECT_NO_THROW(file->sync());

  struct stat byDescriptor, byPath;
  ASSERT_EQ(::fstat(descriptor, &byDescriptor), 0);
  ASSERT_EQ(::stat(path.utf8Ptr(), &byPath), 0);
  ASSERT_EQ(byDescriptor.st_ino, byPath.st_ino);

  int saved = ::dup(descriptor);
  ASSERT_GE(saved, 0);
  ASSERT_EQ(::close(descriptor), 0);
  EXPECT_THROW(file->sync(), IOException);

  // The file closes its descriptor, so it must be valid again by then.
  ASSERT_EQ(::dup2(saved, descriptor), descriptor);
  ::close(saved);
  EXPECT_NO_THROW(file->sync());
  file->close();
  File::removeDirectoryRecursive(dir);
}
#endif

#ifdef STAR_SYSTEM_LINUX
namespace {

int g_syncError = 0;
unsigned g_syncFailures = 0;
unsigned g_syncCalls = 0;

void failNextSyncs(int error, unsigned count) {
  g_syncError = error;
  g_syncFailures = count;
  g_syncCalls = 0;
}

}

// Replaces the one from the C library in this executable, because the errors of
// a real disk cannot be produced here.
extern "C" int fdatasync(int descriptor) {
  ++g_syncCalls;
  if (g_syncFailures > 0) {
    --g_syncFailures;
    errno = g_syncError;
    return -1;
  }
  return (int)::syscall(SYS_fdatasync, descriptor);
}

TEST(FileTest, SyncRetriesOnlyWhenInterrupted) {
  auto file = File::ephemeralFile();
  file->writeFull("data", 4);

  failNextSyncs(EINTR, 3);
  EXPECT_NO_THROW(file->sync());
  EXPECT_EQ(g_syncCalls, 4u);

  for (int error : {EIO, ENOSPC, EDQUOT, EROFS}) {
    failNextSyncs(error, 1);
    EXPECT_THROW(file->sync(), IOException) << strerror(error);
    EXPECT_EQ(g_syncCalls, 1u);
  }

  for (int error : {EINVAL, ENOTSUP, EOPNOTSUPP}) {
    failNextSyncs(error, 1);
    EXPECT_NO_THROW(file->sync()) << strerror(error);
    EXPECT_EQ(g_syncCalls, 1u);
  }
  failNextSyncs(0, 0);
}

TEST(FileTest, FailedSyncStopsADatabaseCommit) {
  auto file = File::ephemeralFile();
  auto openDatabase = [&](BTreeDatabase& db) {
    db.setContentIdentifier("SyncTest");
    db.setKeySize(4);
    db.setAutoCommit(false);
    db.setIODevice(file);
    db.open();
  };
  ByteArray const key("key1", 4);
  ByteArray const value(100, 'x');
  {
    BTreeDatabase db;
    openDatabase(db);
    db.insert(key, value);
    failNextSyncs(EIO, 1);
    EXPECT_THROW(db.commit(), IOException);
    // The error is reported once, and the same commit can be tried again.
    EXPECT_NO_THROW(db.commit());
  }
  BTreeDatabase db;
  openDatabase(db);
  EXPECT_EQ(db.find(key), value);
}
#endif
