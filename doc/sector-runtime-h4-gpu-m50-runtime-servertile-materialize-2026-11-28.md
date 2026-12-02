# H4 GPU M50 — Runtime ServerTile materialize wiring

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Claim 50%:** **No** (independent of Project review)  
**DenseUint32:** refused  

## Tip

Wire private ServerTile materialize into `WorldGenerationComputeRuntime`:

- Option `serverTileMaterializeLimited` (config + Options, default off)
- Accessors `serverTileMaterialize()`
- `materializeServerTilePrivate(offer)` while active; refuse when inactive
- Clear/disable on `stopOnWorldThread`

Does not invent `semanticComplete`. Does not live-install.

## Evidence

- GTest `RuntimeServerTileMaterializePrivateWiring`
- Gate marker `runtime_servertile_materialize_wired`
- Project review remains `next=awaiting_project_review_for_m50`

## Tip-final note

HOLD until Build `46178157858` terminal; Integrator schedules 1 Build @ INT `796413ff`
(plus this tip after merge).
