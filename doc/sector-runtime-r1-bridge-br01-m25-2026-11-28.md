# R1-BRIDGE BR-01 m25 — FakeStorage ↔ SectorLoadLevel shadow

Data: 28/11/2026 UTC. Branch `cursor/r1-bridge-load-shadow-b4a3` (base INT).

Critério **R1-BRIDGE ACEITO** (autonomia Project). Tip material **m25** no menor
BR cloud-safe. Sem wholesale do tip R1 antigo; branch fresca a partir de
`cursor/integration-sector-runtime-7342`.

## Entrega

| ID | API / teste |
| --- | --- |
| BR-01 | `WorldRegionStorageLoadShadow` — tokens `WorldRegionSectorLoadLevel` alinhados a `SectorLoadLevel` (None/Tiles/Entities/Loaded); gate via `WorldRegionFakeStorage`; flags `WritesWorldStorage=false` / `OpensSqlite=false` (paridade H2 IO-01) |
| gtest | `WorldRegionStorageLoadShadowTest` BR01A..E — NoAssets |

Filtro: `WorldRegionStorageLoadShadowTest.*`

## Explicitamente fora deste tip

- BR-02 noteInterest streaming harness
- BR-03 `captureRegionalSnapshots` vivo
- BR-04 config regional persistida (overlap R2 residual §2 — **não tocado**; R2 claim100 fechado)
- BR-05 `.world` / WorldServerThread / MP (Desktop)

## Coordenação

- R2: sem overlap de configs neste tip (BR-01 só load-level tokens).
- H2 IO-01: contrato read-only (`WorldGenerationFakeStorage` flags); sem editar H2.
- Absorção INT: tip cirúrgico (header + teste + CMake + doc); **sem** merge wholesale R1.

## Ready-for-integration

Reportar tip SHA no front-status / coordinator quando CI NoAssets do filtro BR-01
PASS (ou compile smoke + tip empurrado se CI ainda em voo).
