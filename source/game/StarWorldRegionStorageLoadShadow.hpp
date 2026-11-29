#pragma once

#include "StarMap.hpp"
#include "StarWorldRegionFakeStorage.hpp"

#include <cstdint>

namespace Star {

// R1-BRIDGE BR-01 m25: FakeStorage ↔ SectorLoadLevel shadow tokens.
// Numeric values match SectorLoadLevel in StarWorldStorage.hpp
// (None/Tiles/Entities/Loaded) without including WorldStorage / SQLite.
enum class WorldRegionSectorLoadLevel : uint8_t {
  None = 0,
  Tiles = 1,
  Entities = 2,

  Loaded = 2
};

enum class WorldRegionStorageLoadResult {
  Applied,
  AlreadyAtLevel,
  SectorNotInstalled,
  Sealed,
  InvalidTarget
};

struct WorldRegionStorageLoadMetrics {
  uint64_t promotes = 0;
  uint64_t demotes = 0;
  uint64_t rejectedNotInstalled = 0;
};

// Cloud-safe adapter: install gate via WorldRegionFakeStorage; load-level
// tokens mirror WorldStorage::sectorLoadLevel without touching .world / m_db.
// Same surface flags as H2 IO-01 WorldGenerationFakeStorage.
class WorldRegionStorageLoadShadow {
public:
  static constexpr bool WritesWorldStorage = false;
  static constexpr bool OpensSqlite = false;
  static constexpr bool LoadsWorldStorageTiles = false;
  static constexpr bool InstallsTiles = false;

  explicit WorldRegionStorageLoadShadow(WorldRegionFakeStorage& storage) : m_storage(storage) {}

  WorldRegionFakeStorage& fakeStorage() { return m_storage; }
  WorldRegionFakeStorage const& fakeStorage() const { return m_storage; }

  WorldRegionFakeStorageInstallResult installSector(Vec2U const& sector) {
    return m_storage.installSector(sector);
  }

  WorldRegionFakeStorageInstallResult uninstallSector(Vec2U const& sector) {
    auto result = m_storage.uninstallSector(sector);
    if (result == WorldRegionFakeStorageInstallResult::Uninstalled)
      m_levels.remove(sector);
    return result;
  }

  WorldRegionSectorLoadLevel loadLevel(Vec2U const& sector) const {
    if (!m_storage.isInstalled(sector))
      return WorldRegionSectorLoadLevel::None;
    if (auto* level = m_levels.ptr(sector))
      return *level;
    return WorldRegionSectorLoadLevel::None;
  }

  WorldRegionStorageLoadResult promoteTo(Vec2U const& sector, WorldRegionSectorLoadLevel target) {
    if (m_sealed || m_storage.sealed())
      return WorldRegionStorageLoadResult::Sealed;
    if (target == WorldRegionSectorLoadLevel::None)
      return WorldRegionStorageLoadResult::InvalidTarget;
    if (!m_storage.isInstalled(sector)) {
      ++m_metrics.rejectedNotInstalled;
      return WorldRegionStorageLoadResult::SectorNotInstalled;
    }
    auto current = loadLevel(sector);
    auto curOrd = static_cast<uint8_t>(current);
    auto tgtOrd = static_cast<uint8_t>(target);
    if (tgtOrd < curOrd)
      return WorldRegionStorageLoadResult::InvalidTarget;
    if (tgtOrd == curOrd)
      return WorldRegionStorageLoadResult::AlreadyAtLevel;
    m_levels.set(sector, target);
    ++m_metrics.promotes;
    return WorldRegionStorageLoadResult::Applied;
  }

  WorldRegionStorageLoadResult demoteTo(Vec2U const& sector, WorldRegionSectorLoadLevel target) {
    if (m_sealed || m_storage.sealed())
      return WorldRegionStorageLoadResult::Sealed;
    if (!m_storage.isInstalled(sector)) {
      ++m_metrics.rejectedNotInstalled;
      return WorldRegionStorageLoadResult::SectorNotInstalled;
    }
    auto current = loadLevel(sector);
    auto curOrd = static_cast<uint8_t>(current);
    auto tgtOrd = static_cast<uint8_t>(target);
    if (tgtOrd > curOrd)
      return WorldRegionStorageLoadResult::InvalidTarget;
    if (tgtOrd == curOrd)
      return WorldRegionStorageLoadResult::AlreadyAtLevel;
    if (target == WorldRegionSectorLoadLevel::None)
      m_levels.remove(sector);
    else
      m_levels.set(sector, target);
    ++m_metrics.demotes;
    return WorldRegionStorageLoadResult::Applied;
  }

  void seal() {
    m_sealed = true;
    m_storage.seal();
  }

  bool sealed() const { return m_sealed || m_storage.sealed(); }

  WorldRegionStorageLoadMetrics metrics() const { return m_metrics; }

  size_t trackedCount() const { return m_levels.size(); }

private:
  WorldRegionFakeStorage& m_storage;
  HashMap<Vec2U, WorldRegionSectorLoadLevel> m_levels;
  WorldRegionStorageLoadMetrics m_metrics;
  bool m_sealed = false;
};

}
