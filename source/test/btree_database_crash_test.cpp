#include "StarBTreeDatabase.hpp"
#include "StarBuffer.hpp"
#include "StarRandom.hpp"

#include "gtest/gtest.h"

using namespace Star;

// The world on the disk has to be complete at every moment: the last committed
// one, or the new one. These tests stop a commit or a compaction at each change
// that it makes to the device, and open what is left.

namespace {
  size_t const SectorSize = 512;

  typedef Map<ByteArray, ByteArray> Content;

  struct Change {
    enum Type { Write, Resize, Sync } type;
    StreamOffset position;
    ByteArray data;
  };

  // Records every change, and optionally refuses one or all from a given one on.
  struct RecordingDevice : Buffer {
    RecordingDevice(ByteArray content = {}) : Buffer(std::move(content)) {}

    void resize(StreamOffset size) override {
      if (size == this->size())
        return;
      record({Change::Resize, size, {}});
      Buffer::resize(size);
    }

    size_t write(char const* data, size_t len) override {
      record({Change::Write, pos(), ByteArray(data, len)});
      return Buffer::write(data, len);
    }

    size_t writeAbsolute(StreamOffset position, char const* data, size_t len) override {
      record({Change::Write, position, ByteArray(data, len)});
      return Buffer::writeAbsolute(position, data, len);
    }

    size_t read(char* data, size_t len) override {
      checkRead();
      return Buffer::read(data, len);
    }

    size_t readAbsolute(StreamOffset position, char* data, size_t len) override {
      checkRead();
      return Buffer::readAbsolute(position, data, len);
    }

    void checkRead() {
      size_t index = reads++;
      if (failReads || (failReadAt && index == *failReadAt))
        throw IOException("Injected read failure");
    }

    void sync() override {
      record({Change::Sync, 0, {}});
    }

    void record(Change change) {
      size_t index = attempts++;
      if (failAt && (index == *failAt || (keepFailing && index > *failAt)))
        throw IOException("Injected device failure");
      if (recording)
        changes.append(std::move(change));
    }

    void start(Maybe<size_t> failure = {}, bool permanent = false) {
      recording = true;
      attempts = 0;
      failAt = failure;
      keepFailing = permanent;
    }

    bool recording = false;
    bool keepFailing = false;
    bool failReads = false;
    size_t attempts = 0;
    Maybe<size_t> failAt;
    size_t reads = 0;
    Maybe<size_t> failReadAt;
    List<Change> changes;
  };

  void applyChange(ByteArray& disk, Change const& change) {
    if (change.type == Change::Resize) {
      disk.resize(change.position, 0);
    } else if (change.type == Change::Write) {
      size_t end = change.position + change.data.size();
      if (disk.size() < end)
        disk.resize(end, 0);
      disk.writeFrom(change.data.ptr(), change.position, change.data.size());
    }
  }

  // A disk may write what was not synced yet in any order, and in part.
  void applySomeChanges(ByteArray& disk, List<Change> const& changes, RandomSource& random) {
    for (auto const& change : changes) {
      if (change.type == Change::Resize) {
        if (random.randb())
          applyChange(disk, change);
        continue;
      }
      for (size_t offset = 0; offset < change.data.size();) {
        StreamOffset position = change.position + offset;
        size_t length = min<size_t>(SectorSize - position % SectorSize, change.data.size() - offset);
        if (random.randb())
          applyChange(disk, {Change::Write, position, ByteArray(change.data.ptr() + offset, length)});
        offset += length;
      }
    }
  }

  void openWorld(BTreeDatabase& db, IODevicePtr device) {
    db.setContentIdentifier("World4");
    db.setKeySize(5);
    db.setBlockSize(2048);
    db.setAutoCommit(false);
    db.setIODevice(std::move(device));
    db.open();
  }

  Content readContent(BTreeDatabase& db) {
    Content content;
    db.forAll([&content](ByteArray key, ByteArray value) { content.add(std::move(key), std::move(value)); });
    return content;
  }

  void expectConsistentBlocks(BTreeDatabase& db) {
    EXPECT_EQ(db.totalBlockCount(), db.freeBlockCount() + db.indexBlockCount() + db.leafBlockCount());
  }

  struct World {
    World(uint32_t entries, uint64_t seed) : entries(entries), random(seed) {}

    ByteArray key(uint32_t i) const {
      char bytes[5] = {(char)(1 + i % 2), (char)(i >> 24), (char)(i >> 16), (char)(i >> 8), (char)i};
      return ByteArray(bytes, 5);
    }

    // Sizes similar to those of entity, tile and large tile sectors.
    void change(BTreeDatabase& db, size_t count) {
      for (size_t i = 0; i < count; ++i)
        put(db, random.randUInt(entries - 1));
    }

    void put(BTreeDatabase& db, uint32_t i) {
      unsigned kind = random.randUInt(9);
      size_t size = kind < 4 ? random.randInt(20, 300) : kind < 9 ? random.randInt(800, 4000) : random.randInt(4000, 14000);
      ByteArray value = random.randBytes(size);
      db.insert(key(i), value);
      content.set(key(i), std::move(value));
    }

    // Leaves free blocks spread over the file.
    void removeSome(BTreeDatabase& db, size_t count) {
      for (size_t i = 0; i < count; ++i) {
        auto k = key(random.randUInt(entries - 1));
        db.remove(k);
        content.remove(k);
      }
    }

    void create(bool withFreeSpace) {
      auto device = make_shared<RecordingDevice>();
      BTreeDatabase db;
      openWorld(db, device);
      for (uint32_t i = 0; i < entries; ++i)
        put(db, i);
      db.commit();
      if (withFreeSpace)
        removeSome(db, entries / 5);
      db.commit();
      // Makes the free space older than the last commit.
      put(db, 0);
      db.commit();
      disk = device->data();
      db.rollback();
    }

    uint32_t entries;
    RandomSource random;
    Content content;
    ByteArray disk;
  };

  enum class Outcome { Previous, New, Damaged };

  Outcome openAfterCrash(ByteArray disk, Content const& previous, Content const& current, bool saveAgain) {
    try {
      auto device = make_shared<RecordingDevice>(std::move(disk));
      BTreeDatabase db;
      openWorld(db, device);
      auto content = readContent(db);
      expectConsistentBlocks(db);
      auto outcome = content == current ? Outcome::New : content == previous ? Outcome::Previous : Outcome::Damaged;
      if (saveAgain && outcome != Outcome::Damaged) {
        World world(previous.size(), 99);
        world.content = std::move(content);
        world.change(db, 10);
        db.close();
        openWorld(db, device);
        EXPECT_EQ(readContent(db), world.content);
        expectConsistentBlocks(db);
      }
      return outcome;
    } catch (std::exception const& e) {
      ADD_FAILURE() << e.what();
      return Outcome::Damaged;
    }
  }

  void expectCompleteAtEveryChange(ByteArray const& disk, List<Change> const& changes, Content const& previous,
      Content const& current, size_t step, unsigned powerLosses, bool saveAgain) {
    RandomSource random(7);
    ByteArray written = disk;
    ByteArray synced = disk;
    List<Change> unsynced;
    for (size_t i = 0; i <= changes.size(); ++i) {
      if (i % step == 0 || i < 10 || changes.size() - i < 10) {
        SCOPED_TRACE(strf("stopped after change {} of {}", i, changes.size()));
        ASSERT_NE(openAfterCrash(written, previous, current, saveAgain), Outcome::Damaged);
        for (unsigned loss = 0; loss < powerLosses; ++loss) {
          ByteArray remaining = synced;
          applySomeChanges(remaining, unsynced, random);
          ASSERT_NE(openAfterCrash(std::move(remaining), previous, current, saveAgain), Outcome::Damaged) << "power loss";
        }
      }
      if (i == changes.size())
        break;
      applyChange(written, changes[i]);
      if (changes[i].type == Change::Sync) {
        for (auto const& change : unsynced)
          applyChange(synced, change);
        unsynced.clear();
      } else {
        unsynced.append(changes[i]);
      }
    }
    EXPECT_EQ(openAfterCrash(written, previous, current, saveAgain), Outcome::New);
  }
}

TEST(BTreeDatabaseCrashTest, InterruptedCommitInAShip) {
  for (bool withFreeSpace : {false, true}) {
    World world(170, 1);
    world.create(withFreeSpace);
    auto previous = world.content;
    auto device = make_shared<RecordingDevice>(world.disk);
    BTreeDatabase db;
    openWorld(db, device);
    world.change(db, 20);
    device->start();
    db.commit();
    ASSERT_GT(device->changes.size(), 20u);
    expectCompleteAtEveryChange(world.disk, device->changes, previous, world.content, 1, 4, true);
  }
}

TEST(BTreeDatabaseCrashTest, InterruptedCommitInAPlanet) {
  World world(10863, 2);
  world.create(true);
  auto previous = world.content;
  auto device = make_shared<RecordingDevice>(world.disk);
  BTreeDatabase db;
  openWorld(db, device);
  world.change(db, 200);
  device->start();
  db.commit();
  ASSERT_GT(device->changes.size(), 200u);
  expectCompleteAtEveryChange(world.disk, device->changes, previous, world.content, 40, 1, false);
}

TEST(BTreeDatabaseCrashTest, InterruptedCompactionWhileClosing) {
  for (size_t changed : {0, 5}) {
    World world(400, 3);
    world.create(true);
    auto previous = world.content;
    auto device = make_shared<RecordingDevice>(world.disk);
    BTreeDatabase db;
    openWorld(db, device);
    world.change(db, changed);
    device->start();
    db.close();
    EXPECT_LT(device->dataSize() * 10, world.disk.size() * 9);
    expectCompleteAtEveryChange(world.disk, device->changes, previous, world.content, 1, 2, true);
  }
}

TEST(BTreeDatabaseCrashTest, FailedCompactionKeepsTheWorld) {
  World world(400, 4);
  world.create(true);
  for (bool permanent : {false, true}) {
    for (size_t failure = 0;; ++failure) {
      SCOPED_TRACE(failure);
      auto device = make_shared<RecordingDevice>(world.disk);
      BTreeDatabase db;
      openWorld(db, device);
      device->start(failure, permanent);
      EXPECT_NO_THROW(db.close());
      bool finished = device->attempts <= failure;
      device->start();
      EXPECT_FALSE(db.isOpen());
      ASSERT_EQ(openAfterCrash(device->data(), world.content, world.content, true), Outcome::New);
      if (finished)
        break;
    }
  }
}

// The first failure of the disk happens while a world with changes is closed.
// Some owners, like the one of universe.chunks, never close it themselves.
TEST(BTreeDatabaseCrashTest, FailedCloseInTheDestructorDoesNotEndTheProcess) {
  World initial(400, 12);
  initial.create(true);
  for (bool permanent : {false, true}) {
    for (size_t failure = 0;; ++failure) {
      SCOPED_TRACE(failure);
      World world = initial;
      auto device = make_shared<RecordingDevice>(world.disk);
      {
        BTreeDatabase db;
        openWorld(db, device);
        world.change(db, 5);
        device->start(failure, permanent);
      }
      ASSERT_NE(openAfterCrash(device->data(), initial.content, world.content, true), Outcome::Damaged);
      if (device->attempts <= failure)
        break;
    }
  }
}

TEST(BTreeDatabaseCrashTest, FailedCloseKeepsTheWorld) {
  World initial(400, 8);
  initial.create(true);
  for (bool permanent : {false, true}) {
    for (size_t failure = 0;; ++failure) {
      SCOPED_TRACE(failure);
      World world = initial;
      auto device = make_shared<RecordingDevice>(world.disk);
      BTreeDatabase db;
      openWorld(db, device);
      world.change(db, 5);
      device->start(failure, permanent);
      bool saved = true;
      try {
        db.close();
      } catch (IOException const&) {
        saved = false;
      }
      bool finished = device->attempts <= failure;
      auto disk = device->data();
      device->start();
      db.close();
      auto outcome = openAfterCrash(std::move(disk), initial.content, world.content, true);
      ASSERT_NE(outcome, Outcome::Damaged);
      if (saved)
        ASSERT_EQ(outcome, Outcome::New);
      if (finished)
        break;
    }
  }
}

// A world that fails to load is closed without changes, which used to compact it
// on a disk that may be failing altogether.
TEST(BTreeDatabaseCrashTest, FailingDiskWhileLoadingKeepsTheWorld) {
  World world(400, 9);
  world.create(true);
  for (bool failReads : {false, true}) {
    auto device = make_shared<RecordingDevice>(world.disk);
    {
      BTreeDatabase db;
      openWorld(db, device);
      device->start(0, true);
      device->failReads = failReads;
    }
    device->failReads = false;
    device->start();
    ASSERT_EQ(openAfterCrash(device->data(), world.content, world.content, true), Outcome::New);
  }
}

// The owner takes an exception here for a damaged world and replaces it.
TEST(BTreeDatabaseCrashTest, FailedWriteWhileOpeningStillOpensTheWorld) {
  World initial(400, 10);
  initial.create(true);
  for (bool permanent : {false, true}) {
    for (size_t failure = 0;; ++failure) {
      SCOPED_TRACE(failure);
      World world = initial;
      // Left behind by a process that stopped before it could shorten the file.
      ByteArray disk = world.disk;
      disk.resize(disk.size() + 4096, 0);
      auto device = make_shared<RecordingDevice>(disk);
      device->start(failure, permanent);
      BTreeDatabase db;
      ASSERT_NO_THROW(openWorld(db, device));
      bool finished = device->attempts <= failure;
      EXPECT_EQ(readContent(db), world.content);

      device->start();
      world.change(db, 5);
      db.commit();
      EXPECT_EQ(readContent(db), world.content);
      expectConsistentBlocks(db);
      ASSERT_EQ(openAfterCrash(device->data(), world.content, world.content, true), Outcome::New);
      if (finished)
        break;
    }
  }
}

// The disk still refuses to write when a world that was only read is closed.
TEST(BTreeDatabaseCrashTest, WorldThatCannotBeWrittenIsClosedByTheDestructor) {
  World world(400, 16);
  world.create(true);
  auto device = make_shared<RecordingDevice>(world.disk);
  device->start(0, true);
  {
    BTreeDatabase db;
    openWorld(db, device);
    EXPECT_EQ(readContent(db), world.content);
  }
  EXPECT_EQ(device->data(), world.disk);
}

TEST(BTreeDatabaseCrashTest, FailedReadWhileOpeningKeepsTheWorld) {
  World world(400, 11);
  world.create(true);
  for (size_t failure = 0;; ++failure) {
    SCOPED_TRACE(failure);
    auto device = make_shared<RecordingDevice>(world.disk);
    device->failReadAt = failure;
    bool opened = false;
    try {
      BTreeDatabase db;
      openWorld(db, device);
      opened = true;
    } catch (IOException const&) {
    }
    device->failReadAt = {};
    ASSERT_EQ(openAfterCrash(device->data(), world.content, world.content, true), Outcome::New);
    if (opened)
      break;
  }
}

TEST(BTreeDatabaseCrashTest, FailedRollbackClosesTheDatabase) {
  World initial(400, 13);
  initial.create(true);
  for (size_t failure = 0;; ++failure) {
    SCOPED_TRACE(failure);
    World world = initial;
    auto device = make_shared<RecordingDevice>(world.disk);
    BTreeDatabase db;
    openWorld(db, device);
    world.change(db, 5);
    device->reads = 0;
    device->failReadAt = failure;
    bool failed = false;
    try {
      db.rollback();
    } catch (IOException const&) {
      failed = true;
    }
    device->failReadAt = {};
    EXPECT_EQ(db.isOpen(), !failed);
    db.close();
    ASSERT_EQ(openAfterCrash(device->data(), initial.content, initial.content, true), Outcome::New);
    if (!failed)
      break;
  }
}

// After a failed sync, Linux can drop what was written and report success for
// the next one. The root that was read when opening is then not on the disk.
TEST(BTreeDatabaseCrashTest, WorldOpenedAgainAfterAFailedSyncSurvivesAPowerLoss) {
  World initial(170, 14);
  initial.create(true);
  for (bool openAgain : {true, false}) {
    World world = initial;
    auto device = make_shared<RecordingDevice>(world.disk);
    auto db = make_unique<BTreeDatabase>();
    openWorld(*db, device);
    world.change(*db, 5);
    auto first = world.content;

    size_t operations;
    {
      auto trialDevice = make_shared<RecordingDevice>(initial.disk);
      BTreeDatabase trial;
      openWorld(trial, trialDevice);
      World trialWorld = initial;
      trialWorld.change(trial, 5);
      trialDevice->start();
      trial.commit();
      operations = trialDevice->attempts;
    }
    device->start(operations - 1);
    ASSERT_THROW(db->commit(), IOException);

    // Everything up to the previous sync is on the disk, and the rest is lost.
    ByteArray synced = initial.disk;
    size_t syncedChanges = 0;
    for (size_t i = 0; i < device->changes.size(); ++i) {
      if (device->changes[i].type == Change::Sync)
        syncedChanges = i;
    }
    for (size_t i = 0; i < syncedChanges; ++i)
      applyChange(synced, device->changes[i]);
    ASSERT_EQ(openAfterCrash(synced, initial.content, first, false), Outcome::Previous);

    device->start();
    device->changes.clear();
    if (openAgain) {
      db->rollbackAndClose();
      db = make_unique<BTreeDatabase>();
      openWorld(*db, device);
    } else {
      db->rollback();
    }
    ASSERT_EQ(readContent(*db), first);
    world.change(*db, 20);
    db->commit();
    expectConsistentBlocks(*db);

    RandomSource random(15);
    List<Change> unsynced;
    for (size_t i = 0; i <= device->changes.size(); ++i) {
      for (unsigned loss = 0; loss < 4; ++loss) {
        SCOPED_TRACE(strf("power loss after change {} of {}", i, device->changes.size()));
        ByteArray remaining = synced;
        applySomeChanges(remaining, unsynced, random);
        auto outcome = openAfterCrash(remaining, initial.content, first, false);
        if (outcome == Outcome::Damaged)
          outcome = openAfterCrash(remaining, world.content, world.content, false);
        ASSERT_NE(outcome, Outcome::Damaged);
      }
      if (i == device->changes.size())
        break;
      if (device->changes[i].type == Change::Sync) {
        for (auto const& change : unsynced)
          applyChange(synced, change);
        unsynced.clear();
      } else {
        unsynced.append(device->changes[i]);
      }
    }
  }
}

// The celestial database does not roll back after a failed commit. It changes
// more entries and commits again.
TEST(BTreeDatabaseCrashTest, FailedCommitCanBeRepeated) {
  World initial(40, 5);
  initial.create(true);
  for (size_t failure = 0;; ++failure) {
    SCOPED_TRACE(failure);
    World world = initial;
    auto device = make_shared<RecordingDevice>(world.disk);
    BTreeDatabase db;
    openWorld(db, device);
    world.change(db, 5);
    auto first = world.content;
    device->start(failure);
    bool failed = false;
    try {
      db.commit();
    } catch (IOException const&) {
      failed = true;
    }
    if (!failed)
      break;
    ASSERT_NE(openAfterCrash(device->data(), initial.content, first, false), Outcome::Damaged);

    size_t changesBefore = device->changes.size();
    world.change(db, 5);
    db.commit();
    EXPECT_EQ(readContent(db), world.content);
    expectConsistentBlocks(db);

    // Nothing written before the failure is known to be on the disk.
    RandomSource random(failure);
    ByteArray synced = world.disk;
    List<Change> unsynced;
    for (size_t i = 0; i <= device->changes.size(); ++i) {
      if (i >= changesBefore) {
        ByteArray remaining = synced;
        applySomeChanges(remaining, unsynced, random);
        auto outcome = openAfterCrash(remaining, initial.content, first, false);
        if (outcome == Outcome::Damaged)
          outcome = openAfterCrash(remaining, world.content, world.content, false);
        ASSERT_NE(outcome, Outcome::Damaged) << "power loss after change " << i;
      }
      if (i == device->changes.size())
        break;
      if (device->changes[i].type == Change::Sync) {
        for (auto const& change : unsynced)
          applyChange(synced, change);
        unsynced.clear();
      } else {
        unsynced.append(device->changes[i]);
      }
    }
  }
}

// Not reusing blocks within a commit must not make the file grow forever.
TEST(BTreeDatabaseCrashTest, FileSizeStaysBoundedOverManyCommits) {
  for (bool reopen : {true, false}) {
    World world(170, 6);
    world.create(false);
    size_t initialSize = world.disk.size();
    auto device = make_shared<RecordingDevice>(world.disk);
    BTreeDatabase db;
    openWorld(db, device);
    for (size_t i = 0; i < 1000; ++i) {
      world.change(db, 20);
      if (reopen) {
        db.close();
        openWorld(db, device);
      } else {
        db.commit();
      }
      ASSERT_LT(device->dataSize() * 2, initialSize * 3) << "commit " << i;
    }
    EXPECT_EQ(readContent(db), world.content);
    expectConsistentBlocks(db);
  }
}
