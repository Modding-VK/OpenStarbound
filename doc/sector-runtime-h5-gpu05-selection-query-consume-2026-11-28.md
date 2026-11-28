# H5 — GPU-05 consome SelectionQuery (INT `1ecb6c6b` / H4 `2c7cbea8`)

Data: 28/11/2026 UTC. Branch `cursor/h5-hardware-scale-9f77`.

## Objetivo

Preparar tip material GPU-05 (caminho SelectionQuery + ganho calibrado)
consumindo H4 `WorldGenerationComputeSelectionQuery` / Runtime
`queryBackendSelection` (INT `1ecb6c6b`), com amostras Desktop `gain_pipeline`
proveniadas e evidence bundle WorldThread — cloud-safe, sem DenseUint32,
sem mouse.

**HOLD:** claim **50%** e merge INT **aguardam liberação Project/user**.
Tip `7f58f2c6` não entra na integração até liberado. Sem self-claim.

## Branch / base

- INT tip consumido localmente: `1ecb6c6b` (merge H4 SelectionQuery `2c7cbea8`)
- Tip H5: `7f58f2c6` (HOLD merge)

## Entrega

1. `transportSampleFromCalibratedGain` — Desktop tip `509aaed0`
   (cpu_us=965212 / gpu_pipeline_us=55554) → H4 transport sample.
2. `queryGpu05BackendSelection` — `SelectionQuery::evaluate` offline ou
   `Runtime::queryBackendSelection` quando ativo.
3. `selectFromCalibratedGainViaSelectionQuery` — mapeia decisão H4 →
   `WorldGenerationHardwareRoutingBackend`.
4. WorldServerThread: pump live + amostra calibrada dispara SelectionQuery.
5. Evidence bundle ModelVersion 3: `worldThreadCalibratedGain` + tipPrefix;
   adoption from WorldThread sem inventar Half/DenseUint32.
6. Gate marker consumido: `gpu05_h4_selection_query_surface`.

## Validação

- Filtro H5+SelectionQuery: **64/64 PASS** local (incl. 8 WorldThreadScale).
- `SelectionQueryH4SurfaceForGpu05` PASS.
- `StarWorldServerThread.cpp.o` OK.
- Sem Actions. Sem merge de volta INT. Sem claim H4 75%.

## Claim

**Não claimed.** Tip material pronto; painel permanece GPU-05 **25%** até
Project/user liberar claim 50% e Integrador mergear. Autores não self-claim.

## Limites

- Sem merge INT até liberação.
- Publish live / dual-context share product default-on: fora deste tip.
- DenseUint32 recusado.

## Próximo

1. Liberação Project/user → claim 50% + merge INT.  
2. Proposta critérios GPU-05→75%: store
   `internal/h5-m75-criteria-proposal-2026-11-28.md` (sem self-claim).
