# Carga de setor gravado e serialização noutro fio

**Data:** 01/01/2027. **Ramo:** `cursor/c2me-carga-serializacao-4d5a`. **Base:** `cursor/integration-sector-runtime-7342` @ `0c9f08ef17a9ba5a18fda4bef32362d64908c607`.

Plano: etapas 4 e 5 de adequação C2ME. O setor continua 32×32. O formato gravado não muda.

## Objetivo

Tirar do fio que pede a carga a leitura e a descodificação do setor já gravado. A instalação de tiles e entidades continua nesse fio, serializada. A descarga tira um instantâneo dos tiles e das entidades; a compressão e a escrita passam para um fio de disco. Uma leitura seguinte vê a gravação ainda pendente. Um setor gravado abaixo de `Complete` retoma a geração a partir do nível guardado. Uma falha de leitura não regenera o setor.

## O que mudou

`WorldStorage` passa a ter um fio `WorldStorageDisk`.

- `findSectorRecord` devolve os bytes comprimidos de uma escrita ainda pendente. Se não houver escrita pendente, o fio de disco lê a base.
- `readSavedTileSector` e `readSavedEntitySector` descodificam nesse fio. O chamador espera o resultado e só depois instala.
- `unloadSectorToLevel`, `syncSector` e a gravação de entidades zombie publicam um instantâneo e seguem. O fio de disco comprime e insere.
- `sync`, `readChunks` e o destrutor esperam as escritas pendentes antes do commit, da leitura integral ou do fecho.
- `closeAfterFailure` pára o fio sem gravar o que ainda não entrou na base, e o rollback desfaz o que ainda não foi commitado.

O índice de unique ids continua no fio que descarrega. `generateQueue`, o teto de trabalhadores, a ordem das filas, o ritmo de envio e a política de descarga não mudaram.

## Sobreposição com a etapa 1

O ramo `cursor/c2me-trabalho-fora-tick-7342` @ `90d963b2` também altera `source/game/StarWorldStorage.cpp` e `source/game/StarWorldStorage.hpp`. Os trechos não são os mesmos: a etapa 1 acrescenta código junto de `logicalComputeLeaseLimit` e do snapshot lógico. Esta entrega mexe na carga, na descarga e no fim do ficheiro. Os dois ramos partem de `0c9f08ef`. A junção posterior precisa de rever esses dois ficheiros. Nenhum ficheiro da etapa 1 foi sobrescrito neste ramo.

## Testes

Build local Linux `RelWithDebInfo`, sem Tracy, disco a 41%.

| Teste | Resultado | Bytes | SHA-256 do log |
| --- | --- | ---: | --- |
| `world_storage_disk_thread_tests` | 2 passaram | 677 | `3ae666ca0ee75e0ffc27d3dd6aad4a19bb1f3dc3aaaf64a25ff60679b6e72890` |
| `client_world_chunks_tests` | 62 passaram | 10063 | `69638929dcc294b28ab5521c05c24af7feffd12d63e258c8f15a1a4775e7ef9f` |
| `logical_window_preview_toggle_tests` | 13 passaram | 2646 | `59107ee843ca7ff8c57b2ccad020631af6b986198d48c0e56f785c4a99983450` |

`ReloadSeesAWriteThatIsStillPending` segura a inserção, descarrega, volta a carregar o mesmo tile e, depois de libertar a escrita, reabre o mundo a partir de `readChunks`. `SavedSectorBelowCompleteResumesGeneration` grava o setor em `CaveLiquid`, recarrega e observa que a geração seguinte pedida é `Finalize`. Um setor `Complete` não volta a pedir geração.

Os logs ficam fora do Git.

## Limites

O chamador da carga completa continua à espera da leitura e da descodificação. O trabalho corre no fio de disco; a instalação continua no fio que pediu. Não há medição de tempo do tick. O jogo não foi aberto. Não houve Actions, merge nem alteração de `main`.

Sanitizers não correram. Estes testes não afirmam ausência de fugas.
