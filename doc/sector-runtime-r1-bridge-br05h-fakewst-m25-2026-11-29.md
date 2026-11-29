# R1-BRIDGE BR-05-H m25 — FakeWST / shadow harness (zero-mouse)

Data: 29/11/2026 UTC. Branch `cursor/br05-fakewst-shadow-harness-bbcc`.

Base: `2059decd` (H0 streaming-real m25 claim after tip-final `46205308556` /
Desktop STR-E/F PASS). Critério R1-BRIDGE **ACEITO** (BR-01..05). Tip material
**m25 harness** BR-05-H. Sem wholesale. Denominador painel **196 intacto**.

## Entrega

| ID | API / teste |
| --- | --- |
| BR-05-H | `WorldRegionFakeWorldServerThread` — tick sintético FakeInterest → `noteInterest` → LoadShadow promote → `captureRegionalSnapshots` → `storeVersioned` → `consumeReadOnly` por dona ativa |
| gtest | `WorldRegionFakeWorldServerThreadTest` BR05H_A..D — NoAssets |

Filtro: `WorldRegionFakeWorldServerThreadTest.*`

Flags: `WritesWorldStorage=false`, `OpensSqlite=false`, `TouchesWorldServer=false`,
`ConstructsWorldServerThread=false`, `OpensMultiplayer=false`, `RequiresGui=false`.

## Explicitamente fora (BR-05 vivo / Desktop)

- Write `.world` / SQLite real
- `WorldServerThread` legado vivo / GUI / mouse / enter-world
- Multiplayer sockets
- Re-probe GPU / DenseUint32
- Reopen painel REG/WT % (já 100%)

## Coordenação

- Reusa BR-01 `WorldRegionStorageLoadShadow`, BR-02 `WorldRegionInterestStreamingHarness`,
  BR-03 `WorldRegionRegionalSnapshotShadow`, WT-05 `WorldRegionRuntimeCoordinator`.
- Dono tip: Desktop+R1 (harness headless). Absorção: cherry-pick cirúrgico INT.
- Sample Desktop das superfícies vivas restantes → manifesto separado (não este tip).

## Ready-for-integration

Tip SHA reportado ao coordinator após push.
