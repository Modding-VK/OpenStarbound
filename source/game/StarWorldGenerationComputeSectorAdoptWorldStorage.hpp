#pragma once

#include "StarWorldGenerationComputeSectorAdopt.hpp"
#include "StarWorldStorage.hpp"

namespace Star {

// Desktop / game host: validates sector coordinates against a live WorldStorage
// without mutating tiles. Used by the sector-adopt probe under Instalaveis assets.
class WorldStorageComputeSectorAdoptHost : public WorldGenerationComputeSectorAdoptHost {
public:
  explicit WorldStorageComputeSectorAdoptHost(WorldStorage* storage) noexcept
    : m_storage(storage) {}

  bool sectorValid(Vec2I const& sector) const override {
    // Sector is Vec2S (size_t). Avoid (int16_t) brace-init — clang -Wc++11-narrowing
    // treats signed→unsigned as narrowing (Desktop LLVM RelWithDebInfo).
    if (!m_storage || sector[0] < 0 || sector[1] < 0)
      return false;
    WorldStorage::Sector s{(size_t)sector[0], (size_t)sector[1]};
    return (bool)m_storage->regionForSector(s);
  }

private:
  WorldStorage* m_storage = nullptr;
};

}
