#pragma once

#include <optional>

#include "StarOrderedMap.hpp"
#include "StarBlockAllocator.hpp"

namespace Star {

template <typename OrderedMapType>
class LruCacheBase {
public:
  typedef typename OrderedMapType::key_type Key;
  typedef typename OrderedMapType::mapped_type Value;

  typedef function<Value(Key const&)> ProducerFunction;

  LruCacheBase(size_t maxSize = 256);

  // Max size cannot be zero, it will be clamped to at least 1 in order to hold
  // the most recent element returned by get.
  size_t maxSize() const;
  void setMaxSize(size_t maxSize);

  size_t currentSize() const;
  size_t allocatorStorageBytes() const { return m_map ? m_map->allocatorStorageBytes() : 0; }

  List<Key> keys() const;
  List<Value> values() const;

  // If the value is in the cache, returns a pointer to it and marks it as
  // accessed, otherwise returns nullptr.
  Value* ptr(Key const& key);

  // Put the given value into the cache.
  void set(Key const& key, Value value);
  // Removes the given value from the cache.  If found and removed, returns
  // true.
  bool remove(Key const& key);

  // Remove all key / value pairs matching a filter.
  void removeWhere(function<bool(Key const&, Value&)> filter);

  // If the value for the key is not found in the cache, produce it with the
  // given producer.  Producer shold take the key as an argument and return the
  // value.
  template <typename Producer>
  Value& get(Key const& key, Producer producer);

  // Clear all cached entries.
  void clear();

private:
  OrderedMapType& storage();

  // Created by the first insertion. A map with a BlockAllocator can reserve a
  // whole block as soon as it is constructed: MSVC's std::list allocates its
  // sentinel node there. A cache that is never used must not pay for that.
  std::optional<OrderedMapType> m_map;
  size_t m_maxSize;
};

template <typename Key, typename Value, typename Compare = std::less<Key>, typename Allocator = BlockAllocator<pair<Key const, Value>, 1024>>
using LruCache = LruCacheBase<OrderedMap<Key, Value, Compare, Allocator>>;

template <typename Key, typename Value, typename Hash = Star::hash<Key>, typename Equals = std::equal_to<Key>, typename Allocator = BlockAllocator<pair<Key const, Value>, 1024>>
using HashLruCache = LruCacheBase<OrderedHashMap<Key, Value, Hash, Equals, Allocator>>;

// For owners that keep many caches of a few entries each. The default block
// holds 1024 entries, and a cache that is used once keeps a whole block.
template <typename Key, typename Value>
using SmallHashLruCache = HashLruCache<Key, Value, Star::hash<Key>, std::equal_to<Key>, BlockAllocator<pair<Key const, Value>, 32>>;

template <typename OrderedMapType>
LruCacheBase<OrderedMapType>::LruCacheBase(size_t maxSize) {
  setMaxSize(maxSize);
}

template <typename OrderedMapType>
size_t LruCacheBase<OrderedMapType>::maxSize() const {
  return m_maxSize;
}

template <typename OrderedMapType>
void LruCacheBase<OrderedMapType>::setMaxSize(size_t maxSize) {
  m_maxSize = max<size_t>(maxSize, 1);

  while (currentSize() > m_maxSize)
    m_map->removeFirst();
}

template <typename OrderedMapType>
size_t LruCacheBase<OrderedMapType>::currentSize() const {
  return m_map ? m_map->size() : 0;
}

template <typename OrderedMapType>
auto LruCacheBase<OrderedMapType>::keys() const -> List<Key> {
  return m_map ? m_map->keys() : List<Key>();
}

template <typename OrderedMapType>
auto LruCacheBase<OrderedMapType>::values() const -> List<Value> {
  return m_map ? m_map->values() : List<Value>();
}

template <typename OrderedMapType>
auto LruCacheBase<OrderedMapType>::ptr(Key const& key) -> Value * {
  if (!m_map)
    return nullptr;
  auto i = m_map->find(key);
  if (i == m_map->end())
    return nullptr;
  i = m_map->toBack(i);
  return &i->second;
}

template <typename OrderedMapType>
void LruCacheBase<OrderedMapType>::set(Key const& key, Value value) {
  auto& map = storage();
  auto i = map.find(key);
  if (i == map.end()) {
    map.add(key, std::move(value));
  } else {
    i->second = std::move(value);
    map.toBack(i);
  }
}

template <typename OrderedMapType>
bool LruCacheBase<OrderedMapType>::remove(Key const& key) {
  return m_map && m_map->remove(key);
}

template <typename OrderedMapType>
void LruCacheBase<OrderedMapType>::removeWhere(function<bool(Key const&, Value&)> filter) {
  if (!m_map)
    return;
  eraseWhere(*m_map, [&filter](auto& p) {
      return filter(p.first, p.second);
    });
}

template <typename OrderedMapType>
template <typename Producer>
auto LruCacheBase<OrderedMapType>::get(Key const& key, Producer producer) -> Value & {
  auto& map = storage();
  auto i = map.find(key);
  if (i == map.end()) {
    while (map.size() > m_maxSize - 1)
      map.removeFirst();
    i = map.insert({key, producer(key)}).first;
  } else {
    i = map.toBack(i);
  }

  return i->second;
}

template <typename OrderedMapType>
void LruCacheBase<OrderedMapType>::clear() {
  if (m_map)
    m_map->clear();
}

template <typename OrderedMapType>
OrderedMapType& LruCacheBase<OrderedMapType>::storage() {
  if (!m_map)
    m_map.emplace();
  return *m_map;
}

}
