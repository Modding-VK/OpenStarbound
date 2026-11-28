#include "StarWorldGenerationComputeRendererShare.hpp"
#include "StarGlShareDonor.hpp"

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
  // Application opt-in donor registry is now in-tree (GlShareDonorRegistry).
  d.applicationDonorHookImplemented = GlShareDonorRegistry::hookImplemented();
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
    // Engineering handoff+compute Desktop PASS; product flag stays off until review.
    record.verdict = WorldGenerationComputeRendererShareVerdict::RefusedActivationBlocked;
    if (!offer.donorSyncDesign
        || !activationUnblockedByDesign(*offer.donorSyncDesign))
      record.reason = "activation_blocked_see_activationBlockReasons";
    else
      record.reason = "activation_blocked_pending_independent_review";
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
  // Engineering Desktop PASS recorded; product activation waits on independent review.
  return "renderer_share=unsupported; admission=gated; activation=off; "
         "activation_blocked=1; donor_sync_design=audited; "
         "application_donor_hook=implemented; share_sync=path_wired; "
         "headless_handoff=desktop_pass; shared_sibling_compute=desktop_pass; "
         "independent_review=pending; dense_uint32=refused; "
         "gui_mouse_automation=forbidden";
}

char const* WorldGenerationComputeRendererShareGate::activationBlockReasons() noexcept {
  // Desktop PASS tips 1bc1fba7 + 4ef6ba4c; still no product rendererShareSupported.
  return "application_donor_hook_implemented;"
         "share_with_sibling_path_wired;"
         "worldthread_claim_path_implemented;"
         "headless_share_handoff_desktop_pass;"
         "headless_shared_sibling_compute_desktop_pass;"
         "renderer_share_activation_still_gated;"
         "high_impact_rendering_needs_independent_review;"
         "not_cloud_safe_as_product;"
         "gui_mouse_automation_forbidden;"
         "next=awaiting_independent_review_for_rendererShareSupported_tip";
}

}
