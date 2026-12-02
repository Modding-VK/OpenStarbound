# H0 / VAL-01 m75: harness wall-clock A/B

Data: 28/11/2026 UTC. Branch `cursor/h0-m75-wallclock-harness-013c`, base
`6dd848c3` (H0 foundations pós-VAL-02 streaming A/B).

[Claim 50%](sector-runtime-h0-fifty-pct-claim-2026-11-28.md)
· [Streaming A/B fingerprints](sector-runtime-h0-val02-streaming-ab-shadow-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Estado: tip material m75 (sem claim 75%)

Fecha o gap **V01-A** da barra m75: API tipada para A/B wall-clock ao longo da
rota VAL-01 fixa.

1. **`WorldGenerationStreamingWallClockSample`** — `elapsedNanoseconds`,
   `liveSectorsGenerated`, `sectorsPerSecond()` só com live generation.
2. **`worldGenerationStreamingWallClockSample`** — multipass + route-shadow;
   chama `liveWork` em NewTerrain/StartupWarmup admitidos.
3. **`compareWorldGenerationStreamingWallClockAB`** — pares A/B + ratio.
4. Catálogo **`streaming-wallclock-ab`** (VAL-01, PreparedDependency,
   `requiresOwnerThread`).
5. Empty `liveWork` → `valid=false` (fingerprints **nunca** substituem wall-clock).

**Não** é claim 75%: falta liveWork terrestre com Root/assets no Desktop
(V01-B). Sem DenseUint32 / mouse / WorldStorage publish.

## Validação

ASan/UBSan: **45/45** Streaming + PlanetSnapshot + EffectBoundary.

Artefato:
`/opt/cursor/artifacts/h0-m75-wallclock-harness-2026-11-28.log`
(SHA-256 `1da06cea611f7319822fc2c20ff472319bfcff59b85429beaf35c1096107feda`).

## Próximo

Desktop `bc-dcfaf34c`: manifesto
`internal/h0-m75-gaps-and-desktop-manifest-2026-11-28.md` — T1 wall-clock live,
T2 mods reais, T3 noise/caches. Critérios:
`internal/h0-m75-criteria-proposal-2026-11-28.md`.
