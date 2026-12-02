# H4 GPU live — M50-D H5 greppable Equal+Gpu log

**Date:** 2026-11-29  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Trigger:** Desktop BLOCKED_M50_D @ `8087fd32` (H5-A no Gpu in log; H5-B probe absent All-DevOnly)  
**DenseUint32:** refused · **No claim** in this tip

## Decision

| Option | Choice |
| --- | --- |
| Aceitar BLOCKED + documentar (sem tip) | **Não** — barra m50 ACEITA exige M50-D Equal GPU real |
| Tip: incluir `gl_compute_probe` no All-DevOnly | **Não** neste tip (packaging GL_ON; Dense noise; mais largo) |
| Tip mínimo: log greppável no gtest L7 | **Sim — READY** |

## Change

`L7ShadowEqualStageLiveInstall` prints:

```
L7_M50D shadowBackend=<CpuReference|GpuOpenGlCompute> verdict=<Equal|...> comparedValues=N
```

Gpu branch also appends `installVerdict=...`. Desktop H5-A greps: `L7_M50D` + `GpuOpenGlCompute` + `verdict=Equal` (PASS) or non-Equal (BLOCKED/refuse documented).

## Validation

- Filter: `WorldGenerationComputeTest.L7ShadowEqualStageLiveInstall`  
- Cloud stub: Cpu Equal line + Gpu non-Equal/refuse line still PASS test  
- Desktop GL-ON tip-final: Gpu `verdict=Equal` → M50-D H5-A PASS path  

## Non-goals

All-DevOnly probe packaging · materials · share-on · m50 claim (só após re-sample Desktop PASS)
