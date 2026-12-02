# H0 A2 residual R2 — LiveTerrestrial probe

Date: 2026-12-01. Tip `cursor/a2-r2-terrestrial-probe-013c` base INT `fa0e5a6a`.

Closes Desktop `HARNESS_MISS_NO_PROBE` for residual R2 (C2/C3/C4).

## Deliverable

- Probe: `world_generation_a2_r2_terrestrial_probe` (All-DevOnly / dist).
- Harness: `StarWorldGenerationA2R2TerrestrialHarness.hpp`.
- Cloud: missing assets → `HARNESS_MISS_NO_ASSETS` exit 0.
- Desktop ACEITA: `regions≥2` · `biome_or_layout_ok=1` · `usedLive=1` ·
  `gqDrainPasses≥2` · `token=HARNESS_OK` · DenseUint32 off.

## Out

S2 `--complete-entities` as Ok · R1 wallclock as Ok · NoAssets Ok · tip-só-docs ·
Programs / storage-instalaveis · DenseUint32 · reopen S2/R1.

## Desktop

```text
world_generation_a2_r2_terrestrial_probe.exe <assets> <scratch-storage>
```
