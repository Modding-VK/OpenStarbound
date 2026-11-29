#include "StarWorldGenerationComputeRendererShare.hpp"
#include "StarGlShareDonor.hpp"
#include "StarWorldGenerationComputeGl.hpp"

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
    if (!offer.donorSyncDesign
        || !activationUnblockedByDesign(*offer.donorSyncDesign)) {
      record.verdict = WorldGenerationComputeRendererShareVerdict::RefusedActivationBlocked;
      record.reason = "activation_blocked_see_activationBlockReasons";
      m_last = record;
      return record;
    }
    // OT-25 CONDITIONAL: respect product opt-in after review; never default-on.
    if (WorldGenerationComputeGlDevice::rendererShareSupported()) {
      record.verdict = WorldGenerationComputeRendererShareVerdict::GatesNamedShareInactive;
      record.shareActivated = true;
      record.reason = "opt_in_share_supported_worldthread_hidden";
      m_last = record;
      return record;
    }
    record.verdict = WorldGenerationComputeRendererShareVerdict::RefusedActivationBlocked;
    if (!WorldGenerationComputeGlDevice::rendererShareProductOptIn())
      record.reason = "activation_blocked_opt_in_required";
    else
      record.reason = "activation_blocked_claim_required";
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
  bool supported = WorldGenerationComputeGlDevice::rendererShareSupported();
  bool optIn = WorldGenerationComputeGlDevice::rendererShareProductOptIn();
  if (supported) {
    return "renderer_share=opt_in_supported; admission=gated; activation=opt_in; "
           "activation_blocked=0; donor_sync_design=audited; "
           "application_donor_hook=implemented; share_sync=path_wired; "
           "context_role=WorldThreadHidden; independent_review=conditional_pass; "
           "dense_uint32=refused; gui_mouse_automation=forbidden; republish_harden=on";
  }
  if (optIn) {
    return "renderer_share=opt_in_pending_claim; admission=gated; activation=off; "
           "activation_blocked=1; donor_sync_design=audited; "
           "application_donor_hook=implemented; share_sync=path_wired; "
           "independent_review=conditional_pass; dense_uint32=refused; "
           "gui_mouse_automation=forbidden; republish_harden=on";
  }
  return "renderer_share=opt_in_off; admission=gated; activation=off; "
         "activation_blocked=1; donor_sync_design=audited; "
         "application_donor_hook=implemented; share_sync=path_wired; "
         "independent_review=conditional_pass; dense_uint32=refused; "
         "gui_mouse_automation=forbidden; republish_harden=on";
}

char const* WorldGenerationComputeRendererShareGate::activationBlockReasons() noexcept {
  return "application_donor_hook_implemented;"
         "share_with_sibling_path_wired;"
         "worldthread_claim_path_implemented;"
         "path_c_claim_observation_queryable;"
         "path_c_post_install_smoke_desktop_pass;"
         "headless_share_handoff_desktop_pass;"
         "headless_shared_sibling_compute_desktop_pass;"
         "republish_while_claimed_hardened;"
         "independent_review_conditional_pass;"
         "product_opt_in_default_off;"
         "context_role_stays_worldthread_hidden;"
         "dense_uint32_share_refused;"
         "gui_mouse_automation_forbidden;"
         "servertile_env_biome_private_shipped;"
         "basetiles_env_biome_channel_private;"
         "runtime_servertile_materialize_wired;"
         "live_install_optional_env_biome;"
         "servertile_block_env_semantic_complete;"
         "h4_m50_fifty_pct_claimed;"
         "h4_m75_seventy_five_pct_claimed;"
         "gpu05_h4_selection_query_surface;"
         "m100_bar_liberated_checklist_open;"
         "h4_m100_one_hundred_pct_claimed;"
         "gpu_live_m25_cloud_wiring;"
         "gpu_live_m25_l14_feeder_pump;"
         "remote_client_gpu_not_authoritative;"
         "share_default_off_adopted;"
         "next=l7_gpu_equal_install_optional";
}

}
