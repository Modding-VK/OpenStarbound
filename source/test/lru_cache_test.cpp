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

TEST(LruCacheTest, ProducerFailureLeavesTheCacheUsable) {
  Lru cache(4);
  EXPECT_THROW(cache.get(1, [](int) -> int { throw std::runtime_error("producer"); }), std::runtime_error);
  EXPECT_EQ(cache.currentSize(), 0u);
  EXPECT_EQ(cache.get(1, twice), 2);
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
