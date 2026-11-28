# H2: prefetch/product cache além da primeira sombra (50%)

Data: 28/11/2026 UTC. Branch `cursor/h2-products-prefetch-9f77`, base `b1162b5d`.
APIs H1 consumidas (já em tip anterior): `PreparedSector-payload`,
`PreparedSector-WorldStorage-path`.

[Memória](sector-runtime/memory-and-prefetch.md)
· [Progressão](sector-runtime/progress.md)
· [Consume H1](sector-runtime-h2-prepared-sector-consume-2026-11-27.md)

## Estado: contratos H2 em 50% (sombra local)

| Contrato | Entrega além do 1º recorte | Ainda 75%+ |
| --- | --- | --- |
| RAM-02 | `insertPayload` / `payload` / `contentToken` opacos | install WorldStorage vivo |
| RAM-03 | fairness multi-`worldId` + `applyExternalPressure` | RSS real do processo |
| RAM-04 | `staleWorldGenerationPrefetchSectors` + `dropStale` + `seedPrefetchPayloads` | carga Tiles em WorldStorage |
| RAM-05 | `closeWorld` / `flushProcess` | teardown acoplado ao WorldServer |
| WT-03 | `markAllAdmittedReady` + ciclos/transições sync | WorldThread / bench startup vivo |
| IO-01 | `contentToken` + `completePromotion` ledger | SQLite / callbacks de install |

`PreparedSector::tryPreparePayload` / `tryShare` amarram payloads reais e
compartilhamento de consumidor sem segundo produtor. `payloadView` lê bytes
residentes quando presentes. Sem VAL-01, sem mouse, sem escrita WorldStorage.

## Validação

Suite NoAssets filtrada (cache/prefetch/batch/decode/PreparedSector): ver artefato
de corrida local quando o build `linux-release` estiver disponível neste
ambiente; tip documenta os casos novos abaixo.

Novos casos: opaque payload + contentToken; multi-world fairness; external
pressure / closeWorld / flushProcess; route-change stale + seed payloads;
sync drain batch; completion ledger; preparePayload + share.

## Limitações

Cloud-safe: sem assets Steam, sem install vivo, sem SQLite. 75% exige
integração com WorldStorage/WorldThread/RSS medido.
