#pragma once

#include <cstddef>
#include <cstdint>

#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarWorldGenerationDependency.hpp"
#include "StarWorldGenerationExecutiveMailbox.hpp"
#include "StarWorldGenerationExecutivePriority.hpp"
#include "StarWorldGenerationExecutiveShadow.hpp"

namespace Star {

// Shadow CPU-03 / WT-01 / WT-02: fair frontier pick, work-class affinity,
// multi-sector batches, drain points, phase budgets and typed overrun.
// Never writes the live world.

struct WorldGenerationExecutiveScheduleStep {
  WorldGenerationDependencyNode node;
  WorldGenerationExecutiveConsumerId consumer;
  uint64_t resultToken = 0;
  size_t estimatedCost = 0;
};

enum class WorldGenerationExecutiveWorkClass : uint8_t {
  CpuIntensive = 0,
  IoBlocking,
  GpuSubmit
};

struct WorldGenerationExecutiveAffinity {
  uint64_t templateKey = 0; // 0 = no preference
  WorldGenerationExecutiveWorkClass workClass = WorldGenerationExecutiveWorkClass::CpuIntensive;
};

enum class WorldGenerationExecutiveDrainPoint : uint8_t {
  BeforeSelect = 0,
  AfterCommit,
  BeforePackets
};

enum class WorldGenerationExecutivePassExitReason : uint8_t {
  EmptyMailboxAndFrontier = 0,
  NoEligibleNode,
  StepBudgetExhausted,
  DrainBudgetExhausted,
  DeadlineReached,
  PhaseBudgetExhausted,
  IndivisibleOverrun,
  Error
};

struct WorldGenerationExecutivePhaseBudget {
  // Soft caps in abstract ticks (0 = unlimited for that phase).
  uint64_t prepTicks = 0;
  uint64_t publishTicks = 0;
  uint64_t packetTicks = 0;
};

struct WorldGenerationExecutivePassBudget {
  size_t maxStarts = 1;
  size_t maxDrainMessages = 64;
  // 0 disables the deadline check.
  uint64_t deadlineTick = 0;
  // Multi-sector batch window for CPU-03 (1 = single startNext behavior).
  size_t maxBatchSectors = 1;
  WorldGenerationExecutivePhaseBudget phases;
  WorldGenerationExecutiveAffinity affinity;
};

struct WorldGenerationExecutivePassResult {
  WorldGenerationExecutivePassExitReason reason = WorldGenerationExecutivePassExitReason::EmptyMailboxAndFrontier;
  size_t starts = 0;
  size_t drained = 0;
  size_t applied = 0;
  size_t batchSectors = 0;
  uint64_t beganTick = 0;
  uint64_t endedTick = 0;
  uint64_t prepTicksSpent = 0;
  uint64_t publishTicksSpent = 0;
  Maybe<uint64_t> overrunTicks;
  WorldGenerationExecutiveDrainPoint lastDrainPoint = WorldGenerationExecutiveDrainPoint::BeforeSelect;
};

class WorldGenerationExecutiveScheduler {
public:
  WorldGenerationExecutiveScheduler(WorldGenerationExecutiveShadowGraph& shadow,
      WorldGenerationExecutiveMailbox& mailbox);

  Maybe<WorldGenerationExecutiveScheduleStep> startNext(
      WorldGenerationDependencyGraph::CurrentLevel const& currentLevel,
      List<WorldGenerationExecutiveDemand> const& demands,
      uint64_t resultToken,
      WorldGenerationExecutiveAffinity const& affinity = {});

  // CPU-03: start up to maxBatchSectors distinct sectors; shrinks when a
  // Visible demand is waiting and the batch would delay it.
  List<WorldGenerationExecutiveScheduleStep> startBatch(
      WorldGenerationDependencyGraph::CurrentLevel const& currentLevel,
      List<WorldGenerationExecutiveDemand> const& demands,
      uint64_t firstResultToken,
      size_t maxBatchSectors,
      WorldGenerationExecutiveAffinity const& affinity = {});

  bool complete(WorldGenerationExecutiveScheduleStep const& step, bool success,
      uint64_t workerFinishedTick, uint64_t observedTick = 0);

  size_t drainMailbox();
  // WT-01: explicit drain points; out-of-order messages apply by rising token.
  size_t drainMailboxAt(WorldGenerationExecutiveDrainPoint point);

  // WT-02: drain then start within budgets; record comparable exit cause.
  WorldGenerationExecutivePassResult runPass(
      WorldGenerationDependencyGraph::CurrentLevel const& currentLevel,
      List<WorldGenerationExecutiveDemand> const& demands,
      WorldGenerationExecutivePassBudget const& budget,
      uint64_t nowTick,
      uint64_t firstResultToken);

private:
  WorldGenerationExecutiveShadowGraph* m_shadow = nullptr;
  WorldGenerationExecutiveMailbox* m_mailbox = nullptr;
  WorldGenerationExecutiveDrainPoint m_lastDrainPoint = WorldGenerationExecutiveDrainPoint::BeforeSelect;

  static bool affinityMatches(WorldGenerationExecutiveShadowGraph const& shadow,
      WorldGenerationDependencyNode const& node, WorldGenerationExecutiveAffinity const& affinity);
  static bool hasUrgentVisibleWaiting(List<WorldGenerationExecutiveDemand> const& demands,
      Set<Vec2U> const& batchSectors);
};

}
