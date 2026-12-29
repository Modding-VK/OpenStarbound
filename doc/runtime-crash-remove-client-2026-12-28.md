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
- **A trava não tem teste automático.** Os testes desta
  correção cobrem a remoção durante o ciclo, não a corrida entre threads. O
  ambiente com `WorldServerThread` só surgiu na continuação "Ações do mundo sob a
  trava viva", que testa outras chamadas.

## Bloqueio ao desligar o preview durante a sessão

Corrigido na branch `cursor/preview-off-live-lock-ebca`, que já inclui a INT em
`a93ed84d`, com os PRs #362, #363 e #364.

**Causa.** `WorldServerThread::update` segura a trava viva quando
`WorldServer::update` chama `setLogicalWindowPreview(false)`. Essa função esperava
o fim das threads de região depois de soltar só a posse dela, não a de quem a
chamou. As threads de região precisam da mesma trava para terminar.

**Observado no jogo.** Sessão de 28/12/2026, 01:43 a 01:45 (BRT), build Tracy da
ponta `3f46f54e`. O jogo congelou, sem exceção:

- a última linha do log, às 01:44:53, é a gravação da configuração, e a única
  diferença gravada é `logicalWindowPreview` de `true` para `false`;
- em três segundos o processo passou de 118 para 48 threads e ficou assim;
- o Windows registrou "Application Hang" (evento 1002) às 01:45:43.

O log fica fora do Git: `starbound.log.2`, de 28/12/2026, tamanho e hash não
registrados. **Não há dump nem pilhas**, portanto a ligação entre este congelamento
e a causa acima é inferência.

**Reprodução.** `logical_window_preview_toggle_tests` usa um `WorldStorage` e
threads de região reais, com um `Root` feito de arquivos mínimos do próprio teste.
O teste desliga a opção com a trava viva segura, que é o estado em que
`WorldServerThread::update` a desliga. Os seis testes escritos antes da correção
excediam o limite de 10 s no código anterior. O caminho completo, por
`WorldServerThread::update`, é coberto por `logical_window_world_actions_tests`,
descrito em "Ações do mundo sob a trava viva".

**Correção.**

- `stopLogicalWindowThreads` solta todas as posses da thread atual, espera o fim
  das threads de região e restaura a mesma profundidade. `setLogicalWindowPreview`
  usa essa função.
- A opção é desligada sob a trava antes da espera, e `publishLogicalWindow` a
  verifica sob a mesma trava. Nada publica regiões entre o pedido e a parada.
- Uma thread de região que acorde depois do pedido não começa setor novo. Antes,
  todos os vizinhos passavam a contar como não publicados, e um setor podia avançar
  como se estivesse na borda da janela. Uma etapa já iniciada termina e é gravada.
- `WorldServerThread::update` toma a trava viva mesmo com o preview desligado,
  porque `WorldServer::update` pode ligá-lo no meio do tick. Antes, o resto desse
  tick corria sem a trava, ao lado das threads recém-criadas.

**Estado durante a espera.** Com a trava solta, as threads de região ainda usam o
host, os templates e o armazenamento. O host só é destruído depois do fim de todas,
e `~WorldServer` e `~WorldStorage` param as threads antes de desmontar o resto. O
runtime já saiu do `WorldStorage` nesse momento, e quem o consulta sob a trava
trata a ausência. Três testes cobrem isso: desligar e destruir o armazenamento com
etapas a meio, e alternar a opção 40 vezes com trabalho pendente.

O tick que desliga a opção espera o fim da etapa em curso em cada região. Esse
tempo não foi medido no jogo.

**Junção com o PR #364.** A espera passa por `joinLogicalSectorRuntime`, que fecha
o conjunto de moldes antes de parar as threads e liberta os moldes parados depois.
Chamar `stop()` diretamente deixaria o conjunto aberto e os moldes na memória.

**Dependência.** `LogicalSectorRuntime::stop` podia perder o aviso para uma thread
em pausa prestes a dormir. O PR #362, já integrado, corrige isso.

**Limite da contagem.** A contagem das posses é por thread, não por mundo. Uma
thread que segurasse a trava do mundo A e parasse o mundo B soltaria a de B vezes a
mais. Corrigido na continuação "Ações do mundo sob a trava viva".

## Achados da revisão independente

A revisão aprovou o SHA `9bb237e4`. Todos vêm da leitura do código.

| | Achado | Estado |
| --- | --- | --- |
| A | Um script que chame `universe.*` no `init` ou `uninit` pede as travas do universo com a trava viva segura. A thread do universo pode ter essas travas e esperar a viva. | registrado |
| B | `UniverseServer::updateShips` lia os chunks da nave sem a trava viva. | corrigido |
| C | Quatro acessos a `m_clientInfo.get` lançam exceção se o cliente de destino já saiu. Em `removeClient`, isso salta a remoção e marca o mundo com erro. Só multijogador. | registrado |
| D | `addClient` corria scripts com a trava do `LuaEngine` e sem a viva. As threads de região pedem as duas na ordem inversa. | corrigido |
| E | O caminho por `world.loadRegion` descrito neste relatório não existe. | corrigido acima |
| F | Com o mapa de calor ligado, `WorldServerThread::run` consulta o `EntityMap` só com `m_mutex`. | corrigido na continuação "Ações do mundo sob a trava viva" |

**B.** A leitura passa por `WorldServerThread::readChunks`, que devolve vazio em
caso de erro. Um conjunto vazio apagaria todos os chunks da nave, por isso é
ignorado aqui. As outras chamadas a `readChunks` em `StarUniverseServer.cpp` não
têm essa verificação e não foram alteradas. A leitura ocorre com `m_mainLock`
seguro, portanto este ponto também entra no achado A.

**D.** `addClient` toma a trava viva depois de `generateRegion` e até o fim. Isso
cobre os scripts e a inclusão em `m_clientInfo`. Tomá-la antes faria
`activateSector` deixar as threads de região em pausa (risco 1 abaixo). A procura
do ponto de partida, antes desse trecho, continua sem a trava, com uma exceção: a
procura por entidade única. `loadUniqueEntity` carrega um setor e corre scripts, por
isso `addClient` e `spawnTargetValid` tomam a trava só durante essa procura.

## Riscos encontrados e não alterados

Todos dependem do preview ligado e vêm da leitura do código, sem reprodução:

1. **As threads de região podem ficar em pausa.** Corrigido na continuação
   abaixo. `activateSector` as pausava quando quem chama já segura a trava, e só
   outra chamada a `activateSector` as retomava. O terreno parava de ser gerado.
2. **`updateAllEntities` e `forAllEntities` guardam ponteiros para dentro do
   mapa.** Se um script soltar a trava por `world.setTemplate` durante o ciclo,
   uma região pode apagar uma dessas entradas.
3. **`executeAction`, `spawnTargetValid` e a primeira parte de `addClient` não
   tomavam a trava viva.** Corrigido na continuação abaixo.

## Ações do mundo sob a trava viva

Riscos 1 e 3 e achado F, na branch `cursor/world-action-live-lock-ebca`, sobre a INT
`79899e8c`, que já inclui o PR #379 (tabela de setores).

**Correção.**

- `executeAction` toma a trava viva, na ordem `m_mutex`, trava viva.
- `addClient`, `findPlayerStart` e `findPlayerSpaceStart` tomam-na em cada leitura
  de entidades, tiles e template, e soltam-na antes de `generateRegion`.
- `activateSector` já não pausa as threads de região. A pausa vinha de um desenho
  em que o fim do tick as retomava. O commit `c942ded0` removeu essa retomada. O
  risco 1 entra aqui porque uma ação sob a trava também gera terreno: ao subir o
  nível da nave, `setCentralStructure` chama `generateRegion`.
- A preparação do mundo, antes de existir `WorldServerThread`, corria ao lado das
  threads de região: a primeira geração, dentro do construtor, já as lança. O
  construtor, `setCentralStructure` e `initLua` tomam a trava viva. As threads param
  no fim do construtor e depois de montar a nave nova, para que propriedades, relógio
  e regras do mundo sejam definidos sem elas. A geração ou o tick seguinte
  relança-as.
- Isso inclui os mundos de masmorra flutuante, em que o construtor gera as regiões
  da masmorra e depois ainda grava a gravidade e procura o ponto de partida. Esses
  mundos têm uma única masmorra, por isso nenhuma outra carrega setores a seguir.
- `recordSectorHeatMapTick` (achado F) procura o jogador no mapa de entidades sob a
  trava. É uma procura por id, uma por cliente local até achar o jogador. O resto da
  amostra não usa dados que as threads de região alterem e corre sem a trava.
- As posses da trava são contadas por mundo. O contador era único por thread, e um
  script pode, pelo universo, correr uma ação noutro mundo. `activateSector` soltava
  então a trava do segundo mundo mais vezes do que a tinha tomado, e deixava-a presa.

Uma ação que gera terreno solta a trava enquanto espera as threads de região e
retoma-a antes de continuar. Ela não pode guardar ponteiros para entidades, tiles
ou setores através de `generateRegion`.

**Prova.** `logical_window_world_actions_tests` corre um `WorldServer`, a sua
`WorldServerThread` e threads de região reais, com arquivos mínimos do próprio
teste. Isso também cobre o caminho que faltava no bloqueio ao desligar o preview: o
teste muda a opção com o mundo em execução e passa por `WorldServerThread::update`.

| Teste | Sem a correção |
| --- | --- |
| ações, `spawnTargetValid` e destino por entidade única esperam a trava | falham |
| gerar terreno dentro de uma ação mantém a trava ao voltar | falha |
| gerar num mundo mantém a trava de outro | bloqueia até o limite do teste |
| threads de região continuam depois de uma ação gerar terreno | falha se só a pausa voltar |
| mudar a opção com o mundo em execução | bloqueia até o limite do teste, se só a correção do bloqueio sair |
| `initLua` com um `UniverseServer` real espera a trava | falha, 3 de 3 |
| preparar o mundo como em `shipWorldPromise` | 8 a 10 avisos do ThreadSanitizer por corrida, 3 de 3 |
| a procura do jogador no mapa de calor espera a trava | falha, 3 de 3 |

As leituras dentro de `findPlayerStart` e `findPlayerSpaceStart` não têm um teste
que falhe sem a trava. Um teste corre-as ao lado das threads de região.

O mesmo vale para os mundos de masmorra flutuante. O teste gera uma masmorra real e
confirma que o construtor termina com a trava segura, mas também passa sem ela. A
corrida nesse caminho vem da leitura do código.

**Validação**, em Linux x64, g++, sem GUI e sem Tracy, no código `4ec1ac9a`:

- ThreadSanitizer a `-O1`, 34 símbolos `__tsan_` no binário: os 14 testes, 5
  corridas, 0 avisos, código de saída 0;
- os 10 testes de desligar o preview e o da tabela de setores, 3 corridas cada, com o
  mesmo resultado;
- a coluna "Sem a correção" das três últimas linhas foi medida na mesma
  configuração, antes de reaplicar a branch em `79899e8c`: código do jogo da INT
  `a62ed698` com o PR #379, e `stopSectorThreads` vazio;
- AddressSanitizer: 39 símbolos `__asan_`, os 14 testes, 5 corridas, 0 erros, código de
  saída 0, sem detecção de vazamentos;
- compilação normal de todos os alvos e suíte `NoAssets`, 175 de 175.

O `UniverseServer` do teste é construído, mas não é iniciado, e não tem jogadores. O
jogo não foi aberto.

**Custo.** Com o preview ligado, as threads de região esperam enquanto uma ação
corre. Não foi medido no jogo. Com o preview desligado, a trava não é tomada.

**Achado A.** Continua aberto e ganha mais um ponto: as ações pedem a trava viva,
e algumas correm com travas do universo ou do contexto do cliente.
A primeira parte está corrigida em
[universe-lock-cycle-2026-12-28.md](universe-lock-cycle-2026-12-28.md).

## Validação da continuação

Linux x64, g++, RelWithDebInfo, sem GUI e sem Tracy, no código `b687b607`, que
inclui a INT em `a93ed84d`:

- compilação de todos os alvos dessa configuração;
- suíte `NoAssets`, 172 de 172;
- `logical_window_preview_toggle_tests`, 10 de 10, e 100 repetições com código de
  saída 0;
- os mesmos dez com AddressSanitizer, 20 repetições: 0 avisos, código de saída 0. A
  detecção de vazamentos ficou desligada;
- os mesmos dez com ThreadSanitizer, a `-O1`, 20 repetições: 0 avisos, código de
  saída 0. Não passam por `WorldServer` nem por Lua;
- com `stop()` direto em vez de `joinLogicalSectorRuntime`, o teste do conjunto de
  moldes falha nos 30 ciclos;
- sem a verificação que impede trabalho novo, o teste correspondente falha: 16
  setores são carregados depois do pedido. Medido antes da junção da INT.

**Correção.** Uma versão anterior deste relatório dizia que os testes tinham
passado com AddressSanitizer. Era falso: o `CMakeLists.txt` substitui
`CMAKE_CXX_FLAGS_RELWITHDEBINFO` e apagou `-fsanitize`. A opção tem de ir em
`CMAKE_CXX_FLAGS` e `CMAKE_C_FLAGS`, e o binário confirma-se com
`nm <binário> | grep -c __asan_` (ou `__tsan_`).

B e D não têm teste automático. O jogo não foi aberto.

## Próximos passos

1. Revisão independente desta branch, por ser mudança de threading.
2. Com autorização, no jogo: desconectar várias vezes durante a geração com o
   preview ligado, e ligar, desligar e ligar de novo na mesma sessão.
3. Tratar o risco 2, o achado A e o achado C.
