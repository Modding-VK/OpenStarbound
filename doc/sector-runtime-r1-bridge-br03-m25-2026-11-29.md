# R1-BRIDGE BR-03 m25 — regional snapshot shadow

Data: 29/11/2026 UTC. Branch `cursor/r1-bridge-regional-snapshot-b4a3`.

Base INT HEAD confirmado: `490ba9e3` (fetch; BR-02 absorvido). Critério
R1-BRIDGE **ACEITO** (BR-01..05). Tip material **m25** BR-03. Sem wholesale.

## Entrega

| ID | API / teste |
| --- | --- |
| BR-03 | `WorldRegionRegionalSnapshotShadow` — `captureRegion` / `captureRegionalSnapshots` espelhando `WorldStorage` sem SQLite; ledger versionado + `consumeReadOnly` por `WorldRegionOwnerIdentity`; LoadShadow opcional para `loadLevel` |
| gtest | `WorldRegionRegionalSnapshotShadowTest` BR03A..F — NoAssets |

Filtro: `WorldRegionRegionalSnapshotShadowTest.*`

Flags: `WritesWorldStorage=false`, `OpensSqlite=false`, `TouchesWorldServer=false`,
`LoadsWorldStorageTiles=false`.

## Explicitamente fora

- BR-04 config persistida (R2 residual já na INT)
- BR-05 Desktop `.world` / WorldServerThread / MP
- `WorldStorage::captureRegionalSnapshots` vivo / tileArray real

## Coordenação

- Reusa `WorldRegionSnapshot` / `WorldRegionObservation` / Coordinator (read-only schedule smoke).
- BR-01 LoadShadow opcional para tokens de loadLevel.
- Absorção: cherry-pick cirúrgico.

## Ready-for-integration

Tip SHA reportado ao coordinator após push.
