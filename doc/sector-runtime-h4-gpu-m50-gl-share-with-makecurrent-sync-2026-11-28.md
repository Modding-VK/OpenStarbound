# H4 — Wire SDL `SHARE_WITH` + WorldThread MakeCurrent sync

**Date:** 2026-11-28 · Branch `cursor/h4-gpu-shadow-9f77` · base `aeec0a81`  
**Milestone:** 25% — **sem claim 50%** · **DenseUint32:** n/a · **activation:** still **OFF**

## Objective

Safe Application→WorldThread GL sibling handoff **before** any product
`rendererShareSupported()` activation:

1. Application publishes donor (context+window), MakeCurrent(donor), creates
   hidden sibling with `SDL_GL_SHARE_WITH_CURRENT_CONTEXT`, restores donor,
   attaches sibling to `GlShareDonorRegistry`.
2. WorldThread `GlDevice::createContext` prefers `claimSharedSibling` +
   `SDL_GL_MakeCurrent` on the claimed pair; destroy notifies registry.
3. `makeCurrentCompute` / `clearComputeCurrent` exist for owner-thread sync.
4. `rendererShareSupported()` remains **false**; DenseUint32 share refused.

## Delivered

| Piece | Role |
| --- | --- |
| `GlShareDonorRegistry` | publish(ctx,window); attach/claim sibling; shareSyncWired; destroy helpers |
| `SdlPlatform` | SHARE_WITH create after publish; revoke destroys unclaimed sibling |
| `GlDevice` | claim in createContext; MakeCurrent APIs; dualContextPrepStatus share_sync=* |
| CMake | `CMAKE_CXX_EXTENSIONS OFF` + starbound/star_core CXX_EXTENSIONS OFF (PCH align) |
| Gate | `share_sync=path_wired`; activation still blocked pending Desktop validation |

## Gates (still refuse activation)

1. `requestActivation` → `RefusedActivationBlocked` /
   `activation_blocked_pending_desktop_share_sync_validation`
2. `rendererShareSupported()` stays **false**
3. `contextRole` never becomes `RendererShared` from this tip
4. DenseUint32 share policy unchanged (refused)

## Compatibility

- Opt-in only (`STAR_WORLDGEN_COMPUTE_SHARE_RENDERER_CONTEXT=1` / CLI / controller).
- Without opt-in, WorldThread keeps creating its own hidden context (CPU/GL fallback unchanged).
- Cloud stub builds: shareSyncWired=false; no SDL share path compiled into product activation.

## Desktop validation (after this tip)

1. Tip ≥ this commit; rebuild client RelWithDebInfo (GUI ON, GL ON). PCH should
   build with CXX_EXTENSIONS OFF (no local PCH disable needed for dialect mismatch).
2. Opt-in env; launch; expect donor publish **and** log
   `SHARE_WITH sibling created` / status `share_sync=wired_unclaimed` then
   (after compute init) `wired_claimed` when WorldThread claims.
3. Confirm admission still `activation=off` + `share_sync=path_wired`;
   `rendererShareSupported=false`.
4. Quit clean; revoke destroys unclaimed sibling or GlDevice notifies claimed destroy.
5. Report store `internal/h4-desktop-gl-share-with-makecurrent-sync-2026-11-28.md`.

## Next unlock

Done in-tree: [WorldThread claim / wired_claimed](sector-runtime-h4-gpu-m50-gl-share-worldthread-claim-2026-11-28.md).
Activation still blocked pending Desktop `wired_claimed` validation + review.

## Non-claims

Not share activation PASS. Not H4 **50%**. Not DenseUint32.
