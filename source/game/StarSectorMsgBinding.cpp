#include "StarSectorMsgBinding.hpp"

namespace Star {

namespace {
thread_local SectorMsgBindingContext tlsCtx;
}

SectorMsgBindingContext& sectorMsgBindingContext() {
  return tlsCtx;
}

void setSectorMsgBinding(SectorMsgBindingContext ctx) {
  tlsCtx = std::move(ctx);
}

void clearSectorMsgBinding() {
  tlsCtx = SectorMsgBindingContext{};
}

bool sectorMsgBindingActive() {
  return tlsCtx.active && tlsCtx.inbox && tlsCtx.outbox;
}

Maybe<CallResult> routeSectorMsg(CallKind kind,
    int64_t targetId,
    SectorIndex targetSector,
    int32_t targetRegionX,
    int32_t targetRegionY,
    SectorPresence targetPresence,
    String messageName,
    Json args) {
  if (!sectorMsgBindingActive())
    return {};

  SectorCall call;
  call.step = tlsCtx.step;
  call.sourceId = tlsCtx.sourceId;
  call.sourceSector = tlsCtx.sourceSector;
  call.sourceRegionX = tlsCtx.sourceRegionX;
  call.sourceRegionY = tlsCtx.sourceRegionY;
  call.targetId = targetId;
  call.targetSector = targetSector;
  call.targetRegionX = targetRegionX;
  call.targetRegionY = targetRegionY;
  call.kind = kind;
  call.messageName = std::move(messageName);
  call.args = std::move(args);
  call.depth = tlsCtx.depth == 0 ? 1 : tlsCtx.depth;

  auto result = submit(std::move(call), targetPresence, *tlsCtx.inbox, *tlsCtx.outbox,
      tlsCtx.capAlreadyUsed, tlsCtx.cap);
  if (!result.rejected)
    ++tlsCtx.capAlreadyUsed;
  return result;
}

}
