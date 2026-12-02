# H4 — Headless shared-sibling compute + fence (pre-activation)

**Date:** 2026-11-28 · Branch `cursor/h4-gpu-shadow-9f77` · base `1bc1fba7`  
**Milestone:** 25% — **sem claim 50%** · **DenseUint32:** n/a · **activation:** still **OFF**

## Context

Desktop PASS `1bc1fba7` proved headless `wired_claimed` (no mouse). Remaining for
**safe product share activation** (not yet flipping `rendererShareSupported`):

| Remaining | Kind | Headless? |
| --- | --- | --- |
| Shared-sibling compute + fence while donor MakeCurrent | Engineering | **Yes (this tip)** |
| Independent review (AGENTS high-impact) | Process | N/A |
| Product `rendererShareSupported` / `RendererShared` | Activation tip | After review |
| In-game `WorldServerThread` claim (Path C) | Optional | Defer; no mouse |

**ServerTile `semanticComplete`** stays a **parallel** OPEN (BlockBiome-only private
array). Closing it needs more non-invented channels — not the next share gate.

## Delivered

Probe handoff extended:

1. Donor + SHARE_WITH sibling (Application role)  
2. WorldThread `startOnWorldThread` claims sibling  
3. Real `GpuOpenGlCompute` TerrainFieldMax2 + fence/pump on **shared** context  
4. Main thread repeatedly `MakeCurrent(donor)` during claim/compute  
5. `rendererShareSupported` stays **false**

## Gates

- `headless_shared_sibling_compute_fence_path`
- `next=desktop_headless_shared_sibling_compute_then_independent_review`
- `activation_blocked_pending_independent_review`
- `gui_mouse_automation_forbidden`

## Desktop validation (headless / logs only)

```
world_generation_gl_compute_probe.exe > h4-m50-gl-share-sibling-compute-run.txt
```

Expect:

- `after_claim … state=wired_claimed`
- `shared_sibling_compute+fence OK`
- `donor_makecurrent_ok=<n> during_claim_compute` with n>0
- `renderer_share=0` / activation off  
**No** `starbound.exe`. **No** mouse.

Report: `internal/h4-desktop-gl-share-shared-sibling-compute-2026-11-28.md`

## After Desktop PASS

Desktop **PASS** `4ef6ba4c`. Next:
[independent review packet](sector-runtime-h4-gpu-m50-renderer-share-independent-review-2026-11-28.md)
before any tip that sets `rendererShareSupported()=true`.

## Non-claims

Not activation PASS. Not H4 **50%**. Not ServerTile semanticComplete. Not DenseUint32.
