# R1 — CLAIM 100% (m100 / tip-final green)

Data: 28/11/2026 UTC. Branch INT `cursor/integration-sector-runtime-7342`.

Preferência Project: AUTO-CLAIM 100% quando tip-final material verde e
`WorldRegionM100Test` PASS (inclui R01B OwnerRetired→Stopped).

[Claim 75%](sector-runtime-r1-m75-claim-2026-11-28.md)
· [m100 gtest](sector-runtime-r1-m100-gtest-2026-11-28.md)
· [CI fix R01B](sector-runtime-r1-m100-ci-fix-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Evidência

| Item | Estado |
| --- | --- |
| Tip-final Build | `46197314205` @`b02c191a` — **success** |
| Create/Upload Installer | **success** |
| NoAssets ctest | **100%** — 96/96 Passed |
| `WorldRegionM100Test` | **Passed** (0.39s) — suite inclui `R01B_ReleaseJoinsShadowZeroRunning` |
| R01B fix material | tip `b6b9cdca` (Stopped pós-OwnerRetired; sem discard→Absent) |
| WorldServer / WorldStorage / MP vivo | **fora** (residual vivo, não reabre a nota m100) |

## Claim

- REG-01, REG-02, WT-05 → **100%**
- R1 → **12/12 (100%)**
- `claim100=true`
- Tip **docs-only** — sem Build próprio (tip-final já terminal)

## Fora deste claim

WorldServer/WorldServerThread vivos, WorldStorage/.world, multiplayer,
tiles/Lua locais vivos, ganho setores/s medido em produção.
