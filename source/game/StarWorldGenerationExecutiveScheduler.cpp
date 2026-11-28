#include "StarWorldGenerationExecutiveScheduler.hpp"

#include <algorithm>

namespace Star {

WorldGenerationExecutiveScheduler::WorldGenerationExecutiveScheduler(
    WorldGenerationExecutiveShadowGraph& shadow, WorldGenerationExecutiveMailbox& mailbox)
  : m_shadow(&shadow), m_mailbox(&mailbox) {}

bool WorldGenerationExecutiveScheduler::affinityMatches(WorldGenerationExecutiveShadowGraph const& shadow,
    WorldGenerationDependencyNode const& node, WorldGenerationExecutiveAffinity const& affinity) {
  if (!affinity.templateKey)
    return true;
  auto record = shadow.record(node);
  if (!record)
    return false;
  // Unstamped nodes (rev 0) stay eligible; affinity filters only when revisions
  // are known on the shadow record.
  if (!record->templateRevision && !record->contentRevision)
    return true;
  // templateKey matches content or template revision when set on the node.
  return record->templateRevision == affinity.templateKey
      || record->contentRevision == affinity.templateKey;
}

bool WorldGenerationExecutiveScheduler::hasUrgentVisibleWaiting(
    List<WorldGenerationExecutiveDemand> const& demands, Set<Vec2U> const& batchSectors) {
  for (auto const& demand : demands) {
    if (demand.interest < WorldGenerationInterestClass::Visible)
      continue;
    if (!batchSectors.contains(demand.focusSector))
      return true;
  }
  return false;
}

Maybe<WorldGenerationExecutiveScheduleStep> WorldGenerationExecutiveScheduler::startNext(
    WorldGenerationDependencyGraph::CurrentLevel const& currentLevel,
    List<WorldGenerationExecutiveDemand> const& demands,
    uint64_t resultToken,
    WorldGenerationExecutiveAffinity const& affinity) {
  if (!m_shadow || !m_mailbox)
    return {};
  auto frontier = m_shadow->preparationFrontier(currentLevel);
  eraseWhere(frontier, [&](WorldGenerationDependencyNode const& node) {
    auto record = m_shadow->record(node);
    return !record || record->executing || !record->publishAuthorized
        || record->preparationPhase == WorldGenerationExecutiveNodePhase::Published
        || record->preparationPhase == WorldGenerationExecutiveNodePhase::Discarded
        || !affinityMatches(*m_shadow, node, affinity);
  });
  auto selected = WorldGenerationExecutivePriority::selectFair(frontier, demands);
  if (!selected)
    return {};
  if (!m_shadow->markExecuting(selected->node, true))
    return {};
  size_t cost = 1;
  if (auto record = m_shadow->record(selected->node))
    cost = record->estimatedCost ? record->estimatedCost : 1;
  return WorldGenerationExecutiveScheduleStep{selected->node, selected->consumer, resultToken, cost};
}

List<WorldGenerationExecutiveScheduleStep> WorldGenerationExecutiveScheduler::startBatch(
    WorldGenerationDependencyGraph::CurrentLevel const& currentLevel,
    List<WorldGenerationExecutiveDemand> const& demands,
    uint64_t firstResultToken,
    size_t maxBatchSectors,
    WorldGenerationExecutiveAffinity const& affinity) {
  List<WorldGenerationExecutiveScheduleStep> steps;
  if (!maxBatchSectors)
    return steps;
  Set<Vec2U> sectors;
  uint64_t token = firstResultToken;
  while (steps.size() < maxBatchSectors) {
    if (steps.size() > 0 && hasUrgentVisibleWaiting(demands, sectors))
      break;
    auto step = startNext(currentLevel, demands, token, affinity);
    if (!step)
      break;
    if (sectors.contains(step->node.sector) && steps.size() > 0) {
      // Prefer distinct sectors in a batch; release and stop expanding.
      m_shadow->markExecuting(step->node, false);
      auto rec = m_shadow->record(step->node);
      if (rec)
        m_shadow->confirmProducerStopped(step->node, rec->taskIncarnation);
      break;
    }
    sectors.add(step->node.sector);
    steps.append(*step);
    ++token;
  }
  return steps;
}

bool WorldGenerationExecutiveScheduler::complete(WorldGenerationExecutiveScheduleStep const& step, bool success,
    uint64_t workerFinishedTick, uint64_t observedTick) {
  if (!m_mailbox)
    return false;
  WorldGenerationExecutiveMailboxMessage message;
  message.node = step.node;
  message.consumer = step.consumer;
  message.resultToken = step.resultToken;
  message.workerFinishedTick = workerFinishedTick;
  message.firstObservedTick = observedTick;
  message.success = success;
  return m_mailbox->post(std::move(message));
}

size_t WorldGenerationExecutiveScheduler::drainMailbox() {
  return drainMailboxAt(WorldGenerationExecutiveDrainPoint::BeforeSelect);
}

size_t WorldGenerationExecutiveScheduler::drainMailboxAt(WorldGenerationExecutiveDrainPoint point) {
  if (!m_shadow || !m_mailbox)
    return 0;
  m_lastDrainPoint = point;
  // Reorder pending messages by rising resultToken so out-of-order posts still
  // apply fairly without inventing live WorldThread sequencing.
  List<WorldGenerationExecutiveMailboxMessage> pending;
  while (auto message = m_mailbox->consume())
    pending.append(*message);
  std::sort(pending.begin(), pending.end(),
      [](WorldGenerationExecutiveMailboxMessage const& a, WorldGenerationExecutiveMailboxMessage const& b) {
        if (a.resultToken != b.resultToken)
          return a.resultToken < b.resultToken;
        return a.workerFinishedTick < b.workerFinishedTick;
      });
  size_t applied = 0;
  for (auto& message : pending) {
    if (m_mailbox->applyToShadow(*m_shadow, message))
      ++applied;
  }
  return applied;
}

WorldGenerationExecutivePassResult WorldGenerationExecutiveScheduler::runPass(
    WorldGenerationDependencyGraph::CurrentLevel const& currentLevel,
    List<WorldGenerationExecutiveDemand> const& demands,
    WorldGenerationExecutivePassBudget const& budget,
    uint64_t nowTick,
    uint64_t firstResultToken) {
  WorldGenerationExecutivePassResult result;
  result.beganTick = nowTick;
  result.endedTick = nowTick;
  if (!m_shadow || !m_mailbox) {
    result.reason = WorldGenerationExecutivePassExitReason::Error;
    return result;
  }

  if (budget.deadlineTick != 0 && nowTick >= budget.deadlineTick) {
    result.reason = WorldGenerationExecutivePassExitReason::DeadlineReached;
    return result;
  }

  // WT-01 BeforeSelect drain (publish/apply phase accounting).
  size_t drainLimit = budget.maxDrainMessages;
  List<WorldGenerationExecutiveMailboxMessage> pending;
  while (auto message = m_mailbox->consume())
    pending.append(*message);
  std::sort(pending.begin(), pending.end(),
      [](WorldGenerationExecutiveMailboxMessage const& a, WorldGenerationExecutiveMailboxMessage const& b) {
        if (a.resultToken != b.resultToken)
          return a.resultToken < b.resultToken;
        return a.workerFinishedTick < b.workerFinishedTick;
      });
  m_lastDrainPoint = WorldGenerationExecutiveDrainPoint::BeforeSelect;
  result.lastDrainPoint = m_lastDrainPoint;
  size_t pendingIndex = 0;
  for (; pendingIndex < pending.size(); ++pendingIndex) {
    if (drainLimit == 0)
      break;
    auto const& message = pending[pendingIndex];
    uint64_t publishCost = 1;
    if (budget.phases.publishTicks != 0
        && result.publishTicksSpent + publishCost > budget.phases.publishTicks) {
      for (size_t i = pendingIndex; i < pending.size(); ++i)
        m_mailbox->post(pending[i]);
      result.reason = WorldGenerationExecutivePassExitReason::PhaseBudgetExhausted;
      result.endedTick = nowTick;
      return result;
    }
    ++result.drained;
    --drainLimit;
    if (m_mailbox->applyToShadow(*m_shadow, message))
      ++result.applied;
    result.publishTicksSpent += publishCost;
  }
  if (pendingIndex < pending.size()) {
    for (size_t i = pendingIndex; i < pending.size(); ++i)
      m_mailbox->post(pending[i]);
    result.reason = WorldGenerationExecutivePassExitReason::DrainBudgetExhausted;
    result.endedTick = nowTick;
    return result;
  }

  size_t batchCap = budget.maxBatchSectors ? budget.maxBatchSectors : 1;
  uint64_t nextToken = firstResultToken;
  while (result.starts < budget.maxStarts) {
    if (budget.deadlineTick != 0 && nowTick >= budget.deadlineTick) {
      result.reason = WorldGenerationExecutivePassExitReason::DeadlineReached;
      result.endedTick = nowTick;
      return result;
    }
    size_t remainingStarts = budget.maxStarts - result.starts;
    size_t want = min(batchCap, remainingStarts);
    auto batch = startBatch(currentLevel, demands, nextToken, want, budget.affinity);
    if (batch.empty()) {
      if (result.starts == 0 && result.drained == 0)
        result.reason = WorldGenerationExecutivePassExitReason::EmptyMailboxAndFrontier;
      else
        result.reason = WorldGenerationExecutivePassExitReason::NoEligibleNode;
      result.endedTick = nowTick;
      return result;
    }

    for (auto const& step : batch) {
      uint64_t cost = step.estimatedCost ? step.estimatedCost : 1;
      if (budget.phases.prepTicks != 0
          && result.prepTicksSpent + cost > budget.phases.prepTicks) {
        // Indivisible start already marked executing — record typed overrun.
        result.overrunTicks = result.prepTicksSpent + cost - budget.phases.prepTicks;
        result.prepTicksSpent += cost;
        ++result.starts;
        ++result.batchSectors;
        nextToken = step.resultToken + 1;
        result.reason = WorldGenerationExecutivePassExitReason::IndivisibleOverrun;
        result.endedTick = nowTick;
        return result;
      }
      result.prepTicksSpent += cost;
      ++result.starts;
      ++result.batchSectors;
      nextToken = step.resultToken + 1;
    }
  }

  result.reason = WorldGenerationExecutivePassExitReason::StepBudgetExhausted;
  result.endedTick = nowTick;
  return result;
}

}
