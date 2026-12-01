# H5 TD-06b / A6 — NoAssets EP ↔ Tracy CSV correlator

**Date:** 2026-12-01 UTC. Branch `cursor/h5-a6-td06b-ep-tracy-corr-d428`.  
Base INT `fca0ecab` · GO A6 pós ACEITA_A5 · DenseUint32 **OFF**.

## Purpose

Cloud-safe digest bridge correlating ExplorationProfile **session cite** with Tracy
CSV/Z1 **cite** (TD-01 envelope zone set). Complements Desktop TD-06 ACEITA
(same-session EP↔CSV) without requiring Desktop captures in CI.

## Artifacts

- `StarWorldGenerationH5Td06EpTracyCorrNoAssets.hpp` — compose + OUT flags
- `world_generation_h5_td06_ep_tracy_corr_m25_test.cpp` — gtest NoAssets

## Compatibility

- Does **not** flip Tracy on Normal builds.
- Does **not** sole-proof VAL-03/L5 (`correlationNotSoleProof=true`).
- Does **not** reopen Desktop TD-06 ACEITA or require `.tracy`/JSONL in git.
- DenseUint32 remains OFF.

## OUT

Tip-só-docs · Build/tip-final dispatch by H5 · Programs/Menu · mouse · GPU-05 live
publish · TD-07/08.

## Evidence

gtest filter `WorldGenerationH5Td06EpTracyCorrM25Test.*` on cloud NoAssets path.
