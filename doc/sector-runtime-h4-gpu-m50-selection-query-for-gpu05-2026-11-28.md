# H4 — selection query surface for H5 GPU-05

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**H4 milestone:** **50% claimed** (unchanged by this tip)  
**DenseUint32:** refused  
**Share default-on:** no  

## Why (cross-phase, H4-owned)

H5 GPU-05 needs a stable H4 API to:

1. turn Desktop/probe `GlTransportTiming` into a transport cost sample  
2. query CPU vs GPU with the existing hysteresis model  
3. call that query from `WorldGenerationComputeRuntime` while active  

This tip ships that surface only. It does **not** implement H5 selection
policy, profiles, render-deadline preemption, or GPU-05 acceptance.

## Delivered

| Piece | Role |
| --- | --- |
| `WorldGenerationComputeSelectionQuery` | `sampleFromGlTiming` / `ingestLastGlTiming` / `evaluate` / `query` |
| Runtime `queryBackendSelection` | active-runtime wrapper over Admission transport model |
| Gate marker | `gpu05_h4_selection_query_surface` |
| GTest | `SelectionQueryH4SurfaceForGpu05` |

## Non-claims

- Not H4 **75%**  
- Not GPU-05 acceptance / H5 edits  
- Not product share default-on  
- Not DenseUint32 invent  

## Consumer note (H5)

Prefer `SelectionQuery::evaluate` / Runtime `queryBackendSelection`. Do not
bypass into DenseUint32 kernels or invent share activation from this API.
