#include "StarSectorWireMutate.hpp"

namespace Star {

IdTable idsForLua(List<WirePeerSlot> const& slots) {
  IdTable out;
  for (auto const& s : slots) {
    if (s.stale || s.entityId == 0) {
      ++out.omitted;
      continue;
    }
    out.ids.append(Json((long long)s.entityId));
  }
  return out;
}

IdTable idsReadableForLua(List<WirePeerSlot> const& slots) {
  IdTable out;
  for (auto const& s : slots) {
    if (s.entityId == 0) {
      ++out.omitted;
      continue;
    }
    out.ids.append(Json((long long)s.entityId));
  }
  return out;
}

PeerIdRead selectPeerIdRead(SectorWirePublish const* publish, bool active, Vec2I tile, bool inputSide) {
  if (!active || !publish)
    return PeerIdRead::Local;
  auto const& side = inputSide ? publish->inputPeers : publish->outputPeers;
  if (!side.contains(tile))
    return PeerIdRead::Local;
  return PeerIdRead::Published;
}

bool enqueueWire(WireMutateQueue& q, WireMutateIntent intent) {
  uint32_t countForSource = 0;
  for (auto const& it : q.items) {
    if (it.sourceEntityId == intent.sourceEntityId)
      ++countForSource;
  }
  if (countForSource >= q.capPerSource) {
    ++q.rejected;
    return false;
  }
  q.items.append(std::move(intent));
  return true;
}

List<WireMutateIntent> drainWire(WireMutateQueue& q) {
  List<WireMutateIntent> out = std::move(q.items);
  q.items = {};
  q.rejected = 0;
  return out;
}

}
