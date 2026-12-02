# H2 m75 sombra cloud-safe — tip material + §6 (CLAIM 75%)

Data: 28/11/2026 UTC. Branch `cursor/h2-products-prefetch-9f77`.
Barra: Project ACEITOU proposta m75. Tips `192fdac4`/`bfe341ed`/`3f277538`
na INT; Store API via Integrador `f5ecef52`/`68c6ff7b`.

**AUTO-CLAIM 75%** — checklist §6 verde (CI NoAssets SUCCESS tip `09dbcfe3`,
run [46188547287](https://github.com/Modding-VK/OpenStarbound/actions/runs/46188547287);
CTest `#54 WorldGenerationH2M75Test` Passed). Preferência: sem pedir
"liberado" ao user. Ver [claim](sector-runtime-h2-m75-claim-2026-11-28.md).

[Progressão](sector-runtime/progress.md)
· [50%](sector-runtime-h2-prefetch-cache-50-2026-11-28.md)

## Artefatos

| Área | Path |
| --- | --- |
| FakeStorage | `StarWorldGenerationFakeStorage.hpp` (`InstallsTiles/LoadsWorldStorageTiles=false`) |
| Lifecycle / pressure | `StarWorldGenerationShadowLifecycle.hpp` |
| Prefetch deps/métricas | `seedPrefetchWithDeps`, `revisePrefetchRoute`, `consumePrefetchHit` |
| Suite | `WorldGenerationH2M75Test` (INT: `PreparedSectorStore`) |

Filtro gtest estável: `WorldGenerationH2M75Test.*`.

## Matriz §6

| Item | Código | CI NoAssets PASS | Claim |
| --- | --- | --- | --- |
| R02-A..E | sim | **PASS** | sim |
| R03-A..E | sim | **PASS** | sim |
| R04-A..E | sim | **PASS** | sim |
| R05-A..E | sim | **PASS** | sim |
| W03-A..E | sim | **PASS** | sim |
| I01-A..F | sim | **PASS** | sim |
| T1–T4 | sim | **PASS** | sim |
| T5 relatório | sim | — | sim |
| `milestone_pct: 75` | tip claim docs | — | **auto** |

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

Evidência INT tip `09dbcfe3`: CTest suite `WorldGenerationH2M75Test` Passed
dentro de NoAssets.

## Limitações (100%)

Sem install WorldStorage, SQLite, WorldThread OS, RSS real, VAL-01, mouse.
