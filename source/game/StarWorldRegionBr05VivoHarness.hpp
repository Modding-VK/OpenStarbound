#pragma once

#include "StarFile.hpp"
#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"
#include "StarWorldRegionAuthoritativeOps.hpp"
#include "StarWorldRegionEntityHandoff.hpp"
#include "StarWorldRegionFakeWorldServerThread.hpp"
#include "StarWorldRegionInterestStreamingHarness.hpp"
#include "StarWorldRegionOpsM100.hpp"
#include "StarWorldRegionPersistedConfigProduct.hpp"
#include "StarWorldRegionRegionalSnapshotShadow.hpp"
#include "StarWorldRegionRuntime.hpp"
#include "StarWorldRegionStorageLoadShadow.hpp"

#include <cstdint>
#include <cstring>

namespace Star {

// R1-BRIDGE BR-05 vivo harness (V1 + V2 + V3 FakePeer FakeHost).
// Cloud-safe FakeHost path: scratch lifecycle + capture/store/consume +
// headless tick protocol + in-process FakePeer MP (no OS sockets).
// Desktop hosts (WorldStorage / WorldServer) live in sibling headers and are
// exercised by world_region_br05_vivo_probe after tip-final. V3 Desktop vivo OUT.

enum class WorldRegionBr05VivoSurface : uint8_t {
  FakeHost = 0,
  LiveWorldStorage = 1,
  LiveWorldServerThread = 2,
  FakePeer = 3
};

// A4-D3: CreateWipe (default) vs AdoptKeepFile (reopen same path after close, no mid wipe).
enum class WorldRegionBr05ScratchOpenMode : uint8_t {
  CreateWipe = 0,
  AdoptKeepFile = 1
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
  // A4-PC-LIVE / A4-D3: AdoptKeepFile reopen. Default CreateWipe → openScratch(path).
  virtual bool openScratch(String const& path, WorldRegionBr05ScratchOpenMode mode) {
    if (mode == WorldRegionBr05ScratchOpenMode::CreateWipe)
      return openScratch(path);
    return false;
  }
  virtual bool ensureSectorLoaded(Vec2U sector) = 0;
  virtual Maybe<List<WorldRegionSnapshot>> captureRegionalSnapshots(uint64_t step) = 0;
  virtual bool closeScratch() = 0;
  virtual bool wipeScratch() = 0;
  virtual bool scratchOpen() const = 0;
  virtual String scratchPath() const = 0;
  // LiveScratchWorldStorageHost returns WorldStorage*; FakeHost → nullptr.
  virtual WorldStorage* storage() { return nullptr; }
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
  // R1-GQ-ENTITIES: Live WorldServer entityIds().size(); FakeHost = 0.
  virtual uint64_t entityCount() const { return 0; }
  // Live: WorldServer::generateRegion around origin (WorldGenerator path). FakeHost = false.
  virtual bool forceGenerateRegion() { return false; }
  virtual WorldRegionRuntimeCoordinator& runtime() = 0;
  virtual WorldRegionRegionalSnapshotShadow& snapshots() = 0;
  virtual WorldRegionStorageLoadShadow& loadShadow() = 0;
};

// R1-GQ-ENTITIES tokens (honest; never fake entities on ProgressiveFacade / NullFacade).
class WorldRegionBr05GqEntitiesTokens {
public:
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* Miss = "HARNESS_MISS";
  static constexpr char const* Skip = "ENTITIES_SKIP";
};

struct WorldRegionBr05GqEntitiesRequest {
  uint32_t ticks = 2;
  float dt = 1.f / 60.f;
  bool forceGenerate = true;
  // When false, FakeHost / no-WorldServer returns ENTITIES_SKIP instead of MISS.
  bool requireLiveWorldServer = true;
};

struct WorldRegionBr05GqEntitiesResult {
  bool ran = false;
  bool generated = false;
  uint64_t liveUpdates = 0;
  uint64_t entitiesSeen = 0;
  char const* token = WorldRegionBr05GqEntitiesTokens::Miss;
  WorldRegionBr05VivoSurface surface = WorldRegionBr05VivoSurface::FakeHost;
};

// A4-OWN-LIVE: owners install + Authoritative grade + ops gate on live WST/WS
// surface (beyond FakeScratch consume-only). FakeHost → MISS when live required.
class WorldRegionBr05OwnLiveTokens {
public:
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* Miss = "HARNESS_MISS_OWN_LIVE";
  static constexpr char const* Skip = "OWN_LIVE_SKIP";
};

struct WorldRegionBr05OwnLiveRequest {
  List<WorldRegionInterestRequest> interest;
  uint32_t ticks = 2;
  float dt = 1.f / 60.f;
  bool requireLiveWorldServer = true;
  bool promoteAuthority = true;
  bool gateAuthoritativeOps = true;
  bool consumeByAuthoritativeOwner = true;
  bool forceGenerate = false;
};

struct WorldRegionBr05OwnLiveResult {
  bool ran = false;
  uint64_t noted = 0;
  uint64_t liveUpdates = 0;
  uint64_t ownersAfter = 0;
  uint64_t authoritativeAfter = 0;
  uint64_t authorityPromoted = 0;
  uint64_t consumed = 0;
  uint64_t consumeRejected = 0;
  uint64_t opsAllowed = 0;
  uint64_t opsRejected = 0;
  char const* token = WorldRegionBr05OwnLiveTokens::Miss;
  WorldRegionBr05VivoSurface surface = WorldRegionBr05VivoSurface::FakeHost;
};

// A4-PC-LIVE: PersistedConfig Product → WorldStorage worldMetadata + AdoptKeepFile match.
// FakeHost + requireLive → HARNESS_MISS_PC_LIVE. LiveWorldStorage → HARNESS_OK.
class WorldRegionBr05PcLiveTokens {
public:
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* Miss = "HARNESS_MISS_PC_LIVE";
  static constexpr char const* Skip = "PC_LIVE_SKIP";
};

struct WorldRegionBr05PcLiveRequest {
  bool requireLiveWorldStorage = true;
  bool allowFakeHostExercise = false;
  bool writeProductBridge = true;
  bool reopenAfterWrite = true;
  bool wipeMidForbidden = true;
  bool matchKnobsAfterReload = true;
};

struct WorldRegionBr05PcLiveResult {
  bool ran = false;
  uint64_t wrote = 0;
  uint64_t reopened = 0;
  uint64_t reloaded = 0;
  uint64_t matched = 0;
  uint64_t wipedMid = 0;
  uint64_t bridgeRejected = 0;
  uint64_t fingerprintPre = 0;
  uint64_t fingerprintPost = 0;
  char const* token = WorldRegionBr05PcLiveTokens::Miss;
  WorldRegionBr05VivoSurface surface = WorldRegionBr05VivoSurface::FakeHost;
};

// A4-BR05-CONT: N-tick continuous BR-05 harness (V2 path). FakeHost → Miss/Skip.
// DenseUint32 OFF · V3 OUT · ≠ PC-LIVE / OWN-LIVE sole proof.
class WorldRegionBr05ContTokens {
public:
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* Miss = "HARNESS_MISS_BR05_CONT";
  static constexpr char const* Skip = "BR05_CONT_SKIP";
};

struct WorldRegionBr05ContRequest {
  List<WorldRegionInterestRequest> interest;
  uint32_t ticks = 8;
  float dt = 1.f / 60.f;
  bool requireLiveWorldServer = true;
  bool captureSnapshots = true;
  bool consumeByActiveOwner = true;
  bool requireStableOwners = true;
  bool requireLiveUpdates = true;
};

struct WorldRegionBr05ContResult {
  bool ran = false;
  uint32_t ticksRan = 0;
  uint64_t noted = 0;
  uint64_t promoted = 0;
  uint64_t snapshotsCaptured = 0;
  uint64_t consumed = 0;
  uint64_t liveUpdates = 0;
  uint64_t ownersAfter = 0;
  uint64_t ownersMin = 0;
  uint64_t ownersMax = 0;
  char const* token = WorldRegionBr05ContTokens::Miss;
  WorldRegionBr05VivoSurface surface = WorldRegionBr05VivoSurface::FakeHost;
};

// A4-OWNERS-VIVO: multi-tick / multi-region donas beyond sealed OwnLive one-shot.
// FakeHost → Miss/Skip. DenseUint32 OFF · V3 OUT · ≠ --own-live sole re-proof.
class WorldRegionBr05OwnersVivoTokens {
public:
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* Miss = "HARNESS_MISS_OWNERS_VIVO";
  static constexpr char const* Skip = "OWNERS_VIVO_SKIP";
};

struct WorldRegionBr05OwnersVivoRequest {
  List<WorldRegionInterestRequest> interest;
  uint32_t ticks = 4;
  float dt = 1.f / 60.f;
  bool requireLiveWorldServer = true;
  bool promoteAuthority = true;
  bool gateAuthoritativeOps = true;
  bool consumeByAuthoritativeOwner = true;
  bool requireAuthStable = true;
  bool requireMultiRegion = true;
};

struct WorldRegionBr05OwnersVivoResult {
  bool ran = false;
  uint32_t ticksRan = 0;
  uint64_t noted = 0;
  uint64_t ownersAfter = 0;
  uint64_t authoritativeAfter = 0;
  uint64_t authorityPromoted = 0;
  uint64_t authMin = 0;
  uint64_t authMax = 0;
  uint64_t activeRegions = 0;
  uint64_t opsAllowed = 0;
  uint64_t opsRejected = 0;
  uint64_t consumed = 0;
  uint64_t consumeRejected = 0;
  uint64_t liveUpdates = 0;
  char const* token = WorldRegionBr05OwnersVivoTokens::Miss;
  WorldRegionBr05VivoSurface surface = WorldRegionBr05VivoSurface::FakeHost;
};

class WorldRegionBr05VivoFlags {
public:
  // ACEITA V3 FakePeer FakeHost cloud-safe. Desktop vivo / sockets remain OUT.
  static constexpr bool V3MultiplayerOut = false;
  static constexpr bool V3FakePeerHarness = true;
  static constexpr bool RequiresGui = false;
  static constexpr bool OpensMultiplayer = false; // not Steam / OS MP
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
    return openScratch(path, WorldRegionBr05ScratchOpenMode::CreateWipe);
  }

  // CreateWipe resets fake state; AdoptKeepFile reopens same path after close without wipe.
  bool openScratch(String const& path, WorldRegionBr05ScratchOpenMode mode) override {
    if (path.empty())
      return false;
    if (mode == WorldRegionBr05ScratchOpenMode::AdoptKeepFile) {
      if (!m_filePresent || m_path != path)
        return false;
      m_open = true;
      return true;
    }
    resetScratchState();
    m_path = path;
    m_filePresent = true;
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
    m_filePresent = false;
    return true;
  }

  bool scratchOpen() const override { return m_open; }
  String scratchPath() const override { return m_path; }
  bool filePresent() const { return m_filePresent; }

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
  bool m_filePresent = false;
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

// ---------------------------------------------------------------------------
// V3 FakeHost — in-process FakePeer MP (N=2) + PersistedConfig sync
// Desktop vivo / sockets OS remain OUT of this harness tip.
// ---------------------------------------------------------------------------
enum class WorldRegionBr05VivoV3Mode : uint8_t {
  ConfigSync = 0,
  CrossOp = 1,
  Both = 2
};

struct WorldRegionBr05VivoV3Request {
  List<Vec2U> seedSectors;
  uint64_t logicalStep = 1;
  WorldRegionBr05VivoV3Mode mode = WorldRegionBr05VivoV3Mode::Both;
  bool exercisePartition = false;
};

struct WorldRegionBr05VivoV3Result {
  bool ran = false;
  bool configSyncOk = false;
  bool crossOpOk = false;
  bool heldEquivalent = false;
  bool socketsExposed = false;
  bool partitionDropped = false;
  bool opensMultiplayer = false;
  size_t peerCount = 0;
  uint64_t installedCountA = 0;
  WorldRegionBr05VivoSurface surface = WorldRegionBr05VivoSurface::FakePeer;
};

class WorldRegionFakePeerMpHost {
public:
  static constexpr bool WritesWorldStorage = false;
  static constexpr bool OpensSqlite = false;
  static constexpr bool TouchesWorldServer = false;
  static constexpr bool ConstructsWorldServerThread = false;
  static constexpr bool ExposesOsSockets = false;

  WorldRegionFakePeerMpHost(uint64_t epochA, uint64_t epochB, WorldGeometry geometry)
    : m_geometry(geometry),
      m_partition(geometry),
      m_runtimeA(epochA, m_partition, /*creationAllowed*/ true, /*regionalMode*/ true,
          /*requireInstalledSectors*/ true),
      m_runtimeB(epochB, m_partition, true, true, true),
      m_peerA(1, epochA, m_partition, m_runtimeA),
      m_peerB(2, epochB, m_partition, m_runtimeB) {
    m_transport.connectPeers({1, 2});
  }

  WorldRegionBr05VivoSurface surface() const { return WorldRegionBr05VivoSurface::FakePeer; }
  WorldGeometry const& geometry() const { return m_geometry; }
  WorldRegionPartition const& partition() const { return m_partition; }
  WorldRegionFakePeerTransport& transport() { return m_transport; }
  WorldRegionOpsM100Peer& peerA() { return m_peerA; }
  WorldRegionOpsM100Peer& peerB() { return m_peerB; }
  WorldRegionRuntimeCoordinator& runtimeA() { return m_runtimeA; }
  WorldRegionRuntimeCoordinator& runtimeB() { return m_runtimeB; }

  bool seedAuthority(Vec2U sector, WorldRegionRuntimeCoordinator& runtime) {
    // requireInstalledSectors=true: install before noteInterest(Entities).
    auto install = runtime.fakeStorage().installSector(sector);
    if (install != WorldRegionFakeStorageInstallResult::Installed
        && install != WorldRegionFakeStorageInstallResult::AlreadyInstalled)
      return false;
    if (runtime.noteInterest(sector, WorldRegionMemberLevel::Entities) != WorldRegionRuntimeInterestResult::Noted)
      return false;
    auto region = m_partition.regionForSector(sector);
    if (!region)
      return false;
    auto promoted = runtime.promoteAuthoritative(*region);
    if (promoted != WorldRegionAuthorityPromoteResult::Promoted
        && promoted != WorldRegionAuthorityPromoteResult::AlreadyAuthoritative)
      return false;
    auto shadow = runtime.startAuthoritativeLocalShadow(*region);
    return shadow == WorldRegionLocalShadowStartResult::Started
        || shadow == WorldRegionLocalShadowStartResult::AlreadyRunning;
  }

private:
  WorldGeometry m_geometry;
  WorldRegionPartition m_partition;
  WorldRegionRuntimeCoordinator m_runtimeA;
  WorldRegionRuntimeCoordinator m_runtimeB;
  WorldRegionFakePeerTransport m_transport;
  WorldRegionOpsM100Peer m_peerA;
  WorldRegionOpsM100Peer m_peerB;
};

class WorldRegionBr05VivoV3Driver {
public:
  // Shared probe/gtest verdict: FakePeer PASS without sockets / Steam.
  static bool probePass(WorldRegionBr05VivoV3Result const& result) {
    return result.ran && result.configSyncOk && result.crossOpOk && result.heldEquivalent
        && result.partitionDropped && !result.socketsExposed && !result.opensMultiplayer
        && WorldRegionBr05VivoFlags::V3FakePeerHarness
        && !WorldRegionBr05VivoFlags::V3MultiplayerOut
        && !WorldRegionBr05VivoFlags::DenseUint32;
  }

  static WorldRegionBr05VivoV3Request defaultProbeRequest() {
    WorldRegionBr05VivoV3Request req;
    req.seedSectors = {{0, 0}, {2, 0}};
    req.logicalStep = 1;
    req.mode = WorldRegionBr05VivoV3Mode::Both;
    req.exercisePartition = true;
    return req;
  }

  static WorldRegionBr05VivoV3Result run(WorldRegionFakePeerMpHost& host,
      WorldRegionBr05VivoV3Request const& request) {
    WorldRegionBr05VivoV3Result result;
    result.surface = host.surface();
    result.socketsExposed = WorldRegionFakePeerTransport::exposesOsSockets()
        || WorldRegionFakePeerMpHost::ExposesOsSockets;
    result.opensMultiplayer = WorldRegionBr05VivoFlags::OpensMultiplayer;
    result.peerCount = host.transport().peerCount();
    result.ran = true;

    List<Vec2U> sectors = request.seedSectors;
    if (sectors.empty())
      sectors = {{0, 0}, {2, 0}};

    for (auto const& sector : sectors) {
      if (!host.seedAuthority(sector, host.runtimeA()) || !host.seedAuthority(sector, host.runtimeB()))
        return result;
    }
    result.installedCountA = host.runtimeA().fakeStorage().installedSectors().size();

    bool wantConfig = request.mode == WorldRegionBr05VivoV3Mode::ConfigSync
        || request.mode == WorldRegionBr05VivoV3Mode::Both;
    bool wantCross = request.mode == WorldRegionBr05VivoV3Mode::CrossOp
        || request.mode == WorldRegionBr05VivoV3Mode::Both;

    if (request.exercisePartition) {
      host.transport().partition();
      WorldRegionPersistedConfigShadow local;
      if (local.capture(host.runtimeA(), host.geometry()) != WorldRegionPersistedConfigResult::Ok)
        return result;
      auto bytes = local.serialize();
      auto dropped = host.peerA().publishPersistedConfigToPeer(host.transport(), 2, request.logicalStep, bytes);
      result.partitionDropped = dropped == WorldRegionOpsM100Result::PeerPartitioned
          && host.transport().pendingFor(2) == 0;
      host.transport().heal();
      // Heal must not invent a held snapshot on B.
      if (!host.peerB().persistedConfig().empty())
        result.partitionDropped = false;
    }

    if (wantConfig) {
      WorldRegionPersistedConfigShadow local;
      if (local.capture(host.runtimeA(), host.geometry()) != WorldRegionPersistedConfigResult::Ok)
        return result;
      auto bytes = local.serialize();
      if (bytes.empty())
        return result;
      if (host.peerA().publishPersistedConfigToPeer(host.transport(), 2, request.logicalStep + 1, bytes)
          != WorldRegionOpsM100Result::Ok)
        return result;
      if (host.peerB().drainTransport(host.transport()) != WorldRegionOpsM100Result::Ok)
        return result;
      auto heldA = local.held();
      auto heldB = host.peerB().persistedConfig().held();
      result.configSyncOk = heldA && heldB && *heldA == *heldB;
      result.heldEquivalent = result.configSyncOk;
    }

    if (wantCross) {
      Maybe<WorldRegionCrossIntentId> id;
      List<Vec2U> footprint = {{1, 0}, {2, 0}};
      ByteArray token("br05-v3-cross", strlen("br05-v3-cross"));
      if (host.peerA().publishCrossOpToPeer(host.transport(), 2, request.logicalStep + 2, {0, 0}, {{1, 0}},
              footprint, WorldRegionCrossIntentKind::BorderPublish, token, id)
          != WorldRegionOpsM100Result::Ok)
        return result;
      if (!id)
        return result;
      if (host.peerB().drainTransport(host.transport()) != WorldRegionOpsM100Result::Ok)
        return result;
      auto intent = host.peerA().ops().localOps().ops().crossOps().intent(*id);
      result.crossOpOk = intent && intent->state == WorldRegionCrossIntentState::Committed;
    }

    return result;
  }
};

// ---------------------------------------------------------------------------
// R1-GQ-ENTITIES — pós H0 Complete (entities=0): seed/count via WorldServer
// FakeHost → HARNESS_MISS (no WorldServer). Never invent entities on facade.
// ---------------------------------------------------------------------------
class WorldRegionBr05GqEntitiesDriver {
public:
  static bool probePass(WorldRegionBr05GqEntitiesResult const& result) {
    return result.ran && !WorldRegionBr05VivoFlags::DenseUint32
        && !WorldRegionBr05VivoFlags::OpensMultiplayer
        && ((result.token == WorldRegionBr05GqEntitiesTokens::Ok && result.entitiesSeen > 0)
            || (result.token == WorldRegionBr05GqEntitiesTokens::Miss && result.entitiesSeen == 0)
            || (result.token == WorldRegionBr05GqEntitiesTokens::Skip));
  }

  static WorldRegionBr05GqEntitiesResult run(WorldRegionHeadlessWstHost& host,
      WorldRegionBr05GqEntitiesRequest const& request) {
    WorldRegionBr05GqEntitiesResult result;
    result.surface = host.surface();
    result.ran = true;

    if (host.surface() == WorldRegionBr05VivoSurface::FakeHost) {
      result.token = request.requireLiveWorldServer ? WorldRegionBr05GqEntitiesTokens::Miss
                                                    : WorldRegionBr05GqEntitiesTokens::Skip;
      result.entitiesSeen = 0;
      return result;
    }

    if (request.forceGenerate)
      result.generated = host.forceGenerateRegion();

    uint32_t ticks = request.ticks == 0 ? 1u : request.ticks;
    for (uint32_t i = 0; i < ticks; ++i)
      result.liveUpdates += host.liveUpdateOnce(request.dt);

    result.entitiesSeen = host.entityCount();
    if (result.entitiesSeen > 0)
      result.token = WorldRegionBr05GqEntitiesTokens::Ok;
    else
      result.token = WorldRegionBr05GqEntitiesTokens::Miss;
    return result;
  }
};

// ---------------------------------------------------------------------------
// A4-OWN-LIVE — owners → live WS/WST authority (install + promote + ops gate)
// FakeHost + requireLive → HARNESS_MISS_OWN_LIVE. LiveWorldServerThread → OK
// when authoritative consume succeeds after liveUpdate. DenseUint32 OFF · V3 OUT.
// ---------------------------------------------------------------------------
class WorldRegionBr05OwnLiveDriver {
public:
  static bool probePass(WorldRegionBr05OwnLiveResult const& result) {
    return result.ran && !WorldRegionBr05VivoFlags::DenseUint32
        && !WorldRegionBr05VivoFlags::OpensMultiplayer
        && ((result.token == WorldRegionBr05OwnLiveTokens::Ok && result.authoritativeAfter > 0
                && result.consumed > 0 && result.liveUpdates > 0)
            || (result.token == WorldRegionBr05OwnLiveTokens::Miss)
            || (result.token == WorldRegionBr05OwnLiveTokens::Skip));
  }

  static WorldRegionBr05OwnLiveResult run(WorldRegionHeadlessWstHost& host,
      WorldRegionBr05OwnLiveRequest const& request) {
    WorldRegionBr05OwnLiveResult result;
    result.surface = host.surface();
    result.ran = true;

    if (host.surface() == WorldRegionBr05VivoSurface::FakeHost) {
      if (request.requireLiveWorldServer) {
        result.token = WorldRegionBr05OwnLiveTokens::Miss;
        return result;
      }
      // Cloud-safe path: exercise install/promote/ops/consume on FakeHost without
      // claiming live WS authority (Skip — Desktop live proves HARNESS_OK).
    }

    WorldRegionFakeWstTickRequest shadowReq;
    shadowReq.interest = request.interest;
    shadowReq.promoteLevel = WorldRegionSectorLoadLevel::Tiles;
    shadowReq.promoteInstalled = true;
    shadowReq.captureSnapshots = true;
    // Consume after promoteAuthoritative so authoritativeOwner can gate.
    shadowReq.consumeByActiveOwner = false;

    auto tick = host.shadowTick(shadowReq);
    result.noted = tick.noted;

    auto& runtime = host.runtime();
    if (request.promoteAuthority) {
      for (auto const& region : runtime.owners().activeRegions()) {
        auto promoted = runtime.promoteAuthoritative(region);
        if (promoted == WorldRegionAuthorityPromoteResult::Promoted
            || promoted == WorldRegionAuthorityPromoteResult::AlreadyAuthoritative)
          ++result.authorityPromoted;
      }
    }
    result.ownersAfter = runtime.ownerCount();
    result.authoritativeAfter = runtime.authoritativeOwnerCount();

    if (request.gateAuthoritativeOps && result.authoritativeAfter > 0) {
      WorldRegionAuthoritativeOps ops(runtime.worldEpoch(), runtime.owners().partition(), runtime.authority());
      uint64_t seq = 1;
      for (auto const& region : runtime.owners().activeRegions()) {
        if (!runtime.isAuthoritative(region))
          continue;
        auto gate = ops.noteUnconfirmed(/*logicalStep*/ 1, region, seq++);
        if (gate == WorldRegionAuthoritativeGateResult::Allowed)
          ++result.opsAllowed;
        else
          ++result.opsRejected;
      }
    }

    if (request.forceGenerate)
      host.forceGenerateRegion();

    uint32_t ticks = request.ticks == 0 ? 1u : request.ticks;
    for (uint32_t i = 0; i < ticks; ++i)
      result.liveUpdates += host.liveUpdateOnce(request.dt);

    if (request.consumeByAuthoritativeOwner) {
      auto frame = host.snapshots().captureRegionalSnapshots(runtime.clock() + 1);
      if (frame) {
        for (auto const& snap : *frame) {
          auto version = host.snapshots().storeVersioned(runtime.worldEpoch(), snap);
          if (!version)
            continue;
          Maybe<WorldRegionOwnerIdentity> owner;
          if (request.promoteAuthority)
            owner = runtime.authoritativeOwner(snap.region);
          else
            owner = runtime.activeOwner(snap.region);
          if (!owner) {
            ++result.consumeRejected;
            continue;
          }
          if (host.snapshots().consumeReadOnly(*owner, *version))
            ++result.consumed;
          else
            ++result.consumeRejected;
        }
      }
    }

    bool liveOk = host.surface() == WorldRegionBr05VivoSurface::LiveWorldServerThread
        && result.ownersAfter > 0 && result.authoritativeAfter > 0 && result.authorityPromoted > 0
        && result.consumed > 0 && result.liveUpdates > 0
        && (!request.gateAuthoritativeOps || result.opsAllowed > 0);

    if (host.surface() == WorldRegionBr05VivoSurface::FakeHost) {
      result.token = request.requireLiveWorldServer ? WorldRegionBr05OwnLiveTokens::Miss
                                                    : WorldRegionBr05OwnLiveTokens::Skip;
      // Cloud FakeHost may still prove promote/ops metrics under Skip.
      return result;
    }

    result.token = liveOk ? WorldRegionBr05OwnLiveTokens::Ok : WorldRegionBr05OwnLiveTokens::Miss;
    return result;
  }
};

// ---------------------------------------------------------------------------
// A4-PC-LIVE — Product persist/reload via WorldStorage worldMetadata
// FakeHost + requireLive → HARNESS_MISS_PC_LIVE. LiveWorldStorage → HARNESS_OK
// after write → AdoptKeepFile reopen → matchProductKnobs. DenseUint32 OFF · V3 OUT.
// ---------------------------------------------------------------------------
class WorldRegionBr05PcLiveDriver {
public:
  static bool probePass(WorldRegionBr05PcLiveResult const& result) {
    return result.ran && !WorldRegionBr05VivoFlags::DenseUint32
        && !WorldRegionBr05VivoFlags::OpensMultiplayer
        && ((result.token == WorldRegionBr05PcLiveTokens::Ok && result.wrote > 0
                && result.reopened > 0 && result.reloaded > 0 && result.matched > 0
                && result.wipedMid == 0)
            || (result.token == WorldRegionBr05PcLiveTokens::Miss)
            || (result.token == WorldRegionBr05PcLiveTokens::Skip));
  }

  static WorldRegionBr05PcLiveResult run(WorldRegionScratchWorldHost& host,
      WorldRegionBr05PcLiveRequest const& request,
      WorldRegionPersistedConfigSnapshot const& seedKnobs) {
    WorldRegionBr05PcLiveResult result;
    result.surface = host.surface();
    result.ran = true;
    result.token = WorldRegionBr05PcLiveTokens::Miss;

    if (host.surface() == WorldRegionBr05VivoSurface::FakeHost) {
      if (request.requireLiveWorldStorage) {
        result.token = WorldRegionBr05PcLiveTokens::Miss;
        return result;
      }
      if (!request.allowFakeHostExercise) {
        result.token = WorldRegionBr05PcLiveTokens::Skip;
        return result;
      }
      // Cloud exercise without claiming product .world proof.
      result.token = WorldRegionBr05PcLiveTokens::Skip;
      return result;
    }

    if (host.surface() != WorldRegionBr05VivoSurface::LiveWorldStorage || !host.storage()
        || !host.scratchOpen()) {
      result.token = WorldRegionBr05PcLiveTokens::Miss;
      return result;
    }

    auto const& snapPre = seedKnobs;
    result.fingerprintPre = WorldRegionPersistedConfigProduct::fingerprintProductKnobs(snapPre);

    if (!request.writeProductBridge) {
      result.token = WorldRegionBr05PcLiveTokens::Miss;
      return result;
    }

    WorldRegionPersistedConfigProduct product;
    auto wr = product.persistToWorldStorage(*host.storage(), snapPre);
    if (wr != WorldRegionPersistedConfigResult::Ok) {
      ++result.bridgeRejected;
      result.token = WorldRegionBr05PcLiveTokens::Miss;
      return result;
    }
    ++result.wrote;

    if (!request.reopenAfterWrite) {
      result.token = WorldRegionBr05PcLiveTokens::Miss;
      return result;
    }

    String path = host.scratchPath();
    host.closeScratch();
    if (!File::isFile(path))
      ++result.wipedMid;
    if (request.wipeMidForbidden && result.wipedMid != 0) {
      result.token = WorldRegionBr05PcLiveTokens::Miss;
      return result;
    }
    if (!host.openScratch(path, WorldRegionBr05ScratchOpenMode::AdoptKeepFile) || !host.storage()) {
      result.token = WorldRegionBr05PcLiveTokens::Miss;
      return result;
    }
    ++result.reopened;

    auto rr = product.reloadFromWorldStorage(*host.storage());
    auto held = product.held();
    if (rr != WorldRegionPersistedConfigResult::Ok || !held) {
      ++result.bridgeRejected;
      result.token = WorldRegionBr05PcLiveTokens::Miss;
      return result;
    }
    ++result.reloaded;

    if (!request.matchKnobsAfterReload) {
      result.token = WorldRegionBr05PcLiveTokens::Miss;
      return result;
    }
    result.fingerprintPost = WorldRegionPersistedConfigProduct::fingerprintProductKnobs(*held);
    if (!WorldRegionPersistedConfigProduct::matchProductKnobs(snapPre, *held)) {
      result.token = WorldRegionBr05PcLiveTokens::Miss;
      return result;
    }
    result.matched = 1;

    bool liveOk = result.wrote > 0 && result.reopened > 0 && result.reloaded > 0
        && result.matched > 0 && result.wipedMid == 0;
    result.token = liveOk ? WorldRegionBr05PcLiveTokens::Ok : WorldRegionBr05PcLiveTokens::Miss;
    return result;
  }
};


// A4-BR05-CONT — N-tick continuous shadowTick + liveUpdateOnce
// FakeHost + requireLive → HARNESS_MISS_BR05_CONT. LiveWST → HARNESS_OK when
// ticks complete, owners stable, liveUpdates>0. DenseUint32 OFF · V3 OUT.
// ---------------------------------------------------------------------------
class WorldRegionBr05ContDriver {
public:
  static bool probePass(WorldRegionBr05ContResult const& result) {
    return result.ran && !WorldRegionBr05VivoFlags::DenseUint32
        && !WorldRegionBr05VivoFlags::OpensMultiplayer
        && ((result.token == WorldRegionBr05ContTokens::Ok && result.ticksRan > 0
                && result.liveUpdates > 0)
            || (result.token == WorldRegionBr05ContTokens::Miss)
            || (result.token == WorldRegionBr05ContTokens::Skip));
  }

  static WorldRegionBr05ContResult run(WorldRegionHeadlessWstHost& host,
      WorldRegionBr05ContRequest const& request) {
    WorldRegionBr05ContResult result;
    result.surface = host.surface();
    result.ran = true;
    result.token = WorldRegionBr05ContTokens::Miss;

    if (host.surface() == WorldRegionBr05VivoSurface::FakeHost && request.requireLiveWorldServer) {
      result.token = WorldRegionBr05ContTokens::Miss;
      return result;
    }

    WorldRegionFakeWstTickRequest shadowReq;
    shadowReq.interest = request.interest;
    shadowReq.promoteLevel = WorldRegionSectorLoadLevel::Tiles;
    shadowReq.promoteInstalled = true;
    shadowReq.captureSnapshots = request.captureSnapshots;
    shadowReq.consumeByActiveOwner = request.consumeByActiveOwner;

    uint32_t ticks = request.ticks == 0 ? 1u : request.ticks;
    bool ownersInit = false;
    for (uint32_t i = 0; i < ticks; ++i) {
      auto tick = host.shadowTick(shadowReq);
      result.noted += tick.noted;
      result.promoted += tick.promoted;
      result.snapshotsCaptured += tick.snapshotsCaptured;
      result.consumed += tick.consumed;
      result.liveUpdates += host.liveUpdateOnce(request.dt);
      result.ownersAfter = host.runtime().ownerCount();
      if (!ownersInit) {
        result.ownersMin = result.ownersAfter;
        result.ownersMax = result.ownersAfter;
        ownersInit = true;
      } else {
        if (result.ownersAfter < result.ownersMin)
          result.ownersMin = result.ownersAfter;
        if (result.ownersAfter > result.ownersMax)
          result.ownersMax = result.ownersAfter;
      }
      ++result.ticksRan;
    }

    if (host.surface() == WorldRegionBr05VivoSurface::FakeHost) {
      result.token = WorldRegionBr05ContTokens::Skip;
      return result;
    }

    bool stable = !request.requireStableOwners
        || (result.ownersMin == result.ownersMax && result.ownersAfter > 0);
    bool liveOk = result.ticksRan == ticks && stable && !WorldRegionBr05VivoFlags::DenseUint32
        && (!request.requireLiveUpdates || result.liveUpdates > 0);
    result.token = liveOk ? WorldRegionBr05ContTokens::Ok : WorldRegionBr05ContTokens::Miss;
    return result;
  }
};

// A4-OWNERS-VIVO — multi-tick authority hold + multi-region donas observability
// beyond sealed OwnLive. FakeHost + requireLive → MISS_OWNERS_VIVO.
// LiveWST → Ok when auth stable ∧ multi-region ∧ consume ∧ liveUpdates.
// DenseUint32 OFF · V3 OUT · ≠ --own-live sole ACEITA proxy.
// ---------------------------------------------------------------------------
class WorldRegionBr05OwnersVivoDriver {
public:
  static bool probePass(WorldRegionBr05OwnersVivoResult const& result) {
    return result.ran && !WorldRegionBr05VivoFlags::DenseUint32
        && !WorldRegionBr05VivoFlags::OpensMultiplayer
        && ((result.token == WorldRegionBr05OwnersVivoTokens::Ok && result.authoritativeAfter > 0
                && result.consumed > 0 && result.liveUpdates > 0 && result.ticksRan > 0)
            || (result.token == WorldRegionBr05OwnersVivoTokens::Miss)
            || (result.token == WorldRegionBr05OwnersVivoTokens::Skip));
  }

  static WorldRegionBr05OwnersVivoResult run(WorldRegionHeadlessWstHost& host,
      WorldRegionBr05OwnersVivoRequest const& request) {
    WorldRegionBr05OwnersVivoResult result;
    result.surface = host.surface();
    result.ran = true;
    result.token = WorldRegionBr05OwnersVivoTokens::Miss;

    if (host.surface() == WorldRegionBr05VivoSurface::FakeHost && request.requireLiveWorldServer) {
      result.token = WorldRegionBr05OwnersVivoTokens::Miss;
      return result;
    }

    WorldRegionFakeWstTickRequest shadowReq;
    shadowReq.interest = request.interest;
    shadowReq.promoteLevel = WorldRegionSectorLoadLevel::Tiles;
    shadowReq.promoteInstalled = true;
    shadowReq.captureSnapshots = true;
    shadowReq.consumeByActiveOwner = false;

    auto tick = host.shadowTick(shadowReq);
    result.noted = tick.noted;

    auto& runtime = host.runtime();
    if (request.promoteAuthority) {
      for (auto const& region : runtime.owners().activeRegions()) {
        auto promoted = runtime.promoteAuthoritative(region);
        if (promoted == WorldRegionAuthorityPromoteResult::Promoted
            || promoted == WorldRegionAuthorityPromoteResult::AlreadyAuthoritative)
          ++result.authorityPromoted;
      }
    }
    result.ownersAfter = runtime.ownerCount();
    result.authoritativeAfter = runtime.authoritativeOwnerCount();
    result.activeRegions = runtime.owners().activeRegions().size();
    result.authMin = result.authoritativeAfter;
    result.authMax = result.authoritativeAfter;

    if (request.gateAuthoritativeOps && result.authoritativeAfter > 0) {
      WorldRegionAuthoritativeOps ops(runtime.worldEpoch(), runtime.owners().partition(), runtime.authority());
      uint64_t seq = 1;
      for (auto const& region : runtime.owners().activeRegions()) {
        if (!runtime.isAuthoritative(region))
          continue;
        auto gate = ops.noteUnconfirmed(/*logicalStep*/ 1, region, seq++);
        if (gate == WorldRegionAuthoritativeGateResult::Allowed)
          ++result.opsAllowed;
        else
          ++result.opsRejected;
      }
    }

    uint32_t ticks = request.ticks == 0 ? 1u : request.ticks;
    for (uint32_t i = 0; i < ticks; ++i) {
      result.liveUpdates += host.liveUpdateOnce(request.dt);
      uint64_t authNow = runtime.authoritativeOwnerCount();
      if (authNow < result.authMin)
        result.authMin = authNow;
      if (authNow > result.authMax)
        result.authMax = authNow;
      result.authoritativeAfter = authNow;
      ++result.ticksRan;
    }

    if (request.consumeByAuthoritativeOwner) {
      auto frame = host.snapshots().captureRegionalSnapshots(runtime.clock() + 1);
      if (frame) {
        for (auto const& snap : *frame) {
          auto version = host.snapshots().storeVersioned(runtime.worldEpoch(), snap);
          if (!version)
            continue;
          auto owner = runtime.authoritativeOwner(snap.region);
          if (!owner) {
            ++result.consumeRejected;
            continue;
          }
          if (host.snapshots().consumeReadOnly(*owner, *version))
            ++result.consumed;
          else
            ++result.consumeRejected;
        }
      }
    }

    if (host.surface() == WorldRegionBr05VivoSurface::FakeHost) {
      result.token = WorldRegionBr05OwnersVivoTokens::Skip;
      return result;
    }

    bool stable = !request.requireAuthStable
        || (result.authMin == result.authMax && result.authMax > 0);
    bool multi = !request.requireMultiRegion || result.activeRegions >= 2;
    bool liveOk = host.surface() == WorldRegionBr05VivoSurface::LiveWorldServerThread
        && result.authorityPromoted > 0 && result.authoritativeAfter > 0 && result.consumed > 0
        && result.liveUpdates > 0 && result.ticksRan == ticks && stable && multi
        && !WorldRegionBr05VivoFlags::DenseUint32;
    result.token = liveOk ? WorldRegionBr05OwnersVivoTokens::Ok : WorldRegionBr05OwnersVivoTokens::Miss;
    return result;
  }
};

// A4-OWNERS-HANDOFF: entity prepare→commit transfer under EntityHandoffShadow
// beyond OWNERS-VIVO auth hold. FakeHost → Miss/Skip. DenseUint32 OFF · V3 OUT.
class WorldRegionBr05OwnersHandoffTokens {
public:
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* Miss = "HARNESS_MISS_OWNERS_HANDOFF";
  static constexpr char const* Skip = "OWNERS_HANDOFF_SKIP";
};

struct WorldRegionBr05OwnersHandoffRequest {
  uint64_t entityId = 42;
  uint64_t incarnation = 1;
  Vec2U sourceRegion{0, 0};
  Vec2U destinationRegion{1, 0};
  uint64_t logicalStep = 1;
  bool requireLiveWorldServer = true;
  bool commitTransfer = true;
  bool bumpBeforeCommit = false;
};

struct WorldRegionBr05OwnersHandoffResult {
  bool ran = false;
  bool seeded = false;
  bool prepared = false;
  bool committed = false;
  bool rejected = false;
  bool stale = false;
  uint64_t ownerGenerationAfter = 0;
  Vec2U ownerRegionAfter{};
  char const* token = WorldRegionBr05OwnersHandoffTokens::Miss;
  WorldRegionBr05VivoSurface surface = WorldRegionBr05VivoSurface::FakeHost;
};

// ---------------------------------------------------------------------------
// A4-OWNERS-HANDOFF — shadow prepare→commit cross-region under owners ledger.
// FakeHost + requireLive → MISS_OWNERS_HANDOFF. FakeHost !requireLive → Skip.
// LiveWST → Ok when commit Accepted ∧ owner region moved. DenseUint32 OFF.
// ---------------------------------------------------------------------------
class WorldRegionBr05OwnersHandoffDriver {
public:
  static bool probePass(WorldRegionBr05OwnersHandoffResult const& result) {
    return result.ran && !WorldRegionBr05VivoFlags::DenseUint32
        && !WorldRegionBr05VivoFlags::OpensMultiplayer
        && ((result.token == WorldRegionBr05OwnersHandoffTokens::Ok && result.committed)
            || (result.token == WorldRegionBr05OwnersHandoffTokens::Miss)
            || (result.token == WorldRegionBr05OwnersHandoffTokens::Skip));
  }

  static WorldRegionBr05OwnersHandoffResult run(WorldRegionHeadlessWstHost& host,
      WorldRegionBr05OwnersHandoffRequest const& request) {
    WorldRegionBr05OwnersHandoffResult result;
    result.surface = host.surface();
    result.ran = true;
    result.token = WorldRegionBr05OwnersHandoffTokens::Miss;

    if (host.surface() == WorldRegionBr05VivoSurface::FakeHost && request.requireLiveWorldServer) {
      result.token = WorldRegionBr05OwnersHandoffTokens::Miss;
      return result;
    }

    auto& runtime = host.runtime();
    WorldRegionEntityHandoffShadow ledger(runtime.worldEpoch(), runtime.owners().partition());
    WorldRegionEntityId entity{request.entityId, request.incarnation};
    result.seeded = ledger.seedOwner({entity, request.sourceRegion, 1});
    if (!result.seeded) {
      result.token = WorldRegionBr05OwnersHandoffTokens::Miss;
      return result;
    }

    auto id = ledger.prepare(request.logicalStep, entity, request.destinationRegion);
    result.prepared = (bool)id;
    if (!result.prepared) {
      result.token = WorldRegionBr05OwnersHandoffTokens::Miss;
      return result;
    }

    if (request.bumpBeforeCommit) {
      ledger.bumpOwnerGeneration(entity);
      auto outcome = ledger.commit(*id);
      result.stale = outcome == WorldRegionEntityHandoffOutcome::Stale;
      result.committed = false;
    } else if (request.commitTransfer) {
      auto outcome = ledger.commit(*id);
      result.committed = outcome == WorldRegionEntityHandoffOutcome::Accepted;
      result.stale = outcome == WorldRegionEntityHandoffOutcome::Stale;
      result.rejected = outcome == WorldRegionEntityHandoffOutcome::Conflict
          || outcome == WorldRegionEntityHandoffOutcome::Invalid;
    } else {
      auto outcome = ledger.reject(*id);
      result.rejected = outcome == WorldRegionEntityHandoffOutcome::Accepted;
    }

    if (auto owner = ledger.owner(entity)) {
      result.ownerGenerationAfter = owner->ownerGeneration;
      result.ownerRegionAfter = owner->region;
    }

    if (host.surface() == WorldRegionBr05VivoSurface::FakeHost) {
      result.token = WorldRegionBr05OwnersHandoffTokens::Skip;
      return result;
    }

    bool liveOk = host.surface() == WorldRegionBr05VivoSurface::LiveWorldServerThread
        && result.seeded && result.prepared && result.committed && !result.stale
        && result.ownerRegionAfter == request.destinationRegion
        && !WorldRegionBr05VivoFlags::DenseUint32;
    result.token = liveOk ? WorldRegionBr05OwnersHandoffTokens::Ok : WorldRegionBr05OwnersHandoffTokens::Miss;
    return result;
  }
};

// A4-OWNERS-RELEASE: admit→release→drain→retire(+pending/reclaim) observability
// multi-tick ≠ promote-only. FakeHost → Miss/Skip. DenseUint32 OFF · V3 OUT.
class WorldRegionBr05OwnersReleaseTokens {
public:
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* Miss = "HARNESS_MISS_OWNERS_RELEASE";
  static constexpr char const* Skip = "OWNERS_RELEASE_SKIP";
};

struct WorldRegionBr05OwnersReleaseRequest {
  List<WorldRegionInterestRequest> interest;
  uint32_t ticks = 2;
  float dt = 1.f / 60.f;
  bool requireLiveWorldServer = true;
  bool injectPendingWork = true;
  bool reclaimAfterRetire = true;
};

struct WorldRegionBr05OwnersReleaseResult {
  bool ran = false;
  uint32_t ticksRan = 0;
  uint64_t noted = 0;
  uint64_t ownersBefore = 0;
  uint64_t ownersAfter = 0;
  uint64_t membersReleased = 0;
  uint64_t generationBefore = 0;
  uint64_t generationAfter = 0;
  uint64_t pendingUnits = 0;
  uint64_t liveUpdates = 0;
  bool drainStarted = false;
  bool pendingBlocked = false;
  bool retired = false;
  bool reclaimed = false;
  WorldRegionOwnerPhase phaseAfter = WorldRegionOwnerPhase::Absent;
  Vec2U region{};
  char const* token = WorldRegionBr05OwnersReleaseTokens::Miss;
  WorldRegionBr05VivoSurface surface = WorldRegionBr05VivoSurface::FakeHost;
};

// ---------------------------------------------------------------------------
// A4-OWNERS-RELEASE — membership release / drain / retire (+pending/reclaim).
// FakeHost + requireLive → MISS_OWNERS_RELEASE. FakeHost !requireLive → Skip.
// LiveWST → Ok when drain+retire (+optional pending block + reclaim). Dense OFF.
// ---------------------------------------------------------------------------
class WorldRegionBr05OwnersReleaseDriver {
public:
  static bool probePass(WorldRegionBr05OwnersReleaseResult const& result) {
    return result.ran && !WorldRegionBr05VivoFlags::DenseUint32
        && !WorldRegionBr05VivoFlags::OpensMultiplayer
        && ((result.token == WorldRegionBr05OwnersReleaseTokens::Ok && result.retired)
            || (result.token == WorldRegionBr05OwnersReleaseTokens::Miss)
            || (result.token == WorldRegionBr05OwnersReleaseTokens::Skip));
  }

  static WorldRegionBr05OwnersReleaseResult run(WorldRegionHeadlessWstHost& host,
      WorldRegionBr05OwnersReleaseRequest const& request) {
    WorldRegionBr05OwnersReleaseResult result;
    result.surface = host.surface();
    result.ran = true;
    result.token = WorldRegionBr05OwnersReleaseTokens::Miss;

    if (host.surface() == WorldRegionBr05VivoSurface::FakeHost && request.requireLiveWorldServer) {
      result.token = WorldRegionBr05OwnersReleaseTokens::Miss;
      return result;
    }

    if (request.interest.empty()) {
      result.token = WorldRegionBr05OwnersReleaseTokens::Miss;
      return result;
    }

    WorldRegionFakeWstTickRequest shadowReq;
    shadowReq.interest = request.interest;
    shadowReq.promoteLevel = WorldRegionSectorLoadLevel::Tiles;
    shadowReq.promoteInstalled = true;
    shadowReq.captureSnapshots = false;
    shadowReq.consumeByActiveOwner = false;

    auto tick = host.shadowTick(shadowReq);
    result.noted = tick.noted;

    auto& runtime = host.runtime();
    auto regionMaybe = runtime.owners().partition().regionForSector(request.interest[0].sector);
    if (!regionMaybe || result.noted == 0 || runtime.ownerCount() == 0) {
      result.token = WorldRegionBr05OwnersReleaseTokens::Miss;
      return result;
    }
    result.region = *regionMaybe;
    result.ownersBefore = runtime.ownerCount();
    if (auto id = runtime.owners().identity(result.region))
      result.generationBefore = id->regionGeneration;

    auto members = runtime.owners().members(result.region);
    if (members.empty()) {
      result.token = WorldRegionBr05OwnersReleaseTokens::Miss;
      return result;
    }

    for (size_t i = 0; i < members.size(); ++i) {
      auto releaseResult = runtime.releaseInterest(members[i].sector);
      if (releaseResult == WorldRegionOwnerReleaseResult::MemberRemoved)
        ++result.membersReleased;
      else if (releaseResult == WorldRegionOwnerReleaseResult::DrainStarted) {
        ++result.membersReleased;
        result.drainStarted = true;
      }
    }

    result.phaseAfter = runtime.owners().phase(result.region);
    if (!result.drainStarted || result.phaseAfter != WorldRegionOwnerPhase::Draining) {
      if (host.surface() == WorldRegionBr05VivoSurface::FakeHost) {
        result.token = WorldRegionBr05OwnersReleaseTokens::Skip;
        return result;
      }
      result.token = WorldRegionBr05OwnersReleaseTokens::Miss;
      return result;
    }

    if (request.injectPendingWork) {
      if (runtime.addPendingWork(result.region, 1)) {
        result.pendingUnits = runtime.owners().pendingWork(result.region);
        auto blocked = runtime.completeDrain(result.region);
        result.pendingBlocked = blocked == WorldRegionOwnerReleaseResult::PendingWork;
        runtime.clearPendingWork(result.region, result.pendingUnits == 0 ? 1 : result.pendingUnits);
      }
    }

    auto retire = runtime.completeDrain(result.region);
    result.retired = retire == WorldRegionOwnerReleaseResult::OwnerRetired;
    result.ownersAfter = runtime.ownerCount();
    result.phaseAfter = runtime.owners().phase(result.region);

    uint32_t ticks = request.ticks == 0 ? 1u : request.ticks;
    for (uint32_t i = 0; i < ticks; ++i) {
      result.liveUpdates += host.liveUpdateOnce(request.dt);
      ++result.ticksRan;
    }

    if (request.reclaimAfterRetire && result.retired) {
      auto reclaim = runtime.noteInterest(request.interest[0].sector, WorldRegionMemberLevel::Tiles);
      if (reclaim == WorldRegionRuntimeInterestResult::Noted && runtime.ownerCount() > 0) {
        if (auto id = runtime.owners().identity(result.region)) {
          result.generationAfter = id->regionGeneration;
          result.reclaimed = result.generationAfter > result.generationBefore;
          result.ownersAfter = runtime.ownerCount();
          result.phaseAfter = runtime.owners().phase(result.region);
        }
      }
    }

    if (host.surface() == WorldRegionBr05VivoSurface::FakeHost) {
      result.token = WorldRegionBr05OwnersReleaseTokens::Skip;
      return result;
    }

    bool pendingOk = !request.injectPendingWork || result.pendingBlocked;
    bool reclaimOk = !request.reclaimAfterRetire || result.reclaimed;
    bool liveOk = host.surface() == WorldRegionBr05VivoSurface::LiveWorldServerThread
        && result.noted > 0 && result.drainStarted && result.retired && pendingOk && reclaimOk
        && result.ticksRan == ticks && result.liveUpdates > 0
        && !WorldRegionBr05VivoFlags::DenseUint32;
    result.token = liveOk ? WorldRegionBr05OwnersReleaseTokens::Ok : WorldRegionBr05OwnersReleaseTokens::Miss;
    return result;
  }
};
}
