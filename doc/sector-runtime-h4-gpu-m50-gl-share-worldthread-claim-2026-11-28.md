# H4 — WorldThread SHARE_WITH claim (`wired_claimed`)

**Date:** 2026-11-28 · Branch `cursor/h4-gpu-shadow-9f77` · base `b59eda42`  
**Milestone:** 25% — **sem claim 50%** · **DenseUint32:** n/a · **activation:** still **OFF**

## Objective

Observe live `share_sync=wired_claimed` when WorldThread claims the Application
SHARE_WITH sibling — **without** enabling `rendererShareSupported()` or product
client-renderer share.

Desktop tip `b59eda42` validated sibling create (`wired_unclaimed`) + early-quit
revoke. Claim was not seen because WorldThread had not started (early quit /
`worldThreadPump` default off).

## Delivered

| Piece | Role |
| --- | --- |
| `GlShareDonorRegistry::shareSyncClaimState` | `not_wired` / `wired_unclaimed` / `wired_claimed` |
| `GlDevice::claimPendingShareSibling` | probe→createContext claim + MakeCurrent |
| `Runtime::claimShareSiblingOnWorldThread` | handoff even when `worldThreadPump=false` |
| `WorldServerThread::run` | always attempts claim after compute start |
| Logs | `SHARE_WITH sibling claimed on WorldThread` + registry status |
| Gates | `worldthread_claim_path_implemented`; activation still blocked |

## Gates (documented; still refuse activation)

| Gate | Meaning |
| --- | --- |
| `share_sync=path_wired` (admission) | In-tree sibling + claim path exist |
| `wired_unclaimed` → `wired_claimed` | Registry handoff states (not product activate) |
| `rendererShareSupported()=false` | Client renderer share stays unsupported |
| `contextRole≠RendererShared` | Role stays Inactive / WorldThreadHidden |
| `requestActivation` → blocked | `activation_blocked_pending_desktop_wired_claimed_validation` |
| DenseUint32 share | Refused (unchanged) |
| Independent review | Still required before any activation tip |
| Not cloud-safe | Live SHARE_WITH needs Desktop GL client |

## Compatibility

- Opt-in Application sibling still required (`STAR_WORLDGEN_COMPUTE_SHARE_RENDERER_CONTEXT=1`).
- Claim runs when a world `WorldServerThread` starts; no need for `worldThreadPump=true`
  just to observe `wired_claimed` (handoff-only then `stop` destroys claimed sibling).
- Without opt-in, no sibling → claim is a no-op; hidden-context path unchanged.

## Desktop validation

1. Tip ≥ this commit; RelWithDebInfo client (GUI ON, GL ON).
2. Opt-in env; isolated smoke storage (**not** `storage-instalaveis`).
3. Launch → expect sibling `wired_unclaimed` log (as tip `b59eda42`).
4. **Enter a world** (starts WorldServerThread) → expect log
   `SHARE_WITH sibling claimed` / `share_sync=wired_claimed` /
   `rendererShareSupported` stays false.
5. Leave world / quit **early** while window still responding.
   - Prefer early WM_CLOSE or clean leave-world; **avoid** late TitleScreen
     broad WM_CLOSE (known `0xC0000409` / `ucrtbase` also on Instalaveis).
6. Confirm claimed sibling destroyed via GlDevice shutdown notify (not
   Application “destroyed unclaimed”).
7. Report: `internal/h4-desktop-gl-share-worldthread-claim-2026-11-28.md`

## Next unlock

Superseded for Desktop validation by headless probe (no mouse):  
[headless handoff](sector-runtime-h4-gpu-m50-gl-share-headless-handoff-2026-11-28.md).  
GUI enter-world claim deferred; computer-use/mouse forbidden.

## Non-claims

Not share activation PASS. Not H4 **50%**. Not DenseUint32.
