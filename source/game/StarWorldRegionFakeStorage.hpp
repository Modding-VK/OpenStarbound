#pragma once

#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarMaybe.hpp"
#include "StarVector.hpp"

namespace Star {

// REG-01 m100 apoio: install de setores in-memory. Sem WorldStorage / .world /
// SQLite. Gate opcional no Runtime: Tiles/Entities exigem setor instalado.
enum class WorldRegionFakeStorageInstallResult {
  Installed,
  AlreadyInstalled,
  Uninstalled,
  NotInstalled,
  Sealed
};

struct WorldRegionFakeStorageMetrics {
  uint64_t installs = 0;
  uint64_t uninstalls = 0;
};

class WorldRegionFakeStorage {
public:
  WorldRegionFakeStorageInstallResult installSector(Vec2U const& sector);
  WorldRegionFakeStorageInstallResult uninstallSector(Vec2U const& sector);
  bool isInstalled(Vec2U const& sector) const;
  size_t installedCount() const;
  // Active installs only (value true). Deterministic order: x then y.
  List<Vec2U> installedSectors() const;
  void seal();
  bool sealed() const;
  WorldRegionFakeStorageMetrics metrics() const;

private:
  HashMap<Vec2U, bool> m_installed;
  WorldRegionFakeStorageMetrics m_metrics;
  bool m_sealed = false;
};

}
