#pragma once

#include "StarFile.hpp"
#include "StarWorldGenerationPrefetchWsVivoHarness.hpp"
#include "StarWorldStorage.hpp"

namespace Star {

// Desktop PW-B / H0-GQ-COMPLETE host: scratch .world + queueSectorPrefetch
// (BaseTiles) or queueSectorActivation (Complete metadata) + generateQueue.
// ProgressiveFacade advances SectorGenerationLevel without WorldServer —
// entities remain 0 (documented). Requires Root (assets). Cloud gtests use
// WorldGenerationPrefetchWsVivoFakeHost instead.

namespace detail {

// Returns complete:true for every generation stage so WorldStorage metadata
// can reach Complete without WorldGenerator(WorldServer*). Does not spawn
// entities (initEntity no-op) — entitiesSeen stays 0.
struct PrefetchWsVivoProgressiveFacade : WorldGeneratorFacade {
  SectorGenerationResult generateSectorLevel(WorldStorage*, Sector const&, SectorGenerationLevel,
      bool) override {
    return SectorGenerationResult{true, {}};
  }
  void sectorLoadLevelChanged(WorldStorage*, Sector const&, SectorLoadLevel) override {}
  void terraformSector(WorldStorage*, Sector const&) override {}
  void initEntity(WorldStorage*, EntityId, EntityPtr const&) override {}
  void destructEntity(WorldStorage*, EntityPtr const&) override {}
  bool entityKeepAlive(WorldStorage*, EntityPtr const&) const override { return false; }
  bool entityPersistent(WorldStorage*, EntityPtr const&) const override { return false; }
  RpcPromise<Vec2I> enqueuePlacement(List<BiomeItemDistribution>, Maybe<DungeonId>) override {
    return RpcPromise<Vec2I>::createFailed("prefetch-ws vivo: placements disabled");
  }
};

// Alias kept for older call sites / docs that named the stub NullFacade.
using PrefetchWsVivoNullFacade = PrefetchWsVivoProgressiveFacade;

}

class WorldGenerationPrefetchWsVivoLiveHost : public WorldGenerationPrefetchWsVivoHost {
public:
  static constexpr bool WritesWorldStorage = true;
  static constexpr bool OpensSqlite = true;
  static constexpr bool DenseUint32 = false;

  explicit WorldGenerationPrefetchWsVivoLiveHost(Vec2U worldSize = Vec2U(64, 64))
    : m_worldSize(worldSize) {}

  WorldGenerationPrefetchWsVivoSurface surface() const override {
    return WorldGenerationPrefetchWsVivoSurface::LiveWorldStorage;
  }

  bool openScratch(String const& path) override {
    if (path.empty())
      return false;
    closeScratch();
    m_path = path;
    try {
      auto parent = File::dirName(path);
      if (!parent.empty() && !File::isDirectory(parent))
        File::makeDirectoryRecursive(parent);
      if (File::isFile(path))
        File::remove(path);
      m_device = File::open(path, IOMode::ReadWrite);
      m_facade = make_shared<detail::PrefetchWsVivoProgressiveFacade>();
      m_storage = make_unique<WorldStorage>(m_worldSize, m_device, m_facade);
      m_open = true;
      return true;
    } catch (...) {
      m_storage.reset();
      m_device.reset();
      m_facade.reset();
      m_open = false;
      return false;
    }
  }

  bool queuePrefetch(Vec2U sector) override {
    if (!m_open || !m_storage)
      return false;
    WorldStorage::Sector s{(size_t)sector[0], (size_t)sector[1]};
    auto tiles = m_storage->tileArray();
    if (!tiles || !tiles->sectorValid(s))
      return false;
    auto level = m_storage->sectorGenerationLevel(s);
    if (level && *level >= SectorGenerationLevel::BaseTiles)
      return false;
    m_storage->queueSectorPrefetch(s);
    return true;
  }

  bool queueActivation(Vec2U sector) override {
    if (!m_open || !m_storage)
      return false;
    WorldStorage::Sector s{(size_t)sector[0], (size_t)sector[1]};
    auto tiles = m_storage->tileArray();
    if (!tiles || !tiles->sectorValid(s))
      return false;
    auto level = m_storage->sectorGenerationLevel(s);
    if (level && *level >= SectorGenerationLevel::Complete)
      return false;
    m_storage->queueSectorActivation(s);
    return true;
  }

  // Synchronous Complete path for Desktop --target-complete (ProgressiveFacade).
  bool activateSectorComplete(Vec2U sector) {
    if (!m_open || !m_storage)
      return false;
    WorldStorage::Sector s{(size_t)sector[0], (size_t)sector[1]};
    auto tiles = m_storage->tileArray();
    if (!tiles || !tiles->sectorValid(s))
      return false;
    try {
      m_storage->activateSector(s);
      return true;
    } catch (...) {
      return false;
    }
  }

  bool drainGenerateQueue(double timeLimitSeconds) override {
    if (!m_open || !m_storage)
      return false;
    try {
      m_storage->generateQueue({}, timeLimitSeconds, {});
      return true;
    } catch (...) {
      return false;
    }
  }

  Maybe<WorldGenerationPrefetchWsSectorLevel> generationLevel(Vec2U sector) const override {
    if (!m_open || !m_storage)
      return {};
    WorldStorage::Sector s{(size_t)sector[0], (size_t)sector[1]};
    auto level = m_storage->sectorGenerationLevel(s);
    if (!level)
      return WorldGenerationPrefetchWsSectorLevel::None;
    if (*level >= SectorGenerationLevel::Complete)
      return WorldGenerationPrefetchWsSectorLevel::Complete;
    if (*level >= SectorGenerationLevel::CaveLiquid)
      return WorldGenerationPrefetchWsSectorLevel::CaveLiquid;
    if (*level >= SectorGenerationLevel::MicroDungeons)
      return WorldGenerationPrefetchWsSectorLevel::MicroDungeons;
    if (*level >= SectorGenerationLevel::BaseTiles)
      return WorldGenerationPrefetchWsSectorLevel::BaseTiles;
    return WorldGenerationPrefetchWsSectorLevel::None;
  }

  // ProgressiveFacade never initEntity — always 0 (H0-GQ-COMPLETE documented).
  uint64_t entityCount() const override { return 0; }

  bool closeScratch() override {
    if (!m_open)
      return false;
    m_storage.reset();
    m_device.reset();
    m_facade.reset();
    m_open = false;
    return true;
  }

  bool wipeScratch() override {
    closeScratch();
    if (!m_path.empty() && File::isFile(m_path)) {
      try {
        File::remove(m_path);
      } catch (...) {
        return false;
      }
    }
    m_path = "";
    return true;
  }

  bool scratchOpen() const override { return m_open; }
  String scratchPath() const override { return m_path; }
  WorldStorage* storage() { return m_storage.get(); }

private:
  Vec2U m_worldSize;
  String m_path;
  IODevicePtr m_device;
  WorldGeneratorFacadePtr m_facade;
  unique_ptr<WorldStorage> m_storage;
  bool m_open = false;
};

}
