# Travas do universo nos caminhos que a #385 deixou

**Data:** 29/12/2026. **Branch:** `cursor/universe-lock-remaining-waits-34b6`, a partir do tip `a33f9e1df546eb77dbe84379057c30ab981c204c` de `cursor/integration-sector-runtime-7342`. Sem merge.

Contexto: [travas do universo](universe-lock-cycle-2026-12-28.md), caminhos adiados pela [PR #385](https://github.com/Modding-VK/OpenStarbound/pull/385). `logicalWindowPreview` continua desligado por padrão.

## Objetivo

`executeForClient`, `flyShips`, `processUniverseFlags`, `setPause` e o resto de `arriveShips` ainda esperavam um mundo com travas do universo presas. Um script desse mundo que chame `universe.*` pede as mesmas travas, e o servidor pode parar sem mensagem no log. O critério é o da #385: soltar `m_mainLock` e `m_clientsLock` antes da espera.

## O que o tip ainda fazia

| Caminho | Trava presa durante a espera |
| --- | --- |
| `executeForClient` | `m_clientsLock` em leitura; dentro da ação voltava a tomar `m_mainLock` |
| `setPause` | `m_clientsLock` em leitura; `m_mainLock` era solta e retomada à volta de cada mundo |
| `processUniverseFlags` | `m_clientsLock` em leitura; `m_mainLock` era solta só durante `placeDungeon` |
| `flyShips` | `m_clientsLock` em leitura durante `startFlyingSky` e `clients()`; a seguir voltava a pedir `m_mainLock` |
| `arriveShips` | o mesmo, durante `stopFlyingSkyAt` e `clients()` |

`createWorld` e a criação da nave em `arriveShips` já esperavam sem essas travas, desde a #385.

## Alteração

O código está em `StarUniverseServer.cpp`. As travas continuam a ser tomadas só para ler e gravar o estado do universo. A ordem continua `m_mainLock` e depois `m_clientsLock`.

- `executeForClient` copia o mundo do cliente, solta as duas travas e corre a ação sem as retomar. O comando volta a pedir as travas de que precisa, como já fazia quando corria com `m_mainLock` recursiva.
- `setPause` decide a pausa com a leitura dos clientes, solta essa trava, e espera cada mundo sem travas do universo. Os pacotes de pausa saem depois, para a lista de clientes lida de novo.
- `processUniverseFlags` solta as duas travas antes de `placeDungeon`.
- `flyShips` e `arriveShips` percorrem uma cópia dos pedidos. Soltam as duas travas antes de `executeAction` e de `clients()`. A coordenada da chegada continua a ser gravada antes de a nave estar pronta, como na #385.

### Ordem do modo padrão

No modo padrão a thread do universo é a única que trata estes pedidos no tick, e a pausa só vale com um cliente. A sequência observável mantém-se: o voo começa, a chegada grava a coordenada e só depois pára o céu da nave, o comando corre no mundo do jogador, a masmorra da flag é colocada quando o mundo da instância está pronto, e a pausa pára o relógio, os mundos e só então avisa o cliente.

Com as travas soltas, um pedido de voo no mesmo sistema pode entrar durante a espera da chegada. Isso já podia acontecer na #385, porque `arriveShips` soltava `m_mainLock` e o pacote só precisa da leitura de `m_clientsLock`.

### UUID repetido durante a chegada

O relatório da #385 descrevia um bloqueio sem scripts: `arriveShips` ou `flyShips` tinham `m_clientsLock` em leitura e voltavam a pedir `m_mainLock`, enquanto a entrada com o UUID de outro cliente tinha `m_mainLock` e esperava a escrita.

No tip atual esse ciclo já não se fecha pela entrada de clientes. `acceptConnection` não espera a escrita: usa `tryLock`, e a desconexão do UUID repetido corre na thread do servidor, em `reapConnections`. `flyShips` e `arriveShips` também correm nessa thread, por isso não se cruzam com essa desconexão. A espera com `m_clientsLock` presa continuava, e é essa espera que esta mudança tira. Não foi reproduzido em teste.

## Compatibilidade

Saves, protocolo, API Lua e configuração não mudam. Mods que chamem `universe.*` a partir de um mundo deixam de poder fechar o ciclo nestes cinco caminhos. O fallback de CPU e o caminho com `logicalWindowPreview` desligado usam o mesmo código de universo. Não há caminho GPU nesta correção.

Diferença de borda: se um segundo cliente entrar enquanto a pausa local espera os mundos, a pausa é desfeita, porque o multijogador não pausa. No modo padrão, com um cliente, isso não acontece.

## Evidência e limites

Leitura do código no tip `a33f9e1df546eb77dbe84379057c30ab981c204c` e do relatório `doc/universe-lock-cycle-2026-12-28.md`.

Compilação local de `source/game/StarUniverseServer.cpp` com g++ 13.3.0, `-std=c++17 -c`, includes de `source/` e `lib/linux/include`. O objeto foi gerado, código de saída 0. Não houve ligação do binário, teste, jogo, Tracy nem disparo de GitHub Actions. O preset `linux-release` não foi usado: esta máquina não tem `VCPKG_ROOT` nem Ninja.

Ficam de fora, como pedido:

- os globais de wiring que restam;
- corridas que não são esta espera, incluindo `m_tempWorldIndex`, `TeamManager::getTeam`, `m_shipSpecies` e a thread do sistema;
- a ordem `m_mainLock` e depois `m_luaLock` em `processChat`;
- o mutex do chat e o do contexto do cliente enquanto um comando ou um RPC espera um mundo;
- `handleWorldMessages`, `getWorld` e `worldDiedWithError`.

A checklist continua com a caixa do achado A aberta até à revisão independente desta mudança.
