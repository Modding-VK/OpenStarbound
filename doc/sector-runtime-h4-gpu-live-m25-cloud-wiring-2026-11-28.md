# H4 GPU live m25 — cloud wiring (Runtime ↔ LiveInstall)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Axis:** GPU live m25 (parallel; does **not** reopen GPU-01…04 100%)  
**Desktop enable:** **No** (this tip)  
**DenseUint32:** refused  
**Share default-on:** no  

## Delivered

| Piece | Behavior |
| --- | --- |
| `Options::liveInstallLimited` | default **false**; config key same name |
| Runtime owns `WorldGenerationComputeLiveInstall` | accessor `liveInstall()` |
| `installLiveFromPublication` | bridge BiomeIdBucket → BlockBiome; calls LiveInstall |
| never-on-diverge | `shadowVerdict != Equal` → `RefusedShadowDiverged` |
| bridge refuse | wrong shape → `RefusedBridge` |
| DenseUint32 | `RefusedKernel` via publication kernel check |
| FakeHost gtest | `M25GpuLiveCloudWiringFakeHost` PASS |

## Non-claims

- Not GPU live m25 **claim** (checklist incomplete until optional Desktop manifesto)  
- Not Desktop LiveInstall enable / Instalaveis  
- Not share default-on / materials invent  

## Next

1. Integrator absorb + tip-final Build cycle  
2. Optional Desktop manifesto for GL-C WorldStorage  
3. Auto-claim m25 when § verde  

Plan: store `internal/h4-m25-gpu-live-plan-after-streaming-2026-11-28.md`
