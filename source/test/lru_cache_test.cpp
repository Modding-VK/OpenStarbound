#include "StarLruCache.hpp"
#include "StarTtlCache.hpp"

#include <stdexcept>

#include "gtest/gtest.h"

using namespace Star;

namespace {

using Lru = HashLruCache<int, int>;

int twice(int key) {
  return key * 2;
}

}

TEST(LruCacheTest, ReservesNothingUntilTheFirstInsertion) {
  Lru cache(4);
  EXPECT_EQ(cache.allocatorStorageBytes(), 0u);

  cache.setMaxSize(2);
  cache.clear();
  cache.removeWhere([](int const&, int&) { return true; });
  EXPECT_FALSE(cache.remove(1));
  EXPECT_EQ(cache.ptr(1), nullptr);
  EXPECT_EQ(cache.currentSize(), 0u);
  EXPECT_TRUE(cache.keys().empty());
  EXPECT_TRUE(cache.values().empty());
  Lru copy(cache);
  EXPECT_EQ(cache.allocatorStorageBytes(), 0u);
  EXPECT_EQ(copy.allocatorStorageBytes(), 0u);

  EXPECT_EQ(cache.get(1, twice), 2);
  EXPECT_GT(cache.allocatorStorageBytes(), 0u);
  EXPECT_EQ(copy.currentSize(), 0u);
}

TEST(LruCacheTest, EvictsTheLeastRecentlyUsedEntry) {
  Lru cache(2);
  cache.get(1, twice);
  cache.get(2, twice);
  EXPECT_NE(cache.ptr(1), nullptr);
  cache.get(3, twice);
  EXPECT_EQ(cache.keys(), (List<int>{1, 3}));

  cache.setMaxSize(1);
  EXPECT_EQ(cache.keys(), (List<int>{3}));
  EXPECT_EQ(cache.maxSize(), 1u);
}

TEST(LruCacheTest, CanBeUsedAgainAfterClear) {
  Lru cache(4);
  cache.set(1, 10);
  cache.set(1, 11);
  EXPECT_EQ(cache.values(), (List<int>{11}));
  cache.clear();
  EXPECT_EQ(cache.currentSize(), 0u);
  EXPECT_EQ(cache.ptr(1), nullptr);
  EXPECT_EQ(cache.get(1, twice), 2);
}

TEST(LruCacheTest, CopiesAreIndependent) {
  Lru cache(4);
  cache.set(1, 10);
  Lru copy(cache);
  copy.set(1, 20);
  copy.set(2, 30);
  EXPECT_EQ(cache.values(), (List<int>{10}));
  cache = copy;
  copy.clear();
  EXPECT_EQ(cache.values(), (List<int>{20, 30}));
  cache = Lru(4);
  EXPECT_EQ(cache.currentSize(), 0u);
}

// What a moved-from cache still holds is not specified, so these tests only
// require that it can be used again without changing the other cache.
TEST(LruCacheTest, MovingAnEmptyCacheReservesNothing) {
  Lru source(2);
  Lru moved(std::move(source));
  EXPECT_EQ(moved.maxSize(), 2u);
  EXPECT_EQ(moved.currentSize(), 0u);
  EXPECT_EQ(moved.allocatorStorageBytes(), 0u);

  Lru assigned(8);
  assigned.set(1, 10);
  assigned = std::move(moved);
  EXPECT_EQ(assigned.maxSize(), 2u);
  EXPECT_EQ(assigned.currentSize(), 0u);
  EXPECT_EQ(assigned.ptr(1), nullptr);

  EXPECT_EQ(source.get(3, twice), 6);
  EXPECT_EQ(moved.get(4, twice), 8);
  EXPECT_EQ(assigned.currentSize(), 0u);
  EXPECT_EQ(assigned.get(5, twice), 10);
}

TEST(LruCacheTest, MovingACacheKeepsEntriesOrderAndLimit) {
  Lru source(3);
  for (int key : {1, 2, 3})
    source.get(key, twice);
  source.ptr(1);

  Lru moved(std::move(source));
  EXPECT_EQ(moved.keys(), (List<int>{2, 3, 1}));
  EXPECT_EQ(moved.values(), (List<int>{4, 6, 2}));
  source.clear();
  source.set(9, 90);
  EXPECT_EQ(moved.keys(), (List<int>{2, 3, 1}));

  Lru assigned(8);
  assigned.set(7, 70);
  assigned = std::move(moved);
  EXPECT_EQ(assigned.keys(), (List<int>{2, 3, 1}));
  moved.clear();
  moved.set(8, 80);
  EXPECT_EQ(assigned.keys(), (List<int>{2, 3, 1}));

  assigned.get(4, twice);
  EXPECT_EQ(assigned.maxSize(), 3u);
  EXPECT_EQ(assigned.keys(), (List<int>{3, 1, 4}));
  EXPECT_EQ(source.keys(), (List<int>{9}));
  EXPECT_EQ(moved.keys(), (List<int>{8}));
}

TEST(LruCacheTest, ProducerFailureLeavesTheCacheUsable) {
  Lru cache(4);
  EXPECT_THROW(cache.get(1, [](int) -> int { throw std::runtime_error("producer"); }), std::runtime_error);
  EXPECT_EQ(cache.currentSize(), 0u);
  EXPECT_EQ(cache.get(1, twice), 2);
}

TEST(LruCacheTest, SmallCacheReservesLessAndKeepsTheSameEntries) {
  // More entries than one small block holds, so eviction also spans blocks.
  Lru large(80);
  SmallHashLruCache<int, int> small(80);
  large.get(0, twice);
  small.get(0, twice);
  EXPECT_LT(small.allocatorStorageBytes() * 8, large.allocatorStorageBytes());

  for (int i = 0; i < 1000; ++i) {
    int key = (i * 37) % 131;
    EXPECT_EQ(small.get(key, twice), large.get(key, twice));
    if (i % 7 == 0)
      EXPECT_EQ(small.remove(i % 131), large.remove(i % 131));
  }
  EXPECT_EQ(small.keys(), large.keys());
  EXPECT_EQ(small.values(), large.values());
}

TEST(LruCacheTest, EmptyTtlCacheCanBeQueriedAndCleaned) {
  HashTtlCache<int, int> cache;
  cache.cleanup();
  cache.clear();
  EXPECT_EQ(cache.ptr(1), nullptr);
  EXPECT_FALSE(cache.remove(1));
  EXPECT_EQ(cache.get(1, twice), 2);
  EXPECT_EQ(cache.currentSize(), 1u);
}
