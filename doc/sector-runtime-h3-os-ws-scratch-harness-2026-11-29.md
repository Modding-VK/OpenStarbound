# H3 — OS WorldStorage scratch harness + probe (T1/T2)

Data: 29/11/2026 UTC. Branch `cursor/h3-os-ws-scratch-harness-6f4b`.
Pin material: `af659805` (`loadHarnessSector`). ACEITA Desktop sample permanece
**HOLD** até BR-05 PASS — este tip **não** é sample Desktop.

## Objetivo

Fechar gap tipável T1+T2: AuthorizedSandbox → caminho OS scratch
(`writesWorldStorage` **físico** true), separado do FakeStorage-only consumer.

## Entregas

| ID | Artefato |
| --- | --- |
| T1 | `StarWorldGenerationLivePublishOsStorage.hpp` — OsFakeScratch + harness NoAssets |
| T1 | gtest `WorldGenerationH3OsWsScratchTest` |
| T2 | `StarWorldGenerationLivePublishOsWorldStorageHost.hpp` — scratch `.world` + `loadHarnessSector` |
| T2 | probe `world_generation_h3_os_ws_vivo_probe` |

## Cloud vs Desktop

| Path | PHYSICAL writes | SQLite | Root |
| --- | --- | --- | --- |
| OsFakeScratch (gtest) | true (ledger) | false | false |
| OsWorldStorageHost (probe) | true | true | true |

## Fora

Sample Desktop ACEITA · tip só-docs · DenseUint32 · PlatformMatrix flip · mouse.

## Validação

- NoAssets: `WorldGenerationH3OsWsScratchTest.*`
- Desktop (pós BR-05 + GO): probe `<assets> <storage-h3-os-ws-vivo>`
