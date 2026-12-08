#include "StarSectorCall.hpp"

namespace Star {

CallResult submit(SectorCall call,
    SectorPresence targetPresence,
    LocalInbox& local,
    CrossRegionOutbox& remote,
    uint32_t capAlreadyUsed,
    uint32_t cap) {
  CallResult result;

  if (capAlreadyUsed >= cap) {
    result.rejected = true;
    return result;
  }

  if (targetPresence != SectorPresence::Active) {
    result.dropped = true;
    return result;
  }

  bool sameRegion = call.sourceRegionX == call.targetRegionX
      && call.sourceRegionY == call.targetRegionY;

  if (!sameRegion) {
    remote.items.append(std::move(call));
    result.queuedRemote = true;
    return result;
  }

  if (call.depth >= 2) {
    local.pending.append(std::move(call));
    return result;
  }

  // depth == 1, same region (includes same sector): caller runs the handler.
  result.ran = true;
  return result;
}

List<SectorCall> drainLocalInbox(LocalInbox& local) {
  List<SectorCall> taken = std::move(local.pending);
  local.pending = List<SectorCall>();
  return taken;
}

}
