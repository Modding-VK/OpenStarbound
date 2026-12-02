#pragma once

#include "StarFile.hpp"
#include "StarWorldRegionBr05VivoHarness.hpp"
#include "StarWorldStorage.hpp"

namespace Star {

// Desktop V1 host: real scratch .world (SQLite via WorldStorage) +
// WorldStorage::captureRegionalSnapshots. Requires Root (assets) like other
// Desktop probes. Cloud gtests use FakeScratchWorldHost instead.
//
// Sectors must mark WorldStorage sector metadata (non-None loadLevel) —
// captureRegionalSnapshots rejects loaded tiles without metadata
// (Desktop FAIL @ e29d054f: ready=4 captured=0). Prefer loadHarnessSector over
// loadSector: @64a77b7b JsonException null→bool in loadSector; @af659805
// 0xC0000409 when harness marked dirty/Loaded(=Entities) before unloadAll.

namespace detail {

struct Br05VivoNullFacade : WorldGeneratorFacade {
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
    return RpcPromise<Vec2I>::createFailed("br05 vivo: placements disabled");
  }
};

}

class WorldRegionLiveScratchWorldStorageHost : public WorldRegionScratchWorldHost {
public:
  static constexpr bool WritesWorldStorage = true;
  static constexpr bool OpensSqlite = true;
  static constexpr bool TouchesWorldServer = false;
  static constexpr bool ConstructsWorldServerThread = false;

  explicit WorldRegionLiveScratchWorldStorageHost(Vec2U worldSize = Vec2U(64, 64))
    : m_worldSize(worldSize) {}

  WorldRegionBr05VivoSurface surface() const override {
    return WorldRegionBr05VivoSurface::LiveWorldStorage;
  }

  bool openScratch(String const& path) override {
    return openScratch(path, WorldRegionBr05ScratchOpenMode::CreateWipe);
  }

  bool openScratch(String const& path, WorldRegionBr05ScratchOpenMode mode) override {
    if (path.empty())
      return false;
    closeScratch();
    m_path = path;
    m_lastError = "";
    try {
      auto parent = File::dirName(path);
      if (!parent.empty() && !File::isDirectory(parent))
        File::makeDirectoryRecursive(parent);
      if (mode == WorldRegionBr05ScratchOpenMode::CreateWipe && File::isFile(path))
        File::remove(path);
      if (mode == WorldRegionBr05ScratchOpenMode::AdoptKeepFile && !File::isFile(path)) {
        m_lastError = "AdoptKeepFile: scratch missing";
        return false;
      }
      m_device = File::open(path, IOMode::ReadWrite);
      m_facade = make_shared<detail::Br05VivoNullFacade>();
      // AdoptKeepFile: load existing WorldStorage from device (same path after close).
      // CreateWipe: blank world at m_worldSize.
      if (mode == WorldRegionBr05ScratchOpenMode::AdoptKeepFile)
        m_storage = make_unique<WorldStorage>(m_device, m_facade);
      else
        m_storage = make_unique<WorldStorage>(m_worldSize, m_device, m_facade);
      m_open = true;
      return true;
    } catch (std::exception const& e) {
      m_lastError = String(e.what());
      m_storage.reset();
      m_device.reset();
      m_facade.reset();
      m_open = false;
      return false;
    } catch (...) {
      m_lastError = "unknown openScratch exception";
      m_storage.reset();
      m_device.reset();
      m_facade.reset();
      m_open = false;
      return false;
    }
  }

  bool ensureSectorLoaded(Vec2U sector) override {
    if (!m_open || !m_storage)
      return false;
    WorldStorage::Sector s{(size_t)sector[0], (size_t)sector[1]};
    auto tiles = m_storage->tileArray();
    if (!tiles || !tiles->sectorValid(s))
      return false;
    try {
      // loadHarnessSector: default tiles + Tiles metadata (no dirty / Entities).
      if (m_storage->sectorLoadLevel(s) == SectorLoadLevel::None)
        m_storage->loadHarnessSector(s);
      return tiles->sectorLoaded(s)
          && m_storage->sectorLoadLevel(s) != SectorLoadLevel::None;
    } catch (std::exception const& e) {
      m_lastError = String(e.what());
      return false;
    }
  }

  Maybe<List<WorldRegionSnapshot>> captureRegionalSnapshots(uint64_t step) override {
    if (!m_open || !m_storage)
      return {};
    return m_storage->captureRegionalSnapshots(step);
  }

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
  String lastError() const { return m_lastError; }
  WorldStorage* storage() override { return m_storage.get(); }

private:
  Vec2U m_worldSize;
  String m_path;
  String m_lastError;
  IODevicePtr m_device;
  WorldGeneratorFacadePtr m_facade;
  unique_ptr<WorldStorage> m_storage;
  bool m_open = false;
};

}
