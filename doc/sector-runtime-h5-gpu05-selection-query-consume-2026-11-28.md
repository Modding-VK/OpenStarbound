# H5 — GPU-05 consome SelectionQuery (INT `1ecb6c6b` / H4 `2c7cbea8`)

Data: 28/11/2026 UTC. Branch `cursor/h5-hardware-scale-9f77`.

## Objetivo

Avançar GPU-05 **25%→50%** consumindo a superfície H4
`WorldGenerationComputeSelectionQuery` / Runtime `queryBackendSelection`
(absorvida em INT `1ecb6c6b`), com amostras Desktop `gain_pipeline` proveniadas
e evidence bundle WorldThread — cloud-safe, sem DenseUint32, sem mouse.

## Branch / base

- INT tip consumido: `1ecb6c6b` (merge H4 SelectionQuery `2c7cbea8`)
- Tip H5 desta entrega: ver `git log -1` após commit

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

**GPU-05 = 50%** — requisitos locais do contrato de seleção heterogênea cobertos:
seletor por custo, histerese/fallback CPU, pump WorldThread, ganho calibrado
proveniado, SelectionQuery H4, evidence pack. Sem publicação autoritativa
(adotion continua fechada) — isso permanece no marco 75%.

## Limites

- Publish live / dual-context share product default-on: fora deste tip.
- Benchmark setores/s ponta a ponta: H4 residual / 75%.
- 2º vendor já no H4 50%; H5 não reabre DenseUint32.

## Próximo

VAL/MOD H5 25→50 só com evidência própria; GPU-05 75% exige integração viva
e revisão independente de adoção.
