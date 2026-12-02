# H5 — GPU-05 consome SelectionQuery (INT `1ecb6c6b` / H4 `2c7cbea8`)

Data: 28/11/2026 UTC. Branch `cursor/h5-hardware-scale-9f77`.

## Objetivo

Tip material GPU-05 (SelectionQuery + ganho calibrado) consumindo H4
`WorldGenerationComputeSelectionQuery` / Runtime `queryBackendSelection`
(INT `1ecb6c6b`), com amostras Desktop `gain_pipeline` proveniadas e evidence
bundle WorldThread — cloud-safe, sem DenseUint32, sem mouse.

## Branch / base

- INT tip consumido: `1ecb6c6b` (merge H4 SelectionQuery `2c7cbea8`)
- Tip material: `7f58f2c6`
- Tip m75 cloud gaps: `3dd58619` (stack ready → Integrador)
- Docs HOLD intermediário: `7bc952aa` (superseded pelo claim)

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
7. m75 cloud gaps (G05-C/D/E/H/I/L + share default-off) em `3dd58619`.

## Validação

- Filtro H5+SelectionQuery: **68/68 PASS** local (12 WorldThreadScale).
- `SelectionQueryH4SurfaceForGpu05` PASS.
- Sem DenseUint32. Share default-off.

## Claim

**GPU-05 = 50% claimed** (28/11/2026). Preferência Project: claim
**auto-liberado** quando checklist/metas do marco estão cumpridas — sem pedir
“liberado” ao user. Merge INT: tip stack até `3dd58619` via Integrador.
**Sem spam Builds**; tip-final só após ciclo material.

## Limites

- Adopt autoritativo / `gatesAdopt` = marco **75%** (barra m75 ACEITA).
- Publish live / share product default-on: fora.
- DenseUint32 recusado.

## Próximo

Integrador merge `3dd58619` (inclui `7f58f2c6`). Continuar gaps Desktop m75
(G05-F/attestation/T5) sem claim 75% até checklist m75 verde.
