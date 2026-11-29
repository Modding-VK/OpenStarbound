# R1-BRIDGE BR-05 vivo m25 — V1 scratch + V2 headless WST harness

Data: 29/11/2026 UTC. Branch `cursor/r1-br05-vivo-harness-b4a3`.

Base: INT HEAD pós L7-D / FakeWST. Project **ACEITA** manifesto BR-05 vivo
(`internal/r1-br05-vivo-aceita-2026-11-29.md`). V3 MP **OUT**. Sem wholesale.
Painel **196 intacto**. DenseUint32 off.

## Entrega

| ID | API / teste |
| --- | --- |
| V1 FakeHost | `WorldRegionFakeScratchWorldHost` + `WorldRegionBr05VivoV1Driver` — scratch path lifecycle → capture → storeVersioned → consumeReadOnly |
| V1 Desktop | `WorldRegionLiveScratchWorldStorageHost` — real `.world` / WorldStorage::captureRegionalSnapshots |
| V2 FakeHost | `WorldRegionFakeHeadlessWstHost` + `WorldRegionBr05VivoV2Driver` — FakeWST ticks + interest/LoadShadow |
| V2 Desktop | `WorldRegionLiveHeadlessWstHost` — WorldServerThread::executeAction → update (sem start OS loop) + shadow interest |
| gtest | `WorldRegionBr05VivoTest` — NoAssets FakeHost |
| probe | `world_region_br05_vivo_probe` — Desktop assets + sandbox storageDir |

Filtro: `WorldRegionBr05VivoTest.*`

## Explicitamente fora

- V3 FakePeer / sockets MP
- Mouse / GUI / enter-world / Programs
- DenseUint32 / GPU re-probe
- Reopen REG/WT %

## Ready-for-integration

Tip SHA reportado ao Integrador após push.
