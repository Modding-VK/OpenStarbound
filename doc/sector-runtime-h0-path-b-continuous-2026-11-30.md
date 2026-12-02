# H0-PATH-B-CONTINUOUS — Prefetch→L5 same WorldStorage

**Tip:** Project GO Path-B-contínuo / ranking A1 @ INT `5b674bfb`  
**DenseUint32:** off

## Problem

Path B ACEITA (`5fe5e8ea`) composed Prefetch + L5 probes with Prefetch `wiped=1` — no continuous world across stages.

## Surface

| Piece | Role |
| --- | --- |
| `StarWorldGenerationPrefetchL5ContinuousHarness.hpp` | FakeHost continuous + driver |
| `world_generation_prefetch_l5_continuous_test.cpp` | cloud FakeHost OK / mid-wipe Miss / Dense Miss |
| `world_generation_prefetch_l5_continuous_probe.cpp` | Desktop LiveHost→`WorldStorageComputeLiveInstallHost` |

## Contract

- Prefetch drain BaseTiles (NewTerrain+StartupWarmup) → L5 install+rollback → `generationLevel` still BaseTiles  
- L5 offer set includes **HotRevisit**; continuous equality uses `offeredL5` (not `prefetched`) for install/rollback  
- Mid-wipe → `HARNESS_MISS` / `continuous=0`  
- Cites H4 L5 APIs; does **not** edit H4 probe or H2 PrefetchPlan

## OUT

DenseUint32 · mouse · Programs · tip só-docs · WorldServer entities (R1)
