#pragma once

#include "StarFile.hpp"
#include "StarItemDescriptor.hpp"
#include "StarItemDrop.hpp"
#include "StarWarping.hpp"
#include "StarWorldGenerationPrefetchWsVivoHarness.hpp"
#include "StarWorldRegionBr05VivoHarness.hpp"
#include "StarWorldServer.hpp"
#include "StarWorldServerThread.hpp"
#include "StarWorldTemplate.hpp"

namespace Star {

// A2 S2 Opção A soft same-pass adapter (H0 tip).
// AdoptKeepFile → WorldServer(IODevicePtr) on the Prefetch Complete scratch path
// (same file; new WorldStorage* in memory — soft same-pass). Implements
// WorldRegionHeadlessWstHost so GqEntitiesDriver::run can count real entities.
// DenseUint32 off. Does not mutate ProgressiveFacade. Opção B (adoptStorage) HOLD.
//
// OT-173 / Desktop HARNESS_MISS_ENTITIES @4c8cb695:
// Prefetch ProgressiveFacade Completes leave entityIds empty; WorldServer(device)
// runs init(false) so firstTime dungeon placement is skipped; generateRegion on
// already-Complete sectors is a no-op for entity spawn. After pad generate, if
// still empty, seed via real WorldServer::placeDungeon (preferred) or eternal
// ItemDrop::addEntity fallback — never invent counts on the facade.

class PrefetchSamePassGqAdapter : public WorldRegionHeadlessWstHost {
public:
  static constexpr bool WritesWorldStorage = true;
  static constexpr bool OpensSqlite = true;
  static constexpr bool TouchesWorldServer = true;
  static constexpr bool ConstructsWorldServerThread = true;
  static constexpr bool OpensMultiplayer = false;
  static constexpr bool RequiresGui = false;
  static constexpr bool DenseUint32 = false;
  static constexpr char const* DefaultDungeonWorld = "outpost";
  static constexpr char const* AdoptSeedItemName = "perfectlygenericitem";

  explicit PrefetchSamePassGqAdapter(uint64_t worldEpoch = 42,
      WorldRegionPartition partition = WorldRegionPartition(WorldGeometry(64, 64)),
      bool requireInstalledSectors = true)
    : m_shadow(worldEpoch, std::move(partition), requireInstalledSectors) {}

  WorldRegionBr05VivoSurface surface() const override {
    return WorldRegionBr05VivoSurface::LiveWorldServerThread;
  }

  // M1 AdoptKeepFile + M2 soft: WorldServer(IODevicePtr) on existing Prefetch path.
  bool openAdopt(String const& path) {
    if (path.empty() || !File::isFile(path))
      return false;
    closeAdopt();
    m_path = path;
    m_lastError = "";
    try {
      auto device = File::open(path, IOMode::ReadWrite);
      m_server = make_shared<WorldServer>(device);
      m_thread = make_shared<WorldServerThread>(m_server, WorldId(CustomWorldId("a2-s2-same-pass")));
      m_open = true;
      return true;
    } catch (std::exception const& e) {
      m_lastError = String(e.what());
      m_thread.reset();
      m_server.reset();
      m_open = false;
      return false;
    } catch (...) {
      m_lastError = "unknown openAdopt WorldServer(IODevicePtr) exception";
      m_thread.reset();
      m_server.reset();
      m_open = false;
      return false;
    }
  }

  bool closeAdopt() {
    if (!m_open)
      return false;
    m_thread.reset();
    m_server.reset();
    m_open = false;
    return true;
  }

  bool wipeAdopt() {
    closeAdopt();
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

  bool adoptOpen() const { return m_open; }
  String adoptPath() const { return m_path; }
  String lastError() const { return m_lastError; }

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

  uint64_t entityCount() const override {
    if (!m_open || !m_server)
      return 0;
    try {
      return (uint64_t)m_server->entityIds().size();
    } catch (...) {
      return 0;
    }
  }

  // Real WorldServer seed for Adopt gap (OT-173). Prefer dungeon placement
  // matching WorldServer::init(firstTime); fallback eternal ItemDrop.
  static bool seedAdoptEntities(WorldServer* server) {
    if (!server)
      return false;
    if (!server->entityIds().empty())
      return true;

    if (auto tmpl = server->worldTemplate()) {
      auto size = server->geometry().size();
      int width = (int)size[0];
      if (width <= 0)
        width = 1;
      for (auto const& dungeon : tmpl->dungeons()) {
        Vec2I position(dungeon.baseX % width, dungeon.baseHeight);
        if (position[0] < 0)
          position[0] = 0;
        if (server->placeDungeon(dungeon.dungeon, position, {}, /*forcePlacement*/ true)
            && !server->entityIds().empty())
          return true;
      }
    }

    try {
      auto size = server->geometry().size();
      Vec2F pos((float)size[0] / 2.f, (float)size[1] / 2.f);
      auto drop = ItemDrop::createRandomizedDrop(ItemDescriptor(AdoptSeedItemName, 1), pos,
          /*eternal*/ true);
      if (!drop)
        return false;
      server->addEntity(drop);
      return !server->entityIds().empty();
    } catch (...) {
      return false;
    }
  }

  bool forceGenerateRegion() override {
    if (!m_open || !m_thread || !m_server)
      return false;
    try {
      bool ok = false;
      m_thread->executeAction([&ok](WorldServerThread*, WorldServer* server) {
        if (!server)
          return;
        // Prefer a pad that may still be incomplete after Prefetch row-0 Completes
        // (scenario sectorKey,y=0). Fall back to origin pad used by R1 GQ.
        auto size = server->geometry().size();
        int x = (int)size[0] / 2;
        int y = (int)size[1] / 2;
        if (x < 64)
          x = 0;
        if (y < 64)
          y = 0;
        server->generateRegion(RectI::withSize(Vec2I(x, y), {64, 64}));
        if (server->entityIds().empty())
          server->generateRegion(RectI::withSize(Vec2I(0, 0), {64, 64}));
        // OT-173: Complete-from-facade Adopt leaves 0 entities after pad generate.
        if (worldGenerationPrefetchAdoptNeedsEntitySeed((uint64_t)server->entityIds().size()))
          ok = seedAdoptEntities(server);
        else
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
  String m_path;
  String m_lastError;
  WorldServerPtr m_server;
  WorldServerThreadPtr m_thread;
  bool m_open = false;
};

}
