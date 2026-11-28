# H4 GPU milestone-50 — GPU-05 transport cost model (limited)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Base INT:** `f5c116fd`  
**Milestone:** **25%** (not claimed)  
**DenseUint32:** refused by preparation admission  

## Why this tip (not live install)

Live WorldStorage install is **BLOCKED** (see companion report). Highest-impact
**safe** open criterion: measured/estimated transport cost for backend choice
(GPU-05 ledger row).

## Delivered

| Piece | Role |
| --- | --- |
| `WorldGenerationComputeTransportCostModel` | estimate + record measured samples |
| `chooseBackend` | CPU vs GPU with transport-inclusive hysteresis |
| Admission wiring | `recordTransportSample` / model-backed `selectBackend` |
| Reasons | `gpu_measured_transport` / `cpu_estimated_transport` / … |

## Cloud

- `TransportCostModelMeasuredSampleRoutesGpu`  
- Updated `PreparationAdmissionStagesWithoutLiveApply`  
- Full `WorldGenerationComputeTest.*`

## Non-claims

- Not calibrated Desktop wall-clock / setores/s  
- Not GPU-05 acceptance / H4 **50%**  
- Not live tile install  

## Desktop (optional later)

Auth ≤ 2026-11-29: record real upload/dispatch/fence/readback us on RTX into
`recordTransportSample` — does not require live install.
