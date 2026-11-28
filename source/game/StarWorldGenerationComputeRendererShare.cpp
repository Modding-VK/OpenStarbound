#include "StarWorldGenerationComputeRendererShare.hpp"

namespace Star {

WorldGenerationComputeRendererShareRecord WorldGenerationComputeRendererShareGate::evaluate(
    WorldGenerationComputeRendererShareOffer const& offer) noexcept {
  WorldGenerationComputeRendererShareRecord record;
  record.shareActivated = false;

  if (offer.requestDenseUint32Share) {
    record.verdict = WorldGenerationComputeRendererShareVerdict::RefusedDenseUint32Policy;
    record.reason = "dense_uint32_share_refused";
    m_last = record;
    return record;
  }
  if (!offer.hasDonorContextToken) {
    record.verdict = WorldGenerationComputeRendererShareVerdict::RefusedNoDonor;
    record.reason = "no_donor_context_token";
    m_last = record;
    return record;
  }
  if (!offer.donorSameProcess) {
    record.verdict = WorldGenerationComputeRendererShareVerdict::RefusedCrossProcess;
    record.reason = "donor_not_same_process";
    m_last = record;
    return record;
  }
  if (!offer.auditedSyncPlan) {
    record.verdict = WorldGenerationComputeRendererShareVerdict::RefusedNoSyncPlan;
    record.reason = "no_audited_sync_plan";
    m_last = record;
    return record;
  }
  if (!offer.worldThreadOwnsCompute) {
    record.verdict = WorldGenerationComputeRendererShareVerdict::RefusedNoWorldThreadOwner;
    record.reason = "worldthread_does_not_own_compute";
    m_last = record;
    return record;
  }

  // Gates named for a future activation tip. Share remains inactive.
  record.verdict = WorldGenerationComputeRendererShareVerdict::GatesNamedShareInactive;
  record.reason = "gates_named_share_inactive";
  record.shareActivated = false;
  m_last = record;
  return record;
}

size_t WorldGenerationComputeRendererShareGate::clear() noexcept {
  m_last = {};
  return 1;
}

char const* WorldGenerationComputeRendererShareGate::shareVerdictName(
    WorldGenerationComputeRendererShareVerdict verdict) noexcept {
  switch (verdict) {
    case WorldGenerationComputeRendererShareVerdict::GatesNamedShareInactive:
      return "GatesNamedShareInactive";
    case WorldGenerationComputeRendererShareVerdict::RefusedNoDonor: return "RefusedNoDonor";
    case WorldGenerationComputeRendererShareVerdict::RefusedCrossProcess:
      return "RefusedCrossProcess";
    case WorldGenerationComputeRendererShareVerdict::RefusedNoSyncPlan: return "RefusedNoSyncPlan";
    case WorldGenerationComputeRendererShareVerdict::RefusedNoWorldThreadOwner:
      return "RefusedNoWorldThreadOwner";
    case WorldGenerationComputeRendererShareVerdict::RefusedDenseUint32Policy:
      return "RefusedDenseUint32Policy";
  }
  return nullptr;
}

char const* WorldGenerationComputeRendererShareGate::admissionStatus() noexcept {
  return "renderer_share=unsupported; admission=gated; activation=off; "
         "dense_uint32=refused; desktop_client_share=pending";
}

}
