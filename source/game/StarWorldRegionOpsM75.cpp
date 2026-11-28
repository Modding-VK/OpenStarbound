#include "StarWorldRegionOpsM75.hpp"

#include <algorithm>

namespace Star {

WorldRegionShadowCrossMailbox::WorldRegionShadowCrossMailbox(WorldRegionAuthoritativeOps& ops)
  : m_ops(ops) {}

bool WorldRegionShadowCrossMailbox::footprintsOverlap(List<Vec2U> const& a, List<Vec2U> const& b) const {
  Set<Vec2U> left;
  for (auto const& s : a)
    left.add(s);
  for (auto const& s : b) {
    if (left.contains(s))
      return true;
  }
  return false;
}

WorldRegionOpsM75Result WorldRegionShadowCrossMailbox::enqueue(uint64_t logicalStep, Vec2U const& sourceRegion,
    List<Vec2U> targetRegions, List<Vec2U> footprintSectors, WorldRegionCrossIntentKind kind,
    Maybe<ByteArray> contentToken, uint64_t committedBarrier, Maybe<WorldRegionCrossIntentId>& outId) {
  outId = {};
  if (!logicalStep || targetRegions.empty() || footprintSectors.empty())
    return WorldRegionOpsM75Result::Invalid;
  if (logicalStep <= committedBarrier)
    return WorldRegionOpsM75Result::StaleStep;

  auto prior = m_lastProposeStep.find(sourceRegion);
  if (prior != m_lastProposeStep.end() && prior->second == logicalStep)
    return WorldRegionOpsM75Result::DuplicateTurn;

  // Bridge kinds require an opaque content token to be Ready.
  bool needsToken = kind == WorldRegionCrossIntentKind::BorderPublish
      || kind == WorldRegionCrossIntentKind::LiquidBridge
      || kind == WorldRegionCrossIntentKind::WireBridge;
  if (needsToken && (!contentToken || contentToken->empty()))
    return WorldRegionOpsM75Result::PayloadNotReady;

  auto gate = m_ops.proposeCrossOp(logicalStep, sourceRegion, targetRegions, footprintSectors, kind, outId);
  if (gate != WorldRegionAuthoritativeGateResult::Allowed || !outId)
    return WorldRegionOpsM75Result::GateDenied;

  WorldRegionCrossMailboxMessage msg;
  msg.intentId = *outId;
  msg.logicalStep = logicalStep;
  msg.sourceRegion = sourceRegion;
  msg.targetRegions = targetRegions;
  msg.footprintSectors = footprintSectors;
  msg.kind = kind;
  msg.contentToken = std::move(contentToken);
  msg.ready = !needsToken || (msg.contentToken && !msg.contentToken->empty());
  m_messages[*outId] = msg;
  m_lastProposeStep[sourceRegion] = logicalStep;
  ++m_enqueues;
  return WorldRegionOpsM75Result::Ok;
}

WorldRegionOpsM75Result WorldRegionShadowCrossMailbox::ack(WorldRegionCrossIntentId const& id, Vec2U const& targetRegion,
    WorldRegionRuntimeCoordinator const& runtime) {
  auto it = m_messages.find(id);
  if (it == m_messages.end())
    return WorldRegionOpsM75Result::Invalid;
  if (std::find(it->second.targetRegions.begin(), it->second.targetRegions.end(), targetRegion)
      == it->second.targetRegions.end())
    return WorldRegionOpsM75Result::Invalid;
  if (runtime.localShadowPhase(targetRegion) != WorldRegionLocalShadowPhase::Running)
    return WorldRegionOpsM75Result::LocalShadowAbsent;

  it->second.ackedTargets.add(targetRegion);
  ++m_acks;
  return WorldRegionOpsM75Result::Ok;
}

WorldRegionOpsM75Result WorldRegionShadowCrossMailbox::reserveOrdered(WorldRegionCrossIntentId const& id) {
  auto msg = m_messages.find(id);
  if (msg == m_messages.end())
    return WorldRegionOpsM75Result::Invalid;
  if (!msg->second.ready)
    return WorldRegionOpsM75Result::PayloadNotReady;

  for (auto const& target : msg->second.targetRegions) {
    if (!msg->second.ackedTargets.contains(target))
      return WorldRegionOpsM75Result::MissingAck;
  }

  auto intent = m_ops.crossOps().intent(id);
  if (!intent)
    return WorldRegionOpsM75Result::Invalid;

  // Earlier Proposed intents that overlap must reserve/reject first (not wall-clock).
  for (size_t seq = 1; seq < id.sequence; ++seq) {
    WorldRegionCrossIntentId earlier{id.worldEpoch, seq};
    auto earlierIntent = m_ops.crossOps().intent(earlier);
    if (!earlierIntent || earlierIntent->state != WorldRegionCrossIntentState::Proposed)
      continue;
    if (footprintsOverlap(earlierIntent->footprintSectors, intent->footprintSectors))
      return WorldRegionOpsM75Result::WaitingOnEarlierSequence;
  }

  auto reserved = m_ops.crossOps().reserve(id);
  if (reserved == WorldRegionCrossOpOutcome::Conflict)
    return WorldRegionOpsM75Result::ReserveConflict;
  if (reserved == WorldRegionCrossOpOutcome::StaleStep)
    return WorldRegionOpsM75Result::StaleStep;
  if (reserved != WorldRegionCrossOpOutcome::Accepted)
    return WorldRegionOpsM75Result::Invalid;

  ++m_orderedReserves;
  return WorldRegionOpsM75Result::Ok;
}

Maybe<WorldRegionCrossMailboxMessage> WorldRegionShadowCrossMailbox::message(WorldRegionCrossIntentId const& id) const {
  auto it = m_messages.find(id);
  if (it == m_messages.end())
    return {};
  return it->second;
}

bool WorldRegionShadowCrossMailbox::hasTurn(Vec2U const& sourceRegion, uint64_t logicalStep) const {
  auto it = m_lastProposeStep.find(sourceRegion);
  return it != m_lastProposeStep.end() && it->second == logicalStep;
}

size_t WorldRegionShadowCrossMailbox::enqueueCount() const {
  return m_enqueues;
}

size_t WorldRegionShadowCrossMailbox::ackCount() const {
  return m_acks;
}

size_t WorldRegionShadowCrossMailbox::orderedReserveCount() const {
  return m_orderedReserves;
}

WorldRegionShadowEntityIndex::WorldRegionShadowEntityIndex(WorldRegionAuthoritativeOps& ops,
    WorldRegionRuntimeCoordinator& runtime)
  : m_ops(ops), m_runtime(runtime) {}

bool WorldRegionShadowEntityIndex::seed(WorldRegionEntityOwner owner, WorldRegionShadowEntityType type) {
  if (!m_ops.handoffs().seedOwner(owner))
    return false;
  m_types[owner.entity] = type;
  m_stagehandAi[owner.entity] = false;
  return true;
}

Maybe<WorldRegionShadowEntityType> WorldRegionShadowEntityIndex::typeOf(WorldRegionEntityId const& entity) const {
  auto it = m_types.find(entity);
  if (it == m_types.end())
    return {};
  return it->second;
}

bool WorldRegionShadowEntityIndex::stagehandAiExecuted(WorldRegionEntityId const& entity) const {
  auto it = m_stagehandAi.find(entity);
  return it != m_stagehandAi.end() && it->second;
}

WorldRegionOpsM75Result WorldRegionShadowEntityIndex::prepareValidated(uint64_t logicalStep,
    WorldRegionEntityId const& entity, Vec2U const& destinationRegion, bool requireCrossIntent,
    Maybe<WorldRegionCrossIntentId> crossIntent, Maybe<WorldRegionEntityHandoffId>& outId) {
  outId = {};
  auto owner = m_ops.handoffs().owner(entity);
  if (!owner)
    return WorldRegionOpsM75Result::Invalid;
  if (m_runtime.localShadowPhase(owner->region) != WorldRegionLocalShadowPhase::Running
      || m_runtime.localShadowPhase(destinationRegion) != WorldRegionLocalShadowPhase::Running)
    return WorldRegionOpsM75Result::LocalShadowAbsent;

  if (requireCrossIntent && !crossIntent)
    return WorldRegionOpsM75Result::CrossIntentRequired;
  if (crossIntent) {
    auto intent = m_ops.crossOps().intent(*crossIntent);
    if (!intent)
      return WorldRegionOpsM75Result::Invalid;
    if (intent->logicalStep != logicalStep)
      return WorldRegionOpsM75Result::StaleStep;
    if (intent->state != WorldRegionCrossIntentState::Reserved
        && intent->state != WorldRegionCrossIntentState::Committed)
      return WorldRegionOpsM75Result::CrossIntentRequired;
  }

  // Stagehand projections never execute AI on handoff validate.
  if (auto type = typeOf(entity)) {
    if (*type == WorldRegionShadowEntityType::StagehandProjection)
      m_stagehandAi[entity] = false;
  }

  if (!m_ops.authority().isAuthoritative(owner->region))
    return WorldRegionOpsM75Result::GateDenied;
  if (!m_ops.authority().isAuthoritative(destinationRegion))
    return WorldRegionOpsM75Result::GateDenied;

  outId = m_ops.handoffs().prepare(logicalStep, entity, destinationRegion, std::move(crossIntent));
  if (!outId)
    return WorldRegionOpsM75Result::Invalid;
  return WorldRegionOpsM75Result::Ok;
}

WorldRegionOpsM75Result WorldRegionShadowEntityIndex::commitValidated(WorldRegionEntityHandoffId const& id) {
  auto committed = m_ops.handoffs().commit(id);
  if (committed == WorldRegionEntityHandoffOutcome::Stale)
    return WorldRegionOpsM75Result::StaleStep;
  if (committed == WorldRegionEntityHandoffOutcome::Duplicate)
    return WorldRegionOpsM75Result::DuplicateTurn;
  if (committed == WorldRegionEntityHandoffOutcome::Conflict)
    return WorldRegionOpsM75Result::ReserveConflict;
  if (committed != WorldRegionEntityHandoffOutcome::Accepted)
    return WorldRegionOpsM75Result::Invalid;
  ++m_commits;
  return WorldRegionOpsM75Result::Ok;
}

size_t WorldRegionShadowEntityIndex::commitCount() const {
  return m_commits;
}

WorldRegionOpsM75::WorldRegionOpsM75(uint64_t worldEpoch, WorldRegionPartition partition,
    WorldRegionRuntimeCoordinator& runtime)
  : m_runtime(runtime),
    m_localOps(worldEpoch, partition, runtime),
    m_mailbox(m_localOps.ops()),
    m_entities(m_localOps.ops(), runtime) {
  refreshCost();
}

bool WorldRegionOpsM75::exposesLiveNetworkApi() {
  return false;
}

bool WorldRegionOpsM75::ensureShadows(Vec2U const& source, List<Vec2U> const& targets) {
  if (!m_runtime.isAuthoritative(source))
    return false;
  if (m_runtime.localShadowPhase(source) != WorldRegionLocalShadowPhase::Running) {
    auto started = m_runtime.startAuthoritativeLocalShadow(source);
    if (started != WorldRegionLocalShadowStartResult::Started
        && started != WorldRegionLocalShadowStartResult::AlreadyRunning)
      return false;
  }
  for (auto const& target : targets) {
    if (!m_runtime.isAuthoritative(target))
      return false;
    if (m_runtime.localShadowPhase(target) != WorldRegionLocalShadowPhase::Running) {
      auto started = m_runtime.startAuthoritativeLocalShadow(target);
      if (started != WorldRegionLocalShadowStartResult::Started
          && started != WorldRegionLocalShadowStartResult::AlreadyRunning)
        return false;
    }
  }
  return true;
}

bool WorldRegionOpsM75::confirmAndAdvance(uint64_t logicalStep, List<Vec2U> const& regions) {
  for (auto const& region : regions) {
    if (m_runtime.confirmAuthoritativeCheckpoint(region, logicalStep) != WorldRegionCheckpointNoteResult::Noted)
      return false;
  }
  // I03-R1-C: pending fake journal must commit before the shared barrier advances.
  if (m_runtime.fakeJournal().pendingCount() != 0) {
    if (m_runtime.fakeJournal().commit() != WorldRegionFakeJournalCommitResult::Committed)
      return false;
  }
  auto advance = m_runtime.advanceCheckpoint(logicalStep);
  if (advance == WorldRegionCheckpointAdvanceResult::Advanced)
    return true;
  if (advance == WorldRegionCheckpointAdvanceResult::WaitingOnOwners) {
    ++m_cost.base.barrierWaits;
    return false;
  }
  return false;
}

void WorldRegionOpsM75::refreshCost() {
  // Mailbox/typed paths accumulate these on m_cost.base; do not let the
  // localOps snapshot wipe them (R05-F cost sample).
  auto committedCrossOps = m_cost.base.committedCrossOps;
  auto committedHandoffs = m_cost.base.committedHandoffs;
  auto barrierWaits = m_cost.base.barrierWaits;
  auto recoveryFailures = m_cost.base.recoveryFailures;
  m_cost.base = m_localOps.cost();
  m_cost.base.committedCrossOps = committedCrossOps + m_localOps.cost().committedCrossOps;
  m_cost.base.committedHandoffs = committedHandoffs + m_localOps.cost().committedHandoffs;
  m_cost.base.barrierWaits = barrierWaits + m_localOps.cost().barrierWaits;
  m_cost.base.recoveryFailures = recoveryFailures + m_localOps.cost().recoveryFailures;
  m_cost.base.runningLocalShadows = m_runtime.runningLocalShadowCount();
  m_cost.base.reservedSectors = m_localOps.ops().crossOps().reservedSectorCount();
  m_cost.base.openIntents = m_localOps.ops().crossOps().size();
  m_cost.base.committedCheckpoint = m_runtime.committedCheckpoint();
  if (m_cost.base.reservedSectors > m_cost.reservedPeak)
    m_cost.reservedPeak = m_cost.base.reservedSectors;
  m_cost.mailboxEnqueues = m_mailbox.enqueueCount();
  m_cost.mailboxAcks = m_mailbox.ackCount();
  m_cost.orderedReserves = m_mailbox.orderedReserveCount();
  m_cost.typedHandoffs = m_entities.commitCount();
  m_cost.journalAppends = m_recoveryJournal.committedCount() + m_recoveryJournal.pendingCount();
  m_cost.journalCommits = m_recoveryJournal.committedCount();
}

WorldRegionOpsM75Result WorldRegionOpsM75::runMailboxCrossOp(uint64_t logicalStep, Vec2U const& sourceRegion,
    List<Vec2U> targetRegions, List<Vec2U> footprintSectors, WorldRegionCrossIntentKind kind,
    Maybe<ByteArray> contentToken, Maybe<WorldRegionCrossIntentId>& outId) {
  outId = {};
  if (!m_runtime.regionalMode())
    return WorldRegionOpsM75Result::LegacyMode;
  if (!ensureShadows(sourceRegion, targetRegions))
    return WorldRegionOpsM75Result::LocalShadowAbsent;

  auto enqueued = m_mailbox.enqueue(logicalStep, sourceRegion, targetRegions, footprintSectors, kind,
      std::move(contentToken), m_runtime.committedCheckpoint(), outId);
  if (enqueued != WorldRegionOpsM75Result::Ok)
    return enqueued;

  for (auto const& target : targetRegions) {
    auto acked = m_mailbox.ack(*outId, target, m_runtime);
    if (acked != WorldRegionOpsM75Result::Ok)
      return acked;
  }

  auto reserved = m_mailbox.reserveOrdered(*outId);
  if (reserved != WorldRegionOpsM75Result::Ok) {
    refreshCost();
    return reserved;
  }

  m_localOps.ops().noteUnconfirmed(logicalStep, sourceRegion, outId->sequence);

  List<Vec2U> involved;
  involved.append(sourceRegion);
  for (auto const& target : targetRegions)
    involved.append(target);

  if (!confirmAndAdvance(logicalStep, involved)) {
    refreshCost();
    return WorldRegionOpsM75Result::CheckpointLagging;
  }

  if (m_localOps.ops().crossOps().commit(*outId) != WorldRegionCrossOpOutcome::Accepted)
    return WorldRegionOpsM75Result::Invalid;

  ++m_cost.base.committedCrossOps;
  refreshCost();
  return WorldRegionOpsM75Result::Ok;
}

WorldRegionOpsM75Result WorldRegionOpsM75::runTypedHandoff(uint64_t logicalStep, WorldRegionEntityId const& entity,
    Vec2U const& destinationRegion, bool requireCrossIntent, Maybe<WorldRegionCrossIntentId> crossIntent,
    Maybe<WorldRegionEntityHandoffId>& outId) {
  outId = {};
  if (!m_runtime.regionalMode())
    return WorldRegionOpsM75Result::LegacyMode;

  auto prepared = m_entities.prepareValidated(logicalStep, entity, destinationRegion, requireCrossIntent,
      std::move(crossIntent), outId);
  if (prepared != WorldRegionOpsM75Result::Ok)
    return prepared;

  auto owner = m_localOps.ops().handoffs().owner(entity);
  if (!owner)
    return WorldRegionOpsM75Result::Invalid;
  m_localOps.ops().noteUnconfirmed(logicalStep, owner->region, outId->sequence);

  List<Vec2U> involved{owner->region, destinationRegion};
  if (!confirmAndAdvance(logicalStep, involved)) {
    refreshCost();
    return WorldRegionOpsM75Result::CheckpointLagging;
  }

  auto committed = m_entities.commitValidated(*outId);
  refreshCost();
  return committed;
}

WorldRegionOpsM75Result WorldRegionOpsM75::runRecoveryWithJournal(uint64_t logicalStep, Vec2U const& region,
    List<Vec2U> checkpointRegions, Maybe<WorldRegionFailureRecord>& outFailure) {
  outFailure = {};
  if (!m_runtime.regionalMode())
    return WorldRegionOpsM75Result::LegacyMode;
  if (!m_runtime.isAuthoritative(region)
      || m_runtime.localShadowPhase(region) != WorldRegionLocalShadowPhase::Running)
    return WorldRegionOpsM75Result::LocalShadowAbsent;

  auto owner = m_runtime.authoritativeOwner(region);
  if (!owner)
    return WorldRegionOpsM75Result::Invalid;

  auto appended = m_recoveryJournal.append(*owner, logicalStep);
  if (appended != WorldRegionFakeJournalAppendResult::Appended
      && appended != WorldRegionFakeJournalAppendResult::Duplicate)
    return WorldRegionOpsM75Result::Invalid;

  outFailure = m_localOps.ops().recovery().fail(logicalStep, region);
  if (!outFailure)
    return WorldRegionOpsM75Result::Invalid;
  ++m_cost.base.recoveryFailures;

  if (!checkpointRegions.empty()) {
    auto checkpointId = m_localOps.ops().recovery().checkpoint(logicalStep, checkpointRegions);
    if (!checkpointId)
      return WorldRegionOpsM75Result::RecoveryBlocked;
  }

  auto committed = m_recoveryJournal.commit();
  if (committed != WorldRegionFakeJournalCommitResult::Committed
      && committed != WorldRegionFakeJournalCommitResult::NothingPending)
    return WorldRegionOpsM75Result::Invalid;

  refreshCost();
  return WorldRegionOpsM75Result::Ok;
}

size_t WorldRegionOpsM75::rejectOpsForDrainedRegion(Vec2U const& region) {
  size_t rejected = 0;
  // Walk cross-op intents by scanning sequences up to current size.
  size_t n = m_localOps.ops().crossOps().size();
  for (size_t seq = 1; seq <= n; ++seq) {
    WorldRegionCrossIntentId id{m_runtime.worldEpoch(), seq};
    auto intent = m_localOps.ops().crossOps().intent(id);
    if (!intent)
      continue;
    if (intent->state != WorldRegionCrossIntentState::Reserved
        && intent->state != WorldRegionCrossIntentState::Proposed)
      continue;
    bool touches = intent->sourceRegion == region;
    for (auto const& t : intent->targetRegions) {
      if (t == region)
        touches = true;
    }
    if (!touches)
      continue;
    if (m_localOps.ops().crossOps().reject(id) == WorldRegionCrossOpOutcome::Accepted)
      ++rejected;
  }

  // Prepared handoffs with source == region → reject.
  // Entity handoff shadow has no enumerate API; reject via known owner bump path is insufficient.
  // Use size scan of sequences similarly.
  size_t handoffs = m_localOps.ops().handoffs().size();
  for (size_t seq = 1; seq <= handoffs; ++seq) {
    WorldRegionEntityHandoffId id{m_runtime.worldEpoch(), seq};
    auto handoff = m_localOps.ops().handoffs().handoff(id);
    if (!handoff || handoff->state != WorldRegionEntityHandoffState::Prepared)
      continue;
    if (handoff->sourceRegion != region && handoff->destinationRegion != region)
      continue;
    if (m_localOps.ops().handoffs().reject(id) == WorldRegionEntityHandoffOutcome::Accepted)
      ++rejected;
  }

  m_cost.drainRejects += rejected;
  refreshCost();
  return rejected;
}

size_t WorldRegionOpsM75::startScaleHarness(size_t regionCount) {
  size_t started = 0;
  // Lay out regions in a 2D sector grid so compact WorldGeometry fixtures
  // (e.g. 256×128 → 4×2 regions) can still host eight local-shadow owners.
  unsigned width = 4;
  for (size_t i = 0; i < regionCount; ++i) {
    Vec2U sector{(unsigned)((i % width) * 2), (unsigned)((i / width) * 2)};
    if (m_runtime.noteInterest(sector, WorldRegionMemberLevel::Entities) != WorldRegionRuntimeInterestResult::Noted)
      continue;
    auto region = m_runtime.owners().partition().regionForSector(sector);
    if (!region)
      continue;
    if (m_runtime.promoteAuthoritative(*region) != WorldRegionAuthorityPromoteResult::Promoted
        && !m_runtime.isAuthoritative(*region))
      continue;
    auto shadow = m_runtime.startAuthoritativeLocalShadow(*region);
    if (shadow == WorldRegionLocalShadowStartResult::Started
        || shadow == WorldRegionLocalShadowStartResult::AlreadyRunning)
      ++started;
  }
  m_cost.scaleRegions = started;
  refreshCost();
  return started;
}

WorldRegionOpsM75CostSnapshot WorldRegionOpsM75::cost() const {
  return m_cost;
}

WorldRegionOpsLocalShadow& WorldRegionOpsM75::localOps() {
  return m_localOps;
}

WorldRegionShadowCrossMailbox& WorldRegionOpsM75::mailbox() {
  return m_mailbox;
}

WorldRegionShadowEntityIndex& WorldRegionOpsM75::entities() {
  return m_entities;
}

WorldRegionFakeJournal& WorldRegionOpsM75::recoveryJournal() {
  return m_recoveryJournal;
}

WorldRegionRuntimeCoordinator& WorldRegionOpsM75::runtime() {
  return m_runtime;
}

}
