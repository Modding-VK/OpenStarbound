# H3 — m100 kernel gaps (cloud-safe; CLAIM 100% auto)

Data: 28/11/2026 UTC. Branch `cursor/h3-m100-kernels-cb55` (base INT).

Proposta: store `internal/h3-m100-criteria-proposal-2026-11-28.md` (**LIBERADA**).
· [CLAIM 75%](sector-runtime-h3-m75-claim-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Objetivo

Fechar gaps **kernels** CPU-04…IO-05 para marco **100% cloud-safe**:
equivalência dual-run, collisionDirty, budget gate, pipeline adopt sombra,
isolamento de journal — sem WorldStorage vivo / mouse.

## Cobertura

| ID | Caso gtest |
| --- | --- |
| K04-A/B | `K04_CpuKernelsDualRunTokenStable` |
| KMD-A/B + KWT-B | `KMD_CompleteCollisionDirtyAndStableToken` |
| KWT-A | `KWT_BudgetExhaustedBlocksLiveShadow` |
| KIO-A/C | `KIO_AdoptPipelineThenLegacyAndLiveDeferredRefused` |
| KIO-B | `KIO_DiscardSectorIsolatesSiblingJournal` |

Filtro: `WorldGenerationH3M100Test.*`. Preferência: **auto-claim 100%** no CI PASS.

## Validação

`g++ -fsyntax-only` no TU. Suite NoAssets via CI.
Filtro PASS Sector Runtime `46194203073` @ `ebda0002` → **CLAIM 100%**
([claim](sector-runtime-h3-m100-claim-2026-11-28.md); auto).
