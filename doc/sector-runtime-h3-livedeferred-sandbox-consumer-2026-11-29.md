# H3 — LiveDeferred AuthorizedSandbox consumer (FakeStorage)

Data: 29/11/2026 UTC. Branch `cursor/h3-livedeferred-sandbox-consumer-6f4b`.
Depends H1 tip `1e115746` (`authorizeLiveInstall` / `AuthorizedSandbox` /
`applyAuthorizedSandbox`).

## Objetivo

Consumir LiveDeferred **autorizado** no `PublicationLiveShadowHarness`:
intent `writesWorldStorage=true` + apply **só** FakeStorage (físico
`WritesWorldStorage=false`). Unauthorized permanece `LiveRefused`.

## API

| Método | Path |
| --- | --- |
| `refuseLiveDeferred` | sem authorize → LiveRefused |
| `publishAuthorizedLiveDeferred` | authorize → AuthorizedSandbox → FakeStorage |
| `publishConfirmedPassAuthorizedSandbox` | frontier WT-04 → mesmo path |

Status novo: `AuthorizedSandboxApplied`. Shadow `publishConfirmedPass` intacto.

## Validação

Filtro NoAssets `WorldGenerationH3LiveDeferredSandboxTest.*`.
Sem Desktop / WorldStorage OS / DenseUint32 / PlatformMatrix flip.

## Claim residual

Eixo vivo pós-100% cloud — FakeStorage sandbox fecha o gap cloud-safe máximo;
OS WorldStorage real continua Desktop.
