#include "StarFile.hpp"
#include "StarString.hpp"
#include "StarFormat.hpp"
#include "StarUnixIoFault.hpp"

#include "gtest/gtest.h"

#ifdef STAR_SYSTEM_FAMILY_UNIX
#include <signal.h>
#include <sys/resource.h>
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
#endif
