# H0 A2 residual R1 — wall-clock probe

Date: 2026-11-30. Tip `cursor/a2-r1-wallclock-probe-013c` base INT `a2e2068d`.

Closes Desktop `HARNESS_MISS_NO_PROBE` for residual R1 (wall-clock continuous A/B).

## Deliverable

- Probe: `world_generation_a2_r1_wallclock_probe` (All-DevOnly / dist).
- Harness: `StarWorldGenerationA2R1WallclockHarness.hpp`.
- Cloud: missing assets → `HARNESS_MISS_NO_ASSETS` exit 0 (no fake sps).
- Desktop ACEITA: Root `worldGenerationLookupSources` liveWork · `usedLive=1` ·
  `bothLive=1` · `runs≥2` · `token=HARNESS_OK` · DenseUint32 off.

## Out

NoAssets adapter as Ok · reopen A2 S2 · R2 terrestrial builder · tip-só-docs ·
storage-instalaveis / Programs · DenseUint32.

## Desktop

```text
world_generation_a2_r1_wallclock_probe.exe <assets> <scratch-storage> --runs=2
```
