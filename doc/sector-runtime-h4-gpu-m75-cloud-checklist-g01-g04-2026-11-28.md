# H4 GPU m75 — cloud checklist G01→G04 (PASS; claim absorbed)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Bar:** Project-accepted m75 proposal  
**Cloud §6:** **PASS**  
**Claim 75%:** **CLAIMED** (auto with Desktop §6; see claim tip)  
**DenseUint32:** refused  
**Share:** opt-in default-off  

## Tip

Cloud-first material evidence for official m75 IDs:

| ID | Cloud evidence |
| --- | --- |
| G01-A/C/D | Runtime caps; stub probe `buildEnabled=false` + failureReason; fingerprintCapabilities stable |
| G01-B / G04-D | admit×2 → cancel one → stageReadyOpen stages 1 only |
| G02-A | `OwnerThreadRejectsForeignMutations` + `GlOwnerThreadAndFenceHarnessNonBlocking` |
| G02-B | `WorldThreadRuntimePumpRehearsalCloudSafe` + deferred pump harness |
| G02-C/D/E | dual-context role names; failContext→CPU redo stage; stagingSnapshot; live refuse |
| G03-A/B/D | Terrain/Biome exact CPU; empty refuse; 1 vs 32² fingerprints; divergent reproducer |
| G03-C | `SectorThroughputProductionShapedMeasuresSetoresPerS` (+ Desktop equal=1) |
| G03-E | **N/A** — Terrain/Biome prep kernels have no RNG stream |
| G04-A | compareShadowBatch Equal on closed 4-kernel set |
| G04-C | wrong fingerprint → `StaleIdentity` |
| T1–T4 | CPU fallback; DenseUint32 refuse; share off; cancel never live |
| §5 multiplayer negative | gate marker `remote_client_gpu_not_authoritative` |

## GTest

`WorldGenerationComputeTest.M75CloudChecklistG01ThroughG04` (+ Owner/Pump/Staging/SectorThroughput)  
Re-verified PASS before auto-claim.

## Gate markers (historical tip)

`m75_bar_accepted_checklist_open` · cloud then Desktop; claim tip updates narrative to claimed.
