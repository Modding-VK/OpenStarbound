# R1 CLAIM 75% — REG-01/02/WT-05 sombra local (cloud-safe)

Data: 28/11/2026 UTC. Branch `cursor/r1-regional-owners-9f77`.

[m75 gtest](sector-runtime-r1-m75-gtest-2026-11-28.md)
· [Local-shadow 50%](sector-runtime-r1-local-shadow-owner-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Claim

**REG-01 / REG-02 / WT-05 → 75%**. Frente R1 → **75%** (9/12 marcos).

Preferência Project: claim auto quando checklist/metas do marco cumpridas
(sem pedir “liberado” ao user). Barra m75 ACEITA; checklist §7 verde.

## Evidência

| Item | Estado |
| --- | --- |
| FakeInterest / payload / dual-mode / FakeJournal | tip `411ec5be` (PR #10) |
| Filtro | `WorldRegionM75Test.*` |
| R01-A..G / R02-A..G / W05-A..G / I03-R1 / T* | cobertos |
| CI NoAssets PASS | INT `09dbcfe3` job «Linux CPU build + NoAssets tests» SUCCESS — `world_generation_contract_WorldRegionM75Test` **Passed** ([run 46188547287](https://github.com/Modding-VK/OpenStarbound/actions/runs/46188547287)) |
| WorldServer / WorldStorage / MP vivo | **fora** (100% / vivo) |
| R2 REG-03/04/05 | **fora** (frente R2) |

## Painel

| Item | Antes | Após claim |
| --- | --- | --- |
| REG-01 / REG-02 / WT-05 | 50% | **75%** |
| R1 fase | 6/12 (50%) | **9/12 (75%)** |
| Delta programa (ramo R1) | +0 | **+3 marcos** |
| INT (se painel em 89/196) | 45,4% | **92/196 ≈ 46,9%** |

IO-03 permanece na nota H3; FakeJournal é só apoio R1 (sem claim IO-03=75%).

## Explicitamente não é 100%

`WorldServer` / `WorldServerThread` vivos, `WorldStorage` / `.world` / SQLite,
multiplayer/sockets, tiles/Lua locais vivos, REG-03/04/05, ganho setores/s.
