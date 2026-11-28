# H0: multipass + route-shadow applyOrigin (OT-33)

Data: 28/11/2026 UTC. Branch `cursor/h0-foundations-9f77`, base `5d81470c`.

[Multipass](sector-runtime-h0-val01-multipass-2026-11-28.md)
· [Rota/save](sector-runtime-h0-val01-route-save-2026-11-28.md)
· [Progressão](sector-runtime/progress.md)

## Estado: tip cloud-safe (sem claim 50%)

`WorldGenerationRouteShadowLedger::applyOrigin` aplica NewTerrain/Startup/
Saved/HotRevisit durante o driver multipass (FIFO ≤4). Fundações além da
primeira matriz, amarradas ao transcript VAL-01. Sem publish/A-B.

H0 permanece **25%**.

## Validação

ASan/UBSan: **12/12** `WorldGenerationStreamingScenarioTest`.

Artefato:
`/opt/cursor/artifacts/val01-multipass-shadow-2026-11-28.log`
(SHA-256 `f3c51f945f5f719a8a863c5a0aecd010c8ee6ab0fff08745e034f86e8eaee539`).

## Próximo

Call sites MOD-01 (Json/custom-terrain) ou comparador VAL-02 planeta — cloud-safe.
