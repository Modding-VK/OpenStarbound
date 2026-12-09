#pragma once

#include "StarSectorCrossRegionBatch.hpp"
#include "StarSectorStepDriver.hpp"

#include <functional>

namespace Star {

// W-lote-binder — OutboxDump → applyBatch costura (etapa 10 / gap10).
// Cap KEEP: empty dumps / never-run / regionalSimOff ⇒ no apply (oracle identical).
// ¬WorldServer · ¬WireProcessor · ¬edit CrossRegionBatch / StepDriver algorithms.

using BatchComponentIdFn = std::function<uint64_t(SectorCall const&)>;

struct SectorBatchBinder {
  List<OutboxDump> dumps;
  PresenceFn presence;
  HandlerFn handler;
  BatchResult last;
  // Set by caller/handler when batch work enqueued WireMutate (fan-out §7.5 redrain).
  bool enqueuedWireMutate = false;
  bool regionalSimOff = false;
  bool ran = false;
};

// Stable harness id when agenda component id is unavailable (generic; ¬mod).
uint64_t batchStableComponentId(SectorCall const& call);

SectorCall batchFixtureCall(uint64_t step,
    int64_t sourceId,
    int64_t targetId,
    SectorIndex targetSector,
    int32_t sourceRegionX,
    int32_t sourceRegionY,
    int32_t targetRegionX,
    int32_t targetRegionY);

BatchItem batchMakeItem(uint64_t componentId, SectorCall call);

// Drain outbox into one dump (clears outbox.items). componentIdFor required.
OutboxDump batchDrainOutbox(CrossRegionOutbox& outbox,
    int32_t sourceRegionX,
    int32_t sourceRegionY,
    BatchComponentIdFn componentIdFor);

// apply / dispatchBatch into binder.last (Cap KEEP via regionalSimOff).
void batchRunApply(SectorBatchBinder& b);

List<int64_t> const& batchDirtyOutputs(SectorBatchBinder const& b);
List<CallReply> const& batchReplies(SectorBatchBinder const& b);

// Wire applyBatch + batchEnqueuedWireMutate (schedule/phaseA remain caller/agenda-owned).
void batchBindStepHooks(SectorStepHooks& hooks, SectorBatchBinder& binder);

}
