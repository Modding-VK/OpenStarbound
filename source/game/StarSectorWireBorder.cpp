#include "StarSectorWireBorder.hpp"

namespace Star {

BorderDecision decide(SectorPresenceView const& remote, bool interestFlag) {
  BorderDecision d;
  d.keepConnection = true;

  switch (remote.presence) {
    case SectorPresence::Active:
      d.evaluable = true;
      d.readable = true;
      d.staleInput = false;
      d.queueSectorCall = true;
      d.ticket = false;
      break;
    case SectorPresence::Tiles:
    case SectorPresence::EntitiesIncomplete:
      d.evaluable = false;
      d.readable = true;
      d.staleInput = true;
      d.queueSectorCall = false;
      d.ticket = interestFlag;
      break;
    case SectorPresence::None:
    default:
      d.evaluable = false;
      d.readable = false;
      d.staleInput = true;
      d.queueSectorCall = false;
      d.ticket = interestFlag;
      break;
  }
  return d;
}

uint64_t wireInterestTtl(uint64_t currentTtl, uint64_t desiredTtl, uint64_t randomizedCap) {
  uint64_t capped = desiredTtl < randomizedCap ? desiredTtl : randomizedCap;
  return currentTtl > capped ? currentTtl : capped;
}

Maybe<WireInterest> wireInterestFrom(BorderDecision const& decision,
    SectorPresenceView const& remote, uint64_t randomizedCap) {
  if (!decision.ticket)
    return {};
  WireInterest w;
  w.sector = remote.sector;
  // Ticket asks for the randomized TTL ceiling; W-st clamps with wireInterestTtl.
  w.desiredTtl = randomizedCap;
  return w;
}

}
