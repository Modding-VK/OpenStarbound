# R1-BRIDGE BR-02 m25 — interest streaming harness

Data: 29/11/2026 UTC. Branch `cursor/r1-bridge-interest-stream-b4a3`.

Base INT HEAD confirmado: `2c934623` (fetch). Critério R1-BRIDGE **ACEITO**.
Tip material **m25** BR-02. Sem wholesale PR; branch fresca da INT.

## Entrega

| ID | API / teste |
| --- | --- |
| BR-02 | `WorldRegionInterestStreamingHarness` — batch → `noteInterest` / `releaseBatch` → `releaseInterest`; bridge read-only H1 `WorldGenerationRegionDemandBatch` (Ready / AdmittedOrReady) |
| gtest | `WorldRegionInterestStreamingHarnessTest` BR02A..F — NoAssets |

Filtro: `WorldRegionInterestStreamingHarnessTest.*`

Flags: `WritesWorldStorage=false`, `OpensSqlite=false`, `TouchesWorldServer=false`,
`RunsLiveStreaming=false`.

## Explicitamente fora

- BR-03 `captureRegionalSnapshots` vivo
- BR-04 config persistida (R2 já entregou `WorldRegionPersistedConfig` residual m25 — **não** reabrir aqui)
- BR-05 Desktop `.world` / WorldServerThread / MP
- Live DAG wait / Thread::yield streaming

## Coordenação

- H1 WT-03: consumo read-only de `RegionDemandBatch`; sem editar H1.
- R2: sem overlap neste tip (persist config já na INT via R2).
- Absorção: cherry-pick cirúrgico; tip-final HOLD fica com Integrator.

## Ready-for-integration

Reportar tip SHA ao coordinator quando tip empurrado (CI NoAssets do filtro em voo OK).
