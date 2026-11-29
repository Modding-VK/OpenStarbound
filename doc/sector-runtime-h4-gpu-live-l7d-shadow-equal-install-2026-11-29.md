# H4 GPU live — L7-D Equal→stage→live install (cloud-safe)

**Date:** 2026-11-29  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Scope:** L7-D only (L7-A/B/C already ACEITA / tip-final). DenseUint32 refused.  
**No** Programs retarget · **no** `storage-instalaveis` · **no** share default-on.

## Delivered

| API / harness | Default | Behavior |
| --- | --- | --- |
| `installLiveAfterShadowEqual` | caller opts livePublish+liveInstall | `compareShadow` → only on **Equal** → admit→stage→sink→LiveInstall |
| `lastShadowEqualReport` | empty until call | observation for Desktop/CI |
| gtest `L7ShadowEqualStageLiveInstall` | — | Cpu↔Cpu Equal install+rollback; Gpu shadow Equal-or-refuse; DenseUint32/NoHost refuse |

Cloud path uses **CpuReference vs CpuReference** (Equal) to prove the WorldThread gate without GL.  
Desktop GL-ON tip-final: same API with `shadowBackend=GpuOpenGlCompute` — install only when shadow Equal.

## never-on-diverge

Non-Equal / ShadowUnavailable → `RefusedShadowDiverged` (no host mutation).  
Kernel ≠ `BiomeIdBucket` → `RefusedKernel` before shadow.

## Explicitly not in this tip

- L7-A/B/C re-runs (already ACEITA)  
- Adapter GPU re-probe / Path C product share  
- EnvBiome materials/liquid · ServerTile live (L5)  
- Permanent `liveInstallLimited` in product config  

## Validation

- Local/CI: `WorldGenerationComputeTest.L7ShadowEqualStageLiveInstall`  
- Desktop (após tip-final absorb): mesmo filtro no testbed; cite Equal GPU real no `lastShadowEqualReport` quando GL-ON  

## Next

Integrator absorb → tip-final → Desktop executa sample L7-D zero-mouse.
