# H1 / CPU-01 — contexto privado + gates H0 (50% sombra)

Data: 28/11/2026 UTC. Branch `cursor/h1-graph-cpu-9f77`.

[Residual 47,5%](sector-runtime-h1-residual-47-2026-11-28.md)
· [Composite H0](sector-runtime-h0-composite-context-2026-11-26.md)
· [Progressão](sector-runtime/progress.md)

## Objetivo

Fechar o residual CPU-01 cloud-safe: gates H0 (identidade, revisão viva,
assetGeneration hotReload/loadMods) antes do handoff H1 → PreparedSector,
sem WorldTemplate compartilhado e sem install.

## Entrega

`WorldGenerationPrivateComputeContext` (move-only):

- `tryOpen` — valida gates H0; admite `SectorShadow` privado
- `revalidate` — StaleRevision / StaleAssetGeneration
- `canReuse` — afinidade worldEpoch + templateRevision + assetGeneration
- `handoffPrepared` — BaseTilesPrivate com `installAuthorized=false`
- `reachesLiveTemplate()` / `reachesLiveWorldStorage()` sempre false

## Marco

- **CPU-01** 25→**50%** local sombra
- Frente H1 **50%** (20/40) por rubrica — **sem claim de adoção**
- 75% exige jobs no caminho vivo / WorldTemplate profundo

## Validação

4 testes `WorldGenerationPrivateComputeContext*`. Syntax-check. Sem Actions.
Sem live WorldStorage.
