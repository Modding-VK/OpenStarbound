# H3 — PublicationLiveShadow (live-publish-shadow → 50%)

Data: 28/11/2026 UTC. Branch `cursor/h3-kernels-publication-9f77`.

[LivePublishBridge H1](sector-runtime-h1-live-publish-bridge-2026-11-28.md)
· [PublicationPass](sector-runtime-h3-publication-pass-2026-11-27.md)
· [Shadow integration](sector-runtime-h3-shadow-integration-2026-11-27.md)
· [Progressão](sector-runtime/progress.md)

## Objetivo

Consumir `apis_ready: live-publish-shadow` (H1, na INT) para fechar o caminho
sombra CPU-04…IO-05 → commit-prep sem WorldStorage. Eleva H3 **25→50%**
local; **sem claim 75%** / live-publish vivo.

## API

| Artefato | Papel |
| --- | --- |
| `WorldGenerationPublicationLiveShadowStage` | códigos StepDelta por kernel/MD/IO |
| `WorldGenerationPublicationLiveShadowHarness` | `publishStepDelta` / `publishConfirmedPass` / `refuseLiveDeferred` / `deliverIoAfterShadow` |

Importa `WorldGenerationPreparedSectorStore` + `WorldGenerationLivePublishBridge`
(H1). `LiveDeferred` → `LiveRefused`. `writesWorldStorage` sempre `false`.

## Contratos 25→50 (sombra local)

CPU-04, MD-02…05, WT-04, IO-02…05 — pipeline completo em sombra via
LivePublishBridge journal + IO unit pós-apply. 75% exige Desktop/live.

## Validação

`WorldGenerationPublicationLiveShadowTest.*` (4) + PreparedSector/LivePublishBridge
importados. Syntax-check; suite NoAssets completa via CI/vcpkg. Sem mouse.

## Frente

- Antes: 25% (10/40)
- Agora: **50%** (20/40)
- Sem claim 75%. Sem live WorldStorage.
