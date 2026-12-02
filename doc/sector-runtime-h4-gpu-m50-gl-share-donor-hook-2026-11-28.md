# H4 — Application opt-in GL share **donor hook**

**Date:** 2026-11-28 · Branch `cursor/h4-gpu-shadow-9f77` · base `70db11cc`  
**Milestone:** 25% — **sem claim 50%** · **DenseUint32:** n/a  

## Delivered

| Piece | Role |
| --- | --- |
| `GlShareDonorRegistry` (core) | Opaque token publish/revoke; **no** native pointer API |
| `SdlPlatform` opt-in | Env / CLI / `ApplicationController::setWorldGenerationComputeShareRendererContext` |
| Shutdown | Revoke donor **before** `SDL_GL_DestroyContext` |
| Gate update | `application_donor_hook=implemented`; activation still **BLOCKED** (`share_sync=not_wired`) |

## Gates (still refuse activation)

1. `requestActivation` → `RefusedActivationBlocked` / `activation_blocked_share_sync_not_wired`  
2. `rendererShareSupported()` stays **false**  
3. No `SDL_GL_SHARE_WITH` / no `RendererShared`  
4. DenseUint32 share policy unchanged (refused)

## Opt-in (Desktop)

```
set STAR_WORLDGEN_COMPUTE_SHARE_RENDERER_CONTEXT=1
# or CLI: +worldgenShareRendererContext
# or runtime: appController()->setWorldGenerationComputeShareRendererContext(true)
```

Log line: `worldgen GL share donor published (opt-in); activation remains blocked…`  
Status: `GlShareDonorRegistry::status()` / Controller `worldGenerationGlShareDonorToken()`.

## Desktop validation (after this tip)

1. Build client RelWithDebInfo + GL ON; tip ≥ this commit.  
2. Launch with opt-in env; confirm log + `gl_share_donor=active` in status.  
3. Confirm `renderer_share_admission` still `activation=off` / `share_sync=not_wired`.  
4. Quit cleanly; confirm donor revoked before context destroy (log).  
5. Report store `internal/h4-desktop-gl-share-donor-hook-2026-11-28.md` (PASS/FAIL + tip SHA).  
**Do not** expect live SHARE_WITH compute yet.

## Next unlock

Done in-tree: [SHARE_WITH + MakeCurrent sync](sector-runtime-h4-gpu-m50-gl-share-with-makecurrent-sync-2026-11-28.md).
Activation still blocked pending Desktop validation + review.

## Non-claims

Not share activation PASS. Not H4 **50%**.
