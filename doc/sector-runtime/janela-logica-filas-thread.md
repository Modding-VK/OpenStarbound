# Janela lógica e filas por thread

[Índice](README.md) · [WorldThread](worldthread.md) · [Threads regionais](regional-threads.md)

Plano e contrato do runtime. O gate `logicalWindowPreview` fica desligado por padrão e preserva `m_generationQueue`. Com o gate ligado, a thread do mundo só publica setores lógicos e as sector threads processam o terreno.

**Tip lido:** `cursor/integration-sector-runtime-7342` @ `3219226b3eef5ecbc33b72498dde3a48bdb27e5a`

## Regra nova

A thread do mundo apenas define os setores lógicos ao redor do jogador.

O processamento de terreno fica integralmente paralelizado nas sector threads dos respectivos setores lógicos.

A thread do mundo não escolhe o próximo setor físico e não executa a geração. Cada setor lógico da janela tem a própria thread, e essa thread processa o terreno da sua região. Vizinhos entre regiões lógicas se coordenam entre essas threads.

## Restrição atual do código

No SHA `3219226b`, isso ainda não é o runtime.

- `WorldServer::update` chama `WorldStorage::generateQueue`. Essa função escolhe o próximo setor físico em `m_generationQueue` e chama `generateSectorToLevel`.
- `generateSectorToLevel` carrega o setor, espera vizinhos e pede cada etapa de geração na thread que está consumindo a fila, hoje a `WorldServerThread`.
- O commit de BaseTiles instala tiles e suja colisão nessa mesma thread. Microdungeon, CaveLiquid, Finalize, entidades e Lua também escrevem o mundo vivo ali.
- O pool `worldSectorWorkerPool` só prepara cópias privadas de BaseTiles. Ele não é a sector thread da região lógica.
- O preview `WorldSectorThreads` só assina metadados. Não gera terreno.

Essa escrita viva central é restrição do código atual. Não é a regra nova. Enquanto essa restrição existir, uma sector thread pode calcular, mas a instalação no `TileSectorArray` e nas entidades ainda cruza a `WorldServerThread`. O plano alvo segue a regra acima: o processamento do terreno da região fica na sector thread. A restrição atual precisa ser dita para a implementação não fingir que o código já publica em paralelo.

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
- região ausente é indisponível, não terreno vazio.

Dentro da mesma região lógica, a própria sector thread ordena os quatro setores físicos e o halo interno.

## Escrita no mundo vivo

Regra alvo: a sector thread processa o terreno da sua região, inclusive as etapas que hoje ainda rodam na thread do mundo.

Restrição atual do código: a `WorldServerThread` é o único escritor de tiles, colisão, líquidos, entidades e Lua. Resultado velho de BaseTiles é recusado por revisão, template e identidade. Enquanto essa restrição permanecer, a sector thread não pode instalar sozinha no mundo vivo. Este plano registra isso como limite do SHA, não como desenho novo.

A implementação futura só pode tratar a escrita como local da sector thread depois que a propriedade da região estiver definida. Até lá, o processamento pode ser paralelo e a publicação viva continua sendo o ponto que o código atual centraliza.

## Orçamento do tick

Hoje `WorldServer::update` calcula `generationTimeLimit` e `generateQueue` para quando o prazo ou `worldStorageGenerationLevelLimit` acaba. Esse corte existe porque a thread do mundo é quem gera.

Na regra nova, a thread do mundo não gasta esse orçamento escolhendo setor físico nem executando geração. O trabalho de terreno acontece nas sector threads, em paralelo.

Ainda assim cada sector thread precisa de um teto por passo: etapas concluídas, tempo ou memória. Esse teto é da própria thread e da região, não uma nova escolha central do próximo setor. Se a restrição atual de escrita viva ainda obrigar um commit na `WorldServerThread`, esse commit continua limitado pelo passo do mundo. Esse limite de publicação é consequência da restrição atual, não a volta da fila central como regra.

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

- Implementar, alterar código ou config, abrir o jogo.
- GPU, DenseUint32, externalização de NPC.
- Mudar `SectorsPerRegion` ou o tamanho do setor físico.
- Trocar o pintor da câmera ou o zoom.
- Alterar keep-alive, overlap ou os números vanilla de TTL.
- Merge e GitHub Actions.

## Arquivos

| Arquivo | Papel no plano |
| --- | --- |
| `source/game/StarWorldRegionPartition.hpp` | setor lógico 2×2 e limites da região |
| `source/game/StarWorldRegionPartition.cpp` | `regionForPosition`, `regionForSector`, `regionBounds` |
| `source/game/StarWorldClientState.cpp` | interesse publicado pelo cliente |
| `source/game/StarWorldServer.cpp` | hoje sinaliza setores físicos; no plano só define o conjunto lógico |
| `source/game/StarWorldServerThread.cpp` | thread do mundo |
| `source/game/StarWorldStorage.hpp` | filas atuais e preview de threads |
| `source/game/StarWorldStorage.cpp` | fila central, vizinhos, TTL, unload, `WorldSectorThreads` |
| `source/game/StarWorldGeneration.cpp` | geração e commit atuais |
| `source/game/scripting/StarWorldLuaBindings.cpp` | `loadRegion` vira setor lógico no conjunto |
| `source/frontend/StarExtrasMenu.cpp` | escolha THREAD |
| `source/frontend/StarWorldThreadingExtras.hpp` | gravação de `worldThreading` |
| `assets/opensb/interface/opensb/extras/extras.config` | aba THREAD |
| `doc/world-threading.md` | restrição atual do escritor único |
| `doc/sector-runtime/regional-threads.md` | thread por região 2×2 |

## Riscos

| Risco | Tratamento no plano |
| --- | --- |
| O código atual ainda gera e escreve na thread do mundo | Dito como restrição do SHA, não como regra nova |
| `N = 8` publica 64 sector threads | Teto do servidor e gate desligado por padrão |
| Vários clientes com `N` diferente | A thread do mundo une os setores lógicos e o servidor limita `N` |
| Vizinho em outra região | Coordenação só entre as duas sector threads |
| Unload com trabalho em voo | A sector thread revoga o próprio trabalho |
| Escrita viva ainda central | Publicação paralela não é assumida enquanto a restrição do código existir |
| `sectorWorkers` confundido com sector thread | Controles separados no Extras |
| Caminho legado | Gate desligado mantém `m_generationQueue` |

## Ordem, quando a implementação for pedida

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

Cada setor lógico publicado tem a própria thread e a própria fila dos setores físicos da região. A thread ordena essa fila, avança o terreno e publica nível, revisão e epoch. O vizinho de outra região espera esse fato. Fato ausente deixa o setor indisponível.

Quando a região sai do conjunto, a thread deixa de renovar o TTL, respeita keep-alive e overlap no unload, e encerra depois que os setores físicos dela saem da memória.

Cada etapa de geração da região — BaseTiles, MicroDungeons, CaveLiquid e Finalize — roda na sector thread, sobre cópia ou estado da região, sem o lock do mundo durante a etapa. Duas sector threads avançam etapas posteriores a BaseTiles ao mesmo tempo quando a dependência de vizinho já publicou o nível anterior. O lock fica no snapshot curto, no commit curto que publica o resultado, no update vivo da thread do mundo e nas consultas de fato, renovação e TTL. O apply de microdungeon, a colocação de plantas e entidades e a ativação de líquido entram nesse commit curto, porque escrevem o mundo vivo. Esse commit não serializa o cálculo das outras regiões e não devolve `m_generationQueue` como regra.
