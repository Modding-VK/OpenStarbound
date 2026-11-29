# R2 residual §2 — CLAIM persist_config m25

Data: 28/11/2026 UTC. Branch `cursor/r2-regional-persist-config-0a11`.

[gtest m25](sector-runtime-r2-persist-config-m25-2026-11-28.md)

## Claim residual

`persist_config_m25: true` (front-status). **Não** altera notas REG-03/04/05
nem o painel 196/196.

Preferência Project: auto-claim quando checklist C1–C6 verde.

## Evidência

| Item | Estado |
| --- | --- |
| `WorldRegionPersistedConfigShadow` | tip material |
| Filtro | `WorldRegionPersistedConfigTest.*` |
| C1–C6 | cobertos |
| WorldStorage / SQLite / performanceMode rename | **fora** |
| Tip R2 OpsM75 stale | **não** usado (branch fresco INT) |
