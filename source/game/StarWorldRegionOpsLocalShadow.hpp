#pragma once

#include "StarWorldRegionAuthoritativeOps.hpp"
#include "StarWorldRegionRuntime.hpp"

namespace Star {

// R2 beyond-first-shadow (50%): REG-03/04/05 ops routed through R1
// WorldRegionRuntimeCoordinator local-shadow owners under a common logical
// step barrier. No live multiplayer, sockets, WorldServerThread, or WorldStorage.

enum class WorldRegionOpsLocalResult : uint8_t {
  Ok = 0,
  GateDenied,
  LocalShadowAbsent,
  ReserveConflict,
  StaleStep,
  CheckpointLagging,
  RecoveryBlocked,
  Invalid
};

struct WorldRegionOpsLocalCostSnapshot {
  size_t runningLocalShadows = 0;
  size_t reservedSectors = 0;
  size_t openIntents = 0;
  size_t committedCrossOps = 0;
  size_t committedHandoffs = 0;
  size_t barrierWaits = 0;
  size_t recoveryFailures = 0;
  uint64_t committedCheckpoint = 0;
};

class WorldRegionOpsLocalShadow {
public:
  WorldRegionOpsLocalShadow(uint64_t worldEpoch, WorldRegionPartition partition,
      WorldRegionRuntimeCoordinator& runtime);

  WorldRegionOpsLocalShadow(WorldRegionOpsLocalShadow const&) = delete;
  WorldRegionOpsLocalShadow& operator=(WorldRegionOpsLocalShadow const&) = delete;

  // Propose+reserve+commit a cross-op once source/targets have Running local-shadow
  // workers and the shared checkpoint barrier can advance to logicalStep.
  WorldRegionOpsLocalResult runCrossOp(uint64_t logicalStep, Vec2U const& sourceRegion,
      List<Vec2U> targetRegions, List<Vec2U> footprintSectors, WorldRegionCrossIntentKind kind,
      Maybe<WorldRegionCrossIntentId>& outId);

  // Prepare+commit an entity handoff between two Running local-shadow owners.
  // Updates the shadow owner index only; no live network/index publication.
  WorldRegionOpsLocalResult runEntityHandoff(uint64_t logicalStep, WorldRegionEntityId const& entity,
      Vec2U const& destinationRegion, Maybe<WorldRegionEntityHandoffId>& outId);

  // Fail an authoritative local-shadow region, invalidate unconfirmed intents for
  // the step, and require a consistent checkpoint (or documented legacy reload).
  WorldRegionOpsLocalResult runRecoveryFail(uint64_t logicalStep, Vec2U const& region,
      List<Vec2U> checkpointRegions, Maybe<WorldRegionFailureRecord>& outFailure);

  WorldRegionOpsLocalCostSnapshot cost() const;
  WorldRegionAuthoritativeOps& ops();
  WorldRegionAuthoritativeOps const& ops() const;
  WorldRegionRuntimeCoordinator& runtime();
  WorldRegionRuntimeCoordinator const& runtime() const;

private:
  bool ensureLocalShadow(Vec2U const& region);
  bool regionsHaveLocalShadow(Vec2U const& source, List<Vec2U> const& targets) const;
  bool confirmAndAdvance(uint64_t logicalStep, List<Vec2U> const& regions);
  void refreshCostCounters();

  WorldRegionRuntimeCoordinator& m_runtime;
  WorldRegionAuthoritativeOps m_ops;
  WorldRegionOpsLocalCostSnapshot m_cost;
};

}
