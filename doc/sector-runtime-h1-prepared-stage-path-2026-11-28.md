# H1 / CPU-02 + DAG-02 — PreparedSector além de probe e path WorldStorage

Data: 28/11/2026 UTC. Branch `cursor/h1-graph-cpu-9f77`.

[Prepared sector (slice anterior)](sector-runtime-h1-prepared-sector-2026-11-27.md)
· [Executive shadow](sector-runtime-h1-executive-shadow-2026-11-27.md)
· [Progressão](sector-runtime/progress.md)

## Objetivo

Avançar CPU-02 e o residual DAG-02 no escopo **cloud-safe**: tipagem
Terrain/Delta, ledger de stage além de `probeHandoff`, interesse por path
WorldStorage na sombra. Sem install vivo, sem mouse, sem Actions.

## Entrega

### CPU-02 → 50% (local sombra)

- `WorldGenerationPreparedTerrainFieldsPayload` /
  `WorldGenerationPreparedStepDeltaPayload` tipados (`valid` / `contentToken`)
- Factories tipadas + overloads opacos preservados para H2/INT
- `authorizeBaseTilesInstall` (flag só; não escreve WorldStorage)
- `stageHandoff` / `revalidateStaged` / `discardStaged` /
  `discardStagedForSector` — ledger de path além de probe
- `writesWorldStorage` permanece `false` em probe, stage e revalidate

### DAG-02 → 50% (local sombra)

- `applyWorldStoragePathInterest` / `clearWorldStoragePathInterest` /
  `pathInterestCount` — demanda por chave epoch+setor
- Path interest retém setor no `unloadSector` sem WorldStorage vivo
- `attachPrepared` / `preparedAttachment` / clear em invalidate/cancel/unload
- 75% continua exigindo interesse/WorldStorage vivos

### Não claim

- Frente H1 **não** está em 50% global (agora **32,5%** = 13/40 marcos)
- Install vivo / publish / VAL-01 / Actions **não** feitos
- DAG-05, CPU-03, WT-*, CPU-05, MD-01 vivo permanecem 25%

## Validação

- `-fsyntax-only` nos TUs alterados (PreparedSector, ExecutiveShadow, testes)
- Suite NoAssets completa depende de vcpkg/imgui ausente neste cloud agent
- Testes novos: tipagem Terrain/Delta, stage/revalidate/discard, authorize+stage,
  path interest, attachPrepared→invalidate

## APIs estáveis adicionadas

- `PreparedSector-stage` — `stageHandoff` / `revalidateStaged` / `discardStaged`
- `PreparedSector-typed-terrain-delta` — payloads tipados
- `PreparedSector-authorize-basetiles` — authorize sem write
- `ExecutiveShadow-WorldStorage-path-interest` — path interest + prepared attach
- `live-publish-shadow` — `WorldGenerationLivePublishBridge` commit-prep
  (ver [bridge](sector-runtime-h1-live-publish-bridge-2026-11-28.md));
  **não** é `live-publish` vivo
