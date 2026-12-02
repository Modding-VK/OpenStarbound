# H1 / CPU-02 + MD-01 — produto PreparedSector, payload e path WorldStorage

Data: 27/11/2026 UTC (atualizado 28/11/2026). Branch `cursor/h1-graph-cpu-9f77`.

[Cancel/mailbox/scheduler](sector-runtime-h1-executive-cancel-mailbox-2026-11-27.md)
· [Stage path 28/11](sector-runtime-h1-prepared-stage-path-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Objetivo

Produto versionado (CPU-02) e candidatos sem halo (MD-01), mais APIs de
payload e caminho lógico WorldStorage para H2, sem install no mundo vivo.

## Estado

- **CPU-02** 50% local: `Empty` / `OrderedCandidates` / `BaseTilesPrivate` /
  `TerrainFields` / `StepDelta` tipados; `payloadView`, `worldStoragePath`,
  `probeHandoff`, `stageHandoff` / `revalidateStaged` / `discardStaged`,
  `authorizeBaseTilesInstall`; `writesWorldStorage` sempre false neste
  recorte. 75% exige install/consumo autoritativo vivo.
- **MD-01** 25%: candidatos só com IDs/nome/seed/posição.

Testes `WorldGenerationPreparedSector*` (incl. stage/authorize/tipagem).
Sem Actions. Sem escrita em WorldStorage.

## APIs estáveis para dependentes (H2)

- `PreparedSector-payload` — `WorldGenerationPreparedPayloadView`
- `PreparedSector-WorldStorage-path` — `worldStoragePath` + `probeHandoff`
- `PreparedSector-stage` — `stageHandoff` / `revalidateStaged` / `discardStaged`
- `PreparedSector-typed-terrain-delta` — payloads tipados (+ overloads opacos)
- `PreparedSector-authorize-basetiles` — authorize sem write

## Próximo passo

Install autorizado controlado no Desktop/integração (75%), ou unificação na
branch de integração. Não disparar Actions nesta frente.
