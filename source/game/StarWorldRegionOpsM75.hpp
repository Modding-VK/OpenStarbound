#pragma once

#include "StarByteArray.hpp"
#include "StarWorldRegionFakeJournal.hpp"
#include "StarWorldRegionOpsLocalShadow.hpp"

namespace Star {

// R2 m75 (barra ACEITA): REG-03/04/05 gaps beyond OpsLocalShadow 50%.
// In-process mailbox + shadow entity index + recovery FakeJournal.
// No live network, sockets, WorldServerThread, or WorldStorage. Sem claim 75%.

enum class WorldRegionOpsM75Result : uint8_t {
  Ok = 0,
  GateDenied,
  LocalShadowAbsent,
  ReserveConflict,
  StaleStep,
  CheckpointLagging,
  RecoveryBlocked,
  DuplicateTurn,
  WaitingOnEarlierSequence,
  MissingAck,
  PayloadNotReady,
  CrossIntentRequired,
  LegacyMode,
  Invalid
};

enum class WorldRegionShadowEntityType : uint8_t {
  PlayerLike = 0,
  MonsterLike,
  VehicleLike,
  StagehandProjection
};

struct WorldRegionOpsM75CostSnapshot {
  WorldRegionOpsLocalCostSnapshot base;
  size_t reservedPeak = 0;
  size_t mailboxEnqueues = 0;
  size_t mailboxAcks = 0;
  size_t orderedReserves = 0;
  size_t drainRejects = 0;
  size_t journalAppends = 0;
  size_t journalCommits = 0;
  size_t typedHandoffs = 0;
  size_t scaleRegions = 0;
};

struct WorldRegionCrossMailboxMessage {
  WorldRegionCrossIntentId intentId;
  uint64_t logicalStep = 0;
  Vec2U sourceRegion;
  List<Vec2U> targetRegions;
  List<Vec2U> footprintSectors;
  WorldRegionCrossIntentKind kind = WorldRegionCrossIntentKind::Generic;
  Maybe<ByteArray> contentToken;
  Set<Vec2U> ackedTargets;
  bool ready = false;
};

// REG-03: in-process cross-region mailbox. Destination ACK is recorded only when
// that region's LocalShadow is Running. Coordinator never mutates footprint.
class WorldRegionShadowCrossMailbox {
public:
  explicit WorldRegionShadowCrossMailbox(WorldRegionAuthoritativeOps& ops);

  WorldRegionOpsM75Result enqueue(uint64_t logicalStep, Vec2U const& sourceRegion, List<Vec2U> targetRegions,
      List<Vec2U> footprintSectors, WorldRegionCrossIntentKind kind, Maybe<ByteArray> contentToken,
      uint64_t committedBarrier, Maybe<WorldRegionCrossIntentId>& outId);

  WorldRegionOpsM75Result ack(WorldRegionCrossIntentId const& id, Vec2U const& targetRegion,
      WorldRegionRuntimeCoordinator const& runtime);

  // Reserve only if no earlier-sequence Proposed intent overlaps the footprint.
  WorldRegionOpsM75Result reserveOrdered(WorldRegionCrossIntentId const& id);

  Maybe<WorldRegionCrossMailboxMessage> message(WorldRegionCrossIntentId const& id) const;
  bool hasTurn(Vec2U const& sourceRegion, uint64_t logicalStep) const;
  size_t enqueueCount() const;
  size_t ackCount() const;
  size_t orderedReserveCount() const;

private:
  bool footprintsOverlap(List<Vec2U> const& a, List<Vec2U> const& b) const;

  WorldRegionAuthoritativeOps& m_ops;
  Map<WorldRegionCrossIntentId, WorldRegionCrossMailboxMessage> m_messages;
  Map<Vec2U, uint64_t> m_lastProposeStep;
  size_t m_enqueues = 0;
  size_t m_acks = 0;
  size_t m_orderedReserves = 0;
};

class WorldRegionShadowEntityIndex {
public:
  WorldRegionShadowEntityIndex(WorldRegionAuthoritativeOps& ops, WorldRegionRuntimeCoordinator& runtime);

  bool seed(WorldRegionEntityOwner owner, WorldRegionShadowEntityType type);
  Maybe<WorldRegionShadowEntityType> typeOf(WorldRegionEntityId const& entity) const;
  bool stagehandAiExecuted(WorldRegionEntityId const& entity) const;

  WorldRegionOpsM75Result prepareValidated(uint64_t logicalStep, WorldRegionEntityId const& entity,
      Vec2U const& destinationRegion, bool requireCrossIntent, Maybe<WorldRegionCrossIntentId> crossIntent,
      Maybe<WorldRegionEntityHandoffId>& outId);

  WorldRegionOpsM75Result commitValidated(WorldRegionEntityHandoffId const& id);

private:
  WorldRegionAuthoritativeOps& m_ops;
  WorldRegionRuntimeCoordinator& m_runtime;
  Map<WorldRegionEntityId, WorldRegionShadowEntityType> m_types;
  Map<WorldRegionEntityId, bool> m_stagehandAi;
  size_t m_commits = 0;

public:
  size_t commitCount() const;
};

class WorldRegionOpsM75 {
public:
  WorldRegionOpsM75(uint64_t worldEpoch, WorldRegionPartition partition, WorldRegionRuntimeCoordinator& runtime);

  WorldRegionOpsM75(WorldRegionOpsM75 const&) = delete;
  WorldRegionOpsM75& operator=(WorldRegionOpsM75 const&) = delete;

  // Full REG-03 mailbox path: enqueue → ACK targets → reserveOrdered → barrier → commit.
  WorldRegionOpsM75Result runMailboxCrossOp(uint64_t logicalStep, Vec2U const& sourceRegion,
      List<Vec2U> targetRegions, List<Vec2U> footprintSectors, WorldRegionCrossIntentKind kind,
      Maybe<ByteArray> contentToken, Maybe<WorldRegionCrossIntentId>& outId);

  WorldRegionOpsM75Result runTypedHandoff(uint64_t logicalStep, WorldRegionEntityId const& entity,
      Vec2U const& destinationRegion, bool requireCrossIntent, Maybe<WorldRegionCrossIntentId> crossIntent,
      Maybe<WorldRegionEntityHandoffId>& outId);

  WorldRegionOpsM75Result runRecoveryWithJournal(uint64_t logicalStep, Vec2U const& region,
      List<Vec2U> checkpointRegions, Maybe<WorldRegionFailureRecord>& outFailure);

  // T6: after drain/demote, reject Reserved intents and Prepared handoffs touching region.
  size_t rejectOpsForDrainedRegion(Vec2U const& region);

  // R05-G helper: admit+promote+start N sector pairs along X.
  size_t startScaleHarness(size_t regionCount);

  WorldRegionOpsM75CostSnapshot cost() const;
  WorldRegionOpsLocalShadow& localOps();
  WorldRegionShadowCrossMailbox& mailbox();
  WorldRegionShadowEntityIndex& entities();
  WorldRegionFakeJournal& recoveryJournal();
  WorldRegionRuntimeCoordinator& runtime();

  // T2 surface: no network hooks on this type (documented + testable by absence).
  static bool exposesLiveNetworkApi();

private:
  bool ensureShadows(Vec2U const& source, List<Vec2U> const& targets);
  bool confirmAndAdvance(uint64_t logicalStep, List<Vec2U> const& regions);
  void refreshCost();

  WorldRegionRuntimeCoordinator& m_runtime;
  WorldRegionOpsLocalShadow m_localOps;
  WorldRegionShadowCrossMailbox m_mailbox;
  WorldRegionShadowEntityIndex m_entities;
  WorldRegionFakeJournal m_recoveryJournal;
  WorldRegionOpsM75CostSnapshot m_cost;
};

}
