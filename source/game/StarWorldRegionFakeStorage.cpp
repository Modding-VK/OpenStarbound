#include "StarWorldRegionFakeStorage.hpp"

#include <algorithm>

namespace Star {

WorldRegionFakeStorageInstallResult WorldRegionFakeStorage::installSector(Vec2U const& sector) {
  if (m_sealed)
    return WorldRegionFakeStorageInstallResult::Sealed;
  if (auto existing = m_installed.ptr(sector)) {
    if (*existing)
      return WorldRegionFakeStorageInstallResult::AlreadyInstalled;
  }
  m_installed[sector] = true;
  ++m_metrics.installs;
  return WorldRegionFakeStorageInstallResult::Installed;
}

WorldRegionFakeStorageInstallResult WorldRegionFakeStorage::uninstallSector(Vec2U const& sector) {
  if (m_sealed)
    return WorldRegionFakeStorageInstallResult::Sealed;
  auto ptr = m_installed.ptr(sector);
  if (!ptr || !*ptr)
    return WorldRegionFakeStorageInstallResult::NotInstalled;
  *ptr = false;
  ++m_metrics.uninstalls;
  return WorldRegionFakeStorageInstallResult::Uninstalled;
}

bool WorldRegionFakeStorage::isInstalled(Vec2U const& sector) const {
  auto ptr = m_installed.ptr(sector);
  return ptr && *ptr;
}

size_t WorldRegionFakeStorage::installedCount() const {
  size_t count = 0;
  for (auto const& entry : m_installed.pairs()) {
    if (entry.second)
      ++count;
  }
  return count;
}

List<Vec2U> WorldRegionFakeStorage::installedSectors() const {
  List<Vec2U> out;
  for (auto const& entry : m_installed.pairs()) {
    if (entry.second)
      out.append(entry.first);
  }
  std::sort(out.begin(), out.end(), [](Vec2U const& a, Vec2U const& b) {
    if (a[0] != b[0])
      return a[0] < b[0];
    return a[1] < b[1];
  });
  return out;
}

void WorldRegionFakeStorage::seal() {
  m_sealed = true;
}

bool WorldRegionFakeStorage::sealed() const {
  return m_sealed;
}

WorldRegionFakeStorageMetrics WorldRegionFakeStorage::metrics() const {
  return m_metrics;
}

}
