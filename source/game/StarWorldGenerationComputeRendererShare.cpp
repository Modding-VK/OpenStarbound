#include "StarWorldGenerationComputeRendererShare.hpp"

namespace Star {

bool WorldGenerationComputeRendererShareGate::donorSyncDesignDocumented(
    WorldGenerationComputeRendererShareDonorSyncDesign const& design) noexcept {
  return design.donorHookContractDocumented && design.threadRolesDocumented
      && design.makeCurrentProtocolDocumented && design.fenceOwnershipDocumented
      && design.shutdownOrderDocumented && design.sdlShareWithPathDocumented;
}

bool WorldGenerationComputeRendererShareGate::activationUnblockedByDesign(
    WorldGenerationComputeRendererShareDonorSyncDesign const& design) noexcept {
  return donorSyncDesignDocumented(design) && design.applicationDonorHookImplemented;
}

WorldGenerationComputeRendererShareDonorSyncDesign
WorldGenerationComputeRendererShareGate::auditedDesignTemplate() noexcept {
  // Mirrors doc/sector-runtime-h4-gpu-m50-renderer-share-activation-design-2026-11-28.md
  WorldGenerationComputeRendererShareDonorSyncDesign d;
  d.donorHookContractDocumented = true;
  d.threadRolesDocumented = true;
  d.makeCurrentProtocolDocumented = true;
  d.fenceOwnershipDocumented = true;
  d.shutdownOrderDocumented = true;
  d.sdlShareWithPathDocumented = true;
  d.applicationDonorHookImplemented = false; // unlock step
  return d;
}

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
  if (offer.requestActivation) {
    // Even with a complete paper design, refuse until Application donor hook exists.
    if (!offer.donorSyncDesign
        || !activationUnblockedByDesign(*offer.donorSyncDesign)) {
      record.verdict = WorldGenerationComputeRendererShareVerdict::RefusedActivationBlocked;
      record.reason = "activation_blocked_see_activationBlockReasons";
      m_last = record;
      return record;
    }
    // Future: hook live + design complete could proceed — still not implemented.
    record.verdict = WorldGenerationComputeRendererShareVerdict::RefusedActivationBlocked;
    record.reason = "activation_path_not_wired";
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

  if (offer.donorSyncDesign && donorSyncDesignDocumented(*offer.donorSyncDesign)
      && !offer.donorSyncDesign->applicationDonorHookImplemented) {
    record.verdict =
        WorldGenerationComputeRendererShareVerdict::DonorSyncDesignAuditedInactive;
    record.reason = "donor_sync_design_audited_application_hook_missing";
    record.shareActivated = false;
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
    case WorldGenerationComputeRendererShareVerdict::RefusedActivationBlocked:
      return "RefusedActivationBlocked";
    case WorldGenerationComputeRendererShareVerdict::DonorSyncDesignAuditedInactive:
      return "DonorSyncDesignAuditedInactive";
  }
  return nullptr;
}

char const* WorldGenerationComputeRendererShareGate::admissionStatus() noexcept {
  return "renderer_share=unsupported; admission=gated; activation=off; "
         "activation_blocked=1; donor_sync_design=audited; "
         "application_donor_hook=missing; dense_uint32=refused; "
         "desktop_client_share=blocked";
}

char const* WorldGenerationComputeRendererShareGate::activationBlockReasons() noexcept {
  // Stable machine-readable tags. Final tag is the concrete unlock step.
  return "no_public_client_gl_donor_api;"
         "worldthread_vs_application_thread_unsynchronized;"
         "hidden_sdl_context_no_share_with_current;"
         "high_impact_rendering_needs_independent_review;"
         "not_cloud_safe;"
         "next=application_opt_in_gl_share_donor_hook";
}

}
