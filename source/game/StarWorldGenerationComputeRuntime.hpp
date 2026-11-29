#pragma once

#include "StarWorldGenerationCompute.hpp"
#include "StarWorldGenerationComputeAdmission.hpp"
#include "StarWorldGenerationComputeBaseTilesMapping.hpp"
#include "StarWorldGenerationComputeBaseTilesMaterialize.hpp"
#include "StarWorldGenerationComputePublish.hpp"
#include "StarWorldGenerationComputeRendererShare.hpp"
#include "StarWorldGenerationComputeLiveInstall.hpp"
#include "StarWorldGenerationComputeSectorAdopt.hpp"
#include "StarWorldGenerationComputeSelectionQuery.hpp"
#include "StarWorldGenerationComputeServerTileMaterialize.hpp"
#include "StarJson.hpp"

#include <cstdint>
#include <memory>

namespace Star {

STAR_CLASS(WorldGenerationComputeRuntime);

// GPU WorldThread + publish-gate + preparation-admission + gated LiveInstall:
// Adopt compute + GlDevice owners on the world thread and pump fences each update
// without blocking. Preparation Terrain/Biome may be admitted/staged; live install
// is opt-in (liveInstallLimited, default off) and never runs on shadow Diverged.
// DenseUint32 refused. Share stays opt-in default-off. H4 GPU-01…04 100% claimed;
// this surface is the GPU-live m25 cloud wiring (no Desktop enable in m25 tip).
class WorldGenerationComputeRuntime {
public:
  struct Options {
    bool enabled = false;
    // When true (default), admit deferred GpuOpenGlCompute tickets without a
    // live gpuOpenGlCompute claim and materialize on CPU after pumpFences.
    bool gpuFenceRehearsal = true;
    bool deferredCompletion = true;
    // When true, pumpUpdate also stages Ready admitted preparation tickets.
    bool autoStageReady = false;
    // When true, allow limited live publish into the in-memory sink (not WorldStorage).
    bool livePublishLimited = false;
    // When true, allow sector adopt receipts (tiles still never mutated here).
    bool sectorAdoptLimited = false;
    // When true, allow BaseTiles overlay mapping plans (still never install tiles).
    bool baseTilesMappingLimited = false;
    // When true, allow private BlockBiome channel materialize (never WorldStorage).
    bool baseTilesMaterializeLimited = false;
    // When true, allow private ServerTile Block+Env materialize (never live install).
    bool serverTileMaterializeLimited = false;
    // GPU live m25: when true, allow LiveInstall via installLiveFromPublication.
    // Default false — never enables Desktop product path by itself.
    bool liveInstallLimited = false;
    // L14 feeder: after auto-stage, apply staged Terrain/Biome into the in-memory
    // live sink (requires livePublishLimited). Default false.
    bool autoFeedLivePublish = false;
    // L14 feeder: after sink feed, install from sink when feeder context is set
    // (requires liveInstallLimited). Default false. Never-on-diverge still applies.
    bool autoFeedLiveInstall = false;
  };

  // Non-owning host + backup gate for pump auto-install. Host must outlive feeder.
  struct LiveInstallFeederContext {
    WorldGenerationComputeLiveInstallHost* host = nullptr;
    Vec2I sector{0, 0};
    String backupPath;
    bool backupCopyVerified = false;
    WorldGenerationComputeShadowVerdict shadowVerdict =
        WorldGenerationComputeShadowVerdict::Equal;
    bool active = false;
  };

  WorldGenerationComputeRuntime() = default;
  ~WorldGenerationComputeRuntime();

  WorldGenerationComputeRuntime(WorldGenerationComputeRuntime const&) = delete;
  WorldGenerationComputeRuntime& operator=(WorldGenerationComputeRuntime const&) = delete;

  // Reads optional object "worldGenerationCompute":
  //   worldThreadPump (bool, default false)
  //   gpuFenceRehearsal (bool, default true)
  //   deferredCompletion (bool, default true)
  //   autoStageReady (bool, default false)
  //   livePublishLimited (bool, default false)
  //   sectorAdoptLimited (bool, default false)
  //   baseTilesMappingLimited (bool, default false)
  //   baseTilesMaterializeLimited (bool, default false)
  //   liveInstallLimited (bool, default false)
  //   autoFeedLivePublish (bool, default false)
  //   autoFeedLiveInstall (bool, default false)
  static Options optionsFromConfig(Json const& config) noexcept;

  // Must run on the WorldServerThread that will own compute/GL for this world.
  void startOnWorldThread(Options options);
  // Non-blocking fence + deferred completion advance. Optionally auto-stages
  // and L14 feeder (sink / install) when flags + context allow.
  size_t pumpUpdate(size_t maxCompletions = 0);
  void stopOnWorldThread();

  // Path C observability: who attempted the SHARE_WITH claim (no GUI required).
  enum class ShareClaimSource : uint8_t {
    HandoffOrProbe = 0,
    WorldServerThread = 1
  };

  // Claim Application SHARE_WITH sibling on this WorldThread (MakeCurrent).
  // Works even when worldThreadPump is off (handoff-only). Product
  // rendererShareSupported still requires opt-in + claimed sibling.
  bool claimShareSiblingOnWorldThread(
      ShareClaimSource source = ShareClaimSource::HandoffOrProbe) noexcept;

  // Last claim observation: none | already_wired | claimed_handoff |
  // claimed_worldserver | failed. Headless/log-only Path C evidence.
  static char const* lastShareClaimObservation() noexcept;
  static char const* lastShareClaimSourceName() noexcept;
  static void clearShareClaimObservation() noexcept;

  // When GlDevice already claimed during createContext/start, the first
  // claimShareSibling* with obs==none records claimed_*; later calls already_wired.
  static char const* shareClaimObservationWhenAlreadyWired(
      ShareClaimSource source, char const* previousObservation) noexcept;

  bool active() const noexcept { return m_active; }
  bool shareHandoffOnly() const noexcept { return m_shareHandoffOnly; }
  bool rehearsal() const noexcept { return m_rehearsal; }
  bool autoStageReady() const noexcept { return m_autoStageReady; }
  size_t lastPumpCompletions() const noexcept { return m_lastPumpCompletions; }
  size_t lastAutoStaged() const noexcept { return m_lastAutoStaged; }
  size_t lastAutoFedSink() const noexcept { return m_lastAutoFedSink; }
  size_t lastAutoInstalled() const noexcept { return m_lastAutoInstalled; }
  WorldGenerationComputeLiveInstallVerdict lastAutoInstallVerdict() const noexcept {
    return m_lastAutoInstallVerdict;
  }
  WorldGenerationComputeService* service() noexcept { return m_service.get(); }
  WorldGenerationComputeService const* service() const noexcept { return m_service.get(); }
  WorldGenerationComputePublishGate* publishGate() noexcept {
    return m_active ? &m_publishGate : nullptr;
  }
  WorldGenerationComputePublishGate const* publishGate() const noexcept {
    return m_active ? &m_publishGate : nullptr;
  }
  WorldGenerationComputeAdmission* admission() noexcept {
    return m_active ? &m_admission : nullptr;
  }
  WorldGenerationComputeAdmission const* admission() const noexcept {
    return m_active ? &m_admission : nullptr;
  }
  WorldGenerationComputeSectorAdopt* sectorAdopt() noexcept {
    return m_active ? &m_sectorAdopt : nullptr;
  }
  WorldGenerationComputeSectorAdopt const* sectorAdopt() const noexcept {
    return m_active ? &m_sectorAdopt : nullptr;
  }
  WorldGenerationComputeRendererShareGate* rendererShareGate() noexcept {
    return m_active ? &m_rendererShare : nullptr;
  }
  WorldGenerationComputeRendererShareGate const* rendererShareGate() const noexcept {
    return m_active ? &m_rendererShare : nullptr;
  }
  WorldGenerationComputeBaseTilesMapping* baseTilesMapping() noexcept {
    return m_active ? &m_baseTilesMapping : nullptr;
  }
  WorldGenerationComputeBaseTilesMapping const* baseTilesMapping() const noexcept {
    return m_active ? &m_baseTilesMapping : nullptr;
  }
  WorldGenerationComputeBaseTilesMaterialize* baseTilesMaterialize() noexcept {
    return m_active ? &m_baseTilesMaterialize : nullptr;
  }
  WorldGenerationComputeBaseTilesMaterialize const* baseTilesMaterialize() const noexcept {
    return m_active ? &m_baseTilesMaterialize : nullptr;
  }
  WorldGenerationComputeServerTileMaterialize* serverTileMaterialize() noexcept {
    return m_active ? &m_serverTileMaterialize : nullptr;
  }
  WorldGenerationComputeServerTileMaterialize const* serverTileMaterialize() const noexcept {
    return m_active ? &m_serverTileMaterialize : nullptr;
  }
  WorldGenerationComputeLiveInstall* liveInstall() noexcept {
    return m_active ? &m_liveInstall : nullptr;
  }
  WorldGenerationComputeLiveInstall const* liveInstall() const noexcept {
    return m_active ? &m_liveInstall : nullptr;
  }

  // Admit Terrain/Biome preparation work (DenseUint32 refused). Empty when inactive.
  WorldGenerationComputeAdmissionRecord admitPreparation(
      WorldGenerationComputeAdmissionRequest request);
  // Stage Ready admitted tickets into the publish gate (no live apply).
  size_t stageReadyOpen(size_t maxRecords = 0);

  // Observation helpers for dual-context prep (no live sharing claim).
  static char const* dualContextPrepStatus() noexcept;
  static bool rendererShareSupported() noexcept;
  static char const* rendererShareAdmissionStatus() noexcept;

  // Evaluate share admission while active. Share never activates in this tip.
  WorldGenerationComputeRendererShareRecord evaluateRendererShare(
      WorldGenerationComputeRendererShareOffer const& offer) noexcept;

  // BaseTiles overlay plan while active. Never materializes/installs tiles.
  WorldGenerationComputeBaseTilesMappingRecord mapBaseTilesOverlay(
      WorldGenerationComputeBaseTilesMappingOffer const& offer) noexcept;

  // Private BlockBiome channel materialize while active. Never WorldStorage.
  WorldGenerationComputeBaseTilesMaterializeRecord materializeBaseTilesBlockBiome(
      WorldGenerationComputeBaseTilesMaterializeOffer const& offer);

  // Private ServerTile Block+Env materialize while active. Never live install.
  // semanticComplete=true for Block+Env biome-index contract only (not H4 50%).
  // Live install uses materializeServerTileThenInstallLive (L5 bridge), not
  // requestInstallToLive on the materialize offer (always RefusedInstallToLive).
  WorldGenerationComputeServerTileMaterializeRecord materializeServerTilePrivate(
      WorldGenerationComputeServerTileMaterializeOffer const& offer);

  // H4→H5 selection query while active (transport-cost + optional GL timing).
  // Never activates product share. Not GPU-05 acceptance.
  WorldGenerationComputeSelectionRecord queryBackendSelection(
      WorldGenerationComputeSelectionOffer offer) noexcept;

  // L5: materialize private ServerTile (BiomeIdBucket Block+Env) then LiveInstall
  // both channels. Requires serverTileMaterializeLimited + liveInstallLimited.
  // never-on-diverge. DenseUint32 refused. Materialize still refuses install-to-live
  // on its own offer; this Runtime bridge is the only gated path.
  // Diagnostic zones: STAR_TRACE_ZONE("WG L5 …") — no-op unless STAR_ENABLE_TRACY.
  struct ServerTileLiveInstallOffer {
    WorldGenerationComputeLivePublication const* publication = nullptr;
    Vec2I sector{0, 0};
    String backupPath;
    bool backupCopyVerified = false;
    WorldGenerationComputeShadowVerdict shadowVerdict =
        WorldGenerationComputeShadowVerdict::Equal;
    WorldGenerationComputeServerTileBaseMode baseMode =
        WorldGenerationComputeServerTileBaseMode::DefaultConstruct;
    ServerTileSectorArray::Array const* baseSector = nullptr;
  };

  WorldGenerationComputeLiveInstallRecord materializeServerTileThenInstallLive(
      WorldGenerationComputeLiveInstallHost* host, ServerTileLiveInstallOffer offer);

  // GPU live m25: bridge BiomeIdBucket publication → BlockBiome LiveInstall.
  // Requires liveInstallLimited. Never installs when shadowVerdict != Equal.
  // DenseUint32 / wrong kernel refused. Default-off. No Desktop enable here.
  WorldGenerationComputeLiveInstallRecord installLiveFromPublication(
      WorldGenerationComputeLiveInstallHost* host,
      WorldGenerationComputeLivePublication const& publication, Vec2I const& sector,
      String const& backupPath, bool backupCopyVerified,
      WorldGenerationComputeShadowVerdict shadowVerdict,
      List<BiomeIndex> const* environmentBiomeChannel = nullptr);

  WorldGenerationComputeLiveInstallRecord rollbackLiveInstall(
      WorldGenerationComputeLiveInstallHost* host);

  // L14: apply staged live-publish kernels into the in-memory sink (Biomes preferred
  // last-write-wins). Requires livePublishLimited. Returns sink publish count.
  size_t feedStagedToLiveSink(size_t maxRecords = 0);

  // L14: install from current sink publication (BiomeIdBucket). never-on-diverge.
  WorldGenerationComputeLiveInstallRecord feedLiveInstallFromSink(
      WorldGenerationComputeLiveInstallHost* host, Vec2I const& sector,
      String const& backupPath, bool backupCopyVerified,
      WorldGenerationComputeShadowVerdict shadowVerdict);

  void setLiveInstallFeederContext(LiveInstallFeederContext context) noexcept;
  void clearLiveInstallFeederContext() noexcept;
  bool liveInstallFeederActive() const noexcept { return m_liveInstallFeeder.active; }

  // L7: compareShadow(primary, shadow) → only on Equal, materialize primary into
  // live sink (if livePublishLimited) and LiveInstall. Desktop uses
  // CpuReference vs GpuOpenGlCompute; cloud FakeHost uses Cpu vs Cpu.
  // DenseUint32 refused via install kernel check. never-on-diverge.
  struct ShadowEqualLiveInstallOffer {
    List<uint32_t> input;
    WorldGenerationComputeInputIdentity identity{};
    uint32_t parameter = 1u;
    Vec2I sector{0, 0};
    String backupPath;
    bool backupCopyVerified = false;
    WorldGenerationComputeBackend primaryBackend =
        WorldGenerationComputeBackend::CpuReference;
    WorldGenerationComputeBackend shadowBackend =
        WorldGenerationComputeBackend::CpuReference;
    List<BiomeIndex> const* environmentBiomeChannel = nullptr;
  };

  WorldGenerationComputeLiveInstallRecord installLiveAfterShadowEqual(
      WorldGenerationComputeLiveInstallHost* host, ShadowEqualLiveInstallOffer offer);

  WorldGenerationComputeShadowReport const& lastShadowEqualReport() const noexcept {
    return m_lastShadowEqualReport;
  }

private:
  bool m_active = false;
  bool m_shareHandoffOnly = false;
  bool m_rehearsal = false;
  bool m_autoStageReady = false;
  bool m_autoFeedLivePublish = false;
  bool m_autoFeedLiveInstall = false;
  size_t m_lastPumpCompletions = 0;
  size_t m_lastAutoStaged = 0;
  size_t m_lastAutoFedSink = 0;
  size_t m_lastAutoInstalled = 0;
  WorldGenerationComputeLiveInstallVerdict m_lastAutoInstallVerdict =
      WorldGenerationComputeLiveInstallVerdict::RefusedDisabled;
  LiveInstallFeederContext m_liveInstallFeeder{};
  WorldGenerationComputeShadowReport m_lastShadowEqualReport{};
  std::unique_ptr<WorldGenerationComputeService> m_service;
  WorldGenerationComputePublishGate m_publishGate;
  WorldGenerationComputeAdmission m_admission;
  WorldGenerationComputeSectorAdopt m_sectorAdopt;
  WorldGenerationComputeRendererShareGate m_rendererShare;
  WorldGenerationComputeBaseTilesMapping m_baseTilesMapping;
  WorldGenerationComputeBaseTilesMaterialize m_baseTilesMaterialize;
  WorldGenerationComputeServerTileMaterialize m_serverTileMaterialize;
  WorldGenerationComputeLiveInstall m_liveInstall;
};

}
