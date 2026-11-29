# R2 residual §2 m50 — FakeStorage sector-set remount

Data: 29/11/2026 UTC. Branch `cursor/r2-persist-config-sectors-0a11`
(base INT `83e9b687`).

[m25](sector-runtime-r2-persist-config-m25-2026-11-28.md) · residual §2

## Barra ACEITA (C1–C4)

| ID | Entrega |
| --- | --- |
| C1 | `WorldRegionFakeStorage::installedSectors()` (ordenado x,y) |
| C2 | Snapshot PersistedConfig **v2** com lista `Vec2U` + count coerente; round-trip |
| C3 | `restore` reinsere setores antes de `seal`; sealed → `SealedCannotRemount` |
| C4 | Flags cloud-safe inalteradas |

Filtro: `WorldRegionPersistedConfigTest.*`  
Sem WorldStorage / SQLite / Desktop / MP / tip OpsM75 stale.

## Validação

`g++ -std=c++17 -fsyntax-only` TUs OK no cloud.
