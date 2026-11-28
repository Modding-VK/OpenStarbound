# R2 CLAIM 75% — REG-03/04/05 sombra local (sem live network)

Data: 28/11/2026 UTC. Branch `cursor/r2-regional-ops-9f77`.

[m75 gtest](sector-runtime-r2-m75-gtest-2026-11-28.md)
· [Ops local-shadow 50%](sector-runtime-r2-ops-local-shadow-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Claim

**REG-03 / REG-04 / REG-05 → 75%**. Frente R2 → **75%** (9/12 marcos).

Preferência Project: claim auto quando checklist/metas do marco cumpridas
(sem pedir “liberado” ao user). Barra m75 ACEITA; checklist §7 verde.

## Evidência

| Item | Estado |
| --- | --- |
| `WorldRegionOpsM75` + mailbox/index/FakeJournal | tip `b3c8c3eb` + residual gtest |
| Filtro | `WorldRegionOpsM75Test.*` |
| R03-A..H / R04-A..H / R05-A..H / R1x / T1..T8 | cobertos (suite m75 + regressão 25/50) |
| Live network / MP vivo / WorldStorage | **fora** (100% / vivo) |

## Explicitamente não é 100%

Rede entre processos, passos independentes, save `.world`, índice/rede vivos,
WorldServerThread, multiplayer vivo.
