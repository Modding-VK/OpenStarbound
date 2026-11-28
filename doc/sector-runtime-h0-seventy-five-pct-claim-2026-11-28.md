# H0 — claim 75% (m75 / Project auto)

Data: 28/11/2026 UTC. Branch `cursor/h0-claim75-docs-013c`.

Material tips (lote INT): wall-clock `cce30472` (PR #31) · DAG/RAM/MOD
`3176edd4` (PR #32). Base foundations `6dd848c3`. Claim50 `724c038b`.

[Progressão](sector-runtime/progress.md)
· [Wall-clock harness](sector-runtime-h0-m75-wallclock-harness-2026-11-28.md)
· [DAG/RAM/MOD 50%](sector-runtime-h0-m75-dag-ram-mod-50-2026-11-28.md)

## Estado: CLAIM 75% (docs-only)

Checklist §4 critérios m75 **ACEITA** — tudo verde:

| Item | Evidência |
| --- | --- |
| V01-A cloud | tip `cce30472` harness wall-clock |
| V01-B Desktop | T1 PASS — `usedLiveGeneration=1` · `bothLive=1` |
| V02-A Desktop | T2 PASS — 44 mods reais · fingerprint estável |
| V02-B Desktop | T3 PASS — noise/caches Root 8/8 |
| D01+D04+R01+M01 @50% | tip `3176edd4` |
| DenseUint32 / mouse | nenhum |

Desktop: `internal/h0-m75-desktop-result-2026-11-28.md` (`bc-dcfaf34c`).

## Notas de contrato

| Contrato | Nota | Escopo 75% |
| --- | --- | --- |
| **VAL-01** | **75%** | wall-clock A/B live + harness cloud |
| **VAL-02** | **75%** | mods reais + noise/caches Root |
| DAG-01 / DAG-04 / RAM-01 / MOD-01 | **50%** | mínimos §3 m75 (sem pular a 75%) |

Fase fórmula H0 ≈ **58,3%** (14/24). **Front** `milestone_pct: 75` /
`claim75: true` (autoritativo Integrador).

## Integração

Tip **docs-only** → Integrador absorve com material `cce30472`/`3176edd4` no
lote. Sem Build obrigatório para este tip de claim.
