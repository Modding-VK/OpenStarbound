#include "StarWorldGenerationComputeRuntime.hpp"
#include "StarWorldGenerationComputeGl.hpp"
#include "StarGlShareDonor.hpp"
#include "StarLogging.hpp"

namespace Star {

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
  m_lastPumpCompletions = 0;
  m_lastAutoStaged = 0;
  m_active = true;
  m_shareHandoffOnly = false;
  if (WorldGenerationComputeGlDevice::shareSyncWired()) {
    Logger::info(
        "WorldGenerationComputeRuntime: SHARE_WITH handoff wired_claimed on start; "
        "status='{}'; rendererShareSupported=0",
        GlShareDonorRegistry::status());
  }
}

bool WorldGenerationComputeRuntime::claimShareSiblingOnWorldThread() noexcept {
  if (WorldGenerationComputeGlDevice::shareSyncWired())
    return true;
  if (!GlShareDonorRegistry::hasUnclaimedSharedSibling())
    return false;

  WorldGenerationComputeGlDevice::adoptOwnerThread();
  bool ok = WorldGenerationComputeGlDevice::claimPendingShareSibling();
  if (ok) {
    // Handoff-only ownership when pump was not enabled; stopOnWorldThread must release.
    if (!m_active)
      m_shareHandoffOnly = true;
    Logger::info(
        "WorldGenerationComputeRuntime: SHARE_WITH sibling claimed on WorldThread; "
        "share_sync={}; handoff_only={}; rendererShareSupported=0; status='{}'",
        GlShareDonorRegistry::shareSyncClaimState(), m_shareHandoffOnly ? 1 : 0,
        GlShareDonorRegistry::status());
  } else {
    Logger::warn(
        "WorldGenerationComputeRuntime: SHARE_WITH sibling claim failed; status='{}'",
        GlShareDonorRegistry::status());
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
  if (m_autoStageReady)
    m_lastAutoStaged = m_admission.stageReadyOpen(*m_service, m_publishGate, maxCompletions);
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
  m_admission.clearPending();
  m_active = false;
  m_shareHandoffOnly = false;
  m_rehearsal = false;
  m_autoStageReady = false;
  m_lastPumpCompletions = 0;
  m_lastAutoStaged = 0;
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

}
