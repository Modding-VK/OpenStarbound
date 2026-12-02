#include "StarWorldGenerationComputeRuntime.hpp"
#include "StarWorldGenerationComputeGl.hpp"
#include "StarGlShareDonor.hpp"
#include "StarLogging.hpp"
#include "StarTrace.hpp"

#include <cstring>
#include <mutex>

namespace Star {

namespace {

std::mutex g_claimObsMutex;
char const* g_lastClaimObservation = "none";
char const* g_lastClaimSourceName = "none";

void setClaimObservationUnlocked(char const* observation, char const* sourceName) {
  g_lastClaimObservation = observation ? observation : "none";
  g_lastClaimSourceName = sourceName ? sourceName : "none";
}

char const* sourceNameOf(WorldGenerationComputeRuntime::ShareClaimSource source) {
  switch (source) {
    case WorldGenerationComputeRuntime::ShareClaimSource::WorldServerThread:
      return "worldserver";
    case WorldGenerationComputeRuntime::ShareClaimSource::HandoffOrProbe:
      return "handoff_or_probe";
  }
  return "unknown";
}

} // namespace

WorldGenerationComputeRuntime::~WorldGenerationComputeRuntime() {
  // Destructor may run off the world thread after join; only tear down if still active.
  if (m_active)
    stopOnWorldThread();
}

WorldGenerationComputeRuntime::Options WorldGenerationComputeRuntime::optionsFromConfig(
    Json const& config) noexcept {
  Options options;
  try {
    Json block = config.get("worldGenerationCompute", JsonObject());
    if (!block.isType(Json::Type::Object))
      return options;
    options.enabled = block.getBool("worldThreadPump", false);
    options.gpuFenceRehearsal = block.getBool("gpuFenceRehearsal", true);
    options.deferredCompletion = block.getBool("deferredCompletion", true);
    options.autoStageReady = block.getBool("autoStageReady", false);
    options.livePublishLimited = block.getBool("livePublishLimited", false);
    options.sectorAdoptLimited = block.getBool("sectorAdoptLimited", false);
    options.baseTilesMappingLimited = block.getBool("baseTilesMappingLimited", false);
    options.baseTilesMaterializeLimited = block.getBool("baseTilesMaterializeLimited", false);
    options.serverTileMaterializeLimited = block.getBool("serverTileMaterializeLimited", false);
    options.liveInstallLimited = block.getBool("liveInstallLimited", false);
    options.autoFeedLivePublish = block.getBool("autoFeedLivePublish", false);
    options.autoFeedLiveInstall = block.getBool("autoFeedLiveInstall", false);
  } catch (...) {
    // Config parse failures leave the runtime inactive (safe default).
    options = {};
  }
  return options;
}

void WorldGenerationComputeRuntime::startOnWorldThread(Options options) {
  stopOnWorldThread();
  if (!options.enabled)
    return;

  auto caps = WorldGenerationComputeService::probeCapabilities();
  m_service = std::make_unique<WorldGenerationComputeService>(caps);
  m_service->setDeferredCpuCompletion(options.deferredCompletion);
  m_service->setGpuFenceRehearsal(options.gpuFenceRehearsal);
  WorldGenerationComputeGlDevice::adoptOwnerThread();
  m_service->adoptOwnerThread();

  m_rehearsal = options.gpuFenceRehearsal;
  m_autoStageReady = options.autoStageReady;
  m_publishGate.setLivePublishLimited(options.livePublishLimited);
  m_sectorAdopt.setEnabled(options.sectorAdoptLimited);
  m_baseTilesMapping.setEnabled(options.baseTilesMappingLimited);
  m_baseTilesMaterialize.setEnabled(options.baseTilesMaterializeLimited);
  m_serverTileMaterialize.setEnabled(options.serverTileMaterializeLimited);
  m_liveInstall.setEnabled(options.liveInstallLimited);
  m_autoFeedLivePublish = options.autoFeedLivePublish;
  m_autoFeedLiveInstall = options.autoFeedLiveInstall;
  m_lastPumpCompletions = 0;
  m_lastAutoStaged = 0;
  m_lastAutoFedSink = 0;
  m_lastAutoInstalled = 0;
  m_lastAutoInstallVerdict = WorldGenerationComputeLiveInstallVerdict::RefusedDisabled;
  m_liveInstallFeeder = {};
  m_active = true;
  m_shareHandoffOnly = false;
  if (WorldGenerationComputeGlDevice::shareSyncWired()) {
    Logger::info(
        "WorldGenerationComputeRuntime: SHARE_WITH handoff wired_claimed on start; "
        "status='{}'; rendererShareSupported={}",
        GlShareDonorRegistry::status(),
        WorldGenerationComputeGlDevice::rendererShareSupported() ? 1 : 0);
  }
}

void WorldGenerationComputeRuntime::clearShareClaimObservation() noexcept {
  std::lock_guard<std::mutex> lock(g_claimObsMutex);
  setClaimObservationUnlocked("none", "none");
}

char const* WorldGenerationComputeRuntime::lastShareClaimObservation() noexcept {
  std::lock_guard<std::mutex> lock(g_claimObsMutex);
  return g_lastClaimObservation;
}

char const* WorldGenerationComputeRuntime::lastShareClaimSourceName() noexcept {
  std::lock_guard<std::mutex> lock(g_claimObsMutex);
  return g_lastClaimSourceName;
}

char const* WorldGenerationComputeRuntime::shareClaimObservationWhenAlreadyWired(
    ShareClaimSource source, char const* previousObservation) noexcept {
  // createContext/startOnWorldThread may claim the sibling without recording
  // observation. First API acknowledgment still reports claimed_* for Path C.
  if (!previousObservation || std::strcmp(previousObservation, "none") == 0) {
    return source == ShareClaimSource::WorldServerThread
        ? "claimed_worldserver"
        : "claimed_handoff";
  }
  return "already_wired";
}

bool WorldGenerationComputeRuntime::claimShareSiblingOnWorldThread(
    ShareClaimSource source) noexcept {
  char const* srcName = sourceNameOf(source);
  if (WorldGenerationComputeGlDevice::shareSyncWired()) {
    std::lock_guard<std::mutex> lock(g_claimObsMutex);
    char const* obs = shareClaimObservationWhenAlreadyWired(source, g_lastClaimObservation);
    setClaimObservationUnlocked(obs, srcName);
    return true;
  }
  if (!GlShareDonorRegistry::hasUnclaimedSharedSibling()) {
    std::lock_guard<std::mutex> lock(g_claimObsMutex);
    setClaimObservationUnlocked("none", srcName);
    return false;
  }

  WorldGenerationComputeGlDevice::adoptOwnerThread();
  bool ok = WorldGenerationComputeGlDevice::claimPendingShareSibling();
  if (ok) {
    // Handoff-only ownership when pump was not enabled; stopOnWorldThread must release.
    if (!m_active)
      m_shareHandoffOnly = true;
    char const* obs = (source == ShareClaimSource::WorldServerThread)
        ? "claimed_worldserver"
        : "claimed_handoff";
    {
      std::lock_guard<std::mutex> lock(g_claimObsMutex);
      setClaimObservationUnlocked(obs, srcName);
    }
    Logger::info(
        "WorldGenerationComputeRuntime: SHARE_WITH sibling claimed on WorldThread; "
        "obs={}; source={}; share_sync={}; handoff_only={}; rendererShareSupported={}; "
        "status='{}'",
        obs, srcName, GlShareDonorRegistry::shareSyncClaimState(),
        m_shareHandoffOnly ? 1 : 0,
        WorldGenerationComputeGlDevice::rendererShareSupported() ? 1 : 0,
        GlShareDonorRegistry::status());
  } else {
    {
      std::lock_guard<std::mutex> lock(g_claimObsMutex);
      setClaimObservationUnlocked("failed", srcName);
    }
    Logger::warn(
        "WorldGenerationComputeRuntime: SHARE_WITH sibling claim failed; source={}; "
        "status='{}'",
        srcName, GlShareDonorRegistry::status());
    if (!m_active) {
      WorldGenerationComputeGlDevice::clearOwnerThread();
      WorldGenerationComputeGlDevice::shutdown();
    }
  }
  return ok;
}

size_t WorldGenerationComputeRuntime::pumpUpdate(size_t maxCompletions) {
  if (!m_active || !m_service)
    return 0;
  m_lastPumpCompletions = m_service->pump(maxCompletions);
  m_lastAutoStaged = 0;
  m_lastAutoFedSink = 0;
  m_lastAutoInstalled = 0;
  if (m_autoStageReady)
    m_lastAutoStaged = m_admission.stageReadyOpen(*m_service, m_publishGate, maxCompletions);
  if (m_autoFeedLivePublish)
    m_lastAutoFedSink = feedStagedToLiveSink(maxCompletions);
  if (m_autoFeedLiveInstall && m_liveInstallFeeder.active && m_liveInstallFeeder.host) {
    auto installed = feedLiveInstallFromSink(m_liveInstallFeeder.host, m_liveInstallFeeder.sector,
        m_liveInstallFeeder.backupPath, m_liveInstallFeeder.backupCopyVerified,
        m_liveInstallFeeder.shadowVerdict);
    m_lastAutoInstallVerdict = installed.verdict;
    if (installed.verdict == WorldGenerationComputeLiveInstallVerdict::InstalledLiveLimited)
      m_lastAutoInstalled = 1;
  }
  return m_lastPumpCompletions;
}

void WorldGenerationComputeRuntime::stopOnWorldThread() {
  if (!m_active && !m_service && !m_shareHandoffOnly)
    return;
  if (m_service) {
    m_service->cancelAll();
    m_service->clearOwnerThread();
  }
  WorldGenerationComputeGlDevice::clearOwnerThread();
  WorldGenerationComputeGlDevice::shutdown();
  m_service.reset();
  m_publishGate.clearStaged();
  m_publishGate.clearLivePublication();
  m_publishGate.setLivePublishLimited(false);
  m_sectorAdopt.clear();
  m_sectorAdopt.setEnabled(false);
  m_rendererShare.clear();
  m_baseTilesMapping.clear();
  m_baseTilesMapping.setEnabled(false);
  m_baseTilesMaterialize.clear();
  m_baseTilesMaterialize.setEnabled(false);
  m_serverTileMaterialize.clear();
  m_serverTileMaterialize.setEnabled(false);
  m_liveInstall.clear();
  m_liveInstall.setEnabled(false);
  m_admission.clearPending();
  m_liveInstallFeeder = {};
  m_active = false;
  m_shareHandoffOnly = false;
  m_rehearsal = false;
  m_autoStageReady = false;
  m_autoFeedLivePublish = false;
  m_autoFeedLiveInstall = false;
  m_lastPumpCompletions = 0;
  m_lastAutoStaged = 0;
  m_lastAutoFedSink = 0;
  m_lastAutoInstalled = 0;
  m_lastAutoInstallVerdict = WorldGenerationComputeLiveInstallVerdict::RefusedDisabled;
}

WorldGenerationComputeAdmissionRecord WorldGenerationComputeRuntime::admitPreparation(
    WorldGenerationComputeAdmissionRequest request) {
  WorldGenerationComputeAdmissionRecord refused;
  refused.identity = request.identity;
  refused.verdict = WorldGenerationComputeAdmissionVerdict::RefusedInactive;
  if (!m_active || !m_service)
    return refused;
  return m_admission.admit(*m_service, std::move(request), m_rehearsal);
}

size_t WorldGenerationComputeRuntime::stageReadyOpen(size_t maxRecords) {
  if (!m_active || !m_service)
    return 0;
  return m_admission.stageReadyOpen(*m_service, m_publishGate, maxRecords);
}

char const* WorldGenerationComputeRuntime::dualContextPrepStatus() noexcept {
  return WorldGenerationComputeGlDevice::dualContextPrepStatus();
}

bool WorldGenerationComputeRuntime::rendererShareSupported() noexcept {
  return WorldGenerationComputeGlDevice::rendererShareSupported();
}

char const* WorldGenerationComputeRuntime::rendererShareAdmissionStatus() noexcept {
  return WorldGenerationComputeRendererShareGate::admissionStatus();
}

WorldGenerationComputeRendererShareRecord WorldGenerationComputeRuntime::evaluateRendererShare(
    WorldGenerationComputeRendererShareOffer const& offer) noexcept {
  WorldGenerationComputeRendererShareRecord refused;
  refused.verdict = WorldGenerationComputeRendererShareVerdict::RefusedNoWorldThreadOwner;
  refused.shareActivated = false;
  refused.reason = "runtime_inactive";
  if (!m_active)
    return refused;
  return m_rendererShare.evaluate(offer);
}

WorldGenerationComputeBaseTilesMappingRecord WorldGenerationComputeRuntime::mapBaseTilesOverlay(
    WorldGenerationComputeBaseTilesMappingOffer const& offer) noexcept {
  WorldGenerationComputeBaseTilesMappingRecord refused;
  refused.verdict = WorldGenerationComputeBaseTilesMappingVerdict::RefusedDisabled;
  refused.tilesMapped = false;
  refused.installedToLive = false;
  if (!m_active)
    return refused;
  return m_baseTilesMapping.map(offer);
}

WorldGenerationComputeBaseTilesMaterializeRecord
WorldGenerationComputeRuntime::materializeBaseTilesBlockBiome(
    WorldGenerationComputeBaseTilesMaterializeOffer const& offer) {
  WorldGenerationComputeBaseTilesMaterializeRecord refused;
  refused.verdict = WorldGenerationComputeBaseTilesMaterializeVerdict::RefusedDisabled;
  refused.installedToLive = false;
  refused.fullServerTiles = false;
  if (!m_active)
    return refused;
  return m_baseTilesMaterialize.materialize(offer);
}

WorldGenerationComputeServerTileMaterializeRecord
WorldGenerationComputeRuntime::materializeServerTilePrivate(
    WorldGenerationComputeServerTileMaterializeOffer const& offer) {
  WorldGenerationComputeServerTileMaterializeRecord refused;
  refused.verdict = WorldGenerationComputeServerTileMaterializeVerdict::RefusedDisabled;
  refused.installedToLive = false;
  refused.semanticComplete = false;
  refused.privateServerTileArray = false;
  if (!m_active)
    return refused;
  return m_serverTileMaterialize.materialize(offer);
}

WorldGenerationComputeSelectionRecord WorldGenerationComputeRuntime::queryBackendSelection(
    WorldGenerationComputeSelectionOffer offer) noexcept {
  WorldGenerationComputeSelectionRecord refused;
  refused.refusedInvalidOffer = true;
  refused.decision.reason = "refused_runtime_inactive";
  refused.decision.backend = WorldGenerationComputeBackend::CpuReference;
  if (!m_active || !m_service)
    return refused;
  if (!offer.capabilities.cpuReference && !offer.capabilities.gpuOpenGlCompute)
    offer.capabilities = m_service->capabilities();
  return WorldGenerationComputeSelectionQuery::query(m_admission.transportCostModel(), offer);
}

WorldGenerationComputeLiveInstallRecord
WorldGenerationComputeRuntime::materializeServerTileThenInstallLive(
    WorldGenerationComputeLiveInstallHost* host, ServerTileLiveInstallOffer offer) {
  STAR_TRACE_ZONE("WG L5 materializeServerTileThenInstallLive");
  WorldGenerationComputeLiveInstallRecord refused;
  refused.sector = offer.sector;
  refused.backupPath = offer.backupPath;
  refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedDisabled;
  if (!m_active)
    return refused;
  if (!host) {
    refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedNoHost;
    return refused;
  }
  // Both gates required: private ServerTile materialize + LiveInstall.
  if (!m_serverTileMaterialize.enabled() || !m_liveInstall.enabled())
    return refused;
  // never-on-diverge before any mutation / materialize side-effect that feeds install.
  if (offer.shadowVerdict != WorldGenerationComputeShadowVerdict::Equal) {
    refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedShadowDiverged;
    return refused;
  }
  if (!offer.publication) {
    refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedBridge;
    return refused;
  }

  WorldGenerationComputeServerTileMaterializeOffer matOffer;
  matOffer.publication = offer.publication;
  matOffer.baseMode = offer.baseMode;
  matOffer.baseSector = offer.baseSector;
  matOffer.requestInstallToLive = false;
  matOffer.requestInventFromTerrainField = false;
  STAR_TRACE_ZONE("WG L5 serverTileMaterialize private");
  auto mat = m_serverTileMaterialize.materialize(matOffer);
  if (mat.verdict
      != WorldGenerationComputeServerTileMaterializeVerdict::MaterializedPrivateServerTileSector
      || !mat.semanticComplete || !m_serverTileMaterialize.privateSector()) {
    if (mat.verdict == WorldGenerationComputeServerTileMaterializeVerdict::RefusedKernel)
      refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedKernel;
    else if (mat.verdict
        == WorldGenerationComputeServerTileMaterializeVerdict::RefusedShapeMismatch)
      refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedShapeMismatch;
    else
      refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedBridge;
    return refused;
  }

  List<BiomeIndex> blockChannel;
  List<BiomeIndex> envChannel;
  STAR_TRACE_ZONE("WG L5 bridgeChannelsForLiveInstall");
  if (!WorldGenerationComputeServerTileMaterialize::bridgeChannelsForLiveInstall(
          *m_serverTileMaterialize.privateSector(), blockChannel, envChannel)) {
    refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedBridge;
    return refused;
  }

  WorldGenerationComputeLiveInstallOffer installOffer;
  installOffer.blockBiomeChannel = &blockChannel;
  installOffer.environmentBiomeChannel = &envChannel;
  installOffer.publication = offer.publication;
  installOffer.sector = offer.sector;
  installOffer.backupPath = offer.backupPath;
  installOffer.backupCopyVerified = offer.backupCopyVerified;
  STAR_TRACE_ZONE("WG L5 liveInstall install");
  return m_liveInstall.install(host, installOffer);
}

WorldGenerationComputeLiveInstallRecord WorldGenerationComputeRuntime::installLiveFromPublication(
    WorldGenerationComputeLiveInstallHost* host,
    WorldGenerationComputeLivePublication const& publication, Vec2I const& sector,
    String const& backupPath, bool backupCopyVerified,
    WorldGenerationComputeShadowVerdict shadowVerdict,
    List<BiomeIndex> const* environmentBiomeChannel) {
  WorldGenerationComputeLiveInstallRecord refused;
  refused.sector = sector;
  refused.backupPath = backupPath;
  refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedDisabled;
  if (!m_active)
    return refused;
  // never-on-diverge: shadow Equal required before any live mutation.
  if (shadowVerdict != WorldGenerationComputeShadowVerdict::Equal) {
    refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedShadowDiverged;
    return refused;
  }
  List<BiomeIndex> blockChannel;
  if (!WorldGenerationComputeLiveInstall::bridgeBlockBiomeChannelFromPublication(
          publication, blockChannel)) {
    refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedBridge;
    return refused;
  }
  WorldGenerationComputeLiveInstallOffer offer;
  offer.blockBiomeChannel = &blockChannel;
  offer.environmentBiomeChannel = environmentBiomeChannel;
  offer.publication = &publication;
  offer.sector = sector;
  offer.backupPath = backupPath;
  offer.backupCopyVerified = backupCopyVerified;
  return m_liveInstall.install(host, offer);
}

WorldGenerationComputeLiveInstallRecord WorldGenerationComputeRuntime::rollbackLiveInstall(
    WorldGenerationComputeLiveInstallHost* host) {
  STAR_TRACE_ZONE("WG L5 liveInstall rollback");
  WorldGenerationComputeLiveInstallRecord refused;
  refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedDisabled;
  if (!m_active)
    return refused;
  return m_liveInstall.rollback(host);
}

size_t WorldGenerationComputeRuntime::feedStagedToLiveSink(size_t maxRecords) {
  if (!m_active || !m_publishGate.livePublishLimited())
    return 0;
  auto staged = m_publishGate.listStaged();
  size_t fed = 0;
  for (auto const& record : staged) {
    if (maxRecords != 0 && fed >= maxRecords)
      break;
    if (!WorldGenerationComputePublishGate::isLivePublishKernel(record.identity.kernel))
      continue;
    if (m_publishGate.applyToLiveWorld(record)
        == WorldGenerationComputePublishVerdict::PublishedLiveLimited)
      ++fed;
  }
  return fed;
}

WorldGenerationComputeLiveInstallRecord WorldGenerationComputeRuntime::feedLiveInstallFromSink(
    WorldGenerationComputeLiveInstallHost* host, Vec2I const& sector, String const& backupPath,
    bool backupCopyVerified, WorldGenerationComputeShadowVerdict shadowVerdict) {
  WorldGenerationComputeLiveInstallRecord refused;
  refused.sector = sector;
  refused.backupPath = backupPath;
  refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedDisabled;
  if (!m_active)
    return refused;
  auto const* pub = m_publishGate.livePublication();
  if (!pub) {
    refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedBridge;
    return refused;
  }
  return installLiveFromPublication(
      host, *pub, sector, backupPath, backupCopyVerified, shadowVerdict);
}

void WorldGenerationComputeRuntime::setLiveInstallFeederContext(
    LiveInstallFeederContext context) noexcept {
  m_liveInstallFeeder = std::move(context);
}

void WorldGenerationComputeRuntime::clearLiveInstallFeederContext() noexcept {
  m_liveInstallFeeder = {};
}

WorldGenerationComputeLiveInstallRecord WorldGenerationComputeRuntime::installLiveAfterShadowEqual(
    WorldGenerationComputeLiveInstallHost* host, ShadowEqualLiveInstallOffer offer) {
  WorldGenerationComputeLiveInstallRecord refused;
  refused.sector = offer.sector;
  refused.backupPath = offer.backupPath;
  refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedDisabled;
  m_lastShadowEqualReport = {};
  if (!m_active || !m_service)
    return refused;
  if (!host) {
    refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedNoHost;
    return refused;
  }
  if (!m_liveInstall.enabled() || !m_publishGate.livePublishLimited())
    return refused;
  if (offer.identity.kernel != WorldGenerationComputeKernel::BiomeIdBucket) {
    refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedKernel;
    return refused;
  }

  // L7 gate: Equal required before stage→sink→install. Cpu vs Cpu is cloud-safe;
  // Desktop uses CpuReference vs GpuOpenGlCompute.
  m_lastShadowEqualReport = m_service->compareShadow(offer.identity, offer.input, offer.parameter,
      offer.primaryBackend, offer.shadowBackend);
  if (m_lastShadowEqualReport.verdict != WorldGenerationComputeShadowVerdict::Equal) {
    refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedShadowDiverged;
    return refused;
  }

  WorldGenerationComputeAdmissionRequest req;
  req.identity = offer.identity;
  req.input = offer.input;
  req.parameter = offer.parameter;
  // Prefer CPU for deterministic stage after Equal (GPU already proved in shadow).
  req.preferLowLatency = true;
  auto adm = admitPreparation(std::move(req));
  if (adm.verdict != WorldGenerationComputeAdmissionVerdict::Admitted) {
    refused.verdict = adm.verdict == WorldGenerationComputeAdmissionVerdict::RefusedKernel
        ? WorldGenerationComputeLiveInstallVerdict::RefusedKernel
        : WorldGenerationComputeLiveInstallVerdict::RefusedBridge;
    return refused;
  }

  // Complete deferred ticket(s), then manual stage→sink→install (flags may be off).
  pumpUpdate(0);
  if (stageReadyOpen(1) == 0) {
    refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedBridge;
    return refused;
  }
  if (feedStagedToLiveSink(1) == 0) {
    refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedBridge;
    return refused;
  }
  auto const* pub = m_publishGate.livePublication();
  if (!pub) {
    refused.verdict = WorldGenerationComputeLiveInstallVerdict::RefusedBridge;
    return refused;
  }
  return installLiveFromPublication(host, *pub, offer.sector, offer.backupPath,
      offer.backupCopyVerified, WorldGenerationComputeShadowVerdict::Equal,
      offer.environmentBiomeChannel);
}

}
