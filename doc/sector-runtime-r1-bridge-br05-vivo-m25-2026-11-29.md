# R1-BRIDGE BR-05 vivo m25 — V1 scratch + V2 headless WST harness

Data: 29/11/2026 UTC. Branch `cursor/r1-br05-vivo-live-fix-b4a3` (fix pós Desktop FAIL).

Base: INT HEAD com tip vivo `e29d054f`. Project **ACEITA** manifesto BR-05 vivo.
V3 MP **OUT**. Sem wholesale. Painel **196 intacto**. DenseUint32 off.

## Entrega

| ID | API / teste |
| --- | --- |
| V1 FakeHost | `WorldRegionFakeScratchWorldHost` + `WorldRegionBr05VivoV1Driver` — scratch path lifecycle → capture → storeVersioned → consumeReadOnly |
| V1 Desktop | `WorldRegionLiveScratchWorldStorageHost` — `WorldStorage::loadSector` (metadata) + captureRegionalSnapshots |
| V2 FakeHost | `WorldRegionFakeHeadlessWstHost` + `WorldRegionBr05VivoV2Driver` — FakeWST ticks + interest/LoadShadow |
| V2 Desktop | `WorldRegionLiveHeadlessWstHost` — floating-dungeon `outpost` WorldTemplate + WorldServerThread::executeAction |
| gtest | `WorldRegionBr05VivoTest` — NoAssets FakeHost (não reabrir) |
| probe | `world_region_br05_vivo_probe` — Desktop assets + sandbox storageDir |

## Fix Desktop FAIL `e29d054f`

- V1: `loadDefaultSector` → `WorldStorage::loadSector` (metadata loadLevel ≠ None).
- V2: blank `WorldServer(Vec2U)` → `WorldTemplate(floatingDungeon outpost)` + surface `lastError`.

Filtro: `WorldRegionBr05VivoTest.*`

## Explicitamente fora

- V3 FakePeer / sockets MP
- Mouse / GUI / enter-world / Programs
- DenseUint32 / GPU re-probe
- Reopen REG/WT %

## Ready-for-integration

Tip SHA reportado ao Integrador após push.
