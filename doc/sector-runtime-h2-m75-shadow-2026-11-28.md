# H2 m75 sombra cloud-safe — tip material (sem claim)

Data: 28/11/2026 UTC. Branch `cursor/h2-products-prefetch-9f77`.
Barra: Project ACEITOU `internal/h2-m75-criteria-proposal-2026-11-28.md`.
**Claim 75% proibido** até checklist §6 verde.

[Progressão](sector-runtime/progress.md)
· [50%](sector-runtime-h2-prefetch-cache-50-2026-11-28.md)
· Contratos: [RAM](sector-runtime/memory-and-prefetch.md) /
[WT-03](sector-runtime/worldthread.md) /
[IO-01](sector-runtime/io-persistence-network.md)

## Entrega deste tip

| Área | Artefato |
| --- | --- |
| FakeStorage | `StarWorldGenerationFakeStorage.hpp` |
| Lifecycle / pressure | `StarWorldGenerationShadowLifecycle.hpp` |
| Prefetch deps/métricas | `seedPrefetchWithDeps`, `revisePrefetchRoute`, `consumePrefetchHit` |
| Suite | `WorldGenerationH2M75Test` (`world_generation_h2_m75_test.cpp`) |

Filtro gtest estável: `WorldGenerationH2M75Test.*`

Cobertura dos IDs da barra: R02-A..E, R03-A..E, R04-A..E, R05-A..E,
W03-A..E, I01-A..F, T1 (`writesWorldStorage=false`).

## Validação

NoAssets: executar
`world_generation_contract_tests --gtest_filter=WorldGenerationH2M75Test.*`
(linux-release). Cloud deste agente sem vcpkg — Integrador/CI valida ao
absorver.

## Limitações / claim

Sem install WorldStorage, sem SQLite, sem WorldThread OS, sem RSS real,
sem VAL-01, sem mouse. `milestone_pct` permanece **50** até Project liberar
claim após §6.
