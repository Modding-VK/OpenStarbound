#pragma once

#include "StarFile.hpp"
#include "StarWarping.hpp"
#include "StarWorldParameters.hpp"
#include "StarWorldRegionBr05VivoHarness.hpp"
#include "StarWorldServer.hpp"
#include "StarWorldServerThread.hpp"
#include "StarWorldTemplate.hpp"

namespace Star {

// Desktop V2 host: WorldServerThread headless ticks via executeAction →
// WorldServer::update, plus FakeWST shadow interest/LoadShadow/consume path.
// A4-OWN-LIVE: WorldRegionBr05OwnLiveDriver promotes Authoritative on this
// host's runtime after openScratch + liveUpdate (beyond FakeScratch consume).
// Does not start the OS thread loop (zero mouse / no GUI). Requires Root.
// V3 MP sockets remain OUT. DenseUint32 OFF.
//
// WorldServer(Vec2U, device) with a blank WorldTemplate(size) throws during
// init/playerStart (Desktop FAIL @ e29d054f). Stable ctor uses the same
// floating-dungeon WorldTemplate path as world_benchmark / dungeon_generation_benchmark
// (default dungeonWorld = "outpost").
// Desktop FAIL @64a77b7b: JsonException null→bool while loading dungeon metadata
// (contains+toBool). Engine now null-safe on protected/breathable/connector.

class WorldRegionLiveHeadlessWstHost : public WorldRegionHeadlessWstHost {
public:
  static constexpr bool WritesWorldStorage = true;
  static constexpr bool OpensSqlite = true;
  static constexpr bool TouchesWorldServer = true;
  static constexpr bool ConstructsWorldServerThread = true;
  static constexpr bool OpensMultiplayer = false;
  static constexpr bool RequiresGui = false;
  static constexpr char const* DefaultDungeonWorld = "outpost";

  explicit WorldRegionLiveHeadlessWstHost(uint64_t worldEpoch, WorldRegionPartition partition,
      String dungeonWorld = DefaultDungeonWorld, bool requireInstalledSectors = true)
    : m_shadow(worldEpoch, std::move(partition), requireInstalledSectors),
      m_dungeonWorld(std::move(dungeonWorld)) {}

  WorldRegionBr05VivoSurface surface() const override {
    return WorldRegionBr05VivoSurface::LiveWorldServerThread;
  }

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
      auto device = File::open(path, IOMode::ReadWrite);
      auto worldParameters = generateFloatingDungeonWorldParameters(m_dungeonWorld);
      auto worldTemplate = make_shared<WorldTemplate>(worldParameters, SkyParameters(), /*seed*/ 42);
      m_server = make_shared<WorldServer>(worldTemplate, device);
      m_thread = make_shared<WorldServerThread>(m_server, WorldId(CustomWorldId("br05-vivo-scratch")));
      m_open = true;
      return true;
    } catch (std::exception const& e) {
      m_lastError = String(e.what());
      m_thread.reset();
      m_server.reset();
      m_open = false;
      return false;
    } catch (...) {
      m_lastError = "unknown openScratch WorldServer exception";
      m_thread.reset();
      m_server.reset();
      m_open = false;
      return false;
    }
  }

  bool closeScratch() {
    if (!m_open)
      return false;
    // Never start() — headless executeAction only. Destroy thread before server.
    m_thread.reset();
    m_server.reset();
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
    m_path = "";
    return true;
  }

  bool scratchOpen() const { return m_open; }
  String scratchPath() const { return m_path; }
  String lastError() const { return m_lastError; }
  String dungeonWorld() const { return m_dungeonWorld; }

  WorldRegionFakeWstTickResult shadowTick(WorldRegionFakeWstTickRequest const& request) override {
    return m_shadow.shadowTick(request);
  }

  uint64_t liveUpdateOnce(float dt) override {
    if (!m_open || !m_thread || !m_server)
      return 0;
    try {
      m_thread->executeAction([dt](WorldServerThread*, WorldServer* server) {
        if (server)
          server->update(dt);
      });
      return m_thread->serverErrorOccurred() ? 0 : 1;
    } catch (std::exception const& e) {
      m_lastError = String(e.what());
      return 0;
    } catch (...) {
      m_lastError = "unknown liveUpdateOnce exception";
      return 0;
    }
  }

  // R1-GQ-ENTITIES: count entities after WorldGenerator-backed generate/update.
  uint64_t entityCount() const override {
    if (!m_open || !m_server)
      return 0;
    try {
      return (uint64_t)m_server->entityIds().size();
    } catch (...) {
      return 0;
    }
  }

  // Drive real WorldGenerator(WorldServer*) via generateRegion (not NullFacade).
  bool forceGenerateRegion() override {
    if (!m_open || !m_thread || !m_server)
      return false;
    try {
      bool ok = false;
      m_thread->executeAction([&ok](WorldServerThread*, WorldServer* server) {
        if (!server)
          return;
        // Origin pad: enough to exercise generateSectorLevel through WorldGenerator.
        server->generateRegion(RectI::withSize(Vec2I(0, 0), {64, 64}));
        ok = true;
      });
      if (m_thread->serverErrorOccurred()) {
        m_lastError = "forceGenerateRegion serverErrorOccurred";
        return false;
      }
      return ok;
    } catch (std::exception const& e) {
      m_lastError = String(e.what());
      return false;
    } catch (...) {
      m_lastError = "unknown forceGenerateRegion exception";
      return false;
    }
  }

  WorldRegionRuntimeCoordinator& runtime() override { return m_shadow.runtime(); }
  WorldRegionRegionalSnapshotShadow& snapshots() override { return m_shadow.snapshots(); }
  WorldRegionStorageLoadShadow& loadShadow() override { return m_shadow.loadShadow(); }
  WorldServerThreadPtr thread() { return m_thread; }
  WorldServerPtr server() { return m_server; }

private:
  WorldRegionFakeHeadlessWstHost m_shadow;
  String m_dungeonWorld;
  String m_path;
  String m_lastError;
  WorldServerPtr m_server;
  WorldServerThreadPtr m_thread;
  bool m_open = false;
};

}
