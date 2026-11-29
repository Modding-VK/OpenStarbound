# H0 E5 — Prefetch offers → L5 FakeHost LiveInstall glue

**Date:** 2026-11-29  
**Base INT:** `d1fa5f07`  
**Trigger:** Integrator `HARNESS_MISS` Prefetch→live (`internal/e5-prefetch-live-install-harness-run-2026-11-29.md`)  
**DenseUint32:** off · no Desktop ST-E vivo neste tip · no Build dispatch · no tip-docs-only

## Criteria

| ID | Proof |
| --- | --- |
| E5-OK | PrefetchPlan/Scenario offers → `materializeServerTileThenInstallLive` + `rollbackLiveInstall` FakeHost → token `HARNESS_OK` |
| E5-MISS | Gates off / DenseUint32 / diverge → token `HARNESS_MISS` |
| Cite L5 | Reuses H4 Runtime L5 APIs; does not edit H4 packs |
| ST-B/C | Prefetch path still `InstallToLive=false`; live only via L5 bridge |

## Surface

- `StarWorldGenerationPrefetchL5LiveInstallHarness.hpp`
- gtest `WorldGenerationPrefetchL5LiveInstallTest.*`
- Filter: `--gtest_filter=WorldGenerationPrefetchL5LiveInstallTest.*`

## Out

Desktop ST-E sample · DenseUint32 invent · Programs · tip-only-docs · Build Actions
