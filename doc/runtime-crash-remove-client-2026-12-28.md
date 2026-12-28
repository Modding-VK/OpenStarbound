# Crash ao desconectar com `logicalWindowPreview` ligado, 28/12/2026

**Branch:** `cursor/remove-client-stale-entity-ebca`, sobre a INT `056c14b2`
**Build observada:** plate Tracy da ponta `3f46f54e`
**Objetivo:** registrar a causa, a correção e os limites do ponteiro nulo em
`WorldServer::removeClient`.

`StarWorldServer.cpp` e `StarEntityMap.cpp` não mudaram entre `3f46f54e` e
`056c14b2`.

## Cenário e configuração

Sessão de teste manual, 01:02 a 01:05 (BRT), um jogador. O preview foi ligado
durante a sessão, por volta das 01:04:07. O log não grava esse valor: ele foi
deduzido dos contadores de geração e do número de threads. O crash ocorreu às
01:05:14, ao desligar o cliente.

## Artefatos

O dump fica fora do Git. Esta análise usou a leitura já feita dele, sem abrir o
arquivo.

| Artefato | Data | Tamanho | SHA-256 |
| --- | --- | --- | --- |
| `starbound.dmp` | 28/12/2026 01:05:17 | não registrado | não registrado |

A build foi identificada pelo GUID do PDB, `01946F13495D6F414C4C44205044422E`.

## Observado

- `c0000005`, leitura do endereço `0x4C`, em `Entity::originConnection`, chamado
  por `WorldServer::removeClient` (`StarWorldServer.cpp:558`).
- 236 threads, 136 delas de região: 135 esperavam `m_logicalWindowLiveMutex` e
  uma lia do disco.
- O `c00000fd` final é consequência: `fatalError` chamou a si próprio.

## Causa

São dois defeitos que se somam.

1. **Desreferência sem verificação, herdada do upstream.** O ciclo percorre uma
   cópia dos ids e chama `entity(entityId)->originConnection()`. Se a entidade já
   saiu do mapa, `entity()` devolve nulo. O código veio do commit `23db1594a`
   (permissões de mundo).
2. **Trava em falta, introduzida pela nossa integração.** Com o preview ligado,
   as threads de região carregam e descarregam setores sob
   `m_logicalWindowLiveMutex`, e isso remove entidades do mesmo `EntityMap`.
   `WorldServerThread::update` toma essa trava, mas
   `WorldServerThread::removeClient` só tomava `m_mutex`, que não exclui as
   threads de região. As threads são de `418403d3`; a trava em `update` é de
   `2d4af104`, que não cobriu os outros pontos de entrada.

O ciclo pode, portanto, falhar de duas formas:

| Via | Depende do preview |
| --- | --- |
| Outra thread descarrega um setor durante o ciclo | sim |
| O `uninit` de uma entidade remove outra na mesma thread | não |

A primeira combina com o dump. **O dump não mostra qual thread removeu a
entidade**, por isso a ligação com este crash é inferência; a corrida em si é
confirmada pela leitura do código.

## Correção

- `EntityMap::releaseConnectionEntities` passa a conter o ciclo e ignora ids que
  já saíram do mapa. A regra de posse não mudou.
- `WorldServerThread::removeClient` toma a trava viva. A ordem é `m_mutex`, trava
  viva, `m_queueMutex`, a mesma de `update`.
- A mesma trava passa a cobrir `playerRevivePosition`, que consulta o mapa logo
  antes de `removeClient` na desconexão, e `sync` e `readChunks`, cujos ciclos
  percorrem `m_sectorMetadata` e as entidades enquanto as threads de região as
  alteram.

A verificação de nulo continua necessária com a trava. O `uninit` de uma
entidade pode remover outra na mesma thread. Além disso, `activateSector` solta a
trava viva enquanto espera um setor, e um script pode chegar lá por
`world.setTemplate`, que chama `addClient` e `generateRegion`. Um admin chega ao
mesmo ponto com `UpdateWorldTemplatePacket`.

A primeira versão deste relatório citava `world.loadRegion`. Está errado: com o
preview ligado, `signalRegion` só anota o interesse e não chama `activateSector`.

## Ciclos vizinhos sem o mesmo defeito

| Ciclo | Motivo |
| --- | --- |
| `WorldServer::update`, `toRemove` | só chama `removeEntity`, que aceita id ausente |
| `WorldServer::removeClient`, `m_entityMessageResponses` | não consulta entidades |
| `WorldClient::clearWorld` | só chama `removeEntity` do cliente, que aceita id ausente |
| `WorldGenerator::clearTileEntities` e troca de bioma | seguram `EntityPtr` |
| `CommandProcessor`, remoção de stagehands | segura `EntityPtr` |

## Compatibilidade

Sem mudança em saves, protocolo, API Lua ou configuração. Com o preview
desligado, que é o padrão, a trava não é tomada e só muda a verificação de nulo.
Com o preview ligado, as threads de região esperam durante a desconexão e
durante a gravação periódica do mundo. Esse custo não foi medido.

## Validação

Linux x64, g++, RelWithDebInfo, sem GUI e sem Tracy:

- compilação de todos os alvos dessa configuração;
- `entity_map_tests`, 4 de 4;
- os mesmos testes sem a verificação de nulo: os dois que removem entidades
  durante o ciclo terminam em falha de segmentação, os outros dois passam;
- suíte `NoAssets`, 170 de 170.

## Não validado

- O jogo não foi aberto e a desconexão com preview ligado não foi repetida.
- **A trava não tem teste automático.** `WorldServerThread` exige um
  `WorldServer` com os assets do jogo, que não existem no CI. Os testes cobrem a
  remoção durante o ciclo, não a corrida entre threads.

## Riscos encontrados e não alterados

Todos dependem do preview ligado e vêm da leitura do código, sem reprodução:

1. **Desligar o preview durante a sessão pode travar o mundo.**
   `WorldServerThread::update` segura a trava viva quando
   `WorldServer::update` chama `setLogicalWindowPreview(false)`, que espera o fim
   das threads de região. Uma delas pode estar à espera dessa trava.
2. **As threads de região podem ficar em pausa.** `activateSector` as pausa
   quando quem chama já segura a trava, e só outra chamada a `activateSector` as
   retoma. A trava nova em `removeClient` acrescenta um caminho para isso.
3. **`updateAllEntities` e `forAllEntities` guardam ponteiros para dentro do
   mapa.** Se um script soltar a trava por `world.setTemplate` durante o ciclo,
   uma região pode apagar uma dessas entradas.
4. **`executeAction`, `addClient` e `spawnTargetValid` ainda não tomam a trava
   viva.** `executeAction` corre ações arbitrárias e pede uma auditoria própria.

## Próximos passos

1. Revisão independente, por ser mudança de threading.
2. Com autorização, repetir a rota com o preview ligado e desconectar várias
   vezes durante a geração.
3. Decidir sobre os riscos 1 a 4, começando pelo 1.
