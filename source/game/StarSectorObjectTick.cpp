#include "StarSectorObjectTick.hpp"

namespace Star {

bool admitObjectTick(SectorObjectTickInput const& o, AllowlistView const& allow) {
  if (o.type != EntityType::Object)
    return false;
  if (!o.master)
    return false;
  if (!allow.listed || !allow.denied)
    return false;
  if (!allow.listed(o.name))
    return false;
  if (allow.denied(o.name))
    return false;
  return true;
}

SectorObjectTickPlan planTicks(List<SectorObjectTickInput> const& objects, AllowlistView const& allow) {
  SectorObjectTickPlan plan;
  Map<SectorIndex, List<int64>> bySector;

  for (auto const& o : objects) {
    if (!o.tileFinite) {
      ++plan.skipped;
      continue;
    }
    if (!admitObjectTick(o, allow))
      continue;

    SectorIndex anchor = sectorIndexForTile(o.tile);
    bySector[anchor].append(o.entityId);
    plan.skip.admittedThisStep.add(o.entityId);
  }

  auto keys = bySector.keys();
  keys.sort();

  for (auto const& k : keys) {
    SectorTickBatch batch;
    batch.sector = k;
    batch.ids = bySector.get(k);
    plan.batches.append(std::move(batch));
  }
  return plan;
}

}
