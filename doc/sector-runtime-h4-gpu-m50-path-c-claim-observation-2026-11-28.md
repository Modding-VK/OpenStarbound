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
- Follow-up fix: first wired+obs==none → `claimed_*` ([doc](sector-runtime-h4-gpu-m50-path-c-first-wired-obs-fix-2026-11-28.md))
- Next: Desktop Path C smoke **retry** after that fix (no mouse)

## Evidence (Desktop / headless probe)

`runShareWithWorldThreadClaimHandoff` prints:

1. after handoff claim: `obs=claimed_handoff source=handoff_or_probe`
2. Path C tag pass: `obs=already_wired source=worldserver`

No mouse. Tip-final installer LIVE INSTALL Desktop PASS (`de0dcc41` /
`46172682824`); pós-install Path C smoke still requested from Desktop.

## Limitations

- Stub builds cannot reach `claimed_worldserver` (needs live GL sibling claim).
- Product `rendererShareSupported` still opt-in gated.
- Project review + ServerTile semanticComplete still OPEN for 50%.
