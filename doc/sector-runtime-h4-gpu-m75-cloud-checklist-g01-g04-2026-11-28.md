# H4 GPU m75 — cloud checklist G01→G04 (no claim)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Bar:** Project-accepted `internal/h4-m75-criteria-proposal-2026-11-28.md`  
**Claim 75%:** **No** (checklist §6 still needs Desktop headless)  
**DenseUint32:** refused  
**Share:** opt-in default-off  

## Tip

Cloud-first material evidence for official m75 IDs:

| ID | Cloud evidence |
| --- | --- |
| G01-A/C/D | Runtime caps; stub probe `buildEnabled=false` + failureReason; fingerprintCapabilities stable |
| G01-B / G04-D | admit×2 → cancel one → stageReadyOpen stages 1 only |
| G02-C/D/E | dual-context role names; failContext→CPU redo stage; stagingSnapshot; live refuse |
| G03-A/B/D | Terrain/Biome exact CPU; empty refuse; 1 vs 32² fingerprints; divergent reproducer |
| G03-C | covered by existing SectorThroughput / prior equal paths (Desktop equal=1 still required) |
| G03-E | **N/A** — Terrain/Biome prep kernels have no RNG stream |
| G04-A | compareShadowBatch Equal on closed 4-kernel set |
| G04-C | wrong fingerprint → `StaleIdentity` |
| G04-B/E | Desktop / tip-final (not this tip) |
| T1–T4 | CPU fallback; DenseUint32 refuse; share off; cancel never live |
| §5 multiplayer negative | gate marker `remote_client_gpu_not_authoritative` |

## GTest

`WorldGenerationComputeTest.M75CloudChecklistG01ThroughG04`  
Filter: `--gtest_filter='WorldGenerationComputeTest.M75CloudChecklistG01ThroughG04'`

## Gate markers

`m75_bar_accepted_checklist_open` · `next=m75_cloud_then_desktop_headless`

## Next

Desktop headless (tip-final + Desktop): G01-C/D probe NVIDIA, G03-C equal=1,
G04-B multi-driver revalidation, T5 hashes — then Project may liberate CLAIM 75%.
