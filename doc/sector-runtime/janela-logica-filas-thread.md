# Janela lógica e filas por thread

[Índice](README.md) · [WorldThread](worldthread.md) · [Threads regionais](regional-threads.md)

Plano e contrato do runtime. O gate `logicalWindowPreview` fica desligado por padrão e preserva `m_generationQueue`. Com o gate ligado, a thread do mundo só publica setores lógicos e as sector threads processam o terreno.

**Tip lido:** `cursor/integration-sector-runtime-7342` @ `3f46f54ee0ae1cc39450e82d8ebf051e365a7cf3`

## Regra nova

A thread do mundo apenas define os setores lógicos ao redor do jogador.

O processamento de terreno fica integralmente paralelizado nas sector threads dos respectivos setores lógicos.

A thread do mundo não escolhe o próximo setor físico e não executa a geração. Cada setor lógico da janela tem a própria thread, e essa thread processa o terreno da sua região. Vizinhos entre regiões lógicas se coordenam entre essas threads.

## Runtime na ponta atual

No SHA `3f46f54e`, a ponta da integração é o merge do PR #357. O runtime da janela lógica entrou pelo PR #349. Depois disso, a INT absorveu o isolamento do `WorldTemplate`, o join das sector threads antes do teardown Lua, a serialização do `LuaEngine` no PR #356 e a libertação da borda quando o vizinho não está publicado.

- `logicalWindowPreview` continua desligado por padrão. Com o gate desligado, `WorldServer::update` segue `generateQueue` e `m_generationQueue`.
- Com o gate ligado, a thread do mundo publica a janela lógica e não escolhe o próximo setor físico.
- Cada setor lógico publicado tem a própria sector thread. Essa thread processa BaseTiles, MicroDungeons, CaveLiquid e Finalize em cópia ou estado da região, sem o lock do mundo durante a etapa.
- `WorldTemplate::getBlockInfo` grava `m_blockCache` e os caches dos seletores. Esses caches são da thread dona. A sector thread pede emprestado um `WorldTemplate` privado durante a etapa e devolve-o antes do commit. Nenhuma cópia serve duas threads ao mesmo tempo. O limite por mundo é um lugar por núcleo, até 8, mais um reservado para o commit, que o pede e atualiza antes do live lock. Ver [templates emprestados](../sector-runtime-logical-template-pool-2026-12-28.md).
- O lock fica no snapshot curto, no commit curto, no update vivo e nas consultas de fato, renovação e TTL.
- A desconexão de um cliente, a gravação periódica e a leitura de chunks também tomam esse lock, na ordem `m_mutex`, lock vivo, `m_queueMutex`. Ver o [crash de 28/12/2026](../runtime-crash-remove-client-2026-12-28.md).
- Desligar o gate com o mundo aberto solta todas as posses desse lock na thread atual, espera o fim das sector threads e restaura a mesma profundidade. Depois do pedido, nenhuma região nova é publicada e nenhuma sector thread começa outro setor.
- As ações de `WorldServerThread::executeAction`, `spawnTargetValid` e as leituras de `addClient` também tomam esse lock. `activateSector` solta todas as posses da thread nesse mundo enquanto espera um setor e retoma-as no fim, sem pausar as sector threads.
- O apply de microdungeon, a colocação de plantas e entidades e a ativação de líquido entram no commit curto, porque escrevem o mundo vivo.
- Com o gate ligado, a borda da janela publicada avança quando o vizinho físico pertence a uma região fora do conjunto publicado. Vizinho publicado e ainda atrasado continua bloqueando. A região de fora não é gerada.
- No teste Desktop da ponta `3f46f54e`, com `logicalWindowPreview` ligado e o jogador parado, a janela publicada terminou a geração, inclusive a borda. Esse teste confirma o comportamento em jogo dessa ponta. Não altera o gate, que permanece desligado por padrão.

O pool `worldSectorWorkerPool` continua auxiliar. Ele não substitui a sector thread da região lógica. O preview `WorldSectorThreads` continua observacional. `sectorWorkers` continua sendo esse pool auxiliar.

## Janela lógica

A thread do mundo só produz o conjunto de setores lógicos.

- `N` é um inteiro de 2 a 8. A janela tem `N × N` setores lógicos.
- O centro é o setor lógico do jogador, `WorldRegionPartition::regionForPosition`.
- O deslocamento é `floor((N - 1) / 2)` para cada lado. Com `N` par, sobra um setor lógico a mais no sentido positivo de X e Y.
- Cada setor lógico cobre até 2×2 setores físicos, `SectorsPerRegion = 2`. A borda do mundo pode recortar a região. O eixo horizontal usa o wrap de `WorldGeometry`.
- A câmera continua desenhando `camera.worldTileRect()`. A janela lógica é o conjunto de regiões cujo terreno as sector threads processam.

| N | Setores lógicos na janela | Threads de setor lógico |
| --- | ---: | ---: |
| 2 | 4 | 4 |
| 3 | 9 | 9 |
| 4 | 16 | 16 |
| 5 | 25 | 25 |
| 6 | 36 | 36 |
| 7 | 49 | 49 |
| 8 | 64 | 64 |

Vários jogadores unem janelas. A thread do mundo publica a união dos setores lógicos. Ela não desce essa união para uma fila de setores físicos.

Pedidos que hoje não vêm da janela do jogador, como Lua `world.loadRegion`, continuam precisando de um setor lógico correspondente. A thread do mundo só acrescenta esse setor lógico ao conjunto. A sector thread dessa região processa o terreno.

## Uma thread por setor lógico

Para cada setor lógico publicado:

1. Nasce, ou já existe, a sector thread daquela região.
2. A thread tem a própria fila dos setores físicos da região, até quatro, mais o halo físico que a própria região precisa para fechar a geração.
3. A thread escolhe a ordem dos setores físicos dela, carrega e gera o terreno dessa região.
4. A thread do mundo não chama `generateQueue`, não lê `firstKey()` e não escolhe o próximo setor físico.

`sectorWorkers` continua sendo o pool auxiliar do processo. Não é o número de sector threads. O número de sector threads segue os setores lógicos publicados.

O caminho atual de `m_generationQueue` fica como comportamento legado enquanto o gate estiver desligado. Com o gate ligado, essa fila central deixa de ser quem escolhe e executa a geração.

## Vizinhos entre regiões lógicas

`adjacentSectors` continua sendo a vizinhança 3×3 física. BaseTiles não espera o nível de geração do vizinho. Do nível seguinte até Complete, o nível anterior da 3×3 continua obrigatório.

Quando o vizinho físico pertence a outra região lógica, as duas sector threads se coordenam:

- a thread dona publica nível de geração, revisão e epoch do setor que concluiu;
- a thread que precisa do vizinho espera esse fato;
- nenhuma das duas pede à thread do mundo qual vizinho gerar em seguida;
- a espera não forma ciclo: o nível anterior precede o nível seguinte;
- vizinho publicado e ainda atrasado continua bloqueando;
- vizinho cuja região não está publicada libera a borda: nenhuma thread publicará esse fato, e a região de fora não é gerada.

Com o gate ligado, a mesma regra vale em `neighborsReady`, na carga e no avanço de geração do mundo vivo. `logicalSectorRegionPublished` decide se a região do vizinho está no conjunto publicado. Região ausente do conjunto é ignorada na espera. Região publicada sem fato, ou com nível anterior ainda baixo, deixa o setor à espera.

Quando o halo do snapshot aponta para um setor não publicado e ainda não carregado, a cópia privada recebe tiles de fronteira `EmptyMaterialId`. Esses tiles ficam só no snapshot. Eles não entram no setor da região não publicada.

`EdgeAdvancesWhenNeighborRegionIsUnpublished` cobre a borda que chega a Complete sem gerar o setor da região de fora. `PublishedDelayedNeighborStillBlocksEdge` cobre a vizinha publicada presa em nível 0: a borda permanece em BaseTiles e só chega a Complete depois da liberação.

Dentro da mesma região lógica, a própria sector thread ordena os quatro setores físicos e o halo interno.

## Escrita no mundo vivo

A sector thread processa o terreno da sua região, inclusive MicroDungeons, CaveLiquid e Finalize.

O cálculo corre fora do lock. A publicação viva ainda passa pelo commit curto: snapshot e revisão são conferidos, e o resultado entra no mundo. Resultado velho é recusado por revisão. O apply de microdungeon, plantas, entidades e ativação de líquido ficam nesse commit.

A propriedade plena da região para escrita local da sector thread ainda não substitui esse commit. O processamento já é paralelo. A publicação viva continua centralizada no commit curto.

## Orçamento do tick

Com o gate desligado, `WorldServer::update` ainda calcula `generationTimeLimit` e `generateQueue` até o prazo ou `worldStorageGenerationLevelLimit`.

Com o gate ligado, a thread do mundo não gasta esse orçamento escolhendo setor físico nem executando geração. O trabalho de terreno acontece nas sector threads, em paralelo.

Cada sector thread tem um teto por passo: etapas concluídas, tempo ou memória. Esse teto é da própria thread e da região. O commit curto da publicação viva continua limitado pelo passo do mundo. Esse limite de publicação não devolve `m_generationQueue` como regra.

## Unload e TTL

A thread do mundo, ao mudar a janela, só retira o setor lógico do conjunto publicado.

A sector thread dessa região:

1. deixa de renovar o interesse dos setores físicos dela;
2. respeita `randomizedSectorTTL`;
3. mantém o setor se houver keep-alive ou overlap com setor de TTL positivo;
4. tira da própria fila o pedido cujo TTL acabou e que ainda não virou carga útil;
5. revoga trabalho em voo; resultado atrasado não entra;
6. descarrega os setores físicos quando o TTL acaba;
7. encerra a thread depois do drain do último setor membro.

Não encurtar TTL e não ignorar keep-alive para caber num número de threads. Setor lógico que saiu da janela, mas ainda tem TTL, continua com a thread até o unload.

A thread que termina o drain marca a própria região como terminada uma única vez, em `runRegion`, no mesmo passo em que confirma que nenhum setor ficou carregado. A partir dessa marca, uma nova publicação pode recolher a thread e criar outra para a mesma região, e a chave passa a pertencer à substituta. Antes de marcar, `runRegion` relê a publicação sob o mesmo mutex. Se a região voltou a ser publicada durante o passo, a thread fica: essa publicação encontrou-a viva e não criou outra, e `activateSector` publica só uma vez antes de esperar pelo setor. `RepublishDuringLastDrainPassKeepsTheRegionRunning` cobre esse caso. Depois da marca, a thread antiga não volta a marcar a região ao sair: uma segunda marca faria a publicação seguinte chamar `join` numa thread viva e publicada, com a thread do mundo presa. A saída por `stopping` não precisa de marca, porque `stop()` junta todas as threads. `stop()` muda o estado e avisa com o mutex do runtime seguro, e só depois faz `join` sem ele: sem o mutex, uma thread em pausa prestes a adormecer perdia o aviso. `StopWakesThreadThatIsAboutToSleepInPause` cobre esse instante. Uma exceção no passo não termina a thread: ela tenta de novo e segue o drain normal. `RepublishDuringThreadExitDoesNotJoinTheReplacement`, `StopCollectsThreadsThatNeverDrained` e `ExceptionKeepsRegionThreadCollectable` cobrem os três casos.

`unloadAll` e o destrutor do mundo juntam as sector threads antes de `uninit` de entidade ou de script. `LuaEngine` é compartilhado e não admite `Npc::init` numa sector thread enquanto outra thread destrói estado Lua. `stop()` espera o `loadSectorToLevel` em voo, inclusive a inicialização de entidade.

Com o gate ligado, a sector thread também inicializa entidades no commit de Finalize e em `loadSectorToLevel`. O `lua_State` do servidor não é seguro entre threads. `LuaEngine` serializa esse estado com um mutex recursivo, e o `ScriptCache` toma esse mutex antes do próprio. A thread do mundo segura o live lock durante o tratamento de pacotes e o resto do tick, além do `WorldServer::update`. `activateSector` solta todas as posses desse lock na thread atual para a sector thread concluir o setor, e depois restaura a mesma profundidade. Com `logicalWindowPreview` desligado, o caminho de `m_generationQueue` e a geração na thread do mundo permanecem iguais.

## Extras

Aba THREAD:

- lista `logicalWindowSize`: 2, 3, 4, 5, 6, 7, 8;
- gate `logicalWindowPreview`, desligado por padrão;
- gravação em `worldThreading`, pelo mesmo caminho dos outros itens THREAD;
- reset defaults desliga o gate e preserva chaves irmãs.

A escolha só altera o conjunto de setores lógicos que a thread do mundo publica. Não escolhe setor físico.

No servidor local, a janela nova vale no próximo tick, quando a thread do mundo republica o conjunto. Em servidor remoto, o Extras do cliente grava a config do cliente. A janela só muda o mundo se o interesse chegar ao servidor e o servidor aceitar o `N` dentro do teto dele.

Arquivos da entrada: `source/frontend/StarExtrasMenu.cpp`, `source/frontend/StarExtrasMenu.hpp`, `source/frontend/StarWorldThreadingExtras.hpp`, `assets/opensb/interface/opensb/extras/extras.config`.

## O que fica de fora

- GPU, DenseUint32, externalização de NPC.
- Mudar `SectorsPerRegion` ou o tamanho do setor físico.
- Trocar o pintor da câmera ou o zoom.
- Alterar keep-alive, overlap ou os números vanilla de TTL.
- Merge e GitHub Actions.

## Arquivos

| Arquivo | Papel no runtime |
| --- | --- |
| `source/game/StarWorldRegionPartition.hpp` | setor lógico 2×2 e limites da região |
| `source/game/StarWorldRegionPartition.cpp` | `regionForPosition`, `regionForSector`, `regionBounds` |
| `source/game/StarWorldClientState.cpp` | interesse publicado pelo cliente |
| `source/game/StarWorldServer.cpp` | com o gate ligado, publica o conjunto lógico; com o gate desligado, segue `generateQueue` |
| `source/game/StarWorldServerThread.cpp` | thread do mundo |
| `source/game/StarWorldStorage.hpp` | filas atuais, preview de threads e `logicalSectorRegionPublished` |
| `source/game/StarWorldStorage.cpp` | fila central, vizinhos, TTL, unload, `WorldSectorThreads` |
| `source/game/StarLogicalSectorRuntime.hpp` | runtime da janela lógica e mapeamento do setor físico |
| `source/game/StarLogicalTemplatePool.hpp` | templates emprestados às sector threads, com limite |
| `source/game/StarLogicalSectorRuntime.cpp` | sector thread, fila da região e espera de vizinho publicado |
| `source/test/logical_window_runtime_test.cpp` | borda com vizinho não publicado e vizinho publicado atrasado |
| `source/game/StarWorldGeneration.cpp` | geração e commit atuais |
| `source/game/scripting/StarWorldLuaBindings.cpp` | `loadRegion` vira setor lógico no conjunto |
| `source/frontend/StarExtrasMenu.cpp` | escolha THREAD |
| `source/frontend/StarWorldThreadingExtras.hpp` | gravação de `worldThreading` |
| `assets/opensb/interface/opensb/extras/extras.config` | aba THREAD |
| `doc/world-threading.md` | restrição atual do escritor único |
| `doc/sector-runtime/regional-threads.md` | thread por região 2×2 |

## Riscos

| Risco | Tratamento no runtime |
| --- | --- |
| Gate desligado | Caminho legado `m_generationQueue` permanece |
| `N = 8` publica 64 sector threads | Teto do servidor e gate desligado por padrão |
| Vários clientes com `N` diferente | A thread do mundo une os setores lógicos e o servidor limita `N` |
| Vizinho em outra região publicada | Coordenação só entre as duas sector threads; vizinho atrasado continua bloqueando |
| Vizinho de região não publicada | A borda avança; a região de fora não é gerada |
| Unload com trabalho em voo | A sector thread revoga o próprio trabalho |
| Escrita viva ainda central | Publicação paralela não é assumida enquanto a restrição do código existir |
| `sectorWorkers` confundido com sector thread | Controles separados no Extras |
| Caminho legado | Gate desligado mantém `m_generationQueue` |
| Cache de `WorldTemplate` compartilhado | Sector thread amostra um template privado; o template vivo fica com a thread do mundo |
| Região publicada de novo durante a saída da thread antiga | Só o drain marca a região como terminada; a thread antiga não marca a chave da substituta |
| Save & Quit com sector thread ainda em `Npc::init` | `unloadAll` junta as sector threads antes de destruir entidade ou script Lua |

## Ordem do runtime

1. Gate e conjunto de setores lógicos publicados pela thread do mundo.
2. Uma thread e uma fila por setor lógico da janela.
3. Processamento do terreno dentro da sector thread.
4. Coordenação de vizinhos entre sector threads.
5. Unload e TTL na própria thread da região.
6. Extras.
7. Tratar a escrita viva só depois de separar a restrição atual da regra nova.

O runtime atrás de `logicalWindowPreview` segue essa ordem. Com o gate desligado, o caminho legado permanece.

Com o gate ligado, a thread do mundo publica a janela lógica, o halo de duas regiões exigido pela dependência de geração, e os setores lógicos pedidos por `loadRegion` ou `generateRegion`. Ela não chama `generateQueue` e não executa `generateSectorToLevel`. `activateSector` só publica a região e espera a sector thread deixar o setor ativo.

O halo fica em duas regiões lógicas. Complete exige CaveLiquid na 3×3 física, CaveLiquid exige MicroDungeons, e MicroDungeons exige BaseTiles. A cadeia alcança três setores físicos. Uma região lógica tem dois setores físicos, então o setor externo da janela precisa da região vizinha e da região seguinte. Uma única região de halo não cobre o terceiro setor.

Cada setor lógico publicado tem a própria thread e a própria fila dos setores físicos da região. A thread ordena essa fila, avança o terreno e publica nível, revisão e epoch. O vizinho de outra região publicada espera esse fato. Fato ausente de região publicada deixa o setor indisponível. Vizinho de região fora do conjunto publicado libera a borda e não entra em geração. Na ponta `3f46f54e`, o teste com o jogador parado confirmou que a janela publicada termina, inclusive a borda.

Quando a região sai do conjunto, a thread deixa de renovar o TTL, respeita keep-alive e overlap no unload, e encerra depois que os setores físicos dela saem da memória.

Cada etapa de geração da região — BaseTiles, MicroDungeons, CaveLiquid e Finalize — roda na sector thread, sobre cópia ou estado da região, sem o lock do mundo durante a etapa. Duas sector threads avançam etapas posteriores a BaseTiles ao mesmo tempo quando a dependência de vizinho já publicou o nível anterior. O lock fica no snapshot curto, no commit curto que publica o resultado, no update vivo da thread do mundo e nas consultas de fato, renovação e TTL. O apply de microdungeon, a colocação de plantas e entidades e a ativação de líquido entram nesse commit curto, porque escrevem o mundo vivo. Esse commit não serializa o cálculo das outras regiões e não devolve `m_generationQueue` como regra.
