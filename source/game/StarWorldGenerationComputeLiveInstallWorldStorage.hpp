#pragma once

#include "StarWorldGenerationComputeLiveInstall.hpp"
#include "StarWorldStorage.hpp"
#include "StarGameTypes.hpp"

namespace Star {

// Desktop / game host: load sector defaults if needed; mutate biome indexes only.
class WorldStorageComputeLiveInstallHost : public WorldGenerationComputeLiveInstallHost {
public:
  explicit WorldStorageComputeLiveInstallHost(WorldStorage* storage) noexcept
    : m_storage(storage) {}

  bool sectorReady(Vec2I const& sector) override {
    if (!m_storage || sector[0] < 0 || sector[1] < 0)
      return false;
    WorldStorage::Sector s{(size_t)sector[0], (size_t)sector[1]};
    auto tiles = m_storage->tileArray();
    if (!tiles || !tiles->sectorValid(s))
      return false;
    if (!tiles->sectorLoaded(s))
      tiles->loadDefaultSector(s);
    return tiles->sectorLoaded(s);
  }

  bool snapshotBlockBiomes(Vec2I const& sector, List<BiomeIndex>& out) override {
    out.clear();
    if (!sectorReady(sector))
      return false;
    int x0 = sector[0] * (int)WorldSectorSize;
    int y0 = sector[1] * (int)WorldSectorSize;
    auto tiles = m_storage->tileArray();
    out.reserve(WorldSectorSize * WorldSectorSize);
    for (int y = 0; y < (int)WorldSectorSize; ++y) {
      for (int x = 0; x < (int)WorldSectorSize; ++x) {
        auto const& tile = tiles->tile(Vec2I(x0 + x, y0 + y));
        out.append(tile.blockBiomeIndex);
      }
    }
    return out.size() == WorldSectorSize * WorldSectorSize;
  }

  bool applyBlockBiomes(Vec2I const& sector, List<BiomeIndex> const& channel) override {
    if (!sectorReady(sector) || channel.size() != WorldSectorSize * WorldSectorSize)
      return false;
    int x0 = sector[0] * (int)WorldSectorSize;
    int y0 = sector[1] * (int)WorldSectorSize;
    auto tiles = m_storage->tileArray();
    size_t i = 0;
    for (int y = 0; y < (int)WorldSectorSize; ++y) {
      for (int x = 0; x < (int)WorldSectorSize; ++x) {
        if (auto* tile = tiles->modifyTile(Vec2I(x0 + x, y0 + y)))
          tile->blockBiomeIndex = channel[i];
        else
          return false;
        ++i;
      }
    }
    return true;
  }

  bool restoreBlockBiomes(Vec2I const& sector, List<BiomeIndex> const& snapshot) override {
    return applyBlockBiomes(sector, snapshot);
  }

  bool snapshotEnvironmentBiomes(Vec2I const& sector, List<BiomeIndex>& out) override {
    out.clear();
    if (!sectorReady(sector))
      return false;
    int x0 = sector[0] * (int)WorldSectorSize;
    int y0 = sector[1] * (int)WorldSectorSize;
    auto tiles = m_storage->tileArray();
    out.reserve(WorldSectorSize * WorldSectorSize);
    for (int y = 0; y < (int)WorldSectorSize; ++y) {
      for (int x = 0; x < (int)WorldSectorSize; ++x) {
        auto const& tile = tiles->tile(Vec2I(x0 + x, y0 + y));
        out.append(tile.environmentBiomeIndex);
      }
    }
    return out.size() == WorldSectorSize * WorldSectorSize;
  }

  bool applyEnvironmentBiomes(Vec2I const& sector, List<BiomeIndex> const& channel) override {
    if (!sectorReady(sector) || channel.size() != WorldSectorSize * WorldSectorSize)
      return false;
    int x0 = sector[0] * (int)WorldSectorSize;
    int y0 = sector[1] * (int)WorldSectorSize;
    auto tiles = m_storage->tileArray();
    size_t i = 0;
    for (int y = 0; y < (int)WorldSectorSize; ++y) {
      for (int x = 0; x < (int)WorldSectorSize; ++x) {
        if (auto* tile = tiles->modifyTile(Vec2I(x0 + x, y0 + y)))
          tile->environmentBiomeIndex = channel[i];
        else
          return false;
        ++i;
      }
    }
    return true;
  }

  bool restoreEnvironmentBiomes(Vec2I const& sector, List<BiomeIndex> const& snapshot) override {
    return applyEnvironmentBiomes(sector, snapshot);
  }

private:
  WorldStorage* m_storage = nullptr;
};

}
