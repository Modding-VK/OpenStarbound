# H4 — Independent review packet: product `rendererShareSupported` tip

**Date:** 2026-11-28 · Branch `cursor/h4-gpu-shadow-9f77` · tip (gates) after Desktop PASS `4ef6ba4c`  
**Milestone:** 25% — **sem claim 50%** · **DenseUint32:** refused · **Mouse/GUI automation:** forbidden  
**Product flag today:** `rendererShareSupported()=false` · `contextRole≠RendererShared` · activation **OFF**

## Purpose

Package engineering evidence for an **independent reviewer** (AGENTS.md high-impact
rendering). This document does **not** authorize flipping product share on.
A future activation tip may proceed only after review records approval.

## Engineering evidence (complete for review)

| Step | Tip | Desktop |
| --- | --- | --- |
| Donor hook opt-in | `aeec0a81` | PASS publish/revoke |
| SHARE_WITH + MakeCurrent sync | `b59eda42` | PASS `wired_unclaimed` |
| WorldThread claim path | `8554d1bc` | (gtest; GUI stop) |
| Headless `wired_claimed` | `1bc1fba7` | PASS no mouse |
| Shared-sibling compute+fence + donor MakeCurrent | `4ef6ba4c` | PASS `donor_makecurrent_ok=32` |

Store reports:

- `internal/h4-desktop-gl-share-donor-hook-2026-11-28.md`
- `internal/h4-desktop-gl-share-with-makecurrent-sync-2026-11-28.md`
- `internal/h4-desktop-gl-share-headless-handoff-2026-11-28.md`
- `internal/h4-desktop-gl-share-shared-sibling-compute-2026-11-28.md`

## Design contract (still binding)

See [activation design](sector-runtime-h4-gpu-m50-renderer-share-activation-design-2026-11-28.md):

1. Only WorldThread MakesCurrent the **compute/sibling** context  
2. Compute fences owned/polled on WorldThread only  
3. Shutdown: WorldThread shutdown → revoke donor → destroy client context  
4. Opaque tokens only; same-process; DenseUint32 share refused  
5. Opt-in only (`STAR_WORLDGEN_COMPUTE_SHARE_RENDERER_CONTEXT` / controller)

## What an activation tip MAY do (after review approval)

- Opt-in path only; default remains unsupported  
- Allow `rendererShareSupported()=true` **only** when donor token valid +
  sibling claimed + WorldThread owner + non-DenseUint32  
- Keep `contextRole=WorldThreadHidden` **or** introduce `RendererShared` only if
  review explicitly allows that enum use  
- Keep cloud stub `rendererShareSupported()=false`  
- Keep refuse paths for DenseUint32 / cross-process / no donor  

## What an activation tip MUST NOT do

- Claim H4 **50%**  
- Enable share by default / without opt-in  
- Require GUI mouse / computer-use for validation  
- Touch live `storage-instalaveis`  
- Invent ServerTile semanticComplete / live WorldStorage install  
- Expose raw `SDL_GLContext*` to Lua/mods  

## Reviewer checklist (sign-off)

- [ ] Donor/sync design matches shipped code  
- [ ] Desktop hashes for handoff + shared-sibling compute accepted  
- [ ] Shutdown / revoke races acceptable  
- [ ] Fence ownership on shared sibling acceptable  
- [ ] Opt-in / default-off acceptable for mods & multiplayer  
- [ ] Explicit approval to author activation tip (separate commit)  

**Until all boxes signed:** `requestActivation` →
`activation_blocked_pending_independent_review`;
`next=awaiting_independent_review_for_rendererShareSupported_tip`.

## Parallel (not this review)

- ServerTile `semanticComplete=false` (BlockBiome-only) — backlog  
- Project review of setores/s ≠ harness — separate 50% gate  

## Non-claims

Not activation PASS. Not H4 **50%**. Not DenseUint32. Not GUI enter-world.
