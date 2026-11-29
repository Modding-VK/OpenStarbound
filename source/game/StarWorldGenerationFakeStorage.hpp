#pragma once

#include "StarByteArray.hpp"
#include "StarHash.hpp"
#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarVector.hpp"

#include <cstdint>
#include <optional>

namespace Star {

// IO-01 m75 cloud-safe: in-memory sector bytes keyed by world/storage epoch.
// Never opens SQLite, never calls WorldStorage, never installs tiles.
struct WorldGenerationFakeStorageKey {
  uint64_t worldEpoch = 0;
  uint64_t storageEpoch = 0;
  Vec2U sector{};

  bool operator==(WorldGenerationFakeStorageKey const& other) const {
    return worldEpoch == other.worldEpoch && storageEpoch == other.storageEpoch
        && sector == other.sector;
  }
};

template <>
struct hash<WorldGenerationFakeStorageKey> {
  size_t operator()(WorldGenerationFakeStorageKey const& key) const {
    size_t h = hash<uint64_t>()(key.worldEpoch);
    hashCombine(h, hash<uint64_t>()(key.storageEpoch));
    hashCombine(h, hash<Vec2U>()(key.sector));
    return h;
  }
};

class WorldGenerationFakeStorage {
public:
  // T1/T2 surface: cloud-safe shadow never installs, never opens SQLite, never
  // calls WorldStorage::loadSector*.
  static constexpr bool InstallsTiles = false;
  static constexpr bool WritesWorldStorage = false;
  static constexpr bool OpensSqlite = false;
  static constexpr bool LoadsWorldStorageTiles = false;

  uint64_t storageEpoch() const { return m_storageEpoch; }
  size_t size() const { return m_entries.size(); }
  uint64_t writes() const { return m_writes; }
  uint64_t misses() const { return m_misses; }

  // Absence is explicit: nullopt, not an error. Does not touch WorldStorage.
  std::optional<ByteArray> get(uint64_t worldEpoch, Vec2U sector) const {
    WorldGenerationFakeStorageKey key{worldEpoch, m_storageEpoch, sector};
    if (auto* bytes = m_entries.ptr(key))
      return *bytes;
    ++m_misses;
    return std::nullopt;
  }

  bool put(uint64_t worldEpoch, Vec2U sector, ByteArray bytes) {
    if (bytes.empty())
      return false;
    WorldGenerationFakeStorageKey key{worldEpoch, m_storageEpoch, sector};
    if (auto* existing = m_entries.ptr(key)) {
      *existing = std::move(bytes);
    } else {
      m_entries.add(key, std::move(bytes));
    }
    ++m_writes;
    return true;
  }

  // Simulate a later save write that invalidates prior decode identities.
  uint64_t bumpStorageEpoch() {
    ++m_storageEpoch;
    return m_storageEpoch;
  }

  size_t eraseWorld(uint64_t worldEpoch) {
    size_t removed = 0;
    List<WorldGenerationFakeStorageKey> doomed;
    for (auto const& pair : m_entries) {
      if (pair.first.worldEpoch == worldEpoch)
        doomed.append(pair.first);
    }
    for (auto const& key : doomed) {
      m_entries.remove(key);
      ++removed;
    }
    return removed;
  }

  void clear() {
    m_entries.clear();
    m_misses = 0;
    m_writes = 0;
  }

private:
  uint64_t m_storageEpoch = 1;
  mutable uint64_t m_misses = 0;
  uint64_t m_writes = 0;
  HashMap<WorldGenerationFakeStorageKey, ByteArray> m_entries;
};

}
