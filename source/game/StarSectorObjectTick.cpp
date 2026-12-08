#include "StarSectorObjectTick.hpp"

namespace Star {

namespace {
bool s_wiringAdmissionEnabled = false;
}

bool wiringAdmissionEnabled() {
  return s_wiringAdmissionEnabled;
}

void setWiringAdmissionEnabled(bool enabled) {
  s_wiringAdmissionEnabled = enabled;
}

AdmitDecision admitOpen(bool modeOn, bool master, EntityType type, ScriptBindingUse const& use) {
  AdmitDecision d;
  if (!modeOn || !master || type != EntityType::Object)
    return d;
  bool unsupported = false;
  for (auto id : use.used) {
    if (id == BindingId::Unsupported) {
      unsupported = true;
      break;
    }
  }
  // Empty used (first step) counts as supported.
  if (unsupported) {
    d.residual = true;
    return d;
  }
  d.sectorOwned = true;
  return d;
}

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
