# H0 — CLAIM 75% (m75 Desktop T1–T3 + NoAssets 50%, auto)

Data: 28/11/2026 UTC. Branch INT `cursor/integration-sector-runtime-7342`.

Preferência Project: claim **auto** quando checklist verde (Desktop T1–T3 PASS +
DAG/RAM/MOD →50% NoAssets absorvido). Sem DenseUint32.

[Progressão](sector-runtime/progress.md)
· Desktop store: `internal/h0-m75-desktop-result-2026-11-28.md` (Project)
· [m75 DAG/RAM/MOD 50%](sector-runtime-h0-m75-dag-ram-mod-50-2026-11-28.md)
· [wall-clock harness](sector-runtime-h0-m75-wallclock-harness-2026-11-28.md)
· [CLAIM 50%](sector-runtime-h0-fifty-pct-claim-2026-11-28.md)

## Evidência

| Item | Estado |
| --- | --- |
| Desktop H0-M75-T1 wall-clock live A/B | ☑ PASS (`usedLiveGeneration`/`bothLive`) |
| Desktop H0-M75-T2 mods reais (44) | ☑ PASS fingerprint estável |
| Desktop H0-M75-T3 noise/caches | ☑ PASS 8/8 RealBlockInfo |
| NoAssets DAG/RAM/MOD →50% | ☑ tip `3176edd4` em INT `b02c191a` |
| Wall-clock harness cloud | ☑ tip `cce30472` em INT |
| Material tip-final | `46197314205` @`b02c191a` (in_progress; docs-only claim) |

## Claim

- DAG-01, DAG-04, RAM-01, VAL-02, MOD-01, VAL-01 → **75%**
- H0 → **18/24 (75%)**
- `claim75=true`; `claim100=false` (vivo/produção residual)
- Tip **docs-only** — sem Build próprio

## Fora deste claim

WorldTemplate/assets profundos, fairness global, produtor BaseTiles completo,
release `main`, mouse automation.
