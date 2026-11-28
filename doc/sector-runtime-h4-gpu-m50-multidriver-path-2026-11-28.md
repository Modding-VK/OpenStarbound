# H4 GPU milestone-50 — multi-driver path

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Milestone:** **25%** — **não claimar 50%** até review Project (2º vendor agora PASS).

## Evidência consumida

### Vendor 1 — NVIDIA

| Item | Valor |
| --- | --- |
| Host | Desktop V Pessoal — GeForce RTX 3050 |
| Driver / GL | 621.40 / 4.6 |
| Tips | `509aaed0` (gain), `462e2cbc` (dual_context) |
| `gain_pipeline` | `gpu_faster=1`, ratio ≈ 15–23 |
| Store | `internal/h4-desktop-gl-probe-gain-pipeline-2026-11-28.md` |

### Vendor 2 — AMD iGPU — **PASS**

| Item | Valor |
| --- | --- |
| Host | Desktop V Pessoal — Ryzen 5600G Radeon iGPU |
| Tip INT | **`e1938529`** |
| `gl: vendor` | `ATI Technologies Inc.` |
| `gl: renderer` | `AMD Radeon(TM) Graphics` |
| `gl: version` | `4.6.0 Core Profile Context 26.11.2.261109` |
| `gain_pipeline` | `gpu_faster=1`, ratio ≈ **2.707**, equal=1 |
| dual_context | WorldThreadHidden OK |
| RealGl* | 3 PASSED |
| Probe log | `h4-m50-gl-probe-amd-igpu-run.txt` · 66216 B · SHA256 `424F2A69D998C5E8094E92F8EF2A6C6CA88B3CCDFCD98F19283CEEF1B70876B3` |
| Contract log | `h4-m50-gl-contract-amd-igpu-run.txt` · 2262 B · SHA256 `4DE3E92F13F842EFD9EEF4CFD6A9893DD899CFB1086A20423857524CA590AD60` |
| Store | `internal/h4-desktop-gl-probe-amd-igpu-2026-11-28.md` |

Método: primary display temporário na AMD (HDMI APU); layout NVIDIA restaurado após probe.  
Ratio AMD ≠ NVIDIA — esperado; prova família/driver distinta, não throughput cruzado.

## Gate 50% (GPU-03/04)

| Item | Estado |
| --- | --- |
| ≥2º vendor | **PASS** (NVIDIA + AMD) |
| Project review SHA256 | **OPEN** |
| Harness ≠ setores/s produção | documentado |

## Não fazer

- Não claimar H4 **50%** só porque o 2º vendor passou
- Não retomar DenseUint32 horizontal
- Não tratar ratio 2.7 (AMD) ou 17–23 (NVIDIA) como throughput de setores/s

## Próximo

1. Project review dos manifests NVIDIA + AMD  
2. WorldStorage adopt só com Desktop+assets ([standby](sector-runtime-h4-gpu-m50-worldstorage-adopt-standby-2026-11-28.md))  
3. Atualizar [ledger](sector-runtime-h4-gpu-m50-criteria-ledger-nvidia-2026-11-28.md) se Project autorizar mudança de %
