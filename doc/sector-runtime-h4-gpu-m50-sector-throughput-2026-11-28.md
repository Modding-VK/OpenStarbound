# H4 — production-shaped setores/s harness

**Date:** 2026-11-28 · Branch `cursor/h4-gpu-shadow-9f77`  
**Milestone:** 25% — **sem claim 50%** · **DenseUint32:** skipped  

## Why

Audit OPEN #9: gain/transport ≠ **setores/s produção**. Owner order: close
with a robust wall-clock harness + Desktop measure.

## Contract

| Unit | Definition |
| --- | --- |
| Sector | `WorldSectorSize²` = 1024 words |
| Stack | TerrainFieldMax2 → ClampU16 → BiomeIdBucket (`passes`) |
| Metric | `cpu_setores_per_s` / `gpu_setores_per_s` from batch wall-clock |
| Distinct from | gain_pipeline ratio; transport upload/fence/readback stages |

## Delivered

- `WorldGenerationComputeSectorThroughput`
- Probe `world_generation_sector_throughput_probe` (GL ON)
- Cloud: `SectorThroughputProductionShapedMeasuresSetoresPerS`

## Desktop

```
world_generation_sector_throughput_probe.exe [sectors=64] [passes=1] [warmup=2]
```

RTX. Report `internal/h4-desktop-sector-throughput-2026-11-28.md`.

## Non-claims

Not live WorldStorage. Not H4 **50%**. Not Full ServerTile / share activation.
