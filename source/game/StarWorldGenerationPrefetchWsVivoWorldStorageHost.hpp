#pragma once

#include "StarFile.hpp"
#include "StarJsonExtra.hpp"
#include "StarRoot.hpp"
#include "StarVersioningDatabase.hpp"
#include "StarWarping.hpp"
#include "StarWorldGenerationPrefetchWsVivoHarness.hpp"
#include "StarWorldParameters.hpp"
#include "StarWorldStorage.hpp"
#include "StarWorldStructure.hpp"
#include "StarWorldTemplate.hpp"

namespace Star {

// Desktop PW-B / H0-GQ-COMPLETE host: scratch .world + queueSectorPrefetch
// (BaseTiles) or queueSectorActivation (Complete metadata) + generateQueue.
// ProgressiveFacade advances SectorGenerationLevel without WorldServer —
// entities remain 0 (documented). Requires Root (assets). Cloud gtests use
// WorldGenerationPrefetchWsVivoFakeHost instead.
// A2 S2 Opção A: ScratchOpenMode::AdoptKeepFile + sealWorldMetadataForAdopt
// for soft same-pass handoff (same path → WorldServer(IODevicePtr)).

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

enum class WorldGenerationPrefetchScratchOpenMode : uint8_t {
  CreateWipe = 0,
  AdoptKeepFile = 1
};

class WorldGenerationPrefetchWsVivoLiveHost : public WorldGenerationPrefetchWsVivoHost {
public:
  static constexpr bool WritesWorldStorage = true;
  static constexpr bool OpensSqlite = true;
  static constexpr bool DenseUint32 = false;
  static constexpr char const* DefaultAdoptDungeonWorld = "outpost";

  explicit WorldGenerationPrefetchWsVivoLiveHost(Vec2U worldSize = Vec2U(64, 64))
    : m_worldSize(worldSize) {}

  WorldGenerationPrefetchWsVivoSurface surface() const override {
    return WorldGenerationPrefetchWsVivoSurface::LiveWorldStorage;
  }

  bool openScratch(String const& path) override {
    return openScratch(path, WorldGenerationPrefetchScratchOpenMode::CreateWipe);
  }

  bool openScratch(String const& path, WorldGenerationPrefetchScratchOpenMode mode) {
    if (path.empty())
      return false;
    closeScratch();
    m_path = path;
    try {
      auto parent = File::dirName(path);
      if (!parent.empty() && !File::isDirectory(parent))
        File::makeDirectoryRecursive(parent);
      if (mode == WorldGenerationPrefetchScratchOpenMode::CreateWipe && File::isFile(path))
        File::remove(path);
      if (mode == WorldGenerationPrefetchScratchOpenMode::AdoptKeepFile && !File::isFile(path))
        return false;
      m_device = File::open(path, IOMode::ReadWrite);
      m_facade = make_shared<detail::PrefetchWsVivoProgressiveFacade>();
      if (mode == WorldGenerationPrefetchScratchOpenMode::AdoptKeepFile)
        m_storage = make_unique<WorldStorage>(m_device, m_facade);
      else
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

  // Reset ptrs without unlink — file kept for Opção A Adopt handoff.
  bool closeScratch() override {
    if (!m_open)
      return false;
    m_storage.reset();
    m_device.reset();
    m_facade.reset();
    m_open = false;
    return true;
  }

  // Alias: closeScratch already keeps the file (wipe only via wipeScratch).
  bool closeScratchKeepFile() { return closeScratch(); }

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
  IODevicePtr device() const { return m_device; }

  // Write WorldServer-loadable metadata + flush sectors so Opção A
  // WorldServer(IODevicePtr) can AdoptKeepFile the same path after close.
  // worldTemplate size must match this host's worldSize (D2: construct host
  // from floating-dungeon template size before openScratch).
  bool sealWorldMetadataForAdopt(String const& dungeonWorld = DefaultAdoptDungeonWorld) {
    if (!m_open || !m_storage)
      return false;
    try {
      auto worldParameters = generateFloatingDungeonWorldParameters(dungeonWorld);
      auto worldTemplate = make_shared<WorldTemplate>(worldParameters, SkyParameters(), /*seed*/ 42);
      if (worldTemplate->size() != m_worldSize)
        return false;
      Json metadata = JsonObject{{"playerStart", jsonFromVec2F(Vec2F((float)m_worldSize[0] / 2.f,
                                                    (float)m_worldSize[1] / 2.f))},
          {"respawnInWorld", false}, {"adjustPlayerStart", true},
          {"worldTemplate", worldTemplate->store()}, {"centralStructure", WorldStructure().store()},
          {"protectedDungeonIds", JsonArray()}, {"worldProperties", JsonObject()},
          {"dungeonIdGravity", JsonArray()}, {"dungeonIdBreathable", JsonArray()},
          {"spawningEnabled", true}, {"scriptStorage", JsonObject()}};
      auto versioned =
          Root::singleton().versioningDatabase()->makeCurrentVersionedJson("WorldMetadata", metadata);
      m_storage->setWorldMetadata(versioned);
      m_storage->unloadAll(true);
      return true;
    } catch (...) {
      return false;
    }
  }

private:
  Vec2U m_worldSize;
  String m_path;
  IODevicePtr m_device;
  WorldGeneratorFacadePtr m_facade;
  unique_ptr<WorldStorage> m_storage;
  bool m_open = false;
};

}
