#include "StarSectorCensusBinder.hpp"

namespace Star {

namespace {

CensusSnapshot const& emptyVisibleSnapshot() {
  static CensusSnapshot const empty;
  return empty;
}

} // namespace

CensusSnapshot const& censusVisibleSnap(SectorCensusBinder const& b) {
  if (b.visible)
    return *b.visible;
  return emptyVisibleSnapshot();
}

void censusPublishSwap(SectorCensusBinder& b, uint64_t step, List<CensusEntry> raw) {
  auto snap = publish(std::move(raw), step, b.ceiling);
  b.visible = make_shared<CensusSnapshot const>(std::move(snap));
}

CensusEntry entryFromObjectExport(int64_t entityId,
    SectorIndex sector,
    Vec2I tile,
    String objectName,
    JsonObject const& exportedPublicFields) {
  CensusEntry e;
  e.entityId = entityId;
  e.sector = sector;
  e.tile = tile;
  e.objectName = std::move(objectName);
  e.publicFields = exportedPublicFields;
  return e;
}

}
