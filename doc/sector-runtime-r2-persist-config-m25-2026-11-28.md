# R2 residual §2 m25 — WorldRegionPersistedConfigShadow

Data: 28/11/2026 UTC. Branch `cursor/r2-regional-persist-config-0a11`
(base INT `0628775f`).

[Progressão](sector-runtime/progress.md) · residual §2 (painel 196/196 intacto)

## Barra ACEITA

Sombra in-memory de knobs regionais: capture / serialize(ByteArray) / clear /
restore. Sem WorldStorage, SQLite, `.world`, rename de `performanceMode` ou
ativação regional por string. Tip fresco desde INT — sem merge wholesale tip
R2 OpsM75 stale.

## Entrega

| ID | Cobertura |
| --- | --- |
| C1/C5 | `capture` desde `WorldRegionRuntimeCoordinator` + geometry fingerprint |
| C2 | Round-trip serialize → clear → `loadSerialized` |
| C3 | Restore recusa sem checkpoint boundary; frontier instável |
| C4 | Flags `WritesWorldStorage` / `OpensSqlite` / `RenamesPerformanceMode` / `ActivatesFromPerformanceModeString` = false |
| C6 | Sem dependência OpsM75 tip stale |

API: `StarWorldRegionPersistedConfig.hpp`  
Filtro: `WorldRegionPersistedConfigTest.*`

## Validação

`g++ -std=c++17 -fsyntax-only` dos TUs OK no cloud.
