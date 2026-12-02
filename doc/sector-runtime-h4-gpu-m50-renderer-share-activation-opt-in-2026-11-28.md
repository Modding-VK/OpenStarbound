# H4 — Opt-in `rendererShareSupported` + republish-while-claimed harden

**Date:** 2026-11-28 · Branch `cursor/h4-gpu-shadow-9f77` · base `bf19973e` (INT merge `fcd74f5e`)  
**OT-25 verdict:** CONDITIONAL  
**Milestone:** 25% — **sem claim 50%** · **DenseUint32:** refused · **Mouse:** forbidden  

## Delivered

### 1) HARDEN (mandatory)

- `GlShareDonorRegistry::publish` refuses while sibling registered (`wired_claimed` or
  unclaimed still attached) — never clears claimed bookkeeping without
  `notifyClaimedSiblingDestroyed` / `takeUnclaimed…ForDestroy`.
- Application skips republish when donor already valid; warns if sibling still wired.
- GTest: `GlShareDonorRefuseRepublishWhileClaimed`.

### 2) Product opt-in (same tip; atomically after harden)

- `setRendererShareProductOptIn` / `rendererShareProductOptIn`
- `rendererShareSupported()` = opt-in **and** claimed sibling on GlDevice
- **Default off**; stub/cloud always `false`
- `contextRole` stays **WorldThreadHidden** (not `RendererShared`)
- Gate `requestActivation`: respects opt-in (`opt_in_share_supported_worldthread_hidden`
  when supported; else `activation_blocked_opt_in_required` /
  `activation_blocked_claim_required`) — no longer
  `activation_blocked_pending_independent_review`
- DenseUint32 share still refused first

## Desktop

Headless probe only if needed (sets opt-in during handoff section). **No mouse.**

## Non-claims

Not H4 **50%**. Not default-on. Not `RendererShared`. Not DenseUint32 share.
