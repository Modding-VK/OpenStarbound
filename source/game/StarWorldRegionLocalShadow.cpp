#include "StarWorldRegionLocalShadow.hpp"

#include "StarFormat.hpp"

#include <limits>

namespace Star {

WorldRegionOwnerLocalShadowLedger::WorldRegionOwnerLocalShadowLedger(
    WorldRegionAuthoritativeOwnerLedger const& authority, WorldRegionOwnerRegistry const& owners, bool creationAllowed)
  : m_authority(authority), m_owners(owners), m_creationAllowed(creationAllowed) {}

WorldRegionOwnerLocalShadowLedger::~WorldRegionOwnerLocalShadowLedger() {
  clear();
}

void WorldRegionOwnerLocalShadowLedger::setCreationAllowed(bool allowed) {
  m_creationAllowed = allowed;
}

bool WorldRegionOwnerLocalShadowLedger::creationAllowed() const {
  return m_creationAllowed;
}

WorldRegionLocalShadowMetrics WorldRegionOwnerLocalShadowLedger::metrics() const {
  return m_metrics;
}

uint64_t WorldRegionOwnerLocalShadowLedger::liveAppliedCommands() const {
  uint64_t total = 0;
  for (auto const& key : m_workers.keys()) {
    auto const& worker = m_workers.get(key);
    if (!worker)
      continue;
    MutexLocker lock(worker->mutex);
    total += worker->record.appliedCommands;
  }
  return total;
}

size_t WorldRegionOwnerLocalShadowLedger::runningCount() const {
  size_t count = 0;
  for (auto const& key : m_workers.keys()) {
    auto const& worker = m_workers.get(key);
    if (worker
        && (worker->record.phase == WorldRegionLocalShadowPhase::Running
            || worker->record.phase == WorldRegionLocalShadowPhase::Joining))
      ++count;
  }
  return count;
}

WorldRegionLocalShadowPhase WorldRegionOwnerLocalShadowLedger::phase(Vec2U const& region) const {
  if (auto workerPtr = m_workers.ptr(region)) {
    if (*workerPtr)
      return (*workerPtr)->record.phase;
  }
  return WorldRegionLocalShadowPhase::Absent;
}

Maybe<WorldRegionLocalShadowSnapshot> WorldRegionOwnerLocalShadowLedger::snapshot(Vec2U const& region) const {
  auto workerPtr = m_workers.ptr(region);
  if (!workerPtr || !*workerPtr)
    return {};
  auto& worker = **workerPtr;
  MutexLocker lock(worker.mutex);
  return worker.record;
}

Maybe<WorldRegionLocalShadowPayload> WorldRegionOwnerLocalShadowLedger::payload(Vec2U const& region,
    WorldRegionLocalKind kind) const {
  auto snap = snapshot(region);
  if (!snap)
    return {};
  if (auto entry = snap->payloads.ptr(worldRegionLocalKindMask(kind)))
    return *entry;
  return {};
}

void WorldRegionOwnerLocalShadowLedger::applyCommand(Worker& worker, Command& command) {
  if (worker.record.owner != command.owner) {
    command.declareResult = WorldRegionLocalDeclareResult::OwnerMismatch;
    command.borderResult = WorldRegionBorderCaptureResult::OwnerMismatch;
    command.checkpointResult = WorldRegionCheckpointNoteResult::OwnerMismatch;
    command.payloadResult = WorldRegionLocalShadowPayloadResult::OwnerMismatch;
    command.stepResult = WorldRegionSectorStepResult::OwnerMismatch;
    return;
  }

  if (command.kind == CommandKind::RunSectorStep) {
    // Invoked only from the worker loop without holding worker.mutex.
    if (!command.stepFn) {
      command.stepResult = WorldRegionSectorStepResult::EmptyStep;
      return;
    }
    try {
      command.stepFn();
      MutexLocker lock(worker.mutex);
      ++worker.record.appliedCommands;
      ++worker.record.logicalAge;
      command.stepResult = WorldRegionSectorStepResult::Applied;
    } catch (...) {
      command.stepResult = WorldRegionSectorStepResult::StepFailed;
    }
    return;
  }

  if (command.kind == CommandKind::DeclareKinds) {
    if (command.kinds == 0) {
      command.declareResult = WorldRegionLocalDeclareResult::EmptyKinds;
      return;
    }
    auto merged = static_cast<uint8_t>(worker.record.kinds | command.kinds);
    if (merged == worker.record.kinds) {
      command.declareResult = WorldRegionLocalDeclareResult::Unchanged;
      return;
    }
    bool first = worker.record.kinds == 0;
    worker.record.kinds = merged;
    ++worker.record.stateRevision;
    ++worker.record.appliedCommands;
    ++worker.record.logicalAge;
    command.declareResult =
        first ? WorldRegionLocalDeclareResult::Declared : WorldRegionLocalDeclareResult::Raised;
    return;
  }

  if (command.kind == CommandKind::PutPayload) {
    auto mask = worldRegionLocalKindMask(command.payloadKind);
    if ((worker.record.kinds & mask) == 0) {
      command.payloadResult = WorldRegionLocalShadowPayloadResult::KindNotDeclared;
      return;
    }
    if (command.contentToken.empty()) {
      command.payloadResult = WorldRegionLocalShadowPayloadResult::EmptyToken;
      return;
    }
    auto existing = worker.record.payloads.ptr(mask);
    if (existing && existing->contentToken == command.contentToken && existing->ready) {
      command.payloadResult = WorldRegionLocalShadowPayloadResult::Unchanged;
      return;
    }
    bool first = !existing;
    WorldRegionLocalShadowPayload payload;
    payload.kind = command.payloadKind;
    payload.contentToken = std::move(command.contentToken);
    payload.payloadRevision = existing ? existing->payloadRevision + 1 : 1;
    payload.ready = true;
    worker.record.payloads[mask] = std::move(payload);
    ++worker.record.stateRevision;
    ++worker.record.appliedCommands;
    ++worker.record.logicalAge;
    command.payloadResult =
        first ? WorldRegionLocalShadowPayloadResult::Ready : WorldRegionLocalShadowPayloadResult::Raised;
    return;
  }

  if (command.kind == CommandKind::PublishBorder) {
    if (command.cells.empty()) {
      command.borderResult = WorldRegionBorderCaptureResult::EmptyCells;
      return;
    }
    WorldRegionBorderSnapshot border;
    border.owner = command.owner;
    border.captureStep = command.captureStep;
    border.logicalAge = command.logicalAge;
    border.cells = std::move(command.cells);
    worker.record.border = std::move(border);
    ++worker.record.stateRevision;
    ++worker.record.appliedCommands;
    ++worker.record.logicalAge;
    command.borderResult = WorldRegionBorderCaptureResult::Captured;
    return;
  }

  if (worker.record.lastCheckpointStep && *worker.record.lastCheckpointStep > command.checkpointStep) {
    command.checkpointResult = WorldRegionCheckpointNoteResult::StepRegression;
    return;
  }
  worker.record.lastCheckpointStep = command.checkpointStep;
  ++worker.record.appliedCommands;
  ++worker.record.logicalAge;
  command.checkpointResult = WorldRegionCheckpointNoteResult::Noted;
}

void WorldRegionOwnerLocalShadowLedger::joinWorker(Worker& worker, WorldRegionLocalShadowPhase terminalPhase) {
  worker.stop->store(true);
  {
    MutexLocker lock(worker.mutex);
    worker.wake.broadcast();
  }
  if (worker.thread)
    worker.thread.finish();
  {
    MutexLocker lock(worker.mutex);
    while (!worker.queue.empty()) {
      auto command = worker.queue.takeFirst();
      command->declareResult = WorldRegionLocalDeclareResult::RegionDraining;
      command->borderResult = WorldRegionBorderCaptureResult::RegionDraining;
      command->checkpointResult = WorldRegionCheckpointNoteResult::RegionDraining;
      command->payloadResult = WorldRegionLocalShadowPayloadResult::RegionDraining;
      command->stepResult = WorldRegionSectorStepResult::RegionDraining;
      command->done->store(true, std::memory_order_release);
    }
    m_metrics.appliedCommands += worker.record.appliedCommands;
    worker.record.phase = terminalPhase;
  }
  ++m_metrics.joins;
}

bool WorldRegionOwnerLocalShadowLedger::enqueueAndWait(Worker& worker, shared_ptr<Command> command) {
  {
    MutexLocker lock(worker.mutex);
    if (worker.record.phase != WorldRegionLocalShadowPhase::Running) {
      command->declareResult = WorldRegionLocalDeclareResult::RegionDraining;
      command->borderResult = WorldRegionBorderCaptureResult::RegionDraining;
      command->checkpointResult = WorldRegionCheckpointNoteResult::RegionDraining;
      command->payloadResult = WorldRegionLocalShadowPayloadResult::RegionDraining;
      command->stepResult = WorldRegionSectorStepResult::RegionDraining;
      command->done->store(true, std::memory_order_release);
      return false;
    }
    worker.queue.append(command);
    worker.wake.signal();
  }

  auto done = command->done;
  for (int i = 0; i < 20000 && !done->load(std::memory_order_acquire); ++i) {
    if ((i & 15) == 0)
      Thread::sleep(1);
    else
      Thread::yield();
  }
  return done->load(std::memory_order_acquire);
}

WorldRegionLocalShadowStartResult WorldRegionOwnerLocalShadowLedger::start(WorldRegionOwnerIdentity const& owner) {
  auto authoritative = m_authority.authoritativeIdentity(owner.region);
  if (!authoritative)
    return WorldRegionLocalShadowStartResult::NotAuthoritative;
  if (*authoritative != owner)
    return WorldRegionLocalShadowStartResult::OwnerMismatch;
  if (!m_creationAllowed) {
    ++m_metrics.creationFailures;
    return WorldRegionLocalShadowStartResult::CreationFailed;
  }
  if (m_nextStubThreadId == std::numeric_limits<uint64_t>::max() - StubIdBase) {
    ++m_metrics.creationFailures;
    return WorldRegionLocalShadowStartResult::CreationFailed;
  }

  if (auto existing = m_workers.ptr(owner.region)) {
    if (*existing
        && ((*existing)->record.phase == WorldRegionLocalShadowPhase::Running
            || (*existing)->record.phase == WorldRegionLocalShadowPhase::Joining))
      return WorldRegionLocalShadowStartResult::AlreadyRunning;
    if (*existing)
      joinWorker(**existing, WorldRegionLocalShadowPhase::Stopped);
  }

  auto created = make_shared<Worker>();
  created->record.owner = owner;
  created->record.phase = WorldRegionLocalShadowPhase::Running;
  created->record.stubThreadId = StubIdBase + (++m_nextStubThreadId);
  created->stop->store(false);

  auto stop = created->stop;
  std::weak_ptr<Worker> weakWorker = created;
  try {
    created->thread =
        Thread::invoke(strf("RegionLocalShadow-{}-{}", owner.region[0], owner.region[1]), [stop, weakWorker]() {
          while (!stop->load(std::memory_order_relaxed)) {
            auto worker = weakWorker.lock();
            if (!worker)
              return;
            shared_ptr<Command> command;
            {
              MutexLocker lock(worker->mutex);
              while (worker->queue.empty() && !stop->load(std::memory_order_relaxed))
                worker->wake.wait(worker->mutex, 50u);
              if (worker->queue.empty())
                continue;
              command = worker->queue.takeFirst();
            }
            // RunSectorStep must not hold worker.mutex (step may be long / re-enter metrics).
            if (command->kind == CommandKind::RunSectorStep)
              applyCommand(*worker, *command);
            else {
              MutexLocker lock(worker->mutex);
              applyCommand(*worker, *command);
            }
            command->done->store(true, std::memory_order_release);
          }
        });
  } catch (...) {
    ++m_metrics.creationFailures;
    return WorldRegionLocalShadowStartResult::CreationFailed;
  }

  m_workers[owner.region] = created;
  ++m_metrics.starts;
  return WorldRegionLocalShadowStartResult::Started;
}

WorldRegionLocalShadowStopResult WorldRegionOwnerLocalShadowLedger::beginJoin(Vec2U const& region) {
  auto workerPtr = m_workers.ptr(region);
  if (!workerPtr || !*workerPtr)
    return WorldRegionLocalShadowStopResult::RegionAbsent;
  auto& worker = **workerPtr;
  MutexLocker lock(worker.mutex);
  if (worker.record.phase == WorldRegionLocalShadowPhase::Joining)
    return WorldRegionLocalShadowStopResult::Joining;
  if (worker.record.phase == WorldRegionLocalShadowPhase::Stopped)
    return WorldRegionLocalShadowStopResult::Stopped;
  if (worker.record.phase == WorldRegionLocalShadowPhase::Failed)
    return WorldRegionLocalShadowStopResult::Failed;
  if (worker.record.phase != WorldRegionLocalShadowPhase::Running)
    return WorldRegionLocalShadowStopResult::NotRunning;
  worker.stop->store(true);
  worker.record.phase = WorldRegionLocalShadowPhase::Joining;
  worker.wake.broadcast();
  return WorldRegionLocalShadowStopResult::Joining;
}

WorldRegionLocalShadowStopResult WorldRegionOwnerLocalShadowLedger::completeJoin(Vec2U const& region) {
  auto workerPtr = m_workers.ptr(region);
  if (!workerPtr || !*workerPtr)
    return WorldRegionLocalShadowStopResult::RegionAbsent;
  auto& worker = **workerPtr;
  if (worker.record.phase == WorldRegionLocalShadowPhase::Stopped)
    return WorldRegionLocalShadowStopResult::Stopped;
  if (worker.record.phase == WorldRegionLocalShadowPhase::Failed)
    return WorldRegionLocalShadowStopResult::Failed;
  if (worker.record.phase != WorldRegionLocalShadowPhase::Joining
      && worker.record.phase != WorldRegionLocalShadowPhase::Running)
    return WorldRegionLocalShadowStopResult::NotRunning;
  joinWorker(worker, WorldRegionLocalShadowPhase::Stopped);
  return WorldRegionLocalShadowStopResult::Stopped;
}

WorldRegionLocalShadowStopResult WorldRegionOwnerLocalShadowLedger::forceStop(Vec2U const& region) {
  auto workerPtr = m_workers.ptr(region);
  if (!workerPtr || !*workerPtr)
    return WorldRegionLocalShadowStopResult::RegionAbsent;
  auto& worker = **workerPtr;
  if (worker.record.phase == WorldRegionLocalShadowPhase::Failed)
    return WorldRegionLocalShadowStopResult::Failed;
  if (worker.record.phase == WorldRegionLocalShadowPhase::Stopped)
    return WorldRegionLocalShadowStopResult::Stopped;
  joinWorker(worker, WorldRegionLocalShadowPhase::Failed);
  ++m_metrics.forceStops;
  return WorldRegionLocalShadowStopResult::Failed;
}

void WorldRegionOwnerLocalShadowLedger::clear() {
  for (auto const& key : m_workers.keys()) {
    auto& worker = m_workers.get(key);
    if (worker
        && (worker->record.phase == WorldRegionLocalShadowPhase::Running
            || worker->record.phase == WorldRegionLocalShadowPhase::Joining))
      joinWorker(*worker, WorldRegionLocalShadowPhase::Stopped);
  }
  m_workers.clear();
}

void WorldRegionOwnerLocalShadowLedger::discard(Vec2U const& region) {
  auto workerPtr = m_workers.ptr(region);
  if (!workerPtr || !*workerPtr)
    return;
  auto& worker = **workerPtr;
  if (worker.record.phase == WorldRegionLocalShadowPhase::Running
      || worker.record.phase == WorldRegionLocalShadowPhase::Joining)
    joinWorker(worker, WorldRegionLocalShadowPhase::Stopped);
  m_workers.remove(region);
}

WorldRegionLocalDeclareResult WorldRegionOwnerLocalShadowLedger::submitDeclareKinds(
    WorldRegionOwnerIdentity const& owner, uint8_t kinds) {
  auto workerPtr = m_workers.ptr(owner.region);
  if (!workerPtr || !*workerPtr)
    return WorldRegionLocalDeclareResult::OwnerThreadAbsent;
  auto& worker = **workerPtr;
  if (worker.record.phase != WorldRegionLocalShadowPhase::Running)
    return WorldRegionLocalDeclareResult::OwnerThreadAbsent;
  if (worker.record.owner != owner)
    return WorldRegionLocalDeclareResult::OwnerMismatch;

  auto command = make_shared<Command>();
  command->kind = CommandKind::DeclareKinds;
  command->owner = owner;
  command->kinds = kinds;
  enqueueAndWait(worker, command);
  return command->declareResult;
}

WorldRegionLocalShadowPayloadResult WorldRegionOwnerLocalShadowLedger::submitPutPayload(
    WorldRegionOwnerIdentity const& owner, WorldRegionLocalKind kind, ByteArray contentToken) {
  auto workerPtr = m_workers.ptr(owner.region);
  if (!workerPtr || !*workerPtr)
    return WorldRegionLocalShadowPayloadResult::OwnerThreadAbsent;
  auto& worker = **workerPtr;
  if (worker.record.phase != WorldRegionLocalShadowPhase::Running)
    return WorldRegionLocalShadowPayloadResult::OwnerThreadAbsent;
  if (worker.record.owner != owner)
    return WorldRegionLocalShadowPayloadResult::OwnerMismatch;

  auto command = make_shared<Command>();
  command->kind = CommandKind::PutPayload;
  command->owner = owner;
  command->payloadKind = kind;
  command->contentToken = std::move(contentToken);
  enqueueAndWait(worker, command);
  return command->payloadResult;
}

WorldRegionBorderCaptureResult WorldRegionOwnerLocalShadowLedger::submitPublishBorder(
    WorldRegionOwnerIdentity const& owner, uint64_t captureStep, uint64_t logicalAge,
    List<WorldRegionBorderCell> cells) {
  auto workerPtr = m_workers.ptr(owner.region);
  if (!workerPtr || !*workerPtr)
    return WorldRegionBorderCaptureResult::OwnerThreadAbsent;
  auto& worker = **workerPtr;
  if (worker.record.phase != WorldRegionLocalShadowPhase::Running)
    return WorldRegionBorderCaptureResult::OwnerThreadAbsent;
  if (worker.record.owner != owner)
    return WorldRegionBorderCaptureResult::OwnerMismatch;

  if (cells.empty())
    return WorldRegionBorderCaptureResult::EmptyCells;
  auto const& partition = m_owners.partition();
  for (auto const& cell : cells) {
    auto cellRegion = partition.regionForPosition(cell.position);
    if (!cellRegion || *cellRegion != owner.region)
      return WorldRegionBorderCaptureResult::ForeignCell;
  }

  auto command = make_shared<Command>();
  command->kind = CommandKind::PublishBorder;
  command->owner = owner;
  command->captureStep = captureStep;
  command->logicalAge = logicalAge;
  command->cells = std::move(cells);
  enqueueAndWait(worker, command);
  return command->borderResult;
}

WorldRegionCheckpointNoteResult WorldRegionOwnerLocalShadowLedger::submitConfirmCheckpoint(
    WorldRegionOwnerIdentity const& owner, uint64_t step) {
  auto workerPtr = m_workers.ptr(owner.region);
  if (!workerPtr || !*workerPtr)
    return WorldRegionCheckpointNoteResult::OwnerThreadAbsent;
  auto& worker = **workerPtr;
  if (worker.record.phase != WorldRegionLocalShadowPhase::Running)
    return WorldRegionCheckpointNoteResult::OwnerThreadAbsent;
  if (worker.record.owner != owner)
    return WorldRegionCheckpointNoteResult::OwnerMismatch;

  auto command = make_shared<Command>();
  command->kind = CommandKind::ConfirmCheckpoint;
  command->owner = owner;
  command->checkpointStep = step;
  enqueueAndWait(worker, command);
  return command->checkpointResult;
}

WorldRegionSectorStepResult WorldRegionOwnerLocalShadowLedger::submitRunSectorStep(
    WorldRegionOwnerIdentity const& owner, std::function<void()> stepFn) {
  auto workerPtr = m_workers.ptr(owner.region);
  if (!workerPtr || !*workerPtr)
    return WorldRegionSectorStepResult::OwnerThreadAbsent;
  auto& worker = **workerPtr;
  if (worker.record.phase != WorldRegionLocalShadowPhase::Running)
    return WorldRegionSectorStepResult::OwnerThreadAbsent;
  if (worker.record.owner != owner)
    return WorldRegionSectorStepResult::OwnerMismatch;
  if (!stepFn)
    return WorldRegionSectorStepResult::EmptyStep;

  auto command = make_shared<Command>();
  command->kind = CommandKind::RunSectorStep;
  command->owner = owner;
  command->stepFn = std::move(stepFn);
  enqueueAndWait(worker, command);
  return command->stepResult;
}

}
