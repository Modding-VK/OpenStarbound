#include "StarSectorObjectTick.hpp"

namespace Star {

namespace {
bool s_wiringAdmissionEnabled = false;
bool s_wiringRegionStepHandoffEnabled = false;
WiringRegionStepHandoffFn s_wiringRegionStepHandoff;
}

bool wiringAdmissionEnabled() {
  return s_wiringAdmissionEnabled;
}

void setWiringAdmissionEnabled(bool enabled) {
  s_wiringAdmissionEnabled = enabled;
}

bool wiringRegionStepHandoffEnabled() {
  return s_wiringRegionStepHandoffEnabled;
}

void setWiringRegionStepHandoffEnabled(bool enabled) {
  s_wiringRegionStepHandoffEnabled = enabled;
}

void setWiringRegionStepHandoff(WiringRegionStepHandoffFn fn) {
  s_wiringRegionStepHandoff = std::move(fn);
}

WiringRegionStepHandoffFn const& wiringRegionStepHandoff() {
  return s_wiringRegionStepHandoff;
}

bool scriptUseHasUnsupported(ScriptBindingUse const& use) {
  for (auto id : use.used) {
    if (bindingIsUnsupported(id))
      return true;
  }
  return false;
}

void noteBindingUse(ScriptBindingUse& use, BindingId id) {
  for (auto existing : use.used) {
    if (existing == id)
      return;
  }
  use.used.append(id);
}

AdmitDecision admitOpen(bool modeOn, bool master, EntityType type, ScriptBindingUse const& use) {
  AdmitDecision d;
  if (!modeOn || !master || type != EntityType::Object)
    return d;
  // Empty used (first step) counts as supported.
  if (scriptUseHasUnsupported(use)) {
    d.residual = true;
    return d;
  }
  d.sectorOwned = true;
  return d;
}

AdmissionClassifyResult classifyOpenAdmissions(
    bool modeOn, List<AdmissionClassifyInput> const& inputs) {
  AdmissionClassifyResult out;
  for (auto const& in : inputs) {
    auto d = admitOpen(modeOn, in.master, in.type, in.use);
    if (d.sectorOwned)
      out.sectorOwnedIds.append(in.use.entityId);
    if (d.residual) {
      out.residualIds.append(in.use.entityId);
      ++out.residualDenied;
    }
  }
  return out;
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
  Map<SectorIndex, List<int64_t>> bySector;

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
