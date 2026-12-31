# Resposta de comando com origem de servidor

**Data:** 31/12/2026. **Branch:** `cursor/server-command-reply-4092`, a partir do tip `ad9f9165fbe5d14055ad537025c05ca7594b5091` de `cursor/integration-sector-runtime-7342`. Commit da correção: `2ed8293d957e47837d19136e3a5d385221bbd77c`. O commit seguinte só regista esse SHA neste relatório. Sem merge.

Contexto: residual registado depois da [PR #393](https://github.com/Modding-VK/OpenStarbound/pull/393) e da [PR #396](https://github.com/Modding-VK/OpenStarbound/pull/396). Relatórios: [`/nick` com origem de servidor](nick-server-origin-2026-12-31.md), [sussurro sem cliente de chat](whisper-missing-chat-client-2026-12-31.md) e [origem `ServerConnectionId` em `userCommand`](server-slash-command-origin-2026-12-30.md). `logicalWindowPreview` continua desligado por padrão.

## Objetivo

Um `adminBroadcast` cujo texto começa por `/` corre o comando com origem `ServerConnectionId`. Essa origem não está em `m_clients`. `ChatProcessor::handleCommand` e `updatePromises` só enfileiravam o resultado quando a origem era um cliente. O comando corria; o texto da resposta não tinha destino.

A resposta não pode lançar. Não se inventa um jogador. `/nick` com origem de servidor, o sussurro já fundido e `/w server` como `No such nick server` mantêm-se. Mods, saves e o protocolo multiplayer não mudam de assinatura.

## Comportamento escolhido

Quando um comando produz uma resposta e a origem é `ServerConnectionId`:

- a chamada regressa sem `MapException`;
- nenhum cliente é criado e `ServerConnectionId` continua fora de `m_clients` e de `m_nicks`;
- a resposta entra numa fila própria do servidor, distinta de `ClientInfo`;
- `UniverseServer::sendPendingChat` retira essa fila e escreve `Server command: …` no log;
- nenhum cliente ligado recebe essa resposta como `CommandResult` nem como outra mensagem de chat;
- um resultado vazio continua sem linha de log.

Quando a origem é um cliente ligado, a resposta continua na fila desse cliente, como no tip.

`/nick` com origem de servidor continua consumido, sem `renick` e sem resposta. `/w server` de um jogador ligado continua `No such nick server` na fila desse jogador. Um `adminBroadcast("/w server …")` passa a registar `No such nick server` no log, porque a origem é o servidor e `m_nicks` não contém `server`. Um sussurro entre clientes ligados continua a chegar.

O rcon `say` / `broadcast` continua a devolver `OK: said …`. Quem precisa do resultado no rcon continua a usar o comando rcon directo, que chama `adminCommand`. `universe.adminBroadcast` continua sem valor de retorno.

## O que o tip fazia

No tip `ad9f9165fbe5d14055ad537025c05ca7594b5091`, `handleCommand` já não chamava `m_clients.get` quando a origem faltava: se `m_clients` não continha `fromConnection`, devolvia verdadeiro e descartava a resposta. `updatePromises` também exigia `m_clients.contains`. `sendPendingChat` só percorre `UniverseServer::m_clients`. `ServerConnectionId` vale `0` e nunca entra em `connectClient`. Por isso a resposta não lançava e também não tinha destino.

Antes da #389, o mesmo sítio fazia `m_clients.get(fromConnection)` e lançava `MapException`. A #393 passou a correr o comando de origem servidor; a resposta continuou sem cliente de destino.

`/nick` e `/w` continuam no `ChatProcessor`. `/w` usa `m_nicks.contains`. `server` não está nesse mapa.

## Alteração

- `handleCommand` e `updatePromises` passam a `enqueueCommandResult`.
- Um cliente ligado continua a receber o `CommandResult` na própria fila.
- `ServerConnectionId` acrescenta o resultado a `m_serverCommandResults`, sem `m_clients.add`.
- Outra origem ausente continua sem fila e sem jogador novo.
- `pullPendingMessages(ServerConnectionId)` devolve essa fila do servidor. `hasClient` e `clients()` não mudam.
- `sendPendingChat` escreve cada resultado do servidor no log e não envia pacote de chat.
- O teste `universe_world_locks` ganha `ServerOriginCommandReplyGoesToTheLogAndNotToAClient`, com o preview ligado e desligado. O caso liga dois clientes, corre `adminBroadcast("/fixturerecordserver")` e `adminBroadcast("/w server hello")`, exige a marca `ran` e as linhas `Server command: ran` e `Server command: No such nick server`, exige que nenhum cliente receba essas respostas e que `ServerConnectionId` continue desligado. Depois `/nick` de servidor não muda alcunhas, um `adminWhisper` chega, `/w server` de um jogador continua `No such nick server` e `/nick` desse jogador muda a alcunha.

`StarCommandProcessor.cpp`, `StarServerClientContext.cpp` e `StarServerRconClient.cpp` não mudam.

## Compatibilidade

Mods, formato de saves, protocolo multiplayer e a API Lua não mudam de assinatura. O fallback de CPU e o caminho com `logicalWindowPreview` desligado usam o mesmo `ChatProcessor` e o mesmo `sendPendingChat`. Não há caminho GPU nesta correção.

O comportamento observável muda no log do servidor: um comando com origem `ServerConnectionId` e resposta não vazia passa a deixar `Server command: …`. O chat dos jogadores não ganha essa linha. Um jogador que escreve um comando continua a receber o próprio `CommandResult`. O rcon `say` / `broadcast` mantém `OK: said …`.

## Evidência e limites

Leitura do código no tip `ad9f9165fbe5d14055ad537025c05ca7594b5091`, confirmado no GitHub em `cursor/integration-sector-runtime-7342` antes da edição: `ChatProcessor::handleCommand`, `updatePromises`, `pullPendingMessages`, `broadcast`, `adminBroadcast`, `whisper`, `UniverseServer::sendPendingChat`, `adminBroadcast`, o rcon `say` / `broadcast` e os relatórios da #393, da #395 e da #396.

Compilação local com g++ 13.3.0: `-std=c++17 -c` de `source/game/StarChatProcessor.cpp` gerou o objecto, código de saída 0; `-fsyntax-only` de `source/game/StarUniverseServer.cpp` e de `source/test/universe_world_locks_test.cpp` também saiu 0. A configuração CMake local não foi tentada até ao fim: faltam `imgui` e `SDL3`. Não se ligou o binário `universe_world_locks_tests` nesta máquina.

Não houve jogo, Tracy local nem disparo de GitHub Actions nesta sessão. O CI desta cabeça ainda não correu.

Ficam de fora:

- a execução local do teste `universe_world_locks`;
- o resultado do rcon `say` / `broadcast` com barra, que continua `OK: said …`;
- o defeito antigo de `renick`, que calcula uma alcunha única e depois grava o nome pedido.

## Próximos passos

Revisão independente desta branch, e o CI da cabeça quando o evento `pull_request` o iniciar. Não há merge para `main` nem para a integração sem essa revisão.
