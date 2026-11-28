# H1 — LivePublishBridge cloud-safe (PreparedSector → commit-prep)

Data: 28/11/2026 UTC. Branch `cursor/h1-graph-cpu-9f77`.

[Stage path](sector-runtime-h1-prepared-stage-path-2026-11-28.md)
· [Prepared sector](sector-runtime-h1-prepared-sector-2026-11-27.md)
· [Progressão](sector-runtime/progress.md)

## Objetivo

Desbloquear o caminho **shadow→vivo** de install/live-publish sem editar H3
e sem escrever WorldStorage no cloud: commit-prep sobre slots `stageHandoff`.

## API

| Artefato | Papel |
| --- | --- |
| `WorldGenerationLivePublishMode` | `Shadow` (default) / `LiveDeferred` (recusado) |
| `WorldGenerationLivePublishIntent` | path + payload + token; `writesWorldStorage=false` |
| `WorldGenerationLivePublishBridge` | `prepareFromStaged` / `stageAndPrepare` / `applyShadow` |

`LiveDeferred` → `LiveRefused` (sem write). `applyShadow` só aceita Shadow
Prepared e grava journal sombra.

## Relação com H3

H3 `waits_on: live-publish` (vivo). Esta fatia expõe
**`live-publish-shadow`** — predecessor cloud-safe. Não claim `live-publish`
até Desktop/install autoritativo. H3 não foi editado.

## Validação

4 testes `WorldGenerationLivePublishBridge*`. Syntax-check dos TUs. Suite
NoAssets completa pendente de vcpkg neste cloud agent. Sem Actions.

## Próximo

Desktop: LiveDeferred → apply real com save de backup; então `apis_ready:
live-publish`. Integração pode consumir intents Prepared + PublicationPass H3.
