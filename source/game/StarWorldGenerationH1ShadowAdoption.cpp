#include "StarWorldGenerationH1ShadowAdoption.hpp"

namespace Star {

namespace {
List<Vec2U> crossNeighbors(Vec2U const& sector) {
  List<Vec2U> result;
  if (sector[0] > 0)
    result.append(Vec2U(sector[0] - 1, sector[1]));
  result.append(Vec2U(sector[0] + 1, sector[1]));
  if (sector[1] > 0)
    result.append(Vec2U(sector[0], sector[1] - 1));
  result.append(Vec2U(sector[0], sector[1] + 1));
  return result;
}
}

WorldGenerationH1ShadowAdoptionHarness::WorldGenerationH1ShadowAdoptionHarness()
  : m_scheduler(m_shadow, m_mailbox),
    m_governor(WorldGenerationResourceProfile::Dynamic) {}

Maybe<WorldGenerationH1AdoptionRecord> WorldGenerationH1ShadowAdoptionHarness::adoptionFor(
    WorldGenerationPreparedWorldStoragePath const& path) const {
  auto it = m_adoptions.find(path);
  if (it == m_adoptions.end())
    return {};
  return it->second;
}

uint64_t WorldGenerationH1ShadowAdoptionHarness::hashAdoption(
    WorldGenerationLivePublishIntent const& intent) {
  uint64_t h = 14695981039346656037ull;
  auto mix = [&](uint64_t v) {
    h ^= v;
    h *= 1099511628211ull;
  };
  mix(intent.publishToken);
  mix(intent.path.worldEpoch);
  mix((uint64_t)(uint32_t)intent.path.sector[0]);
  mix((uint64_t)(uint32_t)intent.path.sector[1]);
  mix((uint64_t)intent.outcome);
  mix((uint64_t)intent.mode);
  return h ? h : 1;
}

WorldGenerationH1AdoptionRecord WorldGenerationH1ShadowAdoptionHarness::decide(
    WorldGenerationLivePublishIntent intent) {
  ++m_metrics.sectorsAttempted;
  WorldGenerationH1AdoptionRecord record;
  record.intent = intent;
  record.writesWorldStorage = false;
  if (intent.writesWorldStorage) {
    record.decision = WorldGenerationH1AdoptionDecision::RejectedWritesWorldStorage;
    m_metrics.allWritesWorldStorageFalse = false;
    ++m_metrics.rejects;
    return record;
  }
  if (intent.mode == WorldGenerationLivePublishMode::LiveDeferred
      || intent.outcome == WorldGenerationLivePublishOutcome::LiveRefused) {
    record.decision = WorldGenerationH1AdoptionDecision::RejectedLiveDeferred;
    ++m_metrics.rejects;
    return record;
  }
  if (intent.outcome == WorldGenerationLivePublishOutcome::StaleIdentity) {
    record.decision = WorldGenerationH1AdoptionDecision::RejectedStale;
    ++m_metrics.rejects;
    return record;
  }
  if (intent.outcome == WorldGenerationLivePublishOutcome::NotAuthorized) {
    record.decision = WorldGenerationH1AdoptionDecision::RejectedNotAuthorized;
    ++m_metrics.rejects;
    return record;
  }
  if (intent.outcome != WorldGenerationLivePublishOutcome::Prepared
      && intent.outcome != WorldGenerationLivePublishOutcome::AppliedShadow) {
    record.decision = WorldGenerationH1AdoptionDecision::RejectedMissing;
    ++m_metrics.rejects;
    return record;
  }
  if (!m_bridge.applyShadow(intent)) {
    record.decision = WorldGenerationH1AdoptionDecision::RejectedMissing;
    ++m_metrics.rejects;
    return record;
  }
  record.intent.outcome = WorldGenerationLivePublishOutcome::AppliedShadow;
  record.decision = WorldGenerationH1AdoptionDecision::AdoptedShadow;
  record.adoptionToken = hashAdoption(record.intent);
  m_adoptions[record.intent.path] = record;
  ++m_metrics.sectorsAdopted;
  m_metrics.abstractTicks += 1;
  return record;
}

WorldGenerationH1AdoptionRecord WorldGenerationH1ShadowAdoptionHarness::adoptPrivateBaseTiles(
    uint64_t worldEpoch, Vec2I sector, uint64_t templateRevision, uint64_t assetGeneration) {
  WorldGenerationSelectorContextIdentity selectors;
  selectors.worldEpoch = worldEpoch;
  selectors.sequence = 1;
  selectors.templateRevision = templateRevision;
  selectors.worldWidth = 128;
  selectors.baseHeight = 16.f;
  selectors.regionSeed = 42;

  WorldGenerationBaseTilesIdentity baseTiles;
  baseTiles.task = {worldEpoch, 1, {(unsigned)sector[0], (unsigned)sector[1]}, {0, 0},
      WorldGenerationTaskStage::BaseTiles};
  baseTiles.tileRevision = 5;
  baseTiles.templateRevision = templateRevision;
  baseTiles.worldSize = {128, 128};
  baseTiles.tileRegion = RectI(0, 0, 32, 32);

  auto context = WorldGenerationPrivateComputeContext::tryOpen(
      m_ledger, selectors, baseTiles, templateRevision, assetGeneration, assetGeneration);
  WorldGenerationH1AdoptionRecord failed;
  failed.decision = WorldGenerationH1AdoptionDecision::RejectedMissing;
  failed.writesWorldStorage = false;
  if (!context) {
    ++m_metrics.sectorsAttempted;
    ++m_metrics.rejects;
    return failed;
  }

  WorldGenerationPreparedProductIdentity productIdentity{sector, templateRevision, 0, 0};
  auto id = context->handoffPrepared(m_store, productIdentity);
  if (!id) {
    ++m_metrics.sectorsAttempted;
    ++m_metrics.rejects;
    return failed;
  }
  if (!m_store.authorizeBaseTilesInstall(*id)) {
    ++m_metrics.sectorsAttempted;
    ++m_metrics.rejects;
    failed.decision = WorldGenerationH1AdoptionDecision::RejectedNotAuthorized;
    return failed;
  }

  auto plan = WorldGenerationDependencyGraph::build(
      {(unsigned)sector[0], (unsigned)sector[1]}, 1, crossNeighbors);
  WorldGenerationExecutiveConsumerId consumer{worldEpoch, 1};
  m_shadow.applyWorldStoragePathInterest(consumer, worldEpoch, sector, plan);
  WorldGenerationDependencyNode root{{(unsigned)sector[0], (unsigned)sector[1]}, 1};
  m_shadow.markPrepared(root);
  WorldGenerationExecutivePreparedAttachment attachment;
  attachment.productId = *id;
  attachment.path.worldEpoch = worldEpoch;
  attachment.path.sector = sector;
  attachment.path.productId = *id;
  attachment.path.kind = WorldGenerationPreparedProductKind::BaseTilesPrivate;
  m_shadow.attachPrepared(root, attachment);

  WorldGenerationResourceObservation obs;
  obs.executableFrontier = 1;
  obs.activeWorkers = 2;
  obs.renderBusyUnits = 1;
  auto suggestion = m_governor.suggestDetailed(obs);
  m_metrics.abstractTicks += suggestion.budget.maxStarts;

  auto intent = m_bridge.stageAndPrepare(m_store, worldEpoch, *id, productIdentity);
  return decide(intent);
}

WorldGenerationH1AdoptionRecord WorldGenerationH1ShadowAdoptionHarness::adoptTerrainShadow(
    uint64_t worldEpoch, WorldGenerationPreparedProductIdentity identity,
    WorldGenerationPreparedTerrainFieldsPayload payload, WorldGenerationLivePublishMode mode) {
  auto id = m_store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, payload));
  if (mode == WorldGenerationLivePublishMode::LiveDeferred) {
    auto staged = m_store.stageHandoff(worldEpoch, id, identity);
    auto intent = m_bridge.prepareFromStaged(m_store, staged.path, identity, mode);
    return decide(intent);
  }
  auto intent = m_bridge.stageAndPrepare(m_store, worldEpoch, id, identity);
  return decide(intent);
}

bool WorldGenerationH1ShadowAdoptionHarness::cancelRecoverAndReadopt(
    WorldGenerationDependencyNode const& node, WorldGenerationExecutiveConsumerId const& consumer,
    uint64_t worldEpoch, WorldGenerationPreparedProductIdentity identity,
    WorldGenerationPreparedTerrainFieldsPayload payload) {
  auto plan = WorldGenerationDependencyGraph::build(node.sector, 1, crossNeighbors);
  m_shadow.applyInterest(consumer, plan);
  if (!m_shadow.markExecuting(node, true))
    return false;
  auto rec = m_shadow.record(node);
  if (!rec)
    return false;
  uint64_t incarnation = rec->taskIncarnation;
  if (!m_shadow.markExecuting(node, false))
    return false;
  if (!m_shadow.invalidate(node))
    return false;
  if (!m_shadow.confirmProducerStopped(node, incarnation))
    return false;
  m_shadow.drainDiscarded();
  ++m_metrics.cancelsRecovered;

  // Fresh interest + adopt after recovery.
  m_shadow.applyInterest(consumer, plan);
  auto adopted = adoptTerrainShadow(worldEpoch, identity, payload);
  return adopted.decision == WorldGenerationH1AdoptionDecision::AdoptedShadow
      && !adopted.writesWorldStorage;
}

bool WorldGenerationH1ShadowAdoptionHarness::dualEpochIsolationOk() {
  WorldGenerationPreparedProductIdentity a{{1, 1}, 5, 0, 0};
  WorldGenerationPreparedProductIdentity b{{9, 9}, 5, 0, 0};
  WorldGenerationPreparedTerrainFieldsPayload payload;
  payload.fieldRevision = 4;
  payload.width = 32;
  payload.height = 32;
  payload.biomeToken = 1;
  payload.terrainToken = 2;
  payload.sampleBytes = 64;

  auto ra = adoptTerrainShadow(10, a, payload);
  auto rb = adoptTerrainShadow(20, b, payload);
  if (ra.decision != WorldGenerationH1AdoptionDecision::AdoptedShadow
      || rb.decision != WorldGenerationH1AdoptionDecision::AdoptedShadow)
    return false;
  m_bridge.discardJournalForSector(a.sector);
  m_adoptions.remove(ra.intent.path);
  return adoptionFor(rb.intent.path).isValid() && !adoptionFor(ra.intent.path).isValid()
      && allRecordsRefuseWorldStorageWrite();
}

bool WorldGenerationH1ShadowAdoptionHarness::allRecordsRefuseWorldStorageWrite() const {
  if (!m_metrics.allWritesWorldStorageFalse)
    return false;
  for (auto const& entry : m_adoptions) {
    if (entry.second.writesWorldStorage || entry.second.intent.writesWorldStorage)
      return false;
  }
  return true;
}

}
