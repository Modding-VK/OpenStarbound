# H4 GPU M50 — LiveInstall optional EnvironmentBiome

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Claim 50%:** **No** (independent of Project review)  
**DenseUint32:** refused  

## Tip

Gated live install may optionally apply `environmentBiomeChannel` alongside the
required `blockBiomeChannel` (same size). Host snapshots/restores both when
present. Block-only path unchanged for compatibility.

## Evidence

- GTest LiveInstall block-only + Block+Env rollback
- WorldStorage host env biome methods
- Probe passes both private BaseTiles channels
- Gate marker `live_install_optional_env_biome`; next remains Project review

## Tip-final

HOLD until Build `46178157858` terminal → Integrator 1 Build @ INT `af1efad8`
(then this tip after merge).
