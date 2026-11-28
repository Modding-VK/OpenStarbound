# H4 — renderer↔compute share activation — audited design (Gap 3)

**Date:** 2026-11-28 · Branch `cursor/h4-gpu-shadow-9f77`  
**Status:** design **AUDITED** · Application donor hook **IMPLEMENTED** (opt-in) ·
activation **still BLOCKED** (sync not wired)  
**Milestone:** 25% — **sem claim 50%** · **DenseUint32:** refused  


## Decision

Activation is **not** safe to tip yet: `StarMainApplication_sdl` keeps
`m_sdlGlContext` private; hidden compute context has no `SHARE_WITH`.
This document is the audited donor/sync contract. Code tip records the
checklist; **never** sets `rendererShareSupported()` or
`contextRole=RendererShared`.

## Roles

| Role | Thread | Owns |
| --- | --- | --- |
| Donor | Application / render | Client `SDL_GLContext` (window) |
| Compute | WorldThread | Shared context **or** current share-group sibling |
| Gate | WorldThread (opt-in) | Admission only; no GL calls in gate |

## Donor contract (unlock prerequisite)

1. **Opt-in Application hook** (same process only), e.g. opaque
   `GlShareDonorToken` minted only when config
   `worldGeneration.computeShareRendererContext=true`.
2. Token must **not** expose raw `SDL_GLContext*` to mods/Lua.
3. Destroy path: Application invalidates token before
   `SDL_GL_DestroyContext`; WorldThread must observe revoke.
4. Until this hook exists → `applicationDonorHookImplemented=false` →
   activation remains BLOCKED.

## Sync plan (must be documented + coded together)

1. **MakeCurrent owner:** only WorldThread MakesCurrent the compute/share
   context; render thread never MakesCurrent that sibling.
2. **Fence ownership:** compute fences created/polled on WorldThread;
   render thread does not ClientWaitSync on compute fences.
3. **Shutdown order:** (a) WorldThread clearOwner + shutdown compute,
   (b) revoke donor token, (c) destroy client context.
4. **SDL path:** create compute context with share-with donor **on the
   thread that currently holds the donor current**, then hand ownership
   to WorldThread per (1) — exact SDL3 attribute sequence in the
   implementation tip that unblocks.

## Activation gate (machine)

All of:

- donor hook implemented + token present + same process  
- design checklist complete (`DonorSyncDesign`)  
- WorldThread owns compute  
- `requestDenseUint32Share=false`  
- independent review recorded for high-impact tip  

Else: `RefusedActivationBlocked` / existing refuse reasons.

## Donor hook status

**Done:** `GlShareDonorRegistry` + Application opt-in publish/revoke
([hook tip](sector-runtime-h4-gpu-m50-gl-share-donor-hook-2026-11-28.md)).

## Next concrete step (unblocks activation)

**Wire SDL `SHARE_WITH` + WorldThread MakeCurrent/fence sync** (high-impact;
independent review). Desktop may validate donor publish today without activation.


## Non-claims

Not share PASS. Not H4 50%. Not Full ServerTile semanticComplete.
