#pragma once

#include "StarFile.hpp"
#include "StarFormat.hpp"
#include "StarGameTypes.hpp"
#include "StarWorldGenerationLivePublishWorldStorage.hpp"
#include "StarWorldStorage.hpp"

namespace Star {

namespace detail {

struct H1GliveWsNullFacade : WorldGeneratorFacade {
  SectorGenerationResult generateSectorLevel(WorldStorage*, Sector const&, SectorGenerationLevel,
      bool) override {
    return SectorGenerationResult{true, {}};
  }
  void sectorLoadLevelChanged(WorldStorage*, Sector const&, SectorLoadLevel) override {}
  void terraformSector(WorldStorage*, Sector const&) override {}
  void initEntity(WorldStorage*, EntityId, EntityPtr const&) override {}
  void destructEntity(WorldStorage*, EntityPtr const&) override {}
  bool entityKeepAlive(WorldStorage*, EntityPtr const&) const override {
    return false;
  }
  bool entityPersistent(WorldStorage*, EntityPtr const&) const override {
    return false;
  }
  RpcPromise<Vec2I> enqueuePlacement(List<BiomeItemDistribution>, Maybe<DungeonId>) override {
    return RpcPromise<Vec2I>::createFailed("h1 glive ws: placements disabled");
  }
};

}

// Desktop T3: WorldGenerationLivePublishWsHost backed by real scratch .world
// (loadHarnessSector). Marker lives in worldMetadata + corner tile biome for
// observable WorldStorage mutation (G2). DenseUint32 off. Sandbox only.
class WorldGenerationLivePublishWsOsHost : public WorldGenerationLivePublishWsHost {
public:
  static constexpr bool WritesWorldStorage = true;
  static constexpr bool DenseUint32 = false;
  static char const* const MetadataKeyPrefix;

  explicit WorldGenerationLivePublishWsOsHost(Vec2U worldSize = Vec2U(64, 64))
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
      m_facade = make_shared<detail::H1GliveWsNullFacade>();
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

  bool sectorReady(Vec2I const& sector) override {
    if (!m_open || !m_storage) {
      m_lastError = "sectorReady: scratch not open";
      return false;
    }
    if (sector[0] < 0 || sector[1] < 0) {
      m_lastError = strf("sectorReady: negative sector ({}, {})", sector[0], sector[1]);
      return false;
    }
    WorldStorage::Sector s{(size_t)sector[0], (size_t)sector[1]};
    auto tiles = m_storage->tileArray();
    if (!tiles || !tiles->sectorValid(s)) {
      m_lastError = strf(
          "sectorReady: sector ({}, {}) out of bounds for worldSize ({}, {}) "
          "(WorldSectorSize={})",
          sector[0], sector[1], m_worldSize[0], m_worldSize[1], WorldSectorSize);
      return false;
    }
    try {
      if (m_storage->sectorLoadLevel(s) == SectorLoadLevel::None)
        m_storage->loadHarnessSector(s);
      if (!(tiles->sectorLoaded(s) && m_storage->sectorLoadLevel(s) != SectorLoadLevel::None)) {
        m_lastError = strf("sectorReady: loadHarnessSector left sector ({}, {}) unloaded",
            sector[0], sector[1]);
        return false;
      }
      m_lastError = "";
      return true;
    } catch (std::exception const& e) {
      m_lastError = String(e.what());
      return false;
    }
  }

  bool snapshotSectorMarker(Vec2I const& sector, uint64_t& outMarker) override {
    outMarker = 0;
    if (!sectorReady(sector))
      return false;
    try {
      outMarker = readMarker(sector);
      return true;
    } catch (std::exception const& e) {
      m_lastError = String(e.what());
      return false;
    }
  }

  bool applySectorMarker(Vec2I const& sector, uint64_t marker) override {
    if (!sectorReady(sector))
      return false;
    try {
      writeMarker(sector, marker);
      m_lastError = "";
      return true;
    } catch (std::exception const& e) {
      m_lastError = String(e.what());
      return false;
    }
  }

  bool restoreSectorMarker(Vec2I const& sector, uint64_t snapshot) override {
    return applySectorMarker(sector, snapshot);
  }

  Maybe<uint64_t> markerAt(Vec2I const& sector) const {
    if (!m_open || !m_storage)
      return {};
    try {
      return readMarker(sector);
    } catch (...) {
      return {};
    }
  }

  bool tilesMutatedObservable(Vec2I const& sector) const {
    if (!m_open || !m_storage)
      return false;
    WorldStorage::Sector s{(size_t)sector[0], (size_t)sector[1]};
    auto tiles = m_storage->tileArray();
    if (!tiles || !tiles->sectorLoaded(s))
      return false;
    int x0 = sector[0] * (int)WorldSectorSize;
    int y0 = sector[1] * (int)WorldSectorSize;
    auto const& tile = tiles->tile(Vec2I(x0, y0));
    return tile.blockBiomeIndex != 0;
  }

  WorldStorage* storage() {
    return m_storage.get();
  }
  bool scratchOpen() const {
    return m_open;
  }
  String scratchPath() const {
    return m_path;
  }
  String lastError() const {
    return m_lastError;
  }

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
  String metadataKey(Vec2I const& sector) const {
    return String(MetadataKeyPrefix) + strf("{}_{}", sector[0], sector[1]);
  }

  uint64_t readMarker(Vec2I const& sector) const {
    auto md = m_storage->worldMetadata();
    if (md.content.type() != Json::Type::Object)
      return 0;
    auto key = metadataKey(sector);
    auto const& obj = md.content.toObject();
    auto it = obj.find(key);
    if (it == obj.end() || !it->second.isType(Json::Type::Int))
      return 0;
    return (uint64_t)it->second.toUInt();
  }

  void writeMarker(Vec2I const& sector, uint64_t marker) {
    auto md = m_storage->worldMetadata();
    JsonObject obj =
        md.content.type() == Json::Type::Object ? md.content.toObject() : JsonObject{};
    obj[metadataKey(sector)] = (uint64_t)marker;
    if (md.identifier.empty())
      md.identifier = "WorldMetadata";
    md.content = std::move(obj);
    m_storage->setWorldMetadata(md);

    // Observable tile mutation (G2): corner blockBiomeIndex encodes low bits.
    int x0 = sector[0] * (int)WorldSectorSize;
    int y0 = sector[1] * (int)WorldSectorSize;
    auto tiles = m_storage->tileArray();
    if (auto* tile = tiles->modifyTile(Vec2I(x0, y0))) {
      BiomeIndex biome = (BiomeIndex)((marker % 250ull) + 1ull);
      tile->blockBiomeIndex = biome;
    }
  }

  Vec2U m_worldSize;
  bool m_open = false;
  String m_path;
  String m_lastError;
  IODevicePtr m_device;
  WorldGeneratorFacadePtr m_facade;
  unique_ptr<WorldStorage> m_storage;
};

inline char const* const WorldGenerationLivePublishWsOsHost::MetadataKeyPrefix =
    "h1GliveWsMarker_";

}
