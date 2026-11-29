# H4 GPU live — L5 ServerTileMaterialize→LiveInstall

**Date:** 2026-11-29  
**Branch tip:** `cursor/h4-l5-servertile-liveinstall-026a`  
**Base INT:** `b9fe89fd` / `cursor/integration-sector-runtime-7342`  
**Scope:** L5 bridge only. DenseUint32 refused.  
**No** Programs retarget · **no** `storage-instalaveis` · **no** share default-on · **no** Build dispatch · **zero mouse**.

## Delivered

| API / harness | Default | Behavior |
| --- | --- | --- |
| `bridgeChannelsForLiveInstall` | static | private ServerTile → BlockBiome + EnvBiome lists (32²) |
| `materializeServerTileThenInstallLive` | both gates off | Equal → private materialize semanticComplete → LiveInstall Block+Env |
| gtest `L5ServerTileMaterializeThenLiveInstall` | — | FakeHost install+rollback; DenseUint32/diverge/disabled/NoHost refuse |

`materializeServerTilePrivate` / materialize offer still **always** refuse `requestInstallToLive`.  
L5 is the **only** gated Runtime path from private ServerTile channels to LiveInstall.

## never-on-diverge

Non-equal shadow → `RefusedShadowDiverged` (no host mutation).  
Kernel ≠ `BiomeIdBucket` → `RefusedKernel`.  
Both `serverTileMaterializeLimited` and `liveInstallLimited` required.

## Explicitly not in this tip

- Materials/collision/liquid invent from TerrainField / DenseUint32  
- Permanent product `liveInstallLimited` / Desktop enable  
- Adapter GPU re-probe / Path C share  
- Build Actions dispatch  

## Validation

- Local/CI: `WorldGenerationComputeTest.L5ServerTileMaterializeThenLiveInstall`  
- Integrator absorbs into INT; **do not** dispatch Build from this tip  

## Next

Integrator absorb → tip-final ledger; Desktop only if Project asks a vivo sample later.
