#pragma once

#include "StarByteArray.hpp"
#include "StarHash.hpp"
#include "StarMap.hpp"
#include "StarVector.hpp"
#include "StarWorldGenerationMemoryPressure.hpp"
#include "StarWorldGenerationTasks.hpp"

#include <cstdint>
#include <optional>
#include <utility>

namespace Star {

// RAM-02 layer tags. Conceptual only: this cache never widens a product's
// validity and never substitutes a modified saved sector or live incarnation.
enum class WorldGenerationResidentProductKind : uint8_t {
  PrivateBaseTiles = 0,
  PureField = 1,
  CandidatePlan = 2,
  DecodeStaging = 3,
  StaticStructure = 4,
  LiveSnapshot = 5
};

enum class WorldGenerationProductCacheInvalidation : uint8_t {
  TemplateRevision = 0,
  TileRevision = 1,
  AssetGeneration = 2,
  All = 3
};

struct WorldGenerationProductRetentionLimits {
  bool enabled = false;
  size_t resumeBytes = 0;
  size_t softBytes = 0;
  size_t hardBytes = 0;
};

// Minimum resident key: product kind + sector + revisions + world partition.
// worldId separates multi-world fairness (RAM-03) without widening validity.
// Not a content hash, PreparedSector payload, or publish ticket.
struct WorldGenerationProductRevisionKey {
  WorldGenerationResidentProductKind kind = WorldGenerationResidentProductKind::PrivateBaseTiles;
  Vec2U sector{};
  uint64_t templateRevision = 0;
  uint64_t tileRevision = 0;
  uint64_t assetGeneration = 0;
  uint64_t worldId = 0;

  bool operator==(WorldGenerationProductRevisionKey const& other) const {
    return kind == other.kind
        && sector == other.sector
        && templateRevision == other.templateRevision
        && tileRevision == other.tileRevision
        && assetGeneration == other.assetGeneration
        && worldId == other.worldId;
  }
  bool operator!=(WorldGenerationProductRevisionKey const& other) const { return !(*this == other); }
};

template <>
struct hash<WorldGenerationProductRevisionKey> {
  size_t operator()(WorldGenerationProductRevisionKey const& key) const {
    size_t h = hash<WorldGenerationResidentProductKind>()(key.kind);
    hashCombine(h, hash<Vec2U>()(key.sector));
    hashCombine(h, hash<uint64_t>()(key.templateRevision));
    hashCombine(h, hash<uint64_t>()(key.tileRevision));
    hashCombine(h, hash<uint64_t>()(key.assetGeneration));
    hashCombine(h, hash<uint64_t>()(key.worldId));
    return h;
  }
};

struct WorldGenerationProductCacheEntry {
  size_t retainedBytes = 0;
  uint64_t insertionSequence = 0;
  uint64_t lastAccessSequence = 0;
  WorldGenerationMemoryDemand demand = WorldGenerationMemoryDemand::Speculative;
  uint32_t benefit = 0;
  uint32_t activeConsumers = 0;
  // Opaque resident payload beyond size accounting (RAM-02 beyond first shadow).
  // Empty + hasPayload=false keeps the size-only first-milestone path.
  ByteArray payload;
  uint64_t contentToken = 0;
  bool hasPayload = false;
  // 0 = no clock TTL. When expiresAtMs != 0, offer is expired at nowMs >= expiresAtMs.
  uint64_t expiresAtMs = 0;
};

inline bool productCacheOfferExpired(WorldGenerationProductCacheEntry const& entry, uint64_t nowMs) {
  if (entry.expiresAtMs == 0)
    return false;
  return nowMs >= entry.expiresAtMs;
}

// Opt-in private product/revision cache with retention (RAM-03), consumer reuse
// (RAM-05), opaque payloads (RAM-02), multi-world fairness and external pressure.
// Owner-thread only unless the caller synchronizes externally. Hit requires exact
// key equality. Active consumers are never evicted. Soft/hard byte limits drain
// speculative/cheap residents first and use hysteresis so a soft drain does not
// immediately re-admit the same speculation.
class WorldGenerationProductRevisionCache {
public:
  explicit WorldGenerationProductRevisionCache(size_t maxEntries = 64,
      WorldGenerationProductRetentionLimits retention = {})
    : m_maxEntries(maxEntries ? maxEntries : 1), m_retention(retention) {
    if (m_retention.enabled) {
      if (m_retention.hardBytes < m_retention.softBytes
          || m_retention.softBytes < m_retention.resumeBytes
          || m_retention.hardBytes == 0)
        m_retention.enabled = false;
    }
  }

  size_t maxEntries() const { return m_maxEntries; }
  size_t size() const { return m_entries.size(); }
  size_t retainedBytes() const { return m_retainedBytes; }
  uint64_t hits() const { return m_hits; }
  uint64_t misses() const { return m_misses; }
  uint64_t evictions() const { return m_evictions; }
  uint64_t invalidations() const { return m_invalidations; }
  uint64_t retentionDrains() const { return m_retentionDrains; }
  uint64_t refusedInserts() const { return m_refusedInserts; }
  uint64_t externalPressureDrains() const { return m_externalPressureDrains; }
  uint64_t worldClosures() const { return m_worldClosures; }
  bool retentionEnabled() const { return m_retention.enabled; }
  bool softPressureLatched() const { return m_softPressureLatched; }

  size_t worldRetainedBytes(uint64_t worldId) const {
    size_t total = 0;
    for (auto const& pair : m_entries) {
      if (pair.first.worldId == worldId)
        total += pair.second.retainedBytes;
    }
    return total;
  }

  size_t distinctWorldCount() const {
    // Small resident sets: linear scan is enough for shadow fairness.
    List<uint64_t> seen;
    for (auto const& pair : m_entries) {
      bool found = false;
      for (auto id : seen) {
        if (id == pair.first.worldId) {
          found = true;
          break;
        }
      }
      if (!found)
        seen.append(pair.first.worldId);
    }
    return seen.size();
  }

  bool contains(WorldGenerationProductRevisionKey const& key) const {
    return m_entries.contains(key);
  }

  std::optional<WorldGenerationProductCacheEntry> find(WorldGenerationProductRevisionKey const& key) {
    if (auto* entry = m_entries.ptr(key)) {
      entry->lastAccessSequence = ++m_sequence;
      ++m_hits;
      return *entry;
    }
    ++m_misses;
    return std::nullopt;
  }

  std::optional<WorldGenerationProductCacheEntry> find(WorldGenerationProductRevisionKey const& key) const {
    if (auto* entry = m_entries.ptr(key)) {
      ++m_hits;
      return *entry;
    }
    ++m_misses;
    return std::nullopt;
  }

  // Clock TTL purge-on-access (fake nowMs; expiresAtMs==0 never expires).
  std::optional<WorldGenerationProductCacheEntry> find(WorldGenerationProductRevisionKey const& key,
      uint64_t nowMs) {
    if (auto* entry = m_entries.ptr(key)) {
      if (productCacheOfferExpired(*entry, nowMs)) {
        if (entry->activeConsumers == 0) {
          m_retainedBytes -= entry->retainedBytes;
          m_entries.remove(key);
          ++m_invalidations;
          updateSoftLatch();
        }
        ++m_misses;
        return std::nullopt;
      }
      entry->lastAccessSequence = ++m_sequence;
      ++m_hits;
      return *entry;
    }
    ++m_misses;
    return std::nullopt;
  }

  // Size-only resident (first milestone). Prefer insertPayload when bytes exist.
  bool insert(WorldGenerationProductRevisionKey const& key, size_t retainedBytes,
      WorldGenerationMemoryDemand demand = WorldGenerationMemoryDemand::Speculative,
      uint32_t benefit = 0, uint64_t expiresAtMs = 0) {
    ByteArray empty;
    return insertInternal(key, retainedBytes, demand, benefit, std::move(empty), false, 0, expiresAtMs);
  }

  // RAM-02 beyond first shadow: retain opaque product bytes with a content token.
  bool insertPayload(WorldGenerationProductRevisionKey const& key, ByteArray payload,
      WorldGenerationMemoryDemand demand = WorldGenerationMemoryDemand::Speculative,
      uint32_t benefit = 0, uint64_t expiresAtMs = 0) {
    size_t bytes = payload.size();
    if (bytes == 0)
      return false;
    uint64_t token = hashPayload(payload);
    return insertInternal(key, bytes, demand, benefit, std::move(payload), true, token, expiresAtMs);
  }

  // Drop expired unreferenced offers at nowMs. Active consumers KEEP (RAM-05).
  size_t drainExpiredOffers(uint64_t nowMs) {
    size_t drained = 0;
    List<WorldGenerationProductRevisionKey> doomed;
    for (auto const& pair : m_entries) {
      if (!productCacheOfferExpired(pair.second, nowMs))
        continue;
      if (pair.second.activeConsumers != 0)
        continue;
      doomed.append(pair.first);
    }
    for (auto const& key : doomed) {
      if (erase(key))
        ++drained;
    }
    return drained;
  }

  std::optional<ByteArray> payload(WorldGenerationProductRevisionKey const& key) const {
    if (auto* entry = m_entries.ptr(key)) {
      if (!entry->hasPayload)
        return std::nullopt;
      return entry->payload;
    }
    return std::nullopt;
  }

  uint64_t contentToken(WorldGenerationProductRevisionKey const& key) const {
    if (auto* entry = m_entries.ptr(key))
      return entry->contentToken;
    return 0;
  }

  bool acquireConsumer(WorldGenerationProductRevisionKey const& key) {
    if (auto* existing = m_entries.ptr(key)) {
      ++existing->activeConsumers;
      existing->lastAccessSequence = ++m_sequence;
      return true;
    }
    return false;
  }

  // Dropping a consumer never discards a still-referenced resident (RAM-05).
  bool releaseConsumer(WorldGenerationProductRevisionKey const& key) {
    if (auto* existing = m_entries.ptr(key)) {
      if (existing->activeConsumers == 0)
        return false;
      --existing->activeConsumers;
      return true;
    }
    return false;
  }

  bool erase(WorldGenerationProductRevisionKey const& key) {
    if (auto* existing = m_entries.ptr(key)) {
      if (existing->activeConsumers != 0)
        return false;
      m_retainedBytes -= existing->retainedBytes;
      m_entries.remove(key);
      ++m_invalidations;
      updateSoftLatch();
      return true;
    }
    return false;
  }

  size_t invalidate(WorldGenerationProductCacheInvalidation kind, uint64_t liveValue) {
    size_t removed = 0;
    List<WorldGenerationProductRevisionKey> doomed;
    for (auto const& pair : m_entries) {
      bool drop = false;
      switch (kind) {
        case WorldGenerationProductCacheInvalidation::TemplateRevision:
          drop = pair.first.templateRevision != liveValue;
          break;
        case WorldGenerationProductCacheInvalidation::TileRevision:
          drop = pair.first.tileRevision != liveValue;
          break;
        case WorldGenerationProductCacheInvalidation::AssetGeneration:
          drop = pair.first.assetGeneration != liveValue;
          break;
        case WorldGenerationProductCacheInvalidation::All:
          drop = true;
          break;
      }
      if (drop && pair.second.activeConsumers == 0)
        doomed.append(pair.first);
    }
    for (auto const& key : doomed) {
      if (erase(key))
        ++removed;
    }
    return removed;
  }

  void clear() {
    List<WorldGenerationProductRevisionKey> doomed;
    for (auto const& pair : m_entries) {
      if (pair.second.activeConsumers == 0)
        doomed.append(pair.first);
    }
    for (auto const& key : doomed)
      erase(key);
    if (m_entries.empty())
      ++m_invalidations;
    updateSoftLatch();
  }

  // RAM-03: reclaim toward an external (RSS-like) ceiling without measuring RSS.
  // Drains unpinned residents until retainedBytes <= maxRetainedBytes.
  size_t applyExternalPressure(size_t maxRetainedBytes) {
    size_t drained = 0;
    while (m_retainedBytes > maxRetainedBytes) {
      if (!evictVictim(false))
        break;
      ++drained;
      ++m_externalPressureDrains;
      ++m_retentionDrains;
    }
    updateSoftLatch();
    return drained;
  }

  // RAM-05: drop unreferenced residents for one logical world on close.
  size_t closeWorld(uint64_t worldId) {
    size_t removed = 0;
    List<WorldGenerationProductRevisionKey> doomed;
    for (auto const& pair : m_entries) {
      if (pair.first.worldId == worldId && pair.second.activeConsumers == 0)
        doomed.append(pair.first);
    }
    for (auto const& key : doomed) {
      if (erase(key))
        ++removed;
    }
    if (removed)
      ++m_worldClosures;
    return removed;
  }

  // RAM-05: process teardown — drop every unreferenced resident.
  size_t flushProcess() {
    size_t before = m_entries.size();
    clear();
    return before >= m_entries.size() ? before - m_entries.size() : 0;
  }

  static uint64_t hashPayload(ByteArray const& bytes) {
    uint64_t h = 14695981039346656037ull;
    char const* p = bytes.ptr();
    size_t n = bytes.size();
    for (size_t i = 0; i < n; ++i) {
      h ^= (uint8_t)p[i];
      h *= 1099511628211ull;
    }
    return h ? h : 1;
  }

private:
  bool insertInternal(WorldGenerationProductRevisionKey const& key, size_t retainedBytes,
      WorldGenerationMemoryDemand demand, uint32_t benefit, ByteArray payload, bool hasPayload,
      uint64_t contentToken, uint64_t expiresAtMs = 0) {
    if (retainedBytes == 0)
      return false;
    if (auto* existing = m_entries.ptr(key)) {
      m_retainedBytes -= existing->retainedBytes;
      existing->retainedBytes = retainedBytes;
      existing->demand = demand;
      existing->benefit = benefit;
      existing->insertionSequence = ++m_sequence;
      existing->lastAccessSequence = existing->insertionSequence;
      existing->hasPayload = hasPayload;
      existing->payload = std::move(payload);
      existing->contentToken = contentToken;
      existing->expiresAtMs = expiresAtMs;
      m_retainedBytes += retainedBytes;
      drainToLimits();
      return true;
    }
    if (m_retention.enabled && m_softPressureLatched
        && demand == WorldGenerationMemoryDemand::Speculative
        && m_retainedBytes + retainedBytes > m_retention.resumeBytes) {
      ++m_refusedInserts;
      return false;
    }
    while (m_entries.size() >= m_maxEntries) {
      if (!evictVictim(false)) {
        ++m_refusedInserts;
        return false;
      }
    }
    if (m_retention.enabled && m_retainedBytes + retainedBytes > m_retention.hardBytes) {
      while (m_retainedBytes + retainedBytes > m_retention.hardBytes) {
        if (!evictVictim(false)) {
          ++m_refusedInserts;
          return false;
        }
      }
    }
    WorldGenerationProductCacheEntry entry;
    entry.retainedBytes = retainedBytes;
    entry.insertionSequence = ++m_sequence;
    entry.lastAccessSequence = entry.insertionSequence;
    entry.demand = demand;
    entry.benefit = benefit;
    entry.hasPayload = hasPayload;
    entry.payload = std::move(payload);
    entry.contentToken = contentToken;
    entry.expiresAtMs = expiresAtMs;
    m_entries.add(key, entry);
    m_retainedBytes += retainedBytes;
    drainToLimits();
    return true;
  }

  static int demandRank(WorldGenerationMemoryDemand demand) {
    switch (demand) {
      case WorldGenerationMemoryDemand::Visible: return 3;
      case WorldGenerationMemoryDemand::Dependency: return 2;
      case WorldGenerationMemoryDemand::Speculative: return 1;
      default: return 0;
    }
  }

  bool betterVictim(WorldGenerationProductRevisionKey const& candidateKey,
      WorldGenerationProductCacheEntry const& candidate,
      WorldGenerationProductRevisionKey const& incumbentKey,
      WorldGenerationProductCacheEntry const& incumbent) const {
    // Multi-world fairness: prefer draining worlds above their fair share.
    size_t worlds = distinctWorldCount();
    if (worlds > 1) {
      size_t fairShare = m_retainedBytes / worlds;
      size_t candBytes = worldRetainedBytes(candidateKey.worldId);
      size_t incBytes = worldRetainedBytes(incumbentKey.worldId);
      bool candOver = candBytes > fairShare;
      bool incOver = incBytes > fairShare;
      if (candOver != incOver)
        return candOver;
    }
    if (demandRank(candidate.demand) != demandRank(incumbent.demand))
      return demandRank(candidate.demand) < demandRank(incumbent.demand);
    if (candidate.benefit != incumbent.benefit)
      return candidate.benefit < incumbent.benefit;
    return candidate.lastAccessSequence < incumbent.lastAccessSequence;
  }

  // softOnly: drain speculation first so visible/dependency residents are not
  // oscillated by soft pressure (RAM-03 hysteresis contract).
  bool evictVictim(bool softOnly) {
    if (m_entries.empty())
      return false;
    WorldGenerationProductRevisionKey victimKey;
    WorldGenerationProductCacheEntry const* victim = nullptr;
    for (auto const& pair : m_entries) {
      if (pair.second.activeConsumers != 0)
        continue;
      if (softOnly && pair.second.demand != WorldGenerationMemoryDemand::Speculative)
        continue;
      if (!victim || betterVictim(pair.first, pair.second, victimKey, *victim)) {
        victimKey = pair.first;
        victim = &pair.second;
      }
    }
    if (!victim)
      return false;
    m_retainedBytes -= victim->retainedBytes;
    m_entries.remove(victimKey);
    ++m_evictions;
    updateSoftLatch();
    return true;
  }

  void drainToLimits() {
    if (!m_retention.enabled)
      return;
    if (m_retainedBytes > m_retention.softBytes) {
      m_softPressureLatched = true;
      while (m_retainedBytes > m_retention.softBytes) {
        if (!evictVictim(true))
          break;
        ++m_retentionDrains;
      }
    }
    updateSoftLatch();
  }

  void updateSoftLatch() {
    if (!m_retention.enabled) {
      m_softPressureLatched = false;
      return;
    }
    if (m_retainedBytes <= m_retention.resumeBytes)
      m_softPressureLatched = false;
    else if (m_retainedBytes > m_retention.softBytes)
      m_softPressureLatched = true;
  }

  size_t m_maxEntries = 1;
  size_t m_retainedBytes = 0;
  WorldGenerationProductRetentionLimits m_retention;
  bool m_softPressureLatched = false;
  mutable uint64_t m_sequence = 0;
  mutable uint64_t m_hits = 0;
  mutable uint64_t m_misses = 0;
  uint64_t m_evictions = 0;
  uint64_t m_invalidations = 0;
  uint64_t m_retentionDrains = 0;
  uint64_t m_refusedInserts = 0;
  uint64_t m_externalPressureDrains = 0;
  uint64_t m_worldClosures = 0;
  HashMap<WorldGenerationProductRevisionKey, WorldGenerationProductCacheEntry> m_entries;
};

}
