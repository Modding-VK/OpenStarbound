#pragma once

#include "StarGameTypes.hpp"
#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarMaybe.hpp"
#include "StarWorldRegionCoordinator.hpp"
#include "StarWorldRegionFakeStorage.hpp"
#include "StarWorldRegionOwner.hpp"
#include "StarWorldRegionStorageLoadShadow.hpp"

#include <cstdint>
#include <limits>

namespace Star {

// R1-BRIDGE BR-03 m25: captureRegionalSnapshots shadow — versioned
// WorldRegionSnapshot without WorldStorage / SQLite / .world. Read-only
// consume by WorldRegionOwnerIdentity (region + worldEpoch match).
struct WorldRegionVersionedSnapshot {
  uint64_t version = 0;
  uint64_t worldEpoch = 0;
  WorldRegionSnapshot snapshot;
};

struct WorldRegionRegionalSnapshotMetrics {
  uint64_t captures = 0;
  uint64_t captureFrames = 0;
  uint64_t stored = 0;
  uint64_t consumed = 0;
  uint64_t consumeRejected = 0;
  uint64_t captureRejected = 0;
};

class WorldRegionRegionalSnapshotShadow {
public:
  static constexpr bool WritesWorldStorage = false;
  static constexpr bool OpensSqlite = false;
  static constexpr bool TouchesWorldServer = false;
  static constexpr bool LoadsWorldStorageTiles = false;

  WorldRegionRegionalSnapshotShadow(WorldRegionPartition partition, WorldRegionFakeStorage& storage,
      WorldRegionStorageLoadShadow* loadShadow = nullptr)
    : m_partition(std::move(partition)), m_storage(storage), m_loadShadow(loadShadow) {}

  WorldRegionPartition const& partition() const { return m_partition; }
  WorldRegionRegionalSnapshotMetrics metrics() const { return m_metrics; }
  size_t storedCount() const { return m_versions.size(); }

  // Mirror WorldStorage::captureRegionalSnapshot for one region using
  // FakeStorage install + optional LoadShadow tokens for loadLevel.
  Maybe<WorldRegionSnapshot> captureRegion(Vec2U region, uint64_t step) {
    auto bounds = m_partition.regionBounds(region);
    if (!bounds)
      return {};
    WorldRegionSnapshot snapshot;
    snapshot.region = region;
    snapshot.captureStep = step;
    for (int64_t x = bounds->xMin(); x < bounds->xMax(); x += (int64_t)WorldSectorSize) {
      for (int64_t y = bounds->yMin(); y < bounds->yMax(); y += (int64_t)WorldSectorSize) {
        Vec2U sector{(unsigned)(x / (int64_t)WorldSectorSize), (unsigned)(y / (int64_t)WorldSectorSize)};
        auto stamp = m_observation.watch(sector);
        if (!stamp) {
          m_observation.reset();
          ++m_metrics.captureRejected;
          return {};
        }
        WorldRegionSectorState state;
        state.sector = sector;
        state.incarnation = *stamp;
        state.loaded = m_storage.isInstalled(sector);
        if (state.loaded) {
          auto level = loadLevelFor(sector);
          state.loadLevel = static_cast<uint8_t>(level);
          state.generationLevel = level == WorldRegionSectorLoadLevel::None
              ? 0
              : (level >= WorldRegionSectorLoadLevel::Entities ? 4 : 1);
          state.contentRevision = contentRevisionFor(sector, level);
        }
        snapshot.sectors.append(state);
      }
    }
    ++m_metrics.captures;
    return snapshot;
  }

  // Mirror WorldStorage::captureRegionalSnapshots: regions touched by installed
  // sectors only; caps match coordinator/observation.
  Maybe<List<WorldRegionSnapshot>> captureRegionalSnapshots(uint64_t step) {
    m_observation.reset();
    HashMap<Vec2U, bool> regions;
    // Enumerate installed via probe of known tracked load-shadow + storage installs
    // by scanning demand from storage: FakeStorage has no iterator of keys only
    // through installedCount — use load-shadow tracked + explicit install map via
    // capture helpers. For m25, collect from a bounded scan of watched installs
    // recorded in m_installedIndex maintained by noteInstalled.
    for (auto const& entry : m_installedIndex) {
      Vec2U const& sector = entry.first;
      if (!m_storage.isInstalled(sector))
        continue;
      auto region = m_partition.regionForSector(sector);
      if (!region) {
        ++m_metrics.captureRejected;
        return {};
      }
      regions.set(*region, true);
      if (regions.size() > WorldRegionCoordinator::MaxRegions) {
        ++m_metrics.captureRejected;
        return {};
      }
    }
    if (regions.empty()) {
      ++m_metrics.captureFrames;
      return List<WorldRegionSnapshot>{};
    }
    List<WorldRegionSnapshot> snapshots;
    for (auto const& pair : regions.pairs()) {
      // Watch every sector in region bounds first (WorldStorage order).
      auto bounds = m_partition.regionBounds(pair.first);
      if (!bounds) {
        m_observation.reset();
        ++m_metrics.captureRejected;
        return {};
      }
      for (int64_t x = bounds->xMin(); x < bounds->xMax(); x += (int64_t)WorldSectorSize) {
        for (int64_t y = bounds->yMin(); y < bounds->yMax(); y += (int64_t)WorldSectorSize) {
          Vec2U sector{(unsigned)(x / (int64_t)WorldSectorSize), (unsigned)(y / (int64_t)WorldSectorSize)};
          if (!m_observation.watch(sector)) {
            m_observation.reset();
            ++m_metrics.captureRejected;
            return {};
          }
        }
      }
      auto snap = captureRegion(pair.first, step);
      if (!snap) {
        m_observation.reset();
        ++m_metrics.captureRejected;
        return {};
      }
      // captureRegion increments captures; frame path already counted per region —
      // adjust: captureRegion always ++captures which is correct.
      snapshots.append(std::move(*snap));
    }
    ++m_metrics.captureFrames;
    return snapshots;
  }

  // Track installs so captureRegionalSnapshots can discover regions without
  // iterating FakeStorage's private map.
  void noteInstalled(Vec2U sector) {
    if (m_storage.isInstalled(sector))
      m_installedIndex.set(sector, true);
  }

  size_t noteInstalledFromStorage(List<Vec2U> const& sectors) {
    size_t n = 0;
    for (auto const& sector : sectors) {
      if (m_storage.isInstalled(sector)) {
        m_installedIndex.set(sector, true);
        ++n;
      }
    }
    return n;
  }

  Maybe<uint64_t> storeVersioned(uint64_t worldEpoch, WorldRegionSnapshot snapshot) {
    if (m_nextVersion == 0)
      m_nextVersion = 1;
    if (m_nextVersion == std::numeric_limits<uint64_t>::max())
      return {};
    uint64_t version = m_nextVersion++;
    WorldRegionVersionedSnapshot entry;
    entry.version = version;
    entry.worldEpoch = worldEpoch;
    entry.snapshot = std::move(snapshot);
    m_versions.set(version, std::move(entry));
    m_latestByRegion.set(m_versions.get(version).snapshot.region, version);
    ++m_metrics.stored;
    return version;
  }

  Maybe<WorldRegionVersionedSnapshot> getVersioned(uint64_t version) const {
    if (auto* entry = m_versions.ptr(version))
      return *entry;
    return {};
  }

  Maybe<WorldRegionVersionedSnapshot> latestForRegion(Vec2U region) const {
    if (auto* version = m_latestByRegion.ptr(region))
      return getVersioned(*version);
    return {};
  }

  // Read-only consume: owner.region + worldEpoch must match the stored entry.
  Maybe<WorldRegionSnapshot> consumeReadOnly(WorldRegionOwnerIdentity const& owner, uint64_t version) const {
    auto entry = getVersioned(version);
    if (!entry || entry->worldEpoch != owner.worldEpoch || entry->snapshot.region != owner.region) {
      ++m_metrics.consumeRejected;
      return {};
    }
    ++m_metrics.consumed;
    return entry->snapshot;
  }

  void clearObservations() { m_observation.reset(); }

private:
  WorldRegionSectorLoadLevel loadLevelFor(Vec2U const& sector) const {
    if (m_loadShadow)
      return m_loadShadow->loadLevel(sector);
    // Installed without load-shadow ⇒ treat as Entities (fully loaded token).
    return WorldRegionSectorLoadLevel::Entities;
  }

  uint64_t contentRevisionFor(Vec2U const& sector, WorldRegionSectorLoadLevel level) const {
    // Stable content token for m25: sector coords + load level ordinal.
    return (uint64_t(sector[0]) << 32) ^ (uint64_t(sector[1]) << 8) ^ uint64_t(static_cast<uint8_t>(level));
  }

  WorldRegionPartition m_partition;
  WorldRegionFakeStorage& m_storage;
  WorldRegionStorageLoadShadow* m_loadShadow = nullptr;
  WorldRegionObservation m_observation;
  HashMap<Vec2U, bool> m_installedIndex;
  HashMap<uint64_t, WorldRegionVersionedSnapshot> m_versions;
  HashMap<Vec2U, uint64_t> m_latestByRegion;
  uint64_t m_nextVersion = 1;
  mutable WorldRegionRegionalSnapshotMetrics m_metrics;
};

}
