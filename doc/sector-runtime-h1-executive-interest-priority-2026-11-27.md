# H1 / DAG-02+DAG-03: interesse e prioridade em sombra

Data: 27/11/2026 UTC (atualizado 28/11/2026). Branch `cursor/h1-graph-cpu-9f77`.

[Executive shadow](sector-runtime-h1-executive-shadow-2026-11-27.md)
· [Stage path](sector-runtime-h1-prepared-stage-path-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Estado

- **DAG-02** 50% local (28/11): além de `applyInterest` / `clearInterest` /
  `anticipatePreparation` / `unloadSector`, há
  `applyWorldStoragePathInterest` / path retain no unload,
  `attachPrepared` e clear em invalidate/cancel/unload. 75% exige interesse
  vivo / WorldStorage real.
- **DAG-03** 25→50%: além de wrap/`selectFair`, há TTL explícito (sem renovação
  por prioridade), teto de carga Background, herança de urgência Visible em
  auxiliar, prazo estimado (`etaTick`), benefício de desbloqueio e
  `selectFairTraced` com motivo/bloqueadores limitados.

Sem publicação no mundo vivo. Sem Actions.

## Validação

8 testes `WorldGenerationExecutivePriority*` (+ suite Executive* restante;
path interest / attachPrepared). Syntax-check cloud; suite NoAssets completa
pendente de deps locais.

## Limitações (por que não 75%)

Sem integração no caminho de geração vivo, multiplayer real ou logs de
produção. O marco 75% exige cenários com assets/mods/saves aplicáveis.

## Próximo passo

Demais contratos H1 ainda em 25% (DAG-05/CPU-03/WT/CPU-05/MD-01 vivo) ou
integração na branch `cursor/integration-sector-runtime-7342`. Não publicar
no mundo vivo nesta frente.
