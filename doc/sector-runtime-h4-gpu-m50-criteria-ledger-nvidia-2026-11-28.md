# H4 GPU milestone-50 — criteria ledger (multi-vendor, no claim)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**H4 tip:** standby `3fd20f75` (docs follow)  
**Desktop NVIDIA:** `509aaed0` / dual_context `462e2cbc`  
**Desktop AMD 2º vendor:** INT `e1938529` — store `internal/h4-desktop-gl-probe-amd-igpu-2026-11-28.md`  
**Milestone percentage:** **25%** — **not claimed as 50%**

## Contract ruling

NVIDIA-only did **not** authorize 50%. AMD iGPU evidence now satisfies the
**≥2º vendor** input for GPU-03/04. That does **not** by itself close H4 50%:
Project review remains required, and GPU-02 still has open gaps
(WorldStorage adopt, renderer share).

## Criteria matrix

| Criterion | Status | Evidence |
| --- | --- | --- |
| CPU reference + shadow Equal | PASS | contract suite |
| Terrain/Biome GL shadow Equal (NVIDIA) | PASS | `509aaed0` / `462e2cbc` |
| Terrain/Biome GL shadow Equal (AMD) | PASS | `e1938529`; ATI/AMD Radeon Graphics GL 4.6 |
| `gain_pipeline` `gpu_faster=1` (NVIDIA) | PASS | ratio ~15–23 |
| `gain_pipeline` `gpu_faster=1` (AMD) | PASS | ratio ≈ **2.707**; probe SHA256 `424F2A69…` |
| WorldThread runtime + fence pump | PASS | tip `76ab0fa2`+ |
| Dual-context WorldThreadHidden (NVIDIA) | PASS | `462e2cbc`; SHA256 `9D52D121…` |
| Dual-context WorldThreadHidden (AMD) | PASS | `e1938529`; RealGl* 3 PASSED; contract SHA256 `4DE3E92F…` |
| ≥2º vendor / driver family | **PASS** | NVIDIA RTX 3050 + AMD Radeon iGPU |
| Renderer↔compute **share** | OPEN | `renderer_share=0` |
| Limited live publish (in-memory sink) | PASS | tip `7a4d7140` |
| Live sector / tile / `generateQueue` adoption | PARTIAL — receipt API (tiles never mutated) | [sector adopt](sector-runtime-h4-gpu-m50-worldstorage-sector-adopt-2026-11-28.md); Desktop probe pending |
| Measured GPU-05 transport cost | OPEN | heuristic only |
| Project review (harness ≠ setores/s) | **OPEN** — blocks 50% claim | SHA256s ready for review |

## 50% evaluation (NVIDIA + AMD)

| Question | Answer |
| --- | --- |
| Multi-driver input for GPU-03/04 closed? | **Yes** — two families, Equal, `gpu_faster=1` |
| Claim H4 / GPU-* **50%** now? | **No** |
| Why not | (1) Project review still OPEN per multidriver path; (2) GPU-02 WorldStorage adopt + renderer share OPEN; (3) harness gain ≠ production setores/s |

Percentages stay **GPU-01…04 = 25%**, H4 phase **25%**, program **5,6%** until Project review decides otherwise.

## Next

1. Project review of NVIDIA + AMD SHA256 manifests  
2. WorldStorage adopt only with Desktop assets + audited tip  
3. Renderer share later
