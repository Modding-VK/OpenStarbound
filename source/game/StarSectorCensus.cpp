#include "StarSectorCensus.hpp"

namespace Star {

namespace {

bool censusEntryLess(CensusEntry const& a, CensusEntry const& b) {
  if (a.sector.sx != b.sector.sx)
    return a.sector.sx < b.sector.sx;
  if (a.sector.sy != b.sector.sy)
    return a.sector.sy < b.sector.sy;
  if (a.tile[0] != b.tile[0])
    return a.tile[0] < b.tile[0];
  if (a.tile[1] != b.tile[1])
    return a.tile[1] < b.tile[1];
  return a.entityId < b.entityId;
}

} // namespace

List<CensusEntry> collectActive(List<CensusTaggedEntry> const& tagged) {
  List<CensusEntry> out;
  for (auto const& item : tagged) {
    if (item.presence == SectorPresence::Active)
      out.append(item.entry);
  }
  return out;
}

CensusSnapshot publish(List<CensusEntry> raw, uint64_t step, uint32_t ceiling) {
  CensusSnapshot snap;
  snap.step = step;

  raw.sort(censusEntryLess);

  if (raw.size() > ceiling) {
    snap.truncated = true;
    raw.resize(ceiling);
  }

  snap.entries = std::move(raw);
  return snap;
}

CensusHit query(CensusSnapshot const& snap, CensusQuery q, WorldGeometry geometry) {
  CensusHit hit;

  if (q.rect.isNull() || q.rect.isEmpty())
    return hit;

  auto pieces = geometry.splitRect(q.rect);
  for (auto const& entry : snap.entries) {
    for (auto const& piece : pieces) {
      if (piece.isNull() || piece.isEmpty())
        continue;
      if (piece.contains(entry.tile)) {
        hit.entries.append(entry);
        break;
      }
    }
  }

  if (hit.entries.size() > q.ceiling) {
    hit.truncated = true;
    hit.entries.resize(q.ceiling);
  }

  return hit;
}

}
