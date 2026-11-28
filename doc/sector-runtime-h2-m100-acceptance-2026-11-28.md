# H2 m100 — aceitação cloud-safe (RAM-02…IO-01)

Data: 28/11/2026 UTC. Branch `cursor/h2-products-prefetch-9f77`.
Project liberou m100 (idle→m100; tip material OK). Sem DenseUint32.
Claim 100%: **auto** quando checklist §6 + CI PASS (sem pedir user).

[Progressão](sector-runtime/progress.md) · [m75 claim](sector-runtime-h2-m75-claim-2026-11-28.md)

## Artefatos

| Área | Path |
| --- | --- |
| Acceptance / install bridge | `StarWorldGenerationAcceptance.hpp` |
| admittedSectors | `StarWorldGenerationRegionDemandBatch.hpp` |
| Suite | `WorldGenerationH2M100Test` |

Filtro: `WorldGenerationH2M100Test.*`

## Matriz §6

| ID | Critério | Teste |
| --- | --- | --- |
| T1 | sem live WS/SQLite | `T1_BridgeNeverUsesLiveWorldStorage` |
| A02 | install token/stale | `A02_AuthorizedInstallTokenAndStale` |
| I01 | promote+apply once | `I01_PromoteApplyOnceBlocksDuplicateDecode` |
| W03 | N producers before wait | `W03_ProducersCompleteBeforeWait` |
| A04 | prefetch revisit gain | `A04_PrefetchRevisitGain` |
| A03/A05 | multi-world no growth | `A03_A05_MultiWorldCycleNoGrowth` |

## Fora de 100%

Enter-world/mouse, WorldStorage::loadSector*, SQLite B-tree, WT OS, RSS/`/proc` real.

## Decisão de adoção (rascunho até CI)

Sob barra cloud-safe ACEITA/liberada: produtos H2 RAM/WT/IO prontos para
adoção em sombra/FakeStorage. Live install permanece Desktop opt-in.
