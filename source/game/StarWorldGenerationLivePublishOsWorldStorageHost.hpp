#pragma once

#include "StarFile.hpp"
#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationLivePublishOsStorage.hpp"
#include "StarWorldGenerationPreparedSector.hpp"
#include "StarWorldStorage.hpp"

namespace Star {

namespace detail {

struct H3OsWsNullFacade : WorldGeneratorFacade {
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
    return RpcPromise<Vec2I>::createFailed("h3 os-ws: placements disabled");
  }
};

}

// Desktop / probe: real scratch .world + loadHarnessSector (pin af659805).
class WorldGenerationLivePublishOsWorldStorageHost {
public:
  static constexpr bool WritesWorldStorage = true;
  static constexpr bool OpensSqlite = true;
  static constexpr bool RequiresRoot = true;
  static constexpr bool DenseUint32 = false;

  explicit WorldGenerationLivePublishOsWorldStorageHost(Vec2U worldSize = Vec2U(64, 64))
    : m_worldSize(worldSize) {}

  bool openScratch(String const& path) {
    if (path.empty())
      return false;
    closeScratch();
    m_path = path;
    m_lastError = "";
    try {
      auto parent = File::dirName(path);
      if (!parent.empty() && !File::isDirectory(parent))
        File::makeDirectoryRecursive(parent);
      if (File::isFile(path))
        File::remove(path);
      m_device = File::open(path, IOMode::ReadWrite);
      m_facade = make_shared<detail::H3OsWsNullFacade>();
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

  bool ensureSectorLoaded(Vec2I sector) {
    if (!m_open || !m_storage)
      return false;
    WorldStorage::Sector s{(size_t)sector[0], (size_t)sector[1]};
    auto tiles = m_storage->tileArray();
    if (!tiles || !tiles->sectorValid(s))
      return false;
    try {
      if (m_storage->sectorLoadLevel(s) == SectorLoadLevel::None)
        m_storage->loadHarnessSector(s);
      return tiles->sectorLoaded(s)
          && m_storage->sectorLoadLevel(s) != SectorLoadLevel::None;
    } catch (std::exception const& e) {
      m_lastError = String(e.what());
      return false;
    }
  }

  WorldGenerationLivePublishOsStorageRecord applyAuthorizedSandbox(
      WorldGenerationLivePublishBridge& bridge, WorldGenerationLivePublishIntent intent) {
    WorldGenerationLivePublishOsStorageRecord record;
    record.sector = intent.path.sector;
    if (!m_open || !m_storage) {
      record.outcome = WorldGenerationLivePublishOsStorageOutcome::Refused;
      return record;
    }
    if (intent.mode != WorldGenerationLivePublishMode::LiveDeferred
        || intent.outcome != WorldGenerationLivePublishOutcome::AuthorizedSandbox
        || !intent.writesWorldStorage || !intent.payload.installAuthorized) {
      record.outcome = WorldGenerationLivePublishOsStorageOutcome::NotAuthorizedSandbox;
      return record;
    }
    if (!ensureSectorLoaded(intent.path.sector)) {
      record.outcome = WorldGenerationLivePublishOsStorageOutcome::LoadFailed;
      return record;
    }
    if (!bridge.recordAuthorizedSandbox(intent)) {
      record.outcome = WorldGenerationLivePublishOsStorageOutcome::JournalFailed;
      return record;
    }
    WorldStorage::Sector s{(size_t)intent.path.sector[0], (size_t)intent.path.sector[1]};
    record.outcome = WorldGenerationLivePublishOsStorageOutcome::Committed;
    record.contentToken = intent.payload.contentToken;
    record.publishToken = intent.publishToken;
    record.writesWorldStorage = true;
    record.storedBytes = 1;
    if (auto tiles = m_storage->tileArray())
      record.storedBytes = tiles->sectorLoaded(s) ? 1 : 0;
    return record;
  }

  WorldStorage* storage() { return m_storage.get(); }
  bool scratchOpen() const { return m_open; }
  String scratchPath() const { return m_path; }
  String lastError() const { return m_lastError; }

  bool closeScratch() {
    if (!m_open)
      return false;
    m_storage.reset();
    m_device.reset();
    m_facade.reset();
    m_open = false;
    return true;
  }

  bool wipeScratch() {
    closeScratch();
    if (!m_path.empty() && File::isFile(m_path)) {
      try {
        File::remove(m_path);
      } catch (...) {
        return false;
      }
    }
    return true;
  }

private:
  Vec2U m_worldSize;
  bool m_open = false;
  String m_path;
  String m_lastError;
  IODevicePtr m_device;
  WorldGeneratorFacadePtr m_facade;
  unique_ptr<WorldStorage> m_storage;
};

} // namespace Star
