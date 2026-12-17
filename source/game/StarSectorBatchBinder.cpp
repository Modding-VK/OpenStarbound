#include "StarSectorBatchBinder.hpp"

namespace Star {

uint64_t batchStableComponentId(SectorCall const& call) {
  // Deterministic harness default: |targetId| (agenda supplies real component ids later).
  if (call.targetId >= 0)
    return (uint64_t)call.targetId;
  return (uint64_t)(-(call.targetId + 1)) + 1;
}

SectorCall batchFixtureCall(uint64_t step,
    int64_t sourceId,
    int64_t targetId,
    SectorIndex targetSector,
    int32_t sourceRegionX,
    int32_t sourceRegionY,
    int32_t targetRegionX,
    int32_t targetRegionY) {
  SectorCall c;
  c.step = step;
  c.sourceId = sourceId;
  c.targetId = targetId;
  c.targetSector = targetSector;
  c.sourceRegionX = sourceRegionX;
  c.sourceRegionY = sourceRegionY;
  c.targetRegionX = targetRegionX;
  c.targetRegionY = targetRegionY;
  c.depth = 1;
  c.messageName = "ping";
  c.args = Json();
  return c;
}

BatchItem batchMakeItem(uint64_t componentId, SectorCall call) {
  BatchItem item;
  item.componentId = componentId;
  item.call = std::move(call);
  return item;
}

OutboxDump batchDrainOutbox(CrossRegionOutbox& outbox,
    int32_t sourceRegionX,
    int32_t sourceRegionY,
    BatchComponentIdFn componentIdFor) {
  OutboxDump dump;
  dump.sourceRegionX = sourceRegionX;
  dump.sourceRegionY = sourceRegionY;
  BatchComponentIdFn idFn = componentIdFor ? componentIdFor : BatchComponentIdFn(batchStableComponentId);
  for (auto const& call : outbox.items)
    dump.items.append(batchMakeItem(idFn(call), call));
  outbox.items.clear();
  return dump;
}

void batchRunApply(SectorBatchBinder& b) {
  PresenceFn presence = b.presence
      ? b.presence
      : PresenceFn([](SectorIndex) { return SectorPresence::Active; });
  HandlerFn handler = b.handler
      ? b.handler
      : HandlerFn([](SectorCall const&) { return HandlerOutcome{}; });

  b.last = dispatchBatch(b.regionalSimOff, b.dumps, std::move(presence), std::move(handler));
  b.ran = true;
}

List<int64_t> const& batchDirtyOutputs(SectorBatchBinder const& b) {
  return b.last.dirtyOutputs;
}

List<CallReply> const& batchReplies(SectorBatchBinder const& b) {
  return b.last.replies;
}

void batchBindStepHooks(SectorStepHooks& hooks, SectorBatchBinder& binder) {
  hooks.applyBatch = [&binder]() { batchRunApply(binder); };
  hooks.batchEnqueuedWireMutate = [&binder]() { return binder.enqueuedWireMutate; };
}

}
