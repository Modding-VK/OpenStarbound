# H0 / MOD-01: call sites Json/custom-terrain (OT-34)

Data: 28/11/2026 UTC. Branch `cursor/h0-foundations-9f77`, base `41634615`.

[EffectBoundary deep](sector-runtime-h0-effect-boundary-deep-2026-11-27.md)
· [Progressão](sector-runtime/progress.md)

## Estado: tip cloud-safe (sem claim 50%)

Amarração de call sites de produção ao catálogo MOD-01:

1. **`worldGenerationEffectCallSite`** — gate genérico Decide/Allows antes do
   functor; recusa devolve `Maybe` vazio.
2. **`WorldGenerationCompositeContext`**:
   - `tryCapture(..., role)` gated por `composite-context-capture` (Worker
     recusa sem consumir RNG).
   - `tryConfigFloat` / `tryCustomTerrainWeighting` — call sites
     `composite-config-float-read` / `composite-custom-terrain-weight`
     (Worker-safe em snapshot admitido).
   - `reconstructPreparedStaticInputs` — flags Json + cardinalidade
     custom-terrain sem copiar árvores/polígonos.
3. Catálogo +3 entradas CompositeContext (PreparedDependency).

H0/MOD-01 permanece **25%**: call sites de captura/leitura wired; não cobre
todo produtor BaseTiles nem normaliza defaults. Sem VAL-02 planeta. Sem
Actions.

## Validação

ASan/UBSan: **15/15** `WorldGenerationEffectBoundaryTest` +
`WorldGenerationEffectCallSiteTest`. CompositeContext header syntax-only OK;
testes Composite (Worker refuse / Worker reads) no alvo CMake contract.

Artefato:
`/opt/cursor/artifacts/mod01-call-sites-2026-11-28.log`
(SHA-256 `f6b319b6ae05b7bf2c9793979498c6754f2516ae16ef6866c5a38d92607a0368`).

## Próximo

VAL-02 planeta NoAssets / mais call sites de produção BaseTiles — cloud-safe.
Sem claim 50% sem Project.
