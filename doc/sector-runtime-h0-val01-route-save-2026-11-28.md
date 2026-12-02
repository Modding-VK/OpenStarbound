# H0 / VAL-01: rota/save/config fixos + sombras além da primeira matriz

Data: 28/11/2026 UTC. Branch `cursor/h0-foundations-9f77`, base `c124f899`.

[Validação](sector-runtime/validation-and-telemetry.md#val-01--benchmark-de-streaming)
· [Progressão](sector-runtime/progress.md)
· [Sombra 2×2](sector-runtime-h0-sector-shadow-four-sector-tight-ledger-2026-11-27.md)

## Estado: tip cloud-safe (sem claim 50%)

Avanço VAL-01 e fundações além da primeira sombra setorial:

1. **`WorldGenerationStreamingScenario`** — seed, fingerprints de
   config/mods/save e rota de interesse com ticks virtuais monotônicos.
   Classifica origens: `NewTerrain`, `SavedCompletion`, `StartupWarmup`,
   `HotRevisit`. Transcript determinístico + fingerprint estável.
2. **`WorldGenerationRouteShadowPlan` / `Ledger`** — admite reservas
   privadas ao longo da rota (além da matriz 2×2 / quatro setores), com
   FIFO sob `maxConcurrentShadows`. Save path não aloca; revisita quente
   reutiliza ou recusa se evicto. Sem publicação no mundo vivo.
3. Integra o harness de passagens existente só nos testes (ordem de
   interesse), sem benchmark A/B de jogo.

H0/VAL-01 permanecem em **25%**: falta streaming real com assets/mods,
medições de setores/s e A/B equivalente. Sem Actions.

## Validação

ASan/UBSan: **8/8** `WorldGenerationStreamingScenarioTest` +
**EffectBoundary** (catálogo ≥78, VAL-01 ≥2 superfícies).

Artefato:
`/opt/cursor/artifacts/val01-route-save-2026-11-28.log`
(SHA-256 `a402aa14e332a18d6c6d95ef217548482e568585f318e8cef64322363af83239`).

## Limitações / próximo

Reserva de sombra é diagnóstica (`RetainedBytes=4096`), não
`sizeof(ServerTileSectorArray::Array)`. Sem WorldStorage/SQLite, sem
Steam assets, sem wall-clock. Próximo cloud-safe: amarrar call sites
MOD-01 / consumir transcript no pass harness com múltiplas passagens;
VAL-01 50% exige máquina local com save/assets.
