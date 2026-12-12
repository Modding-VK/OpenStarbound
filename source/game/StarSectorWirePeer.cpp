#include "StarSectorWirePeer.hpp"

namespace Star {

namespace {

WirePeerSlot makeMissingSlot(size_t nodeIndex, Vec2I const& remoteTile) {
  WirePeerSlot slot;
  slot.entityId = 0;
  slot.nodeIndex = static_cast<uint16_t>(nodeIndex);
  auto sec = sectorIndexForTile(remoteTile);
  slot.sectorX = sec.sx;
  slot.sectorY = sec.sy;
  slot.stale = true;
  return slot;
}

WirePeerSlot fillOne(WireConnection const& conn, PeerIndex const& index, BorderFn const& border) {
  auto const& tile = conn.entityLocation;
  auto maybeId = index.idAtTile.maybe(tile);
  if (!maybeId)
    return makeMissingSlot(conn.nodeIndex, tile);

  SectorIndex remoteSector = index.sectorAtTile.value(tile, sectorIndexForTile(tile));

  BorderDecision bd;
  if (border) {
    bd = border(remoteSector);
  } else {
    // Default: indexed peers are Active/evaluable.
    bd.evaluable = true;
    bd.readable = true;
    bd.keepConnection = true;
    bd.staleInput = false;
    bd.queueSectorCall = true;
    bd.ticket = false;
  }

  WirePeerSlot slot;
  slot.nodeIndex = static_cast<uint16_t>(conn.nodeIndex);
  slot.sectorX = remoteSector.sx;
  slot.sectorY = remoteSector.sy;

  if (!bd.readable) {
    // None: connection conceptually kept; slot stale with id 0.
    slot.entityId = 0;
    slot.stale = true;
    return slot;
  }

  slot.entityId = *maybeId;
  if (!bd.evaluable) {
    // Tiles / EntitiesIncomplete: real id for diagnostics, still stale.
    slot.stale = true;
    return slot;
  }

  slot.stale = false;
  return slot;
}

List<List<WirePeerSlot>> fillSide(List<List<WireConnection>> const& byNode,
    PeerIndex const& index, BorderFn const& border) {
  List<List<WirePeerSlot>> out;
  for (auto const& conns : byNode) {
    List<WirePeerSlot> row;
    for (auto const& conn : conns)
      row.append(fillOne(conn, index, border));
    out.append(std::move(row));
  }
  return out;
}

}

PeerIndex indexEntities(List<PeerEntityRef> const& nodes) {
  PeerIndex index;
  for (auto const& n : nodes) {
    if (!index.idAtTile.contains(n.tile)) {
      index.idAtTile.set(n.tile, n.entityId);
      index.sectorAtTile.set(n.tile, n.sector);
      continue;
    }
    // Keep the smaller entityId; count a duplicate.
    ++index.duplicateTiles;
    if (n.entityId < index.idAtTile.get(n.tile)) {
      index.idAtTile.set(n.tile, n.entityId);
      index.sectorAtTile.set(n.tile, n.sector);
    }
  }
  return index;
}

SectorPresence peerPresenceForDiscovery(bool inRegionBatch, bool remoteEntityLoaded) {
  if (inRegionBatch)
    return SectorPresence::Active;
  if (remoteEntityLoaded)
    return SectorPresence::EntitiesIncomplete;
  return SectorPresence::None;
}

PeerFillOutput fill(PeerFillInput const& node, PeerIndex const& index, BorderFn const& border) {
  PeerFillOutput out;
  out.inputPeers = fillSide(node.inputsByNode, index, border);
  out.outputPeers = fillSide(node.outputsByNode, index, border);
  return out;
}

}
