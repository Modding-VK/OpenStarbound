# H4 — Headless SHARE_WITH claim handoff (no mouse / no GUI client)

**Date:** 2026-11-28 · Branch `cursor/h4-gpu-shadow-9f77` · base `8554d1bc`  
**Milestone:** 25% — **sem claim 50%** · **DenseUint32:** n/a · **activation:** still **OFF**

## Objective

Validate `wired_unclaimed` → `wired_claimed` **without** Starbound client GUI,
computer-use, or mouse automation. Desktop STOP on cursor hijack is permanent
for this front.

## Delivered

| Piece | Role |
| --- | --- |
| Probe `runShareWithWorldThreadClaimHandoff` | Hidden SDL donor + SHARE_WITH sibling + WorldThread claim |
| Log lines | `share_handoff: after_attach/after_claim … state=wired_claimed` |
| `/worldgenShareSync` | Read-only console status (optional inject; no activation) |
| Gates | `headless_share_handoff_probe_implemented`; `gui_mouse_automation_forbidden` |

## Design — injection paths (no mouse)

| Path | When | How |
| --- | --- | --- |
| **A — Headless probe (canonical)** | Desktop validate tip | Run `world_generation_gl_compute_probe.exe`; grep `share_handoff` + `wired_claimed` |
| **B — Console status** | Client already running (human or text inject) | `/worldgenShareSync` prints claim state; does **not** enter world |
| **C — Future enter-world inject** | Deferred | Internal API / scripted join without computer-use; not in this tip |

Path A is sufficient for `wired_claimed` evidence. Path C (full enter-world
without mouse) remains a separate tip if product-path claim must be re-proven
inside `WorldServerThread` after human confirmation.

## Gates (still refuse activation)

1. `rendererShareSupported()=false`
2. `requestActivation` → `activation_blocked_pending_desktop_headless_wired_claimed`
3. `gui_mouse_automation_forbidden` — Desktop must not move cursor
4. DenseUint32 share refused
5. Independent review before any product activation

## Desktop validation (headless / logs only)

1. Tip ≥ this commit; build RelWithDebInfo **GL ON** (client optional; probe required).
2. **Do not** launch starbound GUI smoke for this tip. **No mouse automation.**
3. Run:
   ```
   world_generation_gl_compute_probe.exe > h4-m50-gl-share-handoff-run.txt
   ```
4. Expect section `--- m50 share_with WorldThread claim (headless) ---` with:
   - `after_attach state=wired_unclaimed`
   - `after_claim … state=wired_claimed renderer_share=0`
   - `share_handoff: wired_claimed OK`
5. Optional contracts: `GlShareDonor*:WorldThreadClaim*:RendererShare*`
6. Report: `internal/h4-desktop-gl-share-headless-handoff-2026-11-28.md`

## Next unlock

Desktop **PASS** `1bc1fba7`. Next engineering:
[shared-sibling compute+fence](sector-runtime-h4-gpu-m50-gl-share-shared-sibling-compute-2026-11-28.md)
then **independent review** before any product activation.

## Non-claims

Not share activation. Not H4 **50%**. Not DenseUint32. Not GUI enter-world PASS.
