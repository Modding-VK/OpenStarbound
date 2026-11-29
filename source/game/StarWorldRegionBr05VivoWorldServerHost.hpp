#pragma once

#include "StarFile.hpp"
#include "StarWarping.hpp"
#include "StarWorldRegionBr05VivoHarness.hpp"
#include "StarWorldServer.hpp"
#include "StarWorldServerThread.hpp"

namespace Star {

// Desktop V2 host: WorldServerThread headless ticks via executeAction →
// WorldServer::update, plus FakeWST shadow interest/LoadShadow/consume path.
// Does not start the OS thread loop (zero mouse / no GUI). Requires Root.
// V3 MP sockets remain OUT.

class WorldRegionLiveHeadlessWstHost : public WorldRegionHeadlessWstHost {
public:
  static constexpr bool WritesWorldStorage = true;
  static constexpr bool OpensSqlite = true;
  static constexpr bool TouchesWorldServer = true;
  static constexpr bool ConstructsWorldServerThread = true;
  static constexpr bool OpensMultiplayer = false;
  static constexpr bool RequiresGui = false;

  explicit WorldRegionLiveHeadlessWstHost(uint64_t worldEpoch, WorldRegionPartition partition,
      Vec2U worldSize = Vec2U(64, 64), bool requireInstalledSectors = true)
    : m_shadow(worldEpoch, std::move(partition), requireInstalledSectors), m_worldSize(worldSize) {}

  WorldRegionBr05VivoSurface surface() const override {
    return WorldRegionBr05VivoSurface::LiveWorldServerThread;
  }

  bool openScratch(String const& path) {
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
      auto device = File::open(path, IOMode::ReadWrite);
      m_server = make_shared<WorldServer>(m_worldSize, device);
      m_thread = make_shared<WorldServerThread>(m_server, WorldId(CustomWorldId("br05-vivo-scratch")));
      m_open = true;
      return true;
    } catch (...) {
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
    } catch (...) {
      return 0;
    }
  }

  WorldRegionRuntimeCoordinator& runtime() override { return m_shadow.runtime(); }
  WorldRegionRegionalSnapshotShadow& snapshots() override { return m_shadow.snapshots(); }
  WorldRegionStorageLoadShadow& loadShadow() override { return m_shadow.loadShadow(); }
  WorldServerThreadPtr thread() { return m_thread; }
  WorldServerPtr server() { return m_server; }

private:
  WorldRegionFakeHeadlessWstHost m_shadow;
  Vec2U m_worldSize;
  String m_path;
  WorldServerPtr m_server;
  WorldServerThreadPtr m_thread;
  bool m_open = false;
};

}
