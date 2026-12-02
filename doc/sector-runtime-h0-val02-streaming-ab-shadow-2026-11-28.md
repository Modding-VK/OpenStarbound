# H0 / VAL-02: streaming A/B + shadow NoAssets

Data: 28/11/2026 UTC. Branch `cursor/val02-streaming-ab-shadow-013c`, base `c6f10101`
(merge PR #18).

[Planet shadow+mods](sector-runtime-h0-val02-planet-shadow-mods-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Estado: tip cloud-safe (sem claim 50%)

Comparador A/B diagnóstico no gap VAL-02 streaming, ainda NoAssets:

1. **`worldGenerationStreamingABSide`** — scenario fingerprint + plan
   transcript + route-shadow plan.
2. **`compareWorldGenerationStreamingAB`** — diffs isolados
   (scenario / transcript / shadow / maxConcurrent / planet overlay).
3. **`worldGenerationRouteShadowPlansEqual`** — igualdade de admissions.
4. Overlay planeta opcional via fingerprint NoAssets (sem builder terrestre).
5. Catálogo +2: `streaming-ab-compare`, `streaming-ab-shadow-plan`.

H0/VAL-02 permanece **25%**: A/B de fingerprints/planos wired; **não** é
benchmark wall-clock setores/s, mods instalados reais nem builder terrestre
com Root/assets. Sem Actions nesta validação local.

## Validação

ASan/UBSan: **42/42** Streaming + PlanetSnapshot + EffectBoundary.

Artefato:
`/opt/cursor/artifacts/val02-streaming-ab-shadow-2026-11-28.log`
(SHA-256 `6632eb6dbc1686ebd4b1731e7cab723fce032471b8ab9a208a74e637a7ef5847`).

## Próximo

Builder terrestre opt-in / BlockInfo em produtores / streaming real com
assets — fora do cloud-safe puro. Sem claim 50% sem Project.
