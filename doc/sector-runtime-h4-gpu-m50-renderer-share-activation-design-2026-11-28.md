# H4 — renderer↔compute share activation — audited design (Gap 3)

**Date:** 2026-11-28 · Branch `cursor/h4-gpu-shadow-9f77`  
**Status:** design **AUDITED** · engineering handoff **Desktop PASS** ·
product activation **BLOCKED** pending **independent review**  
**Milestone:** 25% — **sem claim 50%** · **DenseUint32:** refused  

## Decision

Product `rendererShareSupported()` / `RendererShared` remain **OFF**. Sync and
headless concurrent compute are implemented and Desktop-validated; AGENTS.md
requires independent review before the activation tip.

Review packet:
[independent review](sector-runtime-h4-gpu-m50-renderer-share-independent-review-2026-11-28.md).

## Roles

| Role | Thread | Owns |
| --- | --- | --- |
| Donor | Application / render | Client `SDL_GLContext` (window) |
| Compute | WorldThread | SHARE_WITH sibling (claimed) |
| Gate | WorldThread (opt-in) | Admission only; no GL calls in gate |

## Donor contract

1. Opt-in Application hook → opaque `GlShareDonorToken` (implemented).  
2. Never expose raw `SDL_GLContext*` to mods/Lua.  
3. Destroy: revoke before client context destroy; WorldThread observes.  

## Sync plan (implemented + Desktop PASS)

1. WorldThread MakesCurrent compute/sibling only.  
2. Fences on WorldThread (shared-sibling compute tip).  
3. Shutdown: compute stop → revoke → destroy donor.  
4. SDL `SHARE_WITH` create on Application thread holding donor current.  

## Activation gate (machine)

Still requires **independent review recorded**. Until then:
`RefusedActivationBlocked` / `activation_blocked_pending_independent_review`.

## Non-claims

Not share PASS. Not H4 50%. Not Full ServerTile semanticComplete.
