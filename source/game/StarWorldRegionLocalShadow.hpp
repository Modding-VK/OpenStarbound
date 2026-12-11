#pragma once

#include "StarByteArray.hpp"
#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarMaybe.hpp"
#include "StarThread.hpp"
#include "StarWorldRegionAuthority.hpp"
#include "StarWorldRegionBorder.hpp"
#include "StarWorldRegionCheckpoint.hpp"
#include "StarWorldRegionLocalState.hpp"

#include <atomic>
#include <functional>
#include <memory>

namespace Star {

// REG-01/02 owner OS thread beyond the CPU-burn stub: exclusive local-shadow
// mailbox. Applies kind inventory, opaque payloads, border snapshots,
// checkpoint notes, and (F3/OT-457) opt-in RunSectorStep callbacks on the
// owner thread only. Cap KEEP: packaged callers never enqueue RunSectorStep.
// No WorldServerThread / WorldStorage / Lua / live tiles inside the ledger.
enum class WorldRegionLocalShadowPhase : uint8_t {
  Absent = 0,
  Running = 1,
  Joining = 2,
  Stopped = 3,
  Failed = 4
};

enum class WorldRegionLocalShadowStartResult {
  Started,
  AlreadyRunning,
  NotAuthoritative,
  OwnerMismatch,
  CreationFailed,
  RegionAbsent
};

enum class WorldRegionLocalShadowStopResult {
  Joining,
  Stopped,
  Unchanged,
  RegionAbsent,
  NotRunning,
  Failed
};

enum class WorldRegionLocalShadowPayloadResult {
  Ready,
  Raised,
  Unchanged,
  KindNotDeclared,
  EmptyToken,
  OwnerMismatch,
  OwnerThreadAbsent,
  RegionDraining
};

// F3 product G4 — enqueue a sector/wiring step to run on the owner OS thread.
enum class WorldRegionSectorStepResult {
  Applied,
  EmptyStep,
  OwnerMismatch,
  OwnerThreadAbsent,
  RegionDraining,
  StepFailed
};

struct WorldRegionLocalShadowPayload {
  WorldRegionLocalKind kind = WorldRegionLocalKind::Tiles;
  ByteArray contentToken;
  uint64_t payloadRevision = 0;
  bool ready = false;
};

struct WorldRegionLocalShadowSnapshot {
  WorldRegionOwnerIdentity owner;
  WorldRegionLocalShadowPhase phase = WorldRegionLocalShadowPhase::Absent;
  uint64_t stubThreadId = 0;
  uint8_t kinds = 0;
  uint64_t stateRevision = 0;
  uint64_t appliedCommands = 0;
  uint64_t logicalAge = 0;
  Maybe<WorldRegionBorderSnapshot> border;
  Maybe<uint64_t> lastCheckpointStep;
  HashMap<uint8_t, WorldRegionLocalShadowPayload> payloads;
};

struct WorldRegionLocalShadowMetrics {
  uint64_t starts = 0;
  uint64_t joins = 0;
  uint64_t creationFailures = 0;
  uint64_t appliedCommands = 0;
  uint64_t forceStops = 0;
};

// OT-479 / sector-perf-parity: wall-clock sample for one LocalShadow owner OS thread.
struct WorldRegionOwnerThreadSample {
  Vec2U region;
  WorldRegionLocalShadowPhase phase = WorldRegionLocalShadowPhase::Absent;
  uint64_t stubThreadId = 0;
  uint64_t appliedCommands = 0;
  uint64_t busyMicroseconds = 0;
  uint64_t waitMicroseconds = 0;
  uint64_t tickCount = 0;
};

char const* worldRegionLocalShadowPhaseName(WorldRegionLocalShadowPhase phase);

class WorldRegionOwnerLocalShadowLedger {
public:
  WorldRegionOwnerLocalShadowLedger(WorldRegionAuthoritativeOwnerLedger const& authority,
      WorldRegionOwnerRegistry const& owners, bool creationAllowed = true);
  ~WorldRegionOwnerLocalShadowLedger();

  WorldRegionOwnerLocalShadowLedger(WorldRegionOwnerLocalShadowLedger const&) = delete;
  WorldRegionOwnerLocalShadowLedger& operator=(WorldRegionOwnerLocalShadowLedger const&) = delete;

  WorldRegionLocalShadowStartResult start(WorldRegionOwnerIdentity const& owner);
  WorldRegionLocalShadowStopResult beginJoin(Vec2U const& region);
  WorldRegionLocalShadowStopResult completeJoin(Vec2U const& region);
  // Fault inject: stop worker without requiring Joining prelude; phase → Failed.
  WorldRegionLocalShadowStopResult forceStop(Vec2U const& region);
  void clear();
  void discard(Vec2U const& region);
  void setCreationAllowed(bool allowed);
  bool creationAllowed() const;

  WorldRegionLocalDeclareResult submitDeclareKinds(WorldRegionOwnerIdentity const& owner, uint8_t kinds);
  WorldRegionLocalShadowPayloadResult submitPutPayload(WorldRegionOwnerIdentity const& owner,
      WorldRegionLocalKind kind, ByteArray contentToken);
  WorldRegionBorderCaptureResult submitPublishBorder(WorldRegionOwnerIdentity const& owner, uint64_t captureStep,
      uint64_t logicalAge, List<WorldRegionBorderCell> cells);
  WorldRegionCheckpointNoteResult submitConfirmCheckpoint(WorldRegionOwnerIdentity const& owner, uint64_t step);
  // Runs stepFn on the owner OS thread (1 thread / região). Empty fn → EmptyStep.
  // Blocks until the owner applies the command (legacy handoff / Cap KEEP default).
  WorldRegionSectorStepResult submitRunSectorStep(WorldRegionOwnerIdentity const& owner, std::function<void()> stepFn);

  // F2 tick-substituta: enqueue RunSectorStep without waiting. Caller joins via
  // waitSectorStepFence (single barrier). Cap KEEP callers keep submitRunSectorStep.
  struct SectorStepFence {
    std::shared_ptr<std::atomic<bool>> done;
    // Keeps the queued Command alive until wait observes stepResult.
    std::shared_ptr<void> hold;
  };
  Maybe<SectorStepFence> submitRunSectorStepAsync(WorldRegionOwnerIdentity const& owner, std::function<void()> stepFn);
  // Returns the step result (Applied / StepFailed / …). OT-486b: CV wake (¬sleep poll).
  WorldRegionSectorStepResult waitSectorStepFence(SectorStepFence const& fence);

  WorldRegionLocalShadowPhase phase(Vec2U const& region) const;
  Maybe<WorldRegionLocalShadowSnapshot> snapshot(Vec2U const& region) const;
  Maybe<WorldRegionLocalShadowPayload> payload(Vec2U const& region, WorldRegionLocalKind kind) const;
  size_t runningCount() const;
  WorldRegionLocalShadowMetrics metrics() const;
  // Sum of appliedCommands across currently held workers (cost ledger m100).
  uint64_t liveAppliedCommands() const;
  // Cumulative busy/wait/tick samples for /debug threads + LogMap (opt-in publisher).
  List<WorldRegionOwnerThreadSample> ownerThreadSamples() const;

private:
  enum class CommandKind : uint8_t {
    DeclareKinds = 1,
    PublishBorder = 2,
    ConfirmCheckpoint = 3,
    PutPayload = 4,
    RunSectorStep = 5
  };

  struct Command {
    CommandKind kind = CommandKind::DeclareKinds;
    WorldRegionOwnerIdentity owner;
    uint8_t kinds = 0;
    WorldRegionLocalKind payloadKind = WorldRegionLocalKind::Tiles;
    ByteArray contentToken;
    uint64_t captureStep = 0;
    uint64_t logicalAge = 0;
    List<WorldRegionBorderCell> cells;
    uint64_t checkpointStep = 0;
    std::function<void()> stepFn;
    WorldRegionLocalDeclareResult declareResult = WorldRegionLocalDeclareResult::RegionAbsent;
    WorldRegionBorderCaptureResult borderResult = WorldRegionBorderCaptureResult::RegionAbsent;
    WorldRegionCheckpointNoteResult checkpointResult = WorldRegionCheckpointNoteResult::RegionAbsent;
    WorldRegionLocalShadowPayloadResult payloadResult = WorldRegionLocalShadowPayloadResult::OwnerThreadAbsent;
    WorldRegionSectorStepResult stepResult = WorldRegionSectorStepResult::OwnerThreadAbsent;
    std::shared_ptr<std::atomic<bool>> done = std::make_shared<std::atomic<bool>>(false);
    // OT-486b Cap KEEP: CV wake replaces sleep(1) poll in waitCommandDone.
    Mutex doneMutex;
    ConditionVariable doneCv;
  };

  struct Worker {
    WorldRegionLocalShadowSnapshot record;
    mutable Mutex mutex;
    ConditionVariable wake;
    Deque<shared_ptr<Command>> queue;
    std::shared_ptr<std::atomic<bool>> stop = std::make_shared<std::atomic<bool>>(false);
    // Cumulative owner-loop timing (Tracy zones are separate; these feed HUD/LogMap).
    std::atomic<uint64_t> busyMicroseconds{0};
    std::atomic<uint64_t> waitMicroseconds{0};
    std::atomic<uint64_t> tickCount{0};
    ThreadFunction<void> thread;
  };

  static void applyCommand(Worker& worker, Command& command);
  static void markCommandDone(Command& command);
  void joinWorker(Worker& worker, WorldRegionLocalShadowPhase terminalPhase);
  bool enqueueCommand(Worker& worker, shared_ptr<Command> command);
  bool waitCommandDone(shared_ptr<Command> const& command);
  bool enqueueAndWait(Worker& worker, shared_ptr<Command> command);

  WorldRegionAuthoritativeOwnerLedger const& m_authority;
  WorldRegionOwnerRegistry const& m_owners;
  bool m_creationAllowed;
  // Opaque stub id space — must never equal worldEpoch/regionGeneration counters.
  static constexpr uint64_t StubIdBase = 0xA11C000000000001ull;
  uint64_t m_nextStubThreadId = 0;
  HashMap<Vec2U, shared_ptr<Worker>> m_workers;
  WorldRegionLocalShadowMetrics m_metrics;
};

}
