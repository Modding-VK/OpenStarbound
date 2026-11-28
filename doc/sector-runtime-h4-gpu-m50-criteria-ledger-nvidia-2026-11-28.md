# H4 GPU milestone-50 — criteria ledger (multi-vendor, no claim)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**H4 tip:** BaseTiles materialize limited (private BlockBiome) · INT `d8c5f3c5`  
**tip-final hold:** `@81809c0d` · share activation still BLOCKED  
**Desktop NVIDIA:** `509aaed0` / dual_context `462e2cbc`  
**Desktop AMD 2º vendor:** INT `e1938529` — store `internal/h4-desktop-gl-probe-amd-igpu-2026-11-28.md`  
**Milestone percentage:** **25%** — **not claimed as 50%**

## Contract ruling

NVIDIA-only did **not** authorize 50%. AMD iGPU evidence now satisfies the
**≥2º vendor** input for GPU-03/04. That does **not** by itself close H4 50%:
Project review remains required, and GPU-02 still has open gaps
(WorldStorage tile mapping / Desktop adopt evidence; renderer **activation**).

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
| Renderer↔compute **share** | PARTIAL — admission OK; **activation BLOCKED** | [blocked](sector-runtime-h4-gpu-m50-renderer-share-activation-blocked-2026-11-28.md); [admission](sector-runtime-h4-gpu-m50-renderer-share-admission-2026-11-28.md) |
| Limited live publish (in-memory sink) | PASS | tip `7a4d7140` |
| Live sector / tile / `generateQueue` adoption | PARTIAL — receipt API; Desktop RTX PASS | [sector adopt](sector-runtime-h4-gpu-m50-worldstorage-sector-adopt-2026-11-28.md); INT `81809c0d`; tilesMutated=0 |
| BaseTiles / tile **mapping** | PARTIAL — overlay plan | [basetiles mapping](sector-runtime-h4-gpu-m50-basetiles-mapping-limited-2026-11-28.md) |
| BaseTiles **materialize** | PARTIAL — private BlockBiome channel only | [materialize](sector-runtime-h4-gpu-m50-basetiles-materialize-limited-2026-11-28.md); full ServerTile still blocked |
| Measured GPU-05 transport cost | OPEN | heuristic only |
| Project review (harness ≠ setores/s) | **OPEN** — blocks 50% claim | SHA256s ready for review |

## 50% evaluation (NVIDIA + AMD)

| Question | Answer |
| --- | --- |
| Multi-driver input for GPU-03/04 closed? | **Yes** — two families, Equal, `gpu_faster=1` |
| Claim H4 / GPU-* **50%** now? | **No** |
| Why not | (1) Project review OPEN; (2) full ServerTile materialize + live install OPEN; (3) share activation BLOCKED; (4) harness ≠ setores/s |

Percentages stay **GPU-01…04 = 25%**, H4 phase **25%**, program **5,6%** until Project review decides otherwise.

## Next

1. Project review of NVIDIA + AMD SHA256 manifests  
2. Full ServerTile / live install (audited; Desktop RTX auth ≤ 2026-11-29) — not private channel tip  
3. Renderer share activation **only** after donor API + sync plan + review  
4. Optional: GPU-05 measured transport cost
