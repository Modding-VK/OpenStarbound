# H4 GPU milestone-50 — criteria ledger (multi-vendor, no claim)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**H4 tip:** GPU-05 transport cost model · INT `f5c116fd`  
**tip-final hold:** `@81809c0d`  
**Milestone percentage:** **25%** — **not claimed as 50%**

## Contract ruling

Multi-driver PASS does **not** authorize 50%. Live WorldStorage install is
**BLOCKED**. Share activation is **BLOCKED**. Project review remains required.

## Criteria still OPEN / PARTIAL (blocks 50%)

| Criterion | Status | Notes |
| --- | --- | --- |
| Live BaseTiles / WorldStorage **install** | PARTIAL — **gated** (backup+rollback; Owner auth) | [gated](sector-runtime-h4-gpu-m50-live-install-gated-2026-11-28.md); Desktop probe pending |
| Renderer↔compute **share activation** | **BLOCKED** | [blocked](sector-runtime-h4-gpu-m50-renderer-share-activation-blocked-2026-11-28.md) |
| Full ServerTile materialize | OPEN | private BlockBiome only ([materialize](sector-runtime-h4-gpu-m50-basetiles-materialize-limited-2026-11-28.md)) |
| Measured GPU-05 transport / Desktop wall-clock | PARTIAL | [transport model](sector-runtime-h4-gpu-m50-gpu05-transport-cost-2026-11-28.md); setores/s still OPEN |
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
| Live install | **BLOCKED** | this tip companion |
| GPU-05 transport cost | PARTIAL | this tip |
| Project review | **OPEN** | blocks claim |

## 50% evaluation

| Question | Answer |
| --- | --- |
| Claim H4 / GPU-* **50%** now? | **No** |
| Why not | Project review OPEN; live install BLOCKED; share activation BLOCKED; setores/s OPEN |

Percentages stay **25%** until Project review decides otherwise.

## Next

1. Project review of manifests  
2. Optional Desktop RTX: record real transport samples (auth ≤ 2026-11-29) — no live install  
3. Live install / share activation only after audited tips + review  
