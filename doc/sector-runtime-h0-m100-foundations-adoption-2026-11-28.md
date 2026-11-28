# H0 m100 — decisão de adoção das fundações

Data: 28/11/2026 UTC. Branch INT `cursor/integration-sector-runtime-7342` (tip `3fd1d064` / PR #34).

Critérios: store `internal/h0-m100-criteria-proposal-2026-11-28.md` (**ACEITA**
Project, fora-de-barra §2). Base claim75 INT `aa60b60c` · material tip-final
`46197314205` @`b02c191a`.

[Claim 75%](sector-runtime-h0-m75-claim-2026-11-28.md)
· [Wall-clock](sector-runtime-h0-m75-wallclock-harness-2026-11-28.md)
· [DAG/RAM/MOD 50%](sector-runtime-h0-m75-dag-ram-mod-50-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Decisão

**Adotar** o pacote de fundações H0 (VAL-01/02, DAG-01/04, RAM-01, MOD-01) no
escopo da barra m100 cloud-safe / Desktop m75 — como baseline de invariantes,
comparadores, mailbox pass-local, admissão e CallSites — **sem** install
WorldStorage, publish vivo, multiplayer, WorldServer live, oceanos completos,
H1 ExecutiveMailbox OS, nem normalização de defaults auditados (§2 fora).

Esta decisão satisfaz a rubrica de **100%**: aceitação no escopo declarado +
evidência m75 revalidada por citação + relatório independente (este doc).

## Evidência citada (m75 — sem re-probe)

| Item | Fonte |
| --- | --- |
| V01-A harness wall-clock | tip `cce30472` · ASan/UBSan 45/45 |
| V01-B wall-clock live | Desktop T1 PASS · `internal/h0-m75-desktop-result-2026-11-28.md` |
| V02-A mods reais (44) | Desktop T2 PASS · mesmo relatório |
| V02-B noise/caches Root 8/8 | Desktop T3 PASS · mesmo relatório |
| DAG/RAM/MOD §3 | tip `3176edd4` · ASan/UBSan 64/64 |
| Claim75 | tip `89c10624` · INT absorb `aa60b60c` |
| NoAssets fingerprints | tips VAL-02 planet/streaming A/B (PR #15–#19) |

ZERO mouse · sem DenseUint32 · tip-final material **intacto** (sem Build spam).

## Escopo adotado vs fora

| Adotado | Fora (§2) |
| --- | --- |
| Route/save/multipass + wall-clock harness/live | Publish / WorldStorage vivo |
| Planet/mods FP + mods reais + noise privados | WorldServer live / oceanos |
| Ticket/admit CallSite + composite | Contexto profundo ilimitado |
| Pass conclusion mailbox same-pass | H1 ExecutiveMailbox / WorldThread OS |
| Admission diagnostic além do envelope | Polígonos/fairness/OOM real |
| EffectBoundary + base-tiles-apply CallSite | Produtor completo / fix defaults |

## AdoptionRecord (resumo)

```
AdoptedFoundationsH0 {
  modelVersion: 1,
  contracts: [VAL-01, VAL-02, DAG-01, DAG-04, RAM-01, MOD-01],
  bar: m100-cloud-safe-adoption,
  writesWorldStorage: false,
  denseUint32: false,
  materialTipFinal: 46197314205,
  desktopM75: PASS,
  decision: AdoptedShadowFoundations
}
```
