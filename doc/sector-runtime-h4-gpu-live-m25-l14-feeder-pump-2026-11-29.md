# H4 GPU live — L14 feeder pump (stage→sink→install)

**Date:** 2026-11-29  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**NoAssets / cloud-safe.** DenseUint32 refused. No Desktop re-probe.

## Delivered

| Flag / API | Default | Behavior |
| --- | --- | --- |
| `autoFeedLivePublish` | false | pump: staged Terrain/Biome → in-memory sink |
| `autoFeedLiveInstall` | false | pump: sink → LiveInstall when feeder context set |
| `setLiveInstallFeederContext` | inactive | non-owning host + backup + shadowVerdict |
| `feedStagedToLiveSink` / `feedLiveInstallFromSink` | — | explicit entry points |

never-on-diverge preserved. gtest: `M25LiveFeederPumpStageSinkInstall` PASS.
