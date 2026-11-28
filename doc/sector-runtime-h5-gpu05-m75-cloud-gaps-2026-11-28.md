# H5 — GPU-05 m75 cloud-first gaps (sem claim)

Data: 28/11/2026 UTC. Branch `cursor/h5-hardware-scale-9f77`.

## Decisão Project

Proposta m75 **ACEITA** como barra pós-50%. Ordem:

1. **HOLD** tip material `7f58f2c6` até liberação claim **50%** (sem merge INT).
2. Fechar gaps m75 **cloud-first** na branch **sem** claim **75%**.

Store: `internal/h5-m75-criteria-proposal-2026-11-28.md` (status ACEITA).

## Tip desta entrega

Sucessor docs+gtest sobre HOLD (ver `git log -1`). Código fecha gaps cloud;
**não** altera `%` do painel; GPU-05 permanece **25%** até claim 50% liberado.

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

## Ainda abertos para claim 75% (não neste tip)

- Pré-condição: liberação claim **50%** + merge INT
- G05-F Desktop revalidação `gpu_faster=1`/`equal=1` (headless, sem mouse)
- G05-G attestation tipPrefix Desktop no tip sob review
- T5 manifesto Desktop hashes no relatório m75 de claim
- Checklist §5 completa + liberação Project claim 75%

## Validação

Filtro `WorldGenerationWorldThreadScaleTest.*`: **12/12 PASS**.  
Filtro H5+SelectionQuery: ver tip (esperado ≥68).  
Sem Actions. Sem DenseUint32. Share default-off. Sem claim 50%/75%.
