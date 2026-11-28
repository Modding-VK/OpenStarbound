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
| Live BaseTiles / WorldStorage **install** | PARTIAL — **gated Desktop PASS** | tip `69b7fc8a`; store Desktop gated PASS |
| Renderer↔compute **share activation** | **BLOCKED** — SHARE_WITH path wired; Desktop validation OPEN | [sync](sector-runtime-h4-gpu-m50-gl-share-with-makecurrent-sync-2026-11-28.md); next=Desktop validate then review activation |
| Full ServerTile materialize | PARTIAL — **private safe** | [private](sector-runtime-h4-gpu-m50-servertile-materialize-private-2026-11-28.md); merge-from-base; semanticComplete=false |
| Measured GPU-05 transport / Desktop wall-clock | PARTIAL — Desktop PASS | tip `200a6b66` |
| Production-shaped **setores/s** | PARTIAL — Desktop PASS | tip `01b32e10`; ~13k gpu setores/s; store Desktop measure |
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
| Full ServerTile private array | PARTIAL | Gap 2 tip (merge-from-base) |
| Renderer share | PARTIAL; activation **BLOCKED** | `84d8e5a6` |
| Live install | PARTIAL gated Desktop **PASS** | `69b7fc8a` |
| setores/s production-shaped | PARTIAL Desktop **PASS** | `01b32e10` |
| GPU-05 transport cost | PARTIAL | model + wall-clock |
| Project review | **OPEN** | blocks claim |

## 50% evaluation

| Question | Answer |
| --- | --- |
| Claim H4 / GPU-* **50%** now? | **No** |
| Why not | Project review OPEN; share activation BLOCKED; ServerTile semanticComplete=false |

Percentages stay **25%** until Project review decides otherwise.

## Next

1. Gap 3: share activation design audit (donor/sync) — tip só se path seguro  
2. Project review of manifests  
**Sem claim 50%.**  


