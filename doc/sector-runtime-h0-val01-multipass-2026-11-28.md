# H0 / VAL-01: transcript amarrado ao pass harness multi-passagem

Data: 28/11/2026 UTC. Branch `cursor/h0-foundations-9f77`, base `622438d2`.

[Rota/save](sector-runtime-h0-val01-route-save-2026-11-28.md)
· [Validação](sector-runtime/validation-and-telemetry.md#val-01--benchmark-de-streaming)
· [Progressão](sector-runtime/progress.md)

## Estado: tip cloud-safe (sem claim 50%)

Além do cenário rota/save:

1. **`worldGenerationStreamingPassWindows`** — divide a rota em janelas
   `floor(tick / budget)` (orçamento virtual).
2. **`worldGenerationStreamingObserveTranscript`** — classifica completions
   observadas (ticks monotônicos) com a mesma origem do plano.
3. **`worldGenerationStreamingRunMultiPass`** (harness de teste) — alimenta
   o `PassHarness` janela a janela, registra HotRevisit sem regenerar, drena
   filas restantes; confere tallies de origem vs plano.

H0/VAL-01 permanecem em **25%**. Sem streaming real/A-B. Sem Actions.

## Validação

ASan/UBSan: **11/11** `WorldGenerationStreamingScenarioTest`.

Artefato:
`/opt/cursor/artifacts/val01-multipass-2026-11-28.log`
(SHA-256 `00b479490af1c5b0fb4e7a884c1391be22fd63cdac93ada18e860545b7170fb8`).

## Limitações / próximo

Ordem de `tickMs` observada segue o relógio do harness (não necessariamente
`arriveTickMs` do plano). Sem WorldStorage/assets. Próximo cloud-safe:
call sites MOD-01 ou amarrar route-shadow ao driver multi-pass.
