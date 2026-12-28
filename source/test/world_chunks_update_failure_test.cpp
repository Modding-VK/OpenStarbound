#include "StarBuffer.hpp"
#include "StarFileSizeLimit.hpp"
#include "StarLogging.hpp"
#include "StarWorldStorage.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

// Refuses changes on request, like a full disk.
struct FailingDevice : Buffer {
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

  bool failing = false;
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
#endif
