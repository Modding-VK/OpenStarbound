#include "StarWorldRegionOpsLocalShadow.hpp"

namespace Star {

WorldRegionOpsLocalShadow::WorldRegionOpsLocalShadow(uint64_t worldEpoch, WorldRegionPartition partition,
    WorldRegionRuntimeCoordinator& runtime)
  : m_runtime(runtime), m_ops(worldEpoch, std::move(partition), runtime.authority()) {
  refreshCostCounters();
}

bool WorldRegionOpsLocalShadow::ensureLocalShadow(Vec2U const& region) {
  if (!m_runtime.isAuthoritative(region))
    return false;
  auto phase = m_runtime.localShadowPhase(region);
  if (phase == WorldRegionLocalShadowPhase::Running)
    return true;
  auto started = m_runtime.startAuthoritativeLocalShadow(region);
  return started == WorldRegionLocalShadowStartResult::Started
      || started == WorldRegionLocalShadowStartResult::AlreadyRunning;
}

bool WorldRegionOpsLocalShadow::regionsHaveLocalShadow(Vec2U const& source, List<Vec2U> const& targets) const {
  if (m_runtime.localShadowPhase(source) != WorldRegionLocalShadowPhase::Running)
    return false;
  for (auto const& target : targets) {
    if (m_runtime.localShadowPhase(target) != WorldRegionLocalShadowPhase::Running)
      return false;
  }
  return true;
}

bool WorldRegionOpsLocalShadow::confirmAndAdvance(uint64_t logicalStep, List<Vec2U> const& regions) {
  for (auto const& region : regions) {
    auto noted = m_runtime.confirmAuthoritativeCheckpoint(region, logicalStep);
    if (noted != WorldRegionCheckpointNoteResult::Noted)
      return false;
  }

  // I03-R1-C: pending fake journal must commit before the shared barrier advances.
  if (m_runtime.fakeJournal().pendingCount() != 0) {
    if (m_runtime.fakeJournal().commit() != WorldRegionFakeJournalCommitResult::Committed) {
      refreshCostCounters();
      return false;
    }
  }

  auto advance = m_runtime.advanceCheckpoint(logicalStep);
  if (advance == WorldRegionCheckpointAdvanceResult::Advanced) {
    refreshCostCounters();
    return true;
  }
  if (advance == WorldRegionCheckpointAdvanceResult::WaitingOnOwners) {
    ++m_cost.barrierWaits;
    refreshCostCounters();
    return false;
  }
  return false;
}

void WorldRegionOpsLocalShadow::refreshCostCounters() {
  m_cost.runningLocalShadows = m_runtime.runningLocalShadowCount();
  m_cost.reservedSectors = m_ops.crossOps().reservedSectorCount();
  m_cost.openIntents = m_ops.crossOps().size();
  m_cost.committedCheckpoint = m_runtime.committedCheckpoint();
}

WorldRegionOpsLocalResult WorldRegionOpsLocalShadow::runCrossOp(uint64_t logicalStep, Vec2U const& sourceRegion,
    List<Vec2U> targetRegions, List<Vec2U> footprintSectors, WorldRegionCrossIntentKind kind,
    Maybe<WorldRegionCrossIntentId>& outId) {
  outId = {};
  if (targetRegions.empty() || footprintSectors.empty())
    return WorldRegionOpsLocalResult::Invalid;

  if (!ensureLocalShadow(sourceRegion))
    return WorldRegionOpsLocalResult::LocalShadowAbsent;
  for (auto const& target : targetRegions) {
    if (!ensureLocalShadow(target))
      return WorldRegionOpsLocalResult::LocalShadowAbsent;
  }
  if (!regionsHaveLocalShadow(sourceRegion, targetRegions))
    return WorldRegionOpsLocalResult::LocalShadowAbsent;

  auto gate = m_ops.proposeCrossOp(logicalStep, sourceRegion, targetRegions, footprintSectors, kind, outId);
  if (gate != WorldRegionAuthoritativeGateResult::Allowed || !outId)
    return WorldRegionOpsLocalResult::GateDenied;

  auto reserved = m_ops.crossOps().reserve(*outId);
  if (reserved == WorldRegionCrossOpOutcome::Conflict) {
    refreshCostCounters();
    return WorldRegionOpsLocalResult::ReserveConflict;
  }
  if (reserved == WorldRegionCrossOpOutcome::StaleStep)
    return WorldRegionOpsLocalResult::StaleStep;
  if (reserved != WorldRegionCrossOpOutcome::Accepted)
    return WorldRegionOpsLocalResult::Invalid;

  // Track unconfirmed publication on the source until checkpoint commit.
  m_ops.noteUnconfirmed(logicalStep, sourceRegion, outId->sequence);

  List<Vec2U> involved;
  involved.append(sourceRegion);
  for (auto const& target : targetRegions)
    involved.append(target);

  if (!confirmAndAdvance(logicalStep, involved)) {
    refreshCostCounters();
    return WorldRegionOpsLocalResult::CheckpointLagging;
  }

  auto committed = m_ops.crossOps().commit(*outId);
  if (committed != WorldRegionCrossOpOutcome::Accepted)
    return WorldRegionOpsLocalResult::Invalid;

  ++m_cost.committedCrossOps;
  refreshCostCounters();
  return WorldRegionOpsLocalResult::Ok;
}

WorldRegionOpsLocalResult WorldRegionOpsLocalShadow::runEntityHandoff(uint64_t logicalStep,
    WorldRegionEntityId const& entity, Vec2U const& destinationRegion,
    Maybe<WorldRegionEntityHandoffId>& outId) {
  outId = {};
  auto owner = m_ops.handoffs().owner(entity);
  if (!owner)
    return WorldRegionOpsLocalResult::Invalid;

  if (!ensureLocalShadow(owner->region) || !ensureLocalShadow(destinationRegion))
    return WorldRegionOpsLocalResult::LocalShadowAbsent;
  if (m_runtime.localShadowPhase(owner->region) != WorldRegionLocalShadowPhase::Running
      || m_runtime.localShadowPhase(destinationRegion) != WorldRegionLocalShadowPhase::Running)
    return WorldRegionOpsLocalResult::LocalShadowAbsent;

  auto gate = m_ops.prepareHandoff(logicalStep, entity, destinationRegion, outId);
  if (gate != WorldRegionAuthoritativeGateResult::Allowed || !outId)
    return WorldRegionOpsLocalResult::GateDenied;

  m_ops.noteUnconfirmed(logicalStep, owner->region, outId->sequence);

  List<Vec2U> involved{owner->region, destinationRegion};
  if (!confirmAndAdvance(logicalStep, involved)) {
    refreshCostCounters();
    return WorldRegionOpsLocalResult::CheckpointLagging;
  }

  auto committed = m_ops.handoffs().commit(*outId);
  if (committed == WorldRegionEntityHandoffOutcome::Stale)
    return WorldRegionOpsLocalResult::StaleStep;
  if (committed == WorldRegionEntityHandoffOutcome::Conflict)
    return WorldRegionOpsLocalResult::ReserveConflict;
  if (committed != WorldRegionEntityHandoffOutcome::Accepted)
    return WorldRegionOpsLocalResult::Invalid;

  ++m_cost.committedHandoffs;
  refreshCostCounters();
  return WorldRegionOpsLocalResult::Ok;
}

WorldRegionOpsLocalResult WorldRegionOpsLocalShadow::runRecoveryFail(uint64_t logicalStep, Vec2U const& region,
    List<Vec2U> checkpointRegions, Maybe<WorldRegionFailureRecord>& outFailure) {
  outFailure = {};
  if (!m_runtime.isAuthoritative(region))
    return WorldRegionOpsLocalResult::GateDenied;
  if (m_runtime.localShadowPhase(region) != WorldRegionLocalShadowPhase::Running)
    return WorldRegionOpsLocalResult::LocalShadowAbsent;

  outFailure = m_ops.recovery().fail(logicalStep, region);
  if (!outFailure)
    return WorldRegionOpsLocalResult::Invalid;

  ++m_cost.recoveryFailures;

  if (!checkpointRegions.empty()) {
    auto checkpointId = m_ops.recovery().checkpoint(logicalStep, checkpointRegions);
    if (!checkpointId)
      return WorldRegionOpsLocalResult::RecoveryBlocked;
  }

  refreshCostCounters();
  return WorldRegionOpsLocalResult::Ok;
}

WorldRegionOpsLocalCostSnapshot WorldRegionOpsLocalShadow::cost() const {
  return m_cost;
}

WorldRegionAuthoritativeOps& WorldRegionOpsLocalShadow::ops() {
  return m_ops;
}

WorldRegionAuthoritativeOps const& WorldRegionOpsLocalShadow::ops() const {
  return m_ops;
}

WorldRegionRuntimeCoordinator& WorldRegionOpsLocalShadow::runtime() {
  return m_runtime;
}

WorldRegionRuntimeCoordinator const& WorldRegionOpsLocalShadow::runtime() const {
  return m_runtime;
}

}
