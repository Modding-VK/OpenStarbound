# H2 m75 sombra cloud-safe — tip material + residual §6 (sem claim)

Data: 28/11/2026 UTC. Branch `cursor/h2-products-prefetch-9f77`.
Barra: Project ACEITOU proposta m75. Tip `192fdac4` absorvido INT
(`23f6071f`; tip INT citado `bf97063a` na fila).
**Claim 75% proibido** até checklist §6 verde + liberação Project.

[Progressão](sector-runtime/progress.md)
· [50%](sector-runtime-h2-prefetch-cache-50-2026-11-28.md)

## Artefatos

| Área | Path |
| --- | --- |
| FakeStorage | `StarWorldGenerationFakeStorage.hpp` (`InstallsTiles/LoadsWorldStorageTiles=false`) |
| Lifecycle / pressure | `StarWorldGenerationShadowLifecycle.hpp` |
| Prefetch deps/métricas | `seedPrefetchWithDeps`, `revisePrefetchRoute`, `consumePrefetchHit` |
| Suite | `WorldGenerationH2M75Test` |

Filtro gtest estável: `WorldGenerationH2M75Test.*` (autocontido: inclui
R04-A plan + R05-A share; não depender de outras suites para §6).

Absorção INT: `192fdac4`/`bfe341ed` via `23f6071f`/`fda09262`. Gap cloud
restante: **CI NoAssets completed/success** (runs anteriores cancelled por
concurrency). Sem claim.

## Matriz §6 (código vs claim)

| Item | Código | CI NoAssets PASS | Claim |
| --- | --- | --- | --- |
| R02-A..E | sim | pendente Integrador | não |
| R03-A..E | sim | pendente | não |
| R04-A..E (+ teleport + plan no filtro) | sim | pendente | não |
| R05-A..E (+ share no filtro) | sim | pendente | não |
| W03-A..E | sim | pendente | não |
| I01-A..F (+ unload) | sim | pendente | não |
| T1 writesWorldStorage=false | sim | pendente | não |
| T2 no WorldStorage load | sim (flags FakeStorage) | pendente | não |
| T3 stale≠Ready / T4 isolation | sim | pendente | não |
| T5 relatório tip | este doc | — | — |
| `milestone_pct: 75` | **só após claim** | — | — |

### W03-D baseline sombra (harness)

| Métrica | Valor esperado no caso `W03_BatchSeedReadyStartupShadow` |
| --- | ---: |
| setores | 4 |
| `syncDrainCycles` | 1 |
| `readyTransitions` | 4 |
| bytes residentes (dep+base ×8) | 64 |

## Validação

```
world_generation_contract_tests --gtest_filter=WorldGenerationH2M75Test.*
```

Esperado ≥ **23** casos PASS. Cloud agente sem vcpkg — Integrador/CI INT
precisa de um run **completed/success** pós-`fda09262` (não cancelled).

## Limitações

Sem install WorldStorage, SQLite, WorldThread OS, RSS real, VAL-01, mouse.
`milestone_pct` permanece **50**.
