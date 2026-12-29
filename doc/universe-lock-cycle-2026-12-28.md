# Travas do universo presas enquanto espera um mundo

**Data:** 28/12/2026. **Branch:** `cursor/universe-lock-cycle-ebca`, sobre `cursor/world-action-live-lock-ebca` (PR #383), que assenta na integração `79899e8c`. **Atualizado em 29/12/2026:** a integração `c0b6af92` entrou por merge (commit anterior deste branch: `06cd4a66`). O que mudou está em [Junção com a integração `c0b6af92`](#junção-com-a-integração-c0b6af92); o resto descreve o estado anterior.

[Crash ao desconectar, achado A](runtime-crash-remove-client-2026-12-28.md) · [Checklist](regional-runtime-execution-checklist.md)

## Objetivo

A thread do universo esperava um mundo com `m_mainLock` ou `m_clientsLock` presas. Os scripts desse mundo podem chamar `universe.*`, que pede as mesmas travas. Cada lado espera pelo outro e o servidor para, sem exceção nem mensagem no log.

Não há registo disto no jogo. Nos assets base, no opensb e em 47 mods lidos, nenhum script de mundo chama `universe.*` e nenhum define `overrideWarp`. O defeito afeta mods que o façam.

## Causa

| Caso | O universo espera com | O script pede | Preview |
| --- | --- | --- | --- |
| 1. Warp para um mundo ocupado enquanto outro jogador entra | `m_clientsLock` em leitura | `m_clientsLock`: quem entra espera para escrever e, a partir daí, ninguém começa a ler | tanto faz |
| 2. Warp para um jogador, incluindo o próprio | `m_mainLock` | `m_mainLock` | tanto faz |
| a) Subir o nível da nave | `m_mainLock` | `m_mainLock`, no `init` de uma entidade que uma thread de região carrega | só ligado |
| b) Criar um mundo (`setWeather`, `weatherList`, chegada da nave) | `m_mainLock` | `m_mainLock`, no `init` do mundo | tanto faz |

`overrideWarp` corria com as duas travas presas e bloqueava da mesma forma.

## Correção

O código está em `StarUniverseServer.cpp`. A regra é: não chamar um mundo, nem um script, com uma trava do universo na mão.

- `warpPlayers` trata um cliente de cada vez em `warpPlayer` e `openSubWorlds`. As travas são tomadas só para ler e gravar o estado do universo.
- `resolveWarpAction` copia o cliente e o mundo de destino e solta as travas antes de correr `overrideWarp` e de perguntar a posição ao mundo.
- `updateShips` percorre uma cópia da lista de clientes e corre a ação da nave sem travas.
- `createWorld` tenta de novo a cada milissegundo, sem travas entre tentativas.
- `arriveShips` já não usa `createWorld`: espera pela nave nos ticks seguintes, como já fazia com o planeta. A correção de `createWorld` não bastava, porque `arriveShips` tem as suas próprias travas.

### O que pode mudar com as travas soltas

| Mudança | Tratamento |
| --- | --- |
| O cliente sai durante o warp | `doDisconnection` espera o fim do warp desse cliente. Um cliente que está a sair não começa um warp. Limpar depois não serviria: enviar pacotes a um cliente que já saiu lança uma exceção e marca o mundo com erro |
| O mundo fecha durante o warp | O cliente volta ao mundo anterior ou à nave |
| Chega outro pedido de warp | O pedido sai da fila antes de ser tratado, por isso o mais recente fica e é tratado a seguir |

`doDisconnection` solta `m_mainLock` enquanto corre os seus scripts, porque `overrideWarp` passa a correr só com a trava de Lua.

### Outros defeitos corrigidos no mesmo código

- Um pedido de warp feito durante outro era apagado com ele.
- Se `addClient` falhasse, o regresso à nave também era apagado, e o cliente ficava sem mundo. Se o destino falhado for a própria nave, não há nova tentativa: o erro vai para o log.
- `shipWorldPromise`, `clientCustomWorldPromise` e `notifyWorldCreated` liam `m_clientsLock` duas vezes na mesma thread, o que bloqueia se alguém esperar para escrever.
- `m_pendingSubWorlds` era alterado sem trava quando chegava um pedido.
- `reapConnections` pedia `m_mainLock` com `m_clientsLock` presa, na ordem inversa de `doDisconnection`. Bloqueou um teste em que um cliente entra com o UUID de outro ligado.

## Compatibilidade

Saves, protocolo, API Lua e configuração não mudam. Diferenças de comportamento:

- `overrideWarp` pode correr ao mesmo tempo que uma mudança na lista de clientes;
- a chegada da nave pode demorar mais uns ticks quando o mundo da nave está fechado;
- quem substitui um cliente com o mesmo UUID espera o fim do warp desse cliente.

## Evidência

`universe_world_locks_tests` inicia um `UniverseServer` real com clientes locais. Usa só ficheiros próprios. Os scripts param onde o teste pede e depois chamam `universe.*`. São 14 testes, cada um com o preview desligado e ligado.

Linux x64, g++, sem GUI e sem Tracy. "Sem a correção" é o código do jogo de `b18c5e7c` com os mesmos testes, em 3 rondas com resultado igual:

| Teste | Preview desligado | Preview ligado |
| --- | --- | --- |
| Caso 1 | bloqueia | bloqueia |
| Caso 2 | bloqueia | bloqueia |
| Caso a) | passa | bloqueia |
| Caso b), por `weatherList` e pela chegada da nave (2 testes) | bloqueiam | bloqueiam |
| `overrideWarp`, com um cliente a entrar ou a ser substituído (2 testes) | bloqueiam | bloqueiam |
| `updateShips` numa nave ocupada | bloqueia | bloqueia |
| Submundos | bloqueia | bloqueia |
| Pedido de warp mais recente | perde-se | perde-se |
| Warp falhado | cliente sem mundo | cliente sem mundo |
| Entrar, viajar e sair; cliente que sai; mundo que fecha (3 testes) | passam | passam |

Os três da última linha não provam um defeito. Protegem o que a correção podia estragar. As pilhas dos processos parados confirmam o ciclo nos casos 1, 2, a), b), `updateShips`, submundos e `overrideWarp` com um cliente a entrar. Não há pilha para `overrideWarp` com o cliente substituído.

**Com a correção**, no código `5bbc8838`:

- os 28 casos passam em 60 execuções completas, 5 em paralelo em 4 núcleos, e os testes de saída, substituição e submundos em mais 150;
- compilação de todos os alvos e suíte `NoAssets`, 176 de 176;
- AddressSanitizer: 39 símbolos `__asan_`, 28 de 28, 3 corridas, 0 erros, código de saída 0, sem detecção de vazamentos;
- ThreadSanitizer a `-O1`, 34 símbolos `__tsan_`: os 14 testes do PR #383, 3 corridas, 0 avisos, código de saída 0;
- ThreadSanitizer nos 28 casos novos, um processo por caso, 2 rondas: todos passam, **mas há 822 avisos e 52 dos 56 processos acabam com código 66**.

Os 822 avisos são corridas de dados em 27 pares de sítios. Nenhum está no código que este PR altera:

| Estado partilhado | Pares | Também sem a correção |
| --- | --- | --- |
| Variáveis globais de `StarSectorLateOutput.cpp` e `StarSectorObjectTick.cpp`, usadas por todos os mundos | 19 | sim |
| `m_activeInstanceWorlds` do sistema solar | 1 | sim |
| `m_tempWorldIndex`, `m_systemWorlds` e a lista de clientes do sistema solar, lidos no fim de `shutdownInactiveWorlds` | 7 | 1 sim, 6 não vistos |

Esses seis só apareceram com a correção. Sem ela, só 7 dos 28 casos chegam ao fim e puderam ser comparados. As linhas envolvidas são iguais nos dois códigos.

## Limites

O jogo não foi aberto e nada foi medido em jogo.

**Ficam para o PR seguinte**, com o mesmo defeito: `executeForClient`, `flyShips`, `processUniverseFlags`, `setPause` e o resto de `arriveShips`. A continuação está em [universe-lock-remaining-waits-2026-12-29.md](universe-lock-remaining-waits-2026-12-29.md).

Destes, `flyShips` e `arriveShips` podem bloquear **sem nenhum script**. Voltam a pedir `m_mainLock` com `m_clientsLock` presa. Se nesse instante um jogador entrar com o UUID de outro ainda ligado, `doDisconnection` tem a primeira e espera a segunda. Um teste bloqueou assim em `arriveShips`, com pilha. Em `flyShips` vem da leitura do código. Os testes deste PR esperam o fim dos voos para não passarem por aí.

**Defeitos vizinhos, não alterados:**

| Defeito | Prova |
| --- | --- |
| A thread do sistema solar termina com uma exceção quando um cliente entra com o UUID de outro: a nave nova é apagada no lugar da antiga. Os jogadores desse sistema deixam de receber atualizações | visto nos testes, com e sem a correção; causa pela leitura |
| A mesma thread termina se um cliente sair entre a lista de clientes e o envio dos pacotes. `worldUpdated` tem o mesmo ciclo | visto nos testes no sistema solar; em `worldUpdated`, leitura |
| Um mundo novo sem clientes pode fechar antes do fim do primeiro tick, seja qual for o prazo, e perde as mensagens que recebeu | visto nos testes, com e sem a correção |
| `handleWorldMessages` não avança se o mundo existe mas já parou, e repete para sempre com as travas presas | leitura |
| `ChatProcessor` e o contexto do cliente seguram as suas travas enquanto um comando ou um RPC espera um mundo | leitura |
| `processChat` pede a trava de Lua com `m_mainLock` presa | leitura |
| `StarSectorLateOutput.cpp` guarda em variáveis globais ponteiros para conjuntos locais do tick de um mundo. Com dois mundos ativos, um pode escrever no conjunto do outro, ou num que já não existe. Não depende do preview e o caminho vem ligado por omissão (`wiringOwnerPhaseAB`) | ThreadSanitizer nas globais; consequência pela leitura |
| `m_systemWorlds` muda quando um cliente entra, sem `m_mainLock`, e `m_tempWorldIndex` muda na criação de uma instância, sem trava | ThreadSanitizer |
| `reapConnections` pode usar um contexto nulo, e `doTriggeredStorage` percorre os clientes sem a trava | leitura |

## Próximos passos

1. Revisão independente, por ser mudança de threading.
2. PR com os pontos adiados, a começar por `flyShips` e `arriveShips`.
3. Corrigir as variáveis globais de `StarSectorLateOutput.cpp`, a thread do sistema solar e `handleWorldMessages`.

## Junção com a integração `c0b6af92`

Os PRs #383 e #384 entraram na integração, que já tinha o #382 ([ficheiros de estado do universo](universe-state-files-stay-in-place-2026-12-28.md)). Esta análise é por leitura do código.

### Decisões

- **Warp.** Fica a estrutura deste PR, com as travas soltas. As três falhas (mundo inválido ou que não abriu, destino de spawn inválido, `addClient` falhado) passam a chamar `warpFailed`, do #382, com `m_mainLock` e a leitura de `m_clientsLock`. O cliente sem mundo vai direto para a nave, recebe o motivo no chat e é desligado se a nave também falhar. O regresso intermediário ao mundo anterior (`playerReturnWarp`), próprio deste PR, sai para haver uma só regra. Em todos os casos o pacote de resultado sai antes do aviso, e `warpFailed` só regista o pedido de desconexão.
- **Pedido mais recente.** `warpFailed` apagava ou substituía o pedido pendente. Como o pedido tratado já saiu da fila, um que lá esteja chegou durante o warp e fica. É ele que resolve um cliente sem mundo. Se a falha tinha motivo, só esse motivo aparece no chat.
- **Pedido negado.** Um `WarpToPlayer` negado era o único pedido descartado sem `warpFailed`. Agora passa por lá, para que um pedido mais recente não deixe o cliente sem mundo. Para quem está num mundo, nada muda.
- **`createWorld`.** Fica a espera sem travas. `triggerWorldCreation` já chama `worldCreationFailed` com as duas travas, como o #382 pedia.
- A checklist mantém as entradas dos dois lados.

### Efeito da nova entrada de clientes

Em `c0b6af92`, `acceptConnection` só obtém a escrita de `m_clientsLock` com `tryLock`, e a desconexão de um UUID repetido corre na thread do servidor. Sistemas solares são carregados com `m_mainLock` e fora da thread do universo; `arriveShips` continua compatível com essa espera.

- `doDisconnection` e os warps correm agora na mesma thread. A espera entre eles (`m_warpingClient`, `m_disconnectingClients`) fica como proteção para um chamador futuro.
- O bloqueio sem scripts em `flyShips` e `arriveShips`, o contexto nulo em `reapConnections`, a nave apagada no sistema solar e `m_systemWorlds` alterado sem `m_mainLock` deixam de ser alcançáveis pela entrada de clientes, pela leitura do código. `flyShips` e o resto de `arriveShips` continuam a esperar mundos com `m_clientsLock` em leitura.

### Cobertura e validação

Os testes não foram alterados e as suas expectativas continuam válidas, mas vários já não provocam o ciclo original. Em `WarpWaitsForAWorldWithoutTheClientsLock`, `OverrideWarpScriptsCanReadTheClientsWhileAClientJoins`, `ShipUpdatesWaitForTheShipWithoutTheClientsLock` e `SubWorldsOpenWhileAClientJoinsAndCloseWhenTheirClientLeaves`, quem entra não fica à espera da escrita. Nos testes com UUID repetido, incluindo `OverrideWarpScriptsCanUseTheMainLockWhileTheirClientIsReplaced`, `ClientsThatLeaveDuringAWarpAreNotLeftInTheWorld` e `AWorldThatClosesDuringAWarpSendsTheClientBack`, a substituição só acontece depois do warp, por isso o mundo já não fecha a meio dele. Os comentários desses testes descrevem `b18c5e7c`. A preservação de um pedido mais recente depois de uma falha não tem teste.

A tabela de evidência vale para as bases indicadas. Depois do merge só houve verificação de sintaxe com g++ (`-fsyntax-only -std=c++17`) de `StarUniverseServer.cpp` e `universe_world_locks_test.cpp`. Os testes ficam para o CI, sobretudo `universe_world_locks` e `client_world_chunks`. Saves e protocolo não mudam com esta junção; o comportamento das falhas de warp é o do #382, com a exceção do pedido mais recente.
