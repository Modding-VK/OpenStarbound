# H0 G1 — Prefetch offers → L5-WS-shaped LiveInstall glue (draft)

**Date:** 2026-11-29  
**Base INT:** `28dcffe0`  
**Branch (local draft):** `cursor/h0-prefetch-l5ws-glue-013c`  
**Status:** **HOLD** tip/push — await Tip C absorb + Tracy tip-final  
**DenseUint32:** off · no H4 probe edit · no Build dispatch · no tip-docs-only

## Criteria

| ID | Proof |
| --- | --- |
| G1-OK | PrefetchPlan/Scenario offers → `materializeServerTileThenInstallLive` + `rollbackLiveInstall` FakeHost (WS-shaped cite) → `HARNESS_OK` |
| G1-MISS | Gates off / DenseUint32 / diverge → `HARNESS_MISS` |
| Cite L5-WS | Names `WorldStorageComputeLiveInstallHost` + `world_generation_l5_ws_live_install_probe`; does not edit H4 packs |
| ST-B/C | Prefetch path still `InstallToLive=false`; live only via L5 bridge |

## Surface

- `StarWorldGenerationPrefetchL5WsGlueHarness.hpp`
- gtest `WorldGenerationPrefetchL5WsGlueTest.*`
- Filter: `--gtest_filter=WorldGenerationPrefetchL5WsGlueTest.*`

## Out / HOLD

Tip/push until Tip C absorb + Tracy tip-final · Desktop Path B sample · DenseUint32 invent · Programs · tip-only-docs · Build Actions
