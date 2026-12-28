#include "StarBuffer.hpp"
#include "StarFileSizeLimit.hpp"
#include "StarLogging.hpp"
#include "StarWorldStorage.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

// Refuses changes or reads on request, like a full or a damaged disk.
struct FailingDevice : Buffer {
  size_t read(char* data, size_t len) override {
    checkRead();
    return Buffer::read(data, len);
  }
  size_t readAbsolute(StreamOffset position, char* data, size_t len) override {
    checkRead();
    return Buffer::readAbsolute(position, data, len);
  }
  void resize(StreamOffset newSize) override {
    if (newSize != size())
      check();
    Buffer::resize(newSize);
  }
  size_t write(char const* data, size_t len) override {
    check();
    return Buffer::write(data, len);
  }
  size_t writeAbsolute(StreamOffset position, char const* data, size_t len) override {
    check();
    return Buffer::writeAbsolute(position, data, len);
  }
  void check() const {
    if (failing)
      throw IOException("fixture write failure");
  }
  void checkRead() {
    if (readsUntilFailure && (*readsUntilFailure)-- == 0) {
      if (keepsFailing)
        readsUntilFailure = 0;
      else
        readsUntilFailure.reset();
      throw IOException("fixture read failure");
    }
  }

  bool failing = false;
  Maybe<unsigned> readsUntilFailure;
  bool keepsFailing = false;
};

ByteArray sectorKey(uint8_t index) {
  char key[5] = {1, 0, (char)index, 0, 0};
  return ByteArray(key, sizeof(key));
}

struct ClientWorldFile {
  void write(WorldChunks const& update) {
    device->open(IOMode::ReadWrite);
    device->seek(0);
    WorldStorage::applyWorldChunksUpdate(device, update);
  }

  bool writeOrKeep(WorldChunks update) {
    return WorldStorage::applyWorldChunksUpdateOrKeep(unsaved, std::move(update), [this](WorldChunks const& all) {
        ++writes;
        write(all);
      });
  }

  WorldChunks contents() const {
    BTreeDatabase db;
    db.setIODevice(make_shared<Buffer>(device->data()));
    db.open();
    WorldChunks chunks;
    db.forAll([&chunks](ByteArray key, ByteArray value) { chunks.add(std::move(key), std::move(value)); });
    return chunks;
  }

  shared_ptr<FailingDevice> device = make_shared<FailingDevice>();
  WorldChunks unsaved;
  unsigned writes = 0;
};

WorldChunks someChunks() {
  WorldChunks chunks;
  for (uint8_t i = 0; i < 40; ++i)
    chunks[sectorKey(i)] = ByteArray(200, (char)i);
  return chunks;
}

}

TEST(WorldChunksUpdateFailureTest, FailedUpdateIsReportedAndLeavesTheFile) {
  ClientWorldFile file;
  file.write(someChunks());
  file.device->failing = true;
  EXPECT_THROW(file.write({{sectorKey(1), ByteArray(200, 'x')}}), std::exception);
  EXPECT_EQ(file.contents(), someChunks());
}

TEST(WorldChunksUpdateFailureTest, FailedUpdateIsSavedWithTheNextOne) {
  ClientWorldFile file;
  file.write(someChunks());

  WorldChunks first{{sectorKey(0), {}}, {sectorKey(1), ByteArray(200, 'x')}, {sectorKey(50), ByteArray(200, 'x')}};
  file.device->failing = true;
  EXPECT_FALSE(file.writeOrKeep(first));
  EXPECT_EQ(file.unsaved, first);
  EXPECT_EQ(file.contents(), someChunks());

  file.device->failing = false;
  EXPECT_TRUE(file.writeOrKeep({{sectorKey(1), ByteArray(200, 'y')}}));
  EXPECT_TRUE(file.unsaved.empty());

  auto expected = someChunks();
  expected.remove(sectorKey(0));
  expected[sectorKey(1)] = ByteArray(200, 'y');
  expected[sectorKey(50)] = ByteArray(200, 'x');
  EXPECT_EQ(file.contents(), expected);
}

// Only part of the update is in memory when a block cannot be read. That part
// must not reach the file, neither after one failed read nor when all fail.
TEST(WorldChunksUpdateFailureTest, FailedReadDuringAnUpdateChangesNothing) {
  WorldChunks previous;
  for (uint8_t i = 0; i < 200; ++i)
    previous[sectorKey(i)] = ByteArray(700, (char)i);
  WorldChunks update;
  for (uint8_t i = 0; i < 250; i += 2)
    update[sectorKey(i)] = ByteArray(700, 'x');
  auto expected = previous;
  expected.merge(update, true);

  for (bool keepsFailing : {false, true}) {
    bool saved = false;
    unsigned failures = 0;
    for (unsigned reads = 0; !saved; ++reads) {
      SCOPED_TRACE(strf("{} reads, {}", reads, keepsFailing ? "all later ones fail" : "one fails"));
      ClientWorldFile file;
      file.write(previous);
      file.device->readsUntilFailure = reads;
      file.device->keepsFailing = keepsFailing;
      saved = file.writeOrKeep(update);
      file.device->readsUntilFailure.reset();
      if (!saved) {
        ++failures;
        ASSERT_EQ(file.unsaved, update);
        ASSERT_EQ(file.contents(), previous);
        ASSERT_TRUE(file.writeOrKeep({}));
      }
      ASSERT_EQ(file.contents(), expected);
    }
    EXPECT_GT(failures, 50u);
  }
}

TEST(WorldChunksUpdateFailureTest, NothingToSaveDoesNotOpenTheFile) {
  ClientWorldFile file;
  EXPECT_TRUE(file.writeOrKeep({}));
  EXPECT_EQ(file.writes, 0u);
}

#ifdef STAR_SYSTEM_FAMILY_UNIX
TEST(WorldChunksUpdateFailureTest, LogThatCannotBeWrittenIsIgnored) {
  auto directory = File::temporaryDirectory();
  auto path = File::relativeTo(directory, "test.log");
  FileLogSink sink(path, LogLevel::Error, true);
  {
    Star::Test::FileSizeLimit limit(0);
    ASSERT_TRUE(limit.active());
    EXPECT_NO_THROW(sink.log("lost", LogLevel::Error));
  }
  sink.log("written", LogLevel::Error);
  auto log = File::readFileString(path);
  EXPECT_TRUE(log.contains("written"));
  EXPECT_FALSE(log.contains("lost"));
  File::removeDirectoryRecursive(directory);
}

// With a real file, and with every amount of space that is too small.
TEST(WorldChunksUpdateFailureTest, FullDiskKeepsTheShipFileAndTheProcess) {
  auto directory = File::temporaryDirectory();
  auto path = File::relativeTo(directory, "test.shipworld");

  WorldChunks update;
  for (uint8_t i = 20; i < 80; ++i)
    update[sectorKey(i)] = ByteArray(3000, 'x');
  auto expected = someChunks();
  expected.merge(update, true);

  bool failed = false;
  bool saved = false;
  for (rlim_t available = 0; !saved; available += 4096 + 512) {
    SCOPED_TRACE(available);
    File::writeFile(String(), path);
    WorldStorage::applyWorldChunksUpdateToFile(path, someChunks());
    auto write = [&](WorldChunks const& chunks) { WorldStorage::applyWorldChunksUpdateToFile(path, chunks); };
    WorldChunks unsaved;
    {
      Star::Test::FileSizeLimit limit(File::fileSize(path) + available);
      ASSERT_TRUE(limit.active());
      saved = WorldStorage::applyWorldChunksUpdateOrKeep(unsaved, update, write);
    }
    failed |= !saved;
    ASSERT_EQ(WorldStorage::getWorldChunksFromFile(path), saved ? expected : someChunks());
    ASSERT_TRUE(WorldStorage::applyWorldChunksUpdateOrKeep(unsaved, {}, write));
    ASSERT_EQ(WorldStorage::getWorldChunksFromFile(path), expected);
  }
  EXPECT_TRUE(failed);

  File::removeDirectoryRecursive(directory);
}

// What is left of a file that could not be created is not a world. It would
// refuse every later save, and be set aside together with the kept update.
TEST(WorldChunksUpdateFailureTest, FileThatCannotBeCreatedIsNotLeftBehind) {
  auto directory = File::temporaryDirectory();
  auto path = File::relativeTo(directory, "test.world");
  auto write = [&](WorldChunks const& chunks) { WorldStorage::applyWorldChunksUpdateToFile(path, chunks); };

  for (bool existsEmpty : {false, true}) {
    bool saved = false;
    unsigned failures = 0;
    for (rlim_t available = 0; !saved; available += 256) {
      SCOPED_TRACE(strf("{} bytes, {}", available, existsEmpty ? "empty file" : "no file"));
      if (File::exists(path))
        File::remove(path);
      if (existsEmpty)
        File::writeFile(String(), path);
      WorldChunks unsaved;
      {
        Star::Test::FileSizeLimit limit(available);
        ASSERT_TRUE(limit.active());
        saved = WorldStorage::applyWorldChunksUpdateOrKeep(unsaved, someChunks(), write);
      }
      if (!saved) {
        ++failures;
        ASSERT_EQ(File::exists(path), existsEmpty);
        if (existsEmpty) {
          ASSERT_EQ(File::fileSize(path), 0);
        }
        ASSERT_EQ(unsaved, someChunks());
        ASSERT_TRUE(WorldStorage::applyWorldChunksUpdateOrKeep(unsaved, {}, write));
      }
      ASSERT_EQ(WorldStorage::getWorldChunksFromFile(path), someChunks());
    }
    EXPECT_GT(failures, 5u);
  }

  File::removeDirectoryRecursive(directory);
}

TEST(WorldChunksUpdateFailureTest, FileThatIsNotAWorldIsNotRemoved) {
  auto directory = File::temporaryDirectory();
  auto path = File::relativeTo(directory, "test.world");
  auto content = ByteArray(3000, 'x');
  File::writeFile(content, path);
  EXPECT_THROW(WorldStorage::applyWorldChunksUpdateToFile(path, someChunks()), std::exception);
  EXPECT_EQ(File::readFile(path), content);
  File::removeDirectoryRecursive(directory);
}
#endif
