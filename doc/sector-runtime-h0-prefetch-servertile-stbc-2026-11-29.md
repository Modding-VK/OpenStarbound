# H0 Prefetch → ServerTile ST-B/C (cloud FakeHost)

**Date:** 2026-11-29  
**Tip pin base:** INT `488fdc2d` · All-DevOnly `15300507022`  
**ACEITA:** ST-B/C READY (`H0-PREFETCH-SERVERTILE` fase 1)  
**DenseUint32:** off · no Desktop ST-D/E · no install-to-live

## Criteria

| ID | Proof |
| --- | --- |
| ST-A | Cite existing `ServerTileMaterialize*` Compute gtests |
| ST-B | PrefetchPlan/Scenario → plan-only ServerTile offers; Saved skipped; `writesWorldStorage=false` |
| ST-C | Fake BaseTiles Prefetch path → `materialize` private ServerTile sector; Hot idempotent |

## Surface

- `StarWorldGenerationPrefetchServerTileHarness.hpp`
- gtest `WorldGenerationPrefetchServerTileTest.*`
- Reuses PrefetchWsVivo steps + `WorldGenerationComputeServerTileMaterialize` (BiomeIdBucket Fake publication)

## Out

Desktop ST-D/E · LiveWorldStorage · DenseUint32 · Programs · tip-only-docs
