#pragma once

#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"
#include "StarWorldRegionFakeWorldServerThread.hpp"
#include "StarWorldRegionInterestStreamingHarness.hpp"
#include "StarWorldRegionRegionalSnapshotShadow.hpp"
#include "StarWorldRegionRuntime.hpp"
#include "StarWorldRegionStorageLoadShadow.hpp"

#include <cstdint>

namespace Star {

// R1-BRIDGE BR-05 vivo m25 harness (V1 + V2; V3 OUT).
// Cloud-safe FakeHost path: scratch lifecycle + capture/store/consume +
// headless tick protocol without Root / live .world / WorldServerThread.
// Desktop hosts (WorldStorage / WorldServer) live in sibling headers and are
// exercised by world_region_br05_vivo_probe after tip-final.

enum class WorldRegionBr05VivoSurface : uint8_t {
  FakeHost = 0,
  LiveWorldStorage = 1,
  LiveWorldServerThread = 2
};

struct WorldRegionBr05VivoV1Request {
  String scratchPath;
  List<Vec2U> sectors;
  uint64_t captureStep = 1;
  bool wipeAfter = true;
  bool consumeByActiveOwner = true;
};

struct WorldRegionBr05VivoV1Result {
  bool opened = false;
  bool closed = false;
  bool wiped = false;
  uint64_t sectorsReady = 0;
  uint64_t snapshotsCaptured = 0;
  uint64_t versionsStored = 0;
  uint64_t consumed = 0;
  uint64_t consumeRejected = 0;
  uint64_t ownersAfter = 0;
  WorldRegionBr05VivoSurface surface = WorldRegionBr05VivoSurface::FakeHost;
};

struct WorldRegionBr05VivoV2Request {
  List<WorldRegionInterestRequest> interest;
  WorldRegionSectorLoadLevel promoteLevel = WorldRegionSectorLoadLevel::Tiles;
  uint32_t ticks = 1;
  float dt = 1.f / 60.f;
  bool captureSnapshots = true;
  bool consumeByActiveOwner = true;
};

struct WorldRegionBr05VivoV2Result {
  uint32_t ticksRan = 0;
  uint64_t noted = 0;
  uint64_t promoted = 0;
  uint64_t snapshotsCaptured = 0;
  uint64_t versionsStored = 0;
  uint64_t consumed = 0;
  uint64_t consumeRejected = 0;
  uint64_t liveUpdates = 0;
  uint64_t ownersAfter = 0;
  bool ran = false;
  WorldRegionBr05VivoSurface surface = WorldRegionBr05VivoSurface::FakeHost;
};

// Narrow host: FakeHost in gtests; WorldStorage host on Desktop V1.
class WorldRegionScratchWorldHost {
public:
  virtual ~WorldRegionScratchWorldHost() = default;
  virtual WorldRegionBr05VivoSurface surface() const = 0;
  virtual bool openScratch(String const& path) = 0;
  virtual bool ensureSectorLoaded(Vec2U sector) = 0;
  virtual Maybe<List<WorldRegionSnapshot>> captureRegionalSnapshots(uint64_t step) = 0;
  virtual bool closeScratch() = 0;
  virtual bool wipeScratch() = 0;
  virtual bool scratchOpen() const = 0;
  virtual String scratchPath() const = 0;
};

// Narrow host: FakeWST in gtests; WorldServerThread host on Desktop V2.
class WorldRegionHeadlessWstHost {
public:
  virtual ~WorldRegionHeadlessWstHost() = default;
  virtual WorldRegionBr05VivoSurface surface() const = 0;
  virtual WorldRegionFakeWstTickResult shadowTick(WorldRegionFakeWstTickRequest const& request) = 0;
  // Live WorldServerThread::executeAction → WorldServer::update. FakeHost = 0.
  virtual uint64_t liveUpdateOnce(float dt) {
    (void)dt;
    return 0;
  }
  virtual WorldRegionRuntimeCoordinator& runtime() = 0;
  virtual WorldRegionRegionalSnapshotShadow& snapshots() = 0;
  virtual WorldRegionStorageLoadShadow& loadShadow() = 0;
};

class WorldRegionBr05VivoFlags {
public:
  static constexpr bool V3MultiplayerOut = true;
  static constexpr bool RequiresGui = false;
  static constexpr bool OpensMultiplayer = false;
  static constexpr bool DenseUint32 = false;
};

// ---------------------------------------------------------------------------
// V1 FakeHost — scratch path bookkeeping + FakeStorage/SnapshotShadow capture
// ---------------------------------------------------------------------------
class WorldRegionFakeScratchWorldHost : public WorldRegionScratchWorldHost {
public:
  static constexpr bool WritesWorldStorage = false;
  static constexpr bool OpensSqlite = false;
  static constexpr bool TouchesWorldServer = false;
  static constexpr bool ConstructsWorldServerThread = false;

  explicit WorldRegionFakeScratchWorldHost(uint64_t worldEpoch, WorldRegionPartition partition,
      bool requireInstalledSectors = true)
    : m_runtime(worldEpoch, std::move(partition), /*creationAllowed*/ true, /*regionalMode*/ true,
          requireInstalledSectors),
      m_loadShadow(m_runtime.fakeStorage()),
      m_snapshots(m_runtime.owners().partition(), m_runtime.fakeStorage(), &m_loadShadow) {}

  WorldRegionBr05VivoSurface surface() const override { return WorldRegionBr05VivoSurface::FakeHost; }
  WorldRegionRuntimeCoordinator& runtime() { return m_runtime; }
  WorldRegionRegionalSnapshotShadow& snapshots() { return m_snapshots; }
  WorldRegionStorageLoadShadow& loadShadow() { return m_loadShadow; }

  bool openScratch(String const& path) override {
    if (path.empty())
      return false;
    resetScratchState();
    m_path = path;
    m_open = true;
    return true;
  }

  bool ensureSectorLoaded(Vec2U sector) override {
    if (!m_open)
      return false;
    auto install = m_runtime.fakeStorage().installSector(sector);
    if (install != WorldRegionFakeStorageInstallResult::Installed
        && install != WorldRegionFakeStorageInstallResult::AlreadyInstalled)
      return false;
    auto promote = m_loadShadow.promoteTo(sector, WorldRegionSectorLoadLevel::Tiles);
    return promote == WorldRegionStorageLoadResult::Applied
        || promote == WorldRegionStorageLoadResult::AlreadyAtLevel;
  }

  Maybe<List<WorldRegionSnapshot>> captureRegionalSnapshots(uint64_t step) override {
    if (!m_open)
      return {};
    return m_snapshots.captureRegionalSnapshots(step);
  }

  bool closeScratch() override {
    if (!m_open)
      return false;
    m_open = false;
    return true;
  }

  bool wipeScratch() override {
    closeScratch();
    resetScratchState();
    m_path = "";
    return true;
  }

  bool scratchOpen() const override { return m_open; }
  String scratchPath() const override { return m_path; }

private:
  void resetScratchState() {
    for (auto const& sector : m_runtime.fakeStorage().installedSectors())
      m_loadShadow.uninstallSector(sector);
    m_snapshots.clearObservations();
  }

  WorldRegionRuntimeCoordinator m_runtime;
  WorldRegionStorageLoadShadow m_loadShadow;
  WorldRegionRegionalSnapshotShadow m_snapshots;
  String m_path;
  bool m_open = false;
};

class WorldRegionBr05VivoV1Driver {
public:
  // Capture from host → storeVersioned on shadow → consumeReadOnly by activeOwner.
  // FakeHost uses its own shadow; live WorldStorage host injects a shadow+runtime.
  static WorldRegionBr05VivoV1Result run(WorldRegionScratchWorldHost& host,
      WorldRegionRuntimeCoordinator& runtime, WorldRegionRegionalSnapshotShadow& shadow,
      WorldRegionBr05VivoV1Request const& request) {
    WorldRegionBr05VivoV1Result result;
    result.surface = host.surface();
    if (!host.openScratch(request.scratchPath))
      return result;
    result.opened = true;

    for (auto const& sector : request.sectors) {
      if (host.ensureSectorLoaded(sector)) {
        ++result.sectorsReady;
        runtime.noteInterest(sector, WorldRegionMemberLevel::Tiles);
      }
    }

    auto frame = host.captureRegionalSnapshots(request.captureStep);
    if (frame) {
      result.snapshotsCaptured = frame->size();
      for (auto const& snap : *frame) {
        auto version = shadow.storeVersioned(runtime.worldEpoch(), snap);
        if (!version)
          continue;
        ++result.versionsStored;
        if (!request.consumeByActiveOwner)
          continue;
        auto owner = runtime.activeOwner(snap.region);
        if (!owner) {
          ++result.consumeRejected;
          continue;
        }
        if (shadow.consumeReadOnly(*owner, *version))
          ++result.consumed;
        else
          ++result.consumeRejected;
      }
    }

    result.ownersAfter = runtime.ownerCount();
    result.closed = host.closeScratch();
    if (request.wipeAfter)
      result.wiped = host.wipeScratch();
    return result;
  }

  static WorldRegionBr05VivoV1Result runFake(WorldRegionFakeScratchWorldHost& host,
      WorldRegionBr05VivoV1Request const& request) {
    return run(host, host.runtime(), host.snapshots(), request);
  }
};

// ---------------------------------------------------------------------------
// V2 FakeHost — FakeWST ticks (+ optional liveUpdateOnce = 0)
// ---------------------------------------------------------------------------
class WorldRegionFakeHeadlessWstHost : public WorldRegionHeadlessWstHost {
public:
  static constexpr bool WritesWorldStorage = false;
  static constexpr bool OpensSqlite = false;
  static constexpr bool TouchesWorldServer = false;
  static constexpr bool ConstructsWorldServerThread = false;

  explicit WorldRegionFakeHeadlessWstHost(uint64_t worldEpoch, WorldRegionPartition partition,
      bool requireInstalledSectors = true)
    : m_fake(worldEpoch, std::move(partition), requireInstalledSectors) {}

  WorldRegionBr05VivoSurface surface() const override { return WorldRegionBr05VivoSurface::FakeHost; }

  WorldRegionFakeWstTickResult shadowTick(WorldRegionFakeWstTickRequest const& request) override {
    return m_fake.tickOnce(request);
  }

  WorldRegionRuntimeCoordinator& runtime() override { return m_fake.runtime(); }
  WorldRegionRegionalSnapshotShadow& snapshots() override { return m_fake.snapshots(); }
  WorldRegionStorageLoadShadow& loadShadow() override { return m_fake.loadShadow(); }
  WorldRegionFakeWorldServerThread& fakeWst() { return m_fake; }

private:
  WorldRegionFakeWorldServerThread m_fake;
};

class WorldRegionBr05VivoV2Driver {
public:
  static WorldRegionBr05VivoV2Result run(WorldRegionHeadlessWstHost& host,
      WorldRegionBr05VivoV2Request const& request) {
    WorldRegionBr05VivoV2Result result;
    result.surface = host.surface();
    result.ran = true;

    WorldRegionFakeWstTickRequest shadowReq;
    shadowReq.interest = request.interest;
    shadowReq.promoteLevel = request.promoteLevel;
    shadowReq.promoteInstalled = true;
    shadowReq.captureSnapshots = request.captureSnapshots;
    shadowReq.consumeByActiveOwner = request.consumeByActiveOwner;

    uint32_t ticks = request.ticks == 0 ? 1u : request.ticks;
    for (uint32_t i = 0; i < ticks; ++i) {
      auto tick = host.shadowTick(shadowReq);
      result.noted += tick.noted;
      result.promoted += tick.promoted;
      result.snapshotsCaptured += tick.snapshotsCaptured;
      result.versionsStored += tick.versionsStored;
      result.consumed += tick.consumed;
      result.consumeRejected += tick.consumeRejected;
      result.liveUpdates += host.liveUpdateOnce(request.dt);
      ++result.ticksRan;
      // Subsequent ticks re-send interest for idempotent promote (AlreadyAtLevel).
    }

    result.ownersAfter = host.runtime().ownerCount();
    return result;
  }
};

}
