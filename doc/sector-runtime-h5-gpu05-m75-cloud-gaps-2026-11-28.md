# H5 — GPU-05 m75 cloud-first gaps (sem claim)

Data: 28/11/2026 UTC. Branch `cursor/h5-hardware-scale-9f77`.

## Decisão Project

Proposta m75 **ACEITA** como barra pós-50%. Preferência posterior: claim
**auto-liberado** quando checklist/metas do marco estiverem cumpridas (sem
pedir “liberado” ao user) — vale 50% e próximos.

1. Claim **GPU-05 50%** auto-liberado (checklist 50% cumprida).
2. Gaps m75 cloud-first neste tip **sem** claim **75%**.
3. Merge INT tip stack até `3dd58619` via Integrador; **sem spam Builds**;
   tip-final só após ciclo material.

Store: `internal/h5-m75-criteria-proposal-2026-11-28.md` (status ACEITA).

## Tip desta entrega

`3dd58619` — gaps cloud + (com tip claim) stack ready para Integrador.

## Gaps cloud fechados neste tip

| ID | Evidência |
| --- | --- |
| G05-C | `M75CloudLowLatencyForcesCpu` → CPU + `DeadlinePrefersCpu` |
| G05-D | corpus test: duas queries idênticas → mesmo backend/reason |
| G05-E | wordCount 0 refuse; small=8 → CPU; large=200 → GPU |
| G05-H / T4 | calibrated gain + adopt **false**; authoritative blocked |
| G05-I / G05-L | sample inválida + runtime inactive → refuse CPU |
| T2 | caminho WT/SelectionQuery sem DenseUint32 invent |
| T3 | `rendererShareSupported()==false` / opt-in false; policy markers |
| §4 negativo | markers multiplayer/saves/share |

Já cobertos antes (tip `7f58f2c6`): G05-A/B/G/J parciais + SelectionQuery consume.

## Claim 75% (posterior)

Checklist §5 cloud **permanece verde**. Desktop G05-F/G/T3/T5 **PASS** @ tip-final
`09dbcfe3` → claim 75% auto-liberado em
[seventy-five-pct-claim](sector-runtime-h5-gpu05-seventy-five-pct-claim-2026-11-28.md).

## Validação

Filtro `WorldGenerationWorldThreadScaleTest.*`: **12/12 PASS**.  
Filtro H5+SelectionQuery: **68/68 PASS** (cloud); Desktop contract **69/69**.  
Sem DenseUint32. Share default-off.
