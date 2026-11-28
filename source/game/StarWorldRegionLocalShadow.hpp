#pragma once

#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarMaybe.hpp"
#include "StarThread.hpp"
#include "StarWorldRegionAuthority.hpp"
#include "StarWorldRegionBorder.hpp"
#include "StarWorldRegionCheckpoint.hpp"
#include "StarWorldRegionLocalState.hpp"

#include <atomic>
#include <memory>

namespace Star {

// REG-01/02 owner OS thread beyond the CPU-burn stub: exclusive local-shadow
// mailbox. Applies kind inventory, border snapshots and checkpoint notes on the
// owner thread only. No WorldServerThread, WorldStorage, Lua, or live tiles.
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
  NotRunning
};

struct WorldRegionLocalShadowSnapshot {
  WorldRegionOwnerIdentity owner;
  WorldRegionLocalShadowPhase phase = WorldRegionLocalShadowPhase::Absent;
  uint64_t stubThreadId = 0;
  uint8_t kinds = 0;
  uint64_t stateRevision = 0;
  uint64_t appliedCommands = 0;
  Maybe<WorldRegionBorderSnapshot> border;
  Maybe<uint64_t> lastCheckpointStep;
};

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
  void clear();
  void setCreationAllowed(bool allowed);
  bool creationAllowed() const;

  WorldRegionLocalDeclareResult submitDeclareKinds(WorldRegionOwnerIdentity const& owner, uint8_t kinds);
  WorldRegionBorderCaptureResult submitPublishBorder(WorldRegionOwnerIdentity const& owner, uint64_t captureStep,
      uint64_t logicalAge, List<WorldRegionBorderCell> cells);
  WorldRegionCheckpointNoteResult submitConfirmCheckpoint(WorldRegionOwnerIdentity const& owner, uint64_t step);

  WorldRegionLocalShadowPhase phase(Vec2U const& region) const;
  Maybe<WorldRegionLocalShadowSnapshot> snapshot(Vec2U const& region) const;
  size_t runningCount() const;

private:
  enum class CommandKind : uint8_t {
    DeclareKinds = 1,
    PublishBorder = 2,
    ConfirmCheckpoint = 3
  };

  struct Command {
    CommandKind kind = CommandKind::DeclareKinds;
    WorldRegionOwnerIdentity owner;
    uint8_t kinds = 0;
    uint64_t captureStep = 0;
    uint64_t logicalAge = 0;
    List<WorldRegionBorderCell> cells;
    uint64_t checkpointStep = 0;
    WorldRegionLocalDeclareResult declareResult = WorldRegionLocalDeclareResult::RegionAbsent;
    WorldRegionBorderCaptureResult borderResult = WorldRegionBorderCaptureResult::RegionAbsent;
    WorldRegionCheckpointNoteResult checkpointResult = WorldRegionCheckpointNoteResult::RegionAbsent;
    std::shared_ptr<std::atomic<bool>> done = std::make_shared<std::atomic<bool>>(false);
  };

  struct Worker {
    WorldRegionLocalShadowSnapshot record;
    mutable Mutex mutex;
    ConditionVariable wake;
    Deque<shared_ptr<Command>> queue;
    std::shared_ptr<std::atomic<bool>> stop = std::make_shared<std::atomic<bool>>(false);
    ThreadFunction<void> thread;
  };

  static void applyCommand(Worker& worker, Command& command);
  void joinWorker(Worker& worker);
  bool enqueueAndWait(Worker& worker, shared_ptr<Command> command);

  WorldRegionAuthoritativeOwnerLedger const& m_authority;
  WorldRegionOwnerRegistry const& m_owners;
  bool m_creationAllowed;
  uint64_t m_nextStubThreadId = 0;
  HashMap<Vec2U, shared_ptr<Worker>> m_workers;
};

}
