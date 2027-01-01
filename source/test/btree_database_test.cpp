#include "StarBTreeDatabase.hpp"
#include "StarBuffer.hpp"
#include "StarDataStreamDevices.hpp"
#include "StarFile.hpp"
#include "StarRandom.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {
  size_t const RandFactor = 0xd5a2f037;
  size_t const MaxSize = 400;
  uint32_t const MaxKey = 100000;

  ByteArray toByteArray(uint32_t k) {
    k = toBigEndian(k);
    return ByteArray((char*)(&k), sizeof(k));
  }

  ByteArray genBlock(uint32_t k) {
    // Make sure not empty, because we test for existence with empty()
    size_t size = (RandFactor * k) % (MaxSize - 1) + 1;
    uint8_t val = (uint8_t)(k % 256);

    ByteArray b(size, 0);

    for (size_t i = 0; i < size; ++i) {
      b[i] = val;
      val += 1;
    }

    return b;
  }

  bool checkBlock(uint32_t k, ByteArray b) {
    return genBlock(k) == b;
  }

  void putAll(BTreeDatabase& db, const List<uint32_t>& keys) {
    for (uint32_t k : keys) {
      ByteArray val = genBlock(k);
      db.insert(toByteArray(k), val);

      int i = Random::randi32();
      if (i % 23 == 0)
        db.commit();
    }
  }

  void checkAll(BTreeDatabase& db, const List<uint32_t>& keys) {
    for (uint32_t k : keys) {
      auto res = db.find(toByteArray(k));
      EXPECT_TRUE((bool)res);
      EXPECT_TRUE(checkBlock(k, *res));
    }

    // Also check that forAll works.

    Set<ByteArray> keySet;
    for (uint32_t k : keys)
      keySet.add(toByteArray(k));

    db.forAll([&keySet](ByteArray const& key, ByteArray const&) { EXPECT_TRUE(keySet.remove(key)); });

    EXPECT_TRUE(keySet.empty());
  }

  size_t removeAll(BTreeDatabase& db, const List<uint32_t>& keys) {
    size_t totalRemoved = 0;
    for (uint32_t k : keys) {
      auto old = db.find(toByteArray(k));
      EXPECT_TRUE(!old || *old == genBlock(k));

      if (db.remove(toByteArray(k))) {
        EXPECT_FALSE((bool)db.find(toByteArray(k)));
        ++totalRemoved;
      }
    }
    return totalRemoved;
  }

  void testBTreeDatabase(size_t testCount, size_t writeRepeat, size_t randCount, size_t rollbackCount, size_t blockSize) {
    auto tmpFile = File::temporaryFile();
    auto finallyGuard = finally([&tmpFile]() { tmpFile->remove(); });

    Set<uint32_t> keySet;
    BTreeDatabase db("TestDB", 4);
    db.setAutoCommit(false);

    while (keySet.size() < testCount)
      keySet.add(Random::randUInt(0, MaxKey));

    List<uint32_t> keys;
    for (uint32_t k : keySet) {
      for (uint32_t j = 0; j < writeRepeat; ++j)
        keys.append(k);
    }

    db.setIndexCacheSize(0);
    db.setBlockSize(blockSize);
    db.setIODevice(tmpFile);
    db.open();

    // record writes/reads repeated writeRepeat times randomly each cycle
    Random::shuffle(keys);
    putAll(db, keys);

    EXPECT_EQ(db.recordCount(), testCount);

    Random::shuffle(keys);
    checkAll(db, keys);

    // Random reads/writes with randCount cycles...
    for (uint32_t i = 0; i < randCount; ++i) {
      List<uint32_t> keysTemp(keys.begin(), keys.begin() + keys.size() / 2);

      Random::shuffle(keysTemp);
      removeAll(db, keysTemp);

      Random::shuffle(keysTemp);
      putAll(db, keysTemp);

      Random::shuffle(keys);
      checkAll(db, keys);
    }

    db.commit();

    // Random reads/writes/rollbacks with rollbackCount cycles...
    for (uint32_t i = 0; i < rollbackCount ; ++i) {
      List<uint32_t> keysTemp(keys.begin(), keys.begin() + keys.size() / 2);
      Random::shuffle(keysTemp);

      removeAll(db, keysTemp);
      db.rollback();

      checkAll(db, keys);
    }

    EXPECT_EQ(db.totalBlockCount(), db.freeBlockCount() + db.indexBlockCount() + db.leafBlockCount());

    // Now testing closing and reading

    db.close();

    // Set the wrong value, should be set to correct value in open()
    db.setBlockSize(blockSize + 512);

    db.open();

    // Checking values...

    checkAll(db, keys);

    EXPECT_EQ(db.totalBlockCount(), db.freeBlockCount() + db.indexBlockCount() + db.leafBlockCount());

    // Removing all records...

    size_t totalRemoved = removeAll(db, keys);

    EXPECT_EQ(totalRemoved, testCount);

    EXPECT_EQ(db.totalBlockCount(), db.freeBlockCount() + db.indexBlockCount() + db.leafBlockCount());

    db.close();
  }
}

TEST(BTreeDatabaseTest, Consistency) {
  testBTreeDatabase(500, 3, 5, 5, 512);

  // Test a range of block sizes to make sure there are not off by one errors
  // in maximum index / leaf size calculations.
  for (size_t i = 0; i < 16; ++i)
    testBTreeDatabase(30, 2, 2, 2, 200 + i);
}

namespace {
  // Refuses every change while failing is set, like a full or broken disk.
  struct FailingBuffer : Buffer {
    void resize(StreamOffset size) override {
      check();
      Buffer::resize(size);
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
        throw IOException("Injected write failure");
    }

    bool failing = false;
  };

  void openInMemory(BTreeDatabase& db, IODevicePtr device) {
    db.setBlockSize(256);
    db.setAutoCommit(false);
    db.setIODevice(device);
    db.open();
  }
}

// Closing a database with enough free space also compacts it, which shortens
// the file first. After a failed write that must not happen: if the disk is
// still failing, the last commit would be lost.
TEST(BTreeDatabaseTest, CloseAfterFailedCommitKeepsTheLastCommit) {
  for (bool stillFailing : {true, false}) {
    SCOPED_TRACE(stillFailing);
    auto device = make_shared<FailingBuffer>();
    List<uint32_t> kept;

    {
      BTreeDatabase db("TestDB", 4);
      openInMemory(db, device);
      for (uint32_t k = 0; k < 600; ++k)
        db.insert(toByteArray(k), genBlock(k));
      db.commit();
      for (uint32_t k = 0; k < 600; ++k) {
        if (k % 3 == 0)
          db.remove(toByteArray(k));
        else
          kept.append(k);
      }
      db.commit();
      ASSERT_GT(db.freeBlockCount() * 20, db.totalBlockCount());
      ByteArray committed = device->data();

      for (uint32_t k = 1000; k < 1020; ++k)
        db.insert(toByteArray(k), genBlock(k));
      device->failing = true;
      EXPECT_THROW(db.commit(), IOException);
      device->failing = stillFailing;

      try {
        db.rollbackAndClose();
      } catch (IOException const&) {
        // Cutting the file back to its committed size can fail as well.
      }
      EXPECT_FALSE(db.isOpen());
      EXPECT_EQ(device->data().left(committed.size()), committed);
    }

    device->failing = false;
    BTreeDatabase db("TestDB", 4);
    openInMemory(db, device);
    checkAll(db, kept);
    EXPECT_EQ(db.recordCount(), kept.size());
    EXPECT_EQ(db.totalBlockCount(), db.freeBlockCount() + db.indexBlockCount() + db.leafBlockCount());
  }
}

TEST(BTreeDatabaseTest, Threading) {
  auto tmpFile = File::temporaryFile();
  auto finallyGuard = finally([&tmpFile]() { tmpFile->remove(); });

  BTreeDatabase db("TestDB", 4);
  db.setAutoCommit(false);
  db.setBlockSize(256);
  db.setIODevice(tmpFile);
  db.open();

  List<uint32_t> writeKeySet;
  List<uint32_t> deleteKeySet;

  while (writeKeySet.size() < 5000) {
    uint32_t key = Random::randu32();
    writeKeySet.append(key);
    if (Random::randf() > 0.3)
      deleteKeySet.append(key);
  }
  Random::shuffle(writeKeySet);

  {
    auto writer = Thread::invoke("databaseTestWriter",
        [&db, &writeKeySet]() {
          try {
            for (uint32_t k : writeKeySet) {
              ByteArray val = genBlock(k);
              db.insert(toByteArray(k), val);
              if (Random::randi32() % 23 == 0)
                db.commit();
            }
          } catch (std::exception const& e) {
            SCOPED_TRACE(outputException(e, true));
            FAIL();
          }
        });

    auto deleter = Thread::invoke("databaseTestDeleter",
        [&db, &deleteKeySet]() {
          try {
            for (uint32_t k : deleteKeySet) {
              db.remove(toByteArray(k));
              if (Random::randi32() % 23 == 0)
                db.commit();
            }
          } catch (std::exception const& e) {
            SCOPED_TRACE(outputException(e, true));
            FAIL();
          }
        });

    writer.finish();
    deleter.finish();

    db.close(false);
    tmpFile->open(IOMode::Read);
    db.open();

    EXPECT_EQ(db.totalBlockCount(), db.freeBlockCount() + db.indexBlockCount() + db.leafBlockCount());

    List<ThreadFunction<void>> readers;
    for (size_t i = 0; i < 5; ++i) {
      readers.append(Thread::invoke("databaseTestReader",
          [&db, &writeKeySet, &deleteKeySet]() {
            try {
              for (uint32_t k : writeKeySet) {
                if (auto res = db.find(toByteArray(k)))
                  EXPECT_TRUE(checkBlock(k, *res));
                else
                  EXPECT_TRUE(deleteKeySet.contains(k));
              }
            } catch (std::exception const& e) {
              SCOPED_TRACE(outputException(e, true));
              FAIL();
            }
          }));
    }
  }
}

namespace {
  uint32_t const TestBlockSize = 2048;
  uint32_t const HeaderSize = 512;
  size_t const RootSelectorBit = 32;
  size_t const RootInfoStart = 33;
  size_t const RootInfoSize = 17;

  ByteArray keyBytes(uint32_t k) {
    k = toBigEndian(k);
    return ByteArray((char*)(&k), sizeof(k));
  }

  uint32_t readFreeListHead(String const& path) {
    ByteArray file = File::readFile(path);
    DataStreamBuffer stream(std::move(file));
    stream.seek(RootSelectorBit);
    bool altRoot = false;
    stream.read(altRoot);
    stream.seek(RootInfoStart + (altRoot ? RootInfoSize : 0));
    return stream.read<uint32_t>();
  }

  void damageFreeListHead(String const& path) {
    uint32_t head = readFreeListHead(path);
    ASSERT_NE(head, (uint32_t)-1);
    auto file = File::open(path, IOMode::ReadWrite);
    file->writeFullAbsolute(HeaderSize + head * (StreamOffset)TestBlockSize, "XX", 2);
    file->close();
  }
}

// A world whose free list is damaged still opens and reads. The next save has
// to succeed after the list is rebuilt, or the open has to be refused.
TEST(BTreeDatabaseTest, DamagedFreeListSavesAgainOrRefusesToOpen) {
  auto tmpFile = File::temporaryFile();
  String path = tmpFile->deviceName();
  auto cleanup = finally([&]() {
    tmpFile.reset();
    if (File::exists(path))
      File::remove(path);
    if (File::exists(path + ".fail"))
      File::remove(path + ".fail");
  });

  BTreeDatabase db("TestDB", 4);
  db.setAutoCommit(false);
  db.setBlockSize(TestBlockSize);
  db.setIODevice(tmpFile);
  db.open();

  for (uint32_t k = 1; k <= 200; ++k) {
    ByteArray value(32, (char)(k % 251));
    db.insert(keyBytes(k), value);
  }
  db.commit();
  for (uint32_t k = 1; k <= 150; ++k)
    db.remove(keyBytes(k));
  db.commit();
  db.close(true);

  damageFreeListHead(path);

  tmpFile->open(IOMode::ReadWrite);
  bool opened = false;
  try {
    db.open();
    opened = true;
  } catch (std::exception const&) {
    opened = false;
  }

  ASSERT_TRUE(opened);

  auto kept = db.find(keyBytes(180));
  ASSERT_TRUE((bool)kept);
  EXPECT_EQ(*kept, ByteArray(32, (char)(180 % 251)));

  ByteArray added(32, (char)7);
  db.insert(keyBytes(900), added);
  ASSERT_NO_THROW(db.commit());
  db.close(true);

  tmpFile->open(IOMode::ReadWrite);
  db.open();
  auto stored = db.find(keyBytes(900));
  ASSERT_TRUE((bool)stored);
  EXPECT_EQ(*stored, added);
  EXPECT_EQ(db.totalBlockCount(), db.freeBlockCount() + db.indexBlockCount() + db.leafBlockCount());
  db.close(true);

  EXPECT_TRUE(File::exists(path + ".fail"));
}

