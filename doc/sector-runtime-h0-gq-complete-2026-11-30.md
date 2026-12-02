# H0-GQ-COMPLETE — Prefetch generateQueue → Complete metadata

**Date:** 2026-11-30  
**Base INT:** `571dbbe9`  
**Branch:** `cursor/h0-gq-complete-571dbbe9-013c`  
**DenseUint32:** off · zero mouse · no Programs · no tip-docs-only · no H4/R1 edits

## Criteria

| ID | Proof |
| --- | --- |
| GQ-OK | FakeHost `runToLevel(Complete)` → `completeReached==seedable` · `entitiesSeen==0` · `HARNESS_OK` |
| GQ-MISS | `forceDenseUint32Miss` → `HARNESS_MISS` |
| Live | ProgressiveFacade + `activateSector` / `queueSectorActivation`; `generationLevel` maps to Complete; **entities=0 documented** (no WorldServer) |
| Compat | Default probe path remains BaseTiles (Path B bit-compat) |

## Surface

- `StarWorldGenerationPrefetchWsVivoHarness.hpp` — levels + `runToLevel` + tokens
- `StarWorldGenerationPrefetchWsVivoWorldStorageHost.hpp` — ProgressiveFacade + `queueActivation`
- Probe: `--target-complete` · `--no-wipe`
- gtest: `WorldGenerationPrefetchWsVivoTest.*`

## OUT

WorldGenerator/WorldServer entities · H4 L5 probe · tip-final Build (Integrador) · DenseUint32 · tip só-docs
