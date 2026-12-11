#include "StarSectorObjectTick.hpp"

namespace Star {

namespace {
bool s_wiringAdmissionEnabled = false;
bool s_wiringRegionStepHandoffEnabled = false;
bool s_wiringRegionStepAsyncBarrierEnabled = false;
bool s_wiringOwnerPhaseABEnabled = false;
bool s_wiringResidualSectorOwnedEnabled = false;
WiringRegionStepHandoffFn s_wiringRegionStepHandoff;
thread_local ScriptBindingUse s_wiringBindingCapture;
thread_local bool s_wiringBindingCaptureActive = false;
uint64_t s_wiringResidualDeniedTotal = 0;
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

bool wiringRegionStepAsyncBarrierEnabled() {
  return s_wiringRegionStepAsyncBarrierEnabled;
}

void setWiringRegionStepAsyncBarrierEnabled(bool enabled) {
  s_wiringRegionStepAsyncBarrierEnabled = enabled;
}

bool wiringOwnerPhaseABEnabled() {
  return s_wiringOwnerPhaseABEnabled;
}

void setWiringOwnerPhaseABEnabled(bool enabled) {
  s_wiringOwnerPhaseABEnabled = enabled;
}

bool wiringResidualSectorOwnedEnabled() {
  return s_wiringResidualSectorOwnedEnabled;
}

void setWiringResidualSectorOwnedEnabled(bool enabled) {
  s_wiringResidualSectorOwnedEnabled = enabled;
}

void setWiringRegionStepHandoff(WiringRegionStepHandoffFn fn) {
  s_wiringRegionStepHandoff = std::move(fn);
}

WiringRegionStepHandoffFn const& wiringRegionStepHandoff() {
  return s_wiringRegionStepHandoff;
}

void syncWiringGatesFromWorldThreadingJson(Json const& threading) {
  // Cap KEEP packaged: omitted keys stay false. tipFIRE plate sets true explicitly.
  setWiringAdmissionEnabled(threading.getBool("wiringAdmission", false));
  setWiringRegionStepHandoffEnabled(threading.getBool("wiringRegionStepHandoff", false));
  setWiringRegionStepAsyncBarrierEnabled(threading.getBool("wiringRegionStepAsyncBarrier", false));
  setWiringOwnerPhaseABEnabled(threading.getBool("wiringOwnerPhaseAB", false));
  setWiringResidualSectorOwnedEnabled(threading.getBool("wiringResidualSectorOwned", false));
}

bool scriptUseHasUnsupported(ScriptBindingUse const& use) {
  for (auto id : use.used) {
    if (bindingIsUnsupported(id))
      return true;
  }
  return false;
}

bool scriptUseHasContainer(ScriptBindingUse const& use) {
  for (auto id : use.used) {
    if (bindingIsContainer(id))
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

void beginWiringBindingCapture(int64_t entityId) {
  s_wiringBindingCapture = ScriptBindingUse{};
  s_wiringBindingCapture.entityId = entityId;
  s_wiringBindingCaptureActive = true;
}

ScriptBindingUse endWiringBindingCapture() {
  s_wiringBindingCaptureActive = false;
  ScriptBindingUse out = std::move(s_wiringBindingCapture);
  s_wiringBindingCapture = ScriptBindingUse{};
  return out;
}

bool wiringBindingCaptureActive() {
  return s_wiringBindingCaptureActive;
}

void noteActiveBindingUse(BindingId id) {
  if (!s_wiringBindingCaptureActive)
    return;
  noteBindingUse(s_wiringBindingCapture, id);
}

uint64_t wiringResidualDeniedTotal() {
  return s_wiringResidualDeniedTotal;
}

void addWiringResidualDenied(uint32_t n) {
  s_wiringResidualDeniedTotal += n;
}

void resetWiringResidualDenied() {
  s_wiringResidualDeniedTotal = 0;
}

AdmitDecision admitOpen(bool modeOn, bool master, EntityType type, ScriptBindingUse const& use) {
  AdmitDecision d;
  if (!modeOn || !master || type != EntityType::Object)
    return d;
  // Empty used (first step) counts as supported.
  if (scriptUseHasUnsupported(use)) {
    d.residual = true;
    // OT-491: optional residual→owner. Cap KEEP default leaves sectorOwned false (D3).
    // OT-492: Container cross-entity stays on WT even when residualSectorOwned
    // (05b sync inventory; IntentHop spawn still armed for sectorOwned callers).
    if (wiringResidualSectorOwnedEnabled() && !scriptUseHasContainer(use))
      d.sectorOwned = true;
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
