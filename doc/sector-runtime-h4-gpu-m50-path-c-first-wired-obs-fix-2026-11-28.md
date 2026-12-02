# H4 GPU M50 — Path C first-wired observation fix

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Claim 50%:** **No**  
**Mouse/GUI:** forbidden · **RendererShared:** not used · **DenseUint32:** refused  

## Problem (Desktop PATH_C_SMOKE_FAIL)

On tip-final `de0dcc41`, `startOnWorldThread` → createContext already claimed the
SHARE_WITH sibling **without** setting `lastShareClaimObservation`. The following
`claimShareSiblingOnWorldThread(HandoffOrProbe)` saw `shareSyncWired()` and wrote
`already_wired`, so probe expected `claimed_handoff` failed and `path_c_obs` never ran.

## Fix

When already wired and previous observation is `none` (or null), the first
`claimShareSibling*` records `claimed_handoff` / `claimed_worldserver` for the
source. Only later calls (obs already set) become `already_wired`.

API: `shareClaimObservationWhenAlreadyWired(source, previousObservation)`.

## Evidence

- GTest `PathCFirstWiredClaimRecordsClaimedNotAlreadyWired`
- Existing Path C + claim gated tests
- Probe order unchanged: expect `claimed_handoff` then Path C `already_wired/worldserver`

## Next

Desktop Path C smoke **retry** on tip that includes this fix (no mouse).
Not H4 50%.
