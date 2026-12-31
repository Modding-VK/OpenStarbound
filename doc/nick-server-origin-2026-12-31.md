# `/nick` com origem de servidor

**Data:** 31/12/2026. **Branch:** `cursor/nick-server-origin-282b`. Nasceu do tip `ee9dd6043e90649e8b25e225c13352caa9197f2c` de `cursor/integration-sector-runtime-7342`. Depois do merge da [PR #393](https://github.com/Modding-VK/OpenStarbound/pull/393), a branch foi rebased sobre `7edd1d00faad02a228dc3a8d3edee2ec7b9ea631`. Depois do merge da [PR #394](https://github.com/Modding-VK/OpenStarbound/pull/394), foi rebased sobre `36955d26f162670fca386d380f78e903ca54b95a`. A [PR #395](https://github.com/Modding-VK/OpenStarbound/pull/395) foi fundida por `ViniKoerich` em `ba6e68450d4793bba6e1f4bdb0779280f9b075b1`. Os pais desse merge são `36955d26` e a cabeça rebased `9c1e9b0a69eefadb0a7d7a66f41cde99fc129054`.

Contexto: residual da revisão da #393. A #393, a #394, a #395 e a [PR #396](https://github.com/Modding-VK/OpenStarbound/pull/396) já estão no tip `3bfbd5edaefd8b184045dc39d7c942c3538fe483`. `logicalWindowPreview` continua desligado por padrão.

## Objetivo

`/nick` e `/w` continuam no `ChatProcessor` e não passam por `userCommand`. Um `adminBroadcast` cujo texto é `/nick …` chega a `handleCommand` com origem `ServerConnectionId`. Essa origem não está em `m_clients`. `renick` chamava `m_clients.get` e lançava `MapException`. Isto já acontecia no tip anterior; a #393 só remove a recusa de `userCommand` com essa origem.

Um comando de servidor sem cliente não pode lançar. Não se inventa um jogador. O mutex do `CommandProcessor` não entra neste caminho. O mutex do `LuaEngine` também não.

## Comportamento escolhido

Quando `/nick` chega sem um cliente em `m_clients`:

- o comando é consumido e não é reenviado como mensagem de chat;
- `renick` não corre;
- nenhum cliente é criado;
- `ServerNick` continua `server`;
- o nome pedido não entra em `m_nicks`;
- nenhuma alcunha de um cliente ligado muda;
- não há `MapException`.

A resposta habitual `Nick changed to …` só existe quando há cliente. Sem cliente, não há fila de mensagens para essa origem, como já acontece com o resultado de outros comandos de servidor.

`renick` público, chamado com uma origem ausente, também deixa de lançar e não cria cliente. Com `ServerConnectionId` devolve `server`. Com outra origem ausente devolve uma string vazia.

Um jogador ligado continua a poder mudar a própria alcunha com `/nick`. O residual de `whisper` e `adminWhisper` quando falta um cliente de chat foi tratado pela #396. `/w server` continua a responder `No such nick server`, porque `m_nicks` não contém `server` e esse comando não chama `whisper`.

## O que o tip fazia

No tip `ee9dd6043e90649e8b25e225c13352caa9197f2c`, e ainda em `7edd1d00faad02a228dc3a8d3edee2ec7b9ea631`, `ChatProcessor::handleCommand` tratava `nick` chamando `renick(message.fromConnection, …)`. `renick` fazia `m_clients.get(clientId)`. `ServerConnectionId` vale `0` e nunca entra em `connectClient`. `Map::get` lança `MapException("Key '…' not found in Map::get()")`.

`UniverseServer::adminBroadcast` chama `ChatProcessor::adminBroadcast`, que faz `broadcast(ServerConnectionId, text)`. Se o texto começa por `/` e não por `//`, `handleCommand` corre ainda no thread do chamador. O `rcon` `say` / `broadcast` e `universe.adminBroadcast` usam esse caminho.

`handleCommand` para `/nick` corre com o mutex do chat preso. `renick` volta a tomar o mesmo mutex recursivo. Não há espera pelo mundo e não há chamada Lua. Esta correção não larga nem prende o mutex do `CommandProcessor` nem o do `LuaEngine`.

## Alteração

- `handleCommand` só chama `renick` quando `m_clients` contém a origem.
- `renick` usa `m_clients.ptr` e, se a origem faltar, regressa sem alterar mapas.
- O teste `universe_world_locks` ganha `ServerOriginNickDoesNotThrowOrRenameAClient`, com o preview ligado e desligado. A fixture já cobre o chat. O caso liga um cliente, chama `universe->adminBroadcast("/nick ServerAlias")` sem `pcall`, exige que a chamada volte, que a alcunha do cliente e a do servidor fiquem iguais, que `ServerAlias` não exista e que o texto não seja difundido. Depois o cliente envia `/nick RenamedFixture` e a alcunha muda.

`StarCommandProcessor.cpp` e `StarServerClientContext.cpp` não mudam. No rebase sobre `36955d26`, o conflito ficou na checklist e em `universe_world_locks_test.cpp`. A checklist ficou com os itens da #393, da #394 e o de `/nick`. O teste ficou com `RpcDoesNotApplyOnAWorldThePlayerAlreadyLeft` e `ServerOriginNickDoesNotThrowOrRenameAClient`.

## Compatibilidade

Mods, formato de saves, protocolo multiplayer e a API Lua não mudam. O fallback de CPU e o caminho com `logicalWindowPreview` desligado usam o mesmo `ChatProcessor`. Não há caminho GPU nesta correção.

O comportamento observável muda quando um texto de origem servidor é `/nick …`: o servidor continua, em vez de lançar. Um jogador que escreve `/nick` continua a mudar a própria alcunha. `/nick` com origem de servidor nunca alterou a alcunha `server` com sucesso; o tip lançava antes.

## Evidência e limites

Leitura do código no tip `ee9dd6043e90649e8b25e225c13352caa9197f2c` e, depois dos rebases, em `7edd1d00faad02a228dc3a8d3edee2ec7b9ea631` e `36955d26f162670fca386d380f78e903ca54b95a`: `ChatProcessor::renick`, `handleCommand`, `broadcast`, `adminBroadcast`, `connectionNick`, `UniverseServer::adminBroadcast`, `processChat`, o relatório e a revisão da #393.

Compilação local com g++ 13.3.0, `-std=c++17 -c`, de `source/game/StarChatProcessor.cpp`, e `-fsyntax-only` de `source/test/universe_world_locks_test.cpp`. Código de saída 0 nos dois, também depois do rebase sobre `36955d26`. A configuração CMake local falhou: `c++` sem `libstdc++`; com g++, faltaram `imgui` e `SDL3`.

O CI da cabeça anterior `49702c16a5d84ff4f7930b93d21175081e5dcb77`, contra a base `ee9dd604`, passou. No Linux Tracy, job `163673669603`, `universe_world_locks` passou em 56.25 s e o `ctest` terminou com `100% tests passed, 0 tests failed out of 178`. No Windows, job `163673669042`, o mesmo teste passou em 64.08 s e o `ctest` também deu 178/178. A política RTX passou. O smoke RTX foi `skipped`. O CTest não nomeia o caso `ServerOriginNickDoesNotThrowOrRenameAClient`. Esses jobs não foram disparados por esta sessão.

O CI da cabeça rebased `9c1e9b0a69eefadb0a7d7a66f41cde99fc129054`, contra a base `36955d26f162670fca386d380f78e903ca54b95a`, passou. Os jobs começaram pelo evento `pull_request` do push, sem disparo desta sessão. No Linux Tracy, job `163706847553`, `universe_world_locks` passou em 50.46 s e o `ctest` terminou com `100% tests passed, 0 tests failed out of 178`. No Windows, job `163706821260`, o mesmo teste passou em 76.49 s e o `ctest` também deu 178/178. A política RTX, job `163706821563`, passou. O smoke RTX, job `163712244254`, foi `skipped`. O CTest não nomeia o caso `ServerOriginNickDoesNotThrowOrRenameAClient`. Os avisos de compilação destes jobs não falharam o `ctest`.

O CI do tip `3bfbd5edaefd8b184045dc39d7c942c3538fe483`, depois do merge da #396, passou. No Linux CPU, job `163746647509`, o `ctest` terminou com `100% tests passed, 0 tests failed out of 178`. No Linux Tracy, job `163746647774`, o mesmo resultado. No Windows, job `163746648720`, também 178/178. Esses jobs não foram disparados por esta sessão.

Não houve jogo, Tracy local nem disparo de GitHub Actions nesta sessão.

Ficam de fora:

- a execução local do teste `universe_world_locks`;
- a resposta de um comando de origem servidor, que continua sem cliente de destino;
- o defeito antigo de `renick`, que calcula uma alcunha única e depois grava o nome pedido.

A cabeça `9c1e9b0a` teve revisão independente com veredito de aprovação antes do merge. O GitHub não tem review submetida nesta PR.
