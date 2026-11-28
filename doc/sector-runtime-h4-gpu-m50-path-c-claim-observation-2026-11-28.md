# H4 GPU M50 — Path C WorldServerThread claim observability

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Claim 50%:** **No**  
**Mouse/GUI automation:** forbidden  
**RendererShared:** not used  
**DenseUint32 share:** refused  

## Objective

Make Path C (SHARE_WITH claim on `WorldServerThread`) observable without client
GUI or mouse: queryable observation + source tag after each claim attempt.

## Contract

| API | Values / role |
| --- | --- |
| `ShareClaimSource` | `HandoffOrProbe` · `WorldServerThread` |
| `lastShareClaimObservation()` | `none` · `already_wired` · `claimed_handoff` · `claimed_worldserver` · `failed` |
| `lastShareClaimSourceName()` | `handoff_or_probe` · `worldserver` · `none` |
| `WorldServerThread` | calls claim with `ShareClaimSource::WorldServerThread` |

Does **not** activate product share beyond existing opt-in ∧ claimed rules.
Does **not** claim H4 50%.

## Evidence (cloud)

- GTest `PathCWorldServerThreadClaimObservation` (stub: `none`/`failed` + `worldserver`)
- GTest `WorldThreadClaimApiGatedNoActivation` records `handoff_or_probe`
- Gate string includes `path_c_claim_observation_queryable`
- Next gate marker: `next=desktop_live_install_no_mouse_evidence`

## Evidence (Desktop / headless probe)

`runShareWithWorldThreadClaimHandoff` prints:

1. after handoff claim: `obs=claimed_handoff source=handoff_or_probe`
2. Path C tag pass: `obs=already_wired source=worldserver`

No mouse. Live-install remains a separate Desktop evidence track.

## Limitations

- Stub builds cannot reach `claimed_worldserver` (needs live GL sibling claim).
- Product `rendererShareSupported` still opt-in gated.
- Live BaseTiles install + Project review still OPEN for 50%.
