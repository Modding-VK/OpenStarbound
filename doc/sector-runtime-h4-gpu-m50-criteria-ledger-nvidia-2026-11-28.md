# H4 GPU milestone-50 — criteria ledger (multi-vendor, no claim)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**H4 tip:** live-install gated `69b7fc8a` · INT `c6be2221`  
**tip-final hold:** `@81809c0d`  
**Milestone percentage:** **25%** — **not claimed as 50%**

## Contract ruling

Multi-driver PASS does **not** authorize 50%. Live install is **gated PASS**
(Desktop sandbox). Share activation is **BLOCKED**. Project review remains required.

## Criteria still OPEN / PARTIAL (blocks 50%)

| Criterion | Status | Notes |
| --- | --- | --- |
| Live BaseTiles / WorldStorage **install** | PARTIAL — **gated Desktop PASS** | tip `69b7fc8a`; store `h4-desktop-live-install-gated-2026-11-28.md` |
| Renderer↔compute **share activation** | **BLOCKED** | [blocked](sector-runtime-h4-gpu-m50-renderer-share-activation-blocked-2026-11-28.md) |
| Full ServerTile materialize | OPEN — **not advance** | private BlockBiome only |
| Measured GPU-05 transport / Desktop wall-clock | PARTIAL — Desktop PASS | tip `200a6b66`; store Desktop wall-clock PASS |
| Production-shaped **setores/s** | PARTIAL — harness tip | [throughput](sector-runtime-h4-gpu-m50-sector-throughput-2026-11-28.md); Desktop measure pending |
| Project review (harness ≠ setores/s) | **OPEN** | SHA256s ready |

## Criteria matrix (summary)

| Criterion | Status | Evidence |
| --- | --- | --- |
| CPU/GPU shadow Equal + gain (NVIDIA+AMD) | PASS | tips `509aaed0` / `e1938529` |
| ≥2º vendor | **PASS** | RTX 3050 + AMD iGPU |
| WorldThread + dual_context | PASS | `462e2cbc` / `e1938529` |
| Limited live publish sink | PASS | `7a4d7140` |
| Sector adopt receipt | PARTIAL / Desktop PASS | `81809c0d`; tilesMutated=0 |
| BaseTiles overlay mapping | PARTIAL | `fd8fe4fd` |
| BaseTiles private materialize | PARTIAL | `7db250dc` |
| Renderer share | PARTIAL; activation **BLOCKED** | `84d8e5a6` |
| Live install | PARTIAL gated Desktop **PASS** | `69b7fc8a` |
| GPU-05 transport cost | PARTIAL | model tip |
| Project review | **OPEN** | blocks claim |

## 50% evaluation

| Question | Answer |
| --- | --- |
| Claim H4 / GPU-* **50%** now? | **No** |
| Why not | Project review OPEN; share activation BLOCKED; Full ServerTile gap; setores/s OPEN |

Percentages stay **25%** until Project review decides otherwise.

## Next

1. Project review of manifests (primary unlock for 50%)  
2. Optional Desktop RTX: transport wall-clock samples (auth ≤ 2026-11-29)  
3. Share activation / Full ServerTile only after audited design + review  
**H4 idle** until a clear remaining criterion is authorized.  

