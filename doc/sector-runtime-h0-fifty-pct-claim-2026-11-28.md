# H0 — claim 50% (OT-47 / Project)

Data: 28/11/2026 UTC. Branch `cursor/h0-claim50-docs-013c`, base tip material
`6dd848c3` (merge PR #19 VAL-02 streaming A/B shadow).

[Progressão](sector-runtime/progress.md)
· [VAL-02 streaming A/B](sector-runtime-h0-val02-streaming-ab-shadow-2026-11-28.md)
· [VAL-01 multipass](sector-runtime-h0-val01-multipass-shadow-2026-11-28.md)

## Estado: CLAIM 50% (docs-only)

Preferência Project: claim auto-liberado quando checklist verde; T3 wall-clock
**BLOCKED-with-reason aceito** como fora do contrato 50% (fingerprints VAL-01
já cobrem cloud; wall-clock A/B → m75/VAL).

| Checklist | Resultado |
| --- | --- |
| H0-T1 Assets/Root instalação | **PASS** (Desktop `bc-dcfaf34c`) |
| H0-T2 RealBlockInfo / terrestrial opt-in | **PASS** 8/8 |
| H0-T3 Streaming wall-clock A/B | **BLOCKED** (sem harness; aceito Project) |
| Mouse / DenseUint32 / GPU re-probe | nenhum |

## O que sobe a 50%

| Contrato | Motivo |
| --- | --- |
| **VAL-01** | rota/save + multipass/transcript/shadow + streaming A/B fingerprints; wall-clock explicitamente fora do 50% |
| **VAL-02** | planeta/mods FP/overlay + streaming A/B NoAssets + terrestrial Desktop T2; mods instalados reais / noise residual → m75 |

## O que permanece 25%

DAG-01, DAG-04, RAM-01, MOD-01 (produtor BaseTiles / mailbox / envelope completo).
Não bloqueiam o **front claim** OT-47 (`milestone_pct: 50`); média fórmula da
fase H0 fica **33,3%** (8/24) até esses contratos avançarem.

## Front-status

- `milestone_pct: 50` · `claim50: true` · `phase: ready-for-integration`
- waits_on Desktop T1/T2/evidência: limpos
- `streaming-wallclock-ab` → residual m75 (não bloqueia 50%)

## Integração

Tip **docs-only** → Integrador absorve **sem Build**. Sem Actions nesta
validação (sem mudança de código).
