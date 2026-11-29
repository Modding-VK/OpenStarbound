# H4 — L5→WS live-install probe (G6 harness)

**Date:** 2026-11-29  
**Branch:** `cursor/h4-l5-ws-live-install-probe-5ae5`  
**Base INT:** `68f60e92` / `cursor/integration-sector-runtime-7342`  
**Auth:** Project HARNESS_MISS → tip H4  
**DenseUint32:** refused · **Share default-on:** no · **Mouse:** no · **Build dispatch:** Integrator tip-final only  

## Delivered

| Item | Detail |
| --- | --- |
| Probe | `world_generation_l5_ws_live_install_probe` |
| Bridge | `materializeServerTileThenInstallLive` + `WorldStorageComputeLiveInstallHost` |
| CMake | All-DevOnly path (mirror `live_publish_ws_install_probe`; not GL-gated) |
| Cloud | `WorldGenerationL5WsProbeContractTest.*` FakeHost refuse/install+rollback + target name |

### CLI

```
world_generation_l5_ws_live_install_probe <assetDir> <storageDir> <backupDir>
  [--create-backup] [--rollback] [--wipe]
  [--refuse-no-backup] [--refuse-diverge] [--refuse-dense]
```

Unknown flag → `FAIL` EXIT 2. Install path requires backup dir (`--create-backup`).

## Explicitly not in this tip

- BaseTiles `LiveInstall` path (`live_install_probe`)  
- `WsOsHost` / LivePublish / PreparedSector  
- Permanent product `liveInstallLimited`  
- `progress.md` / other-front checklists  
- Claim residual L5-WS Desktop sample  

## Validation

- Cloud: `--gtest_filter=WorldGenerationL5WsProbeContractTest.*`  
- Desktop (post tip-final): L5-WS-A…E per ACEITA draft  

## Next

Integrator absorb → tip-final All-DevOnly → Desktop sample under ACEITA.
