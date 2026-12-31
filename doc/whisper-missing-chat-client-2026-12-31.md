# Sussurro sem cliente de chat

**Data:** 31/12/2026. **Branch:** `cursor/whisper-missing-chat-client-d3e9`, a partir do tip `ba6e68450d4793bba6e1f4bdb0779280f9b075b1` de `cursor/integration-sector-runtime-7342`. Sem merge.

Contexto: residual da revisão da [PR #395](https://github.com/Modding-VK/OpenStarbound/pull/395) e do relatório [`/nick` com origem de servidor](nick-server-origin-2026-12-31.md). A #395 já está no tip. `logicalWindowPreview` continua desligado por padrão.

## Objetivo

`whisper` e `adminWhisper` com destino `ServerConnectionId` liam `m_clients.get`. Essa origem não está em `m_clients`. `Map::get` lançava `MapException`. `/w server` não passa por `whisper`: `m_nicks` não contém `server` e o comando responde `No such nick server`.

Um comando de servidor sem cliente não pode lançar. Não se inventa um jogador. O comportamento de `/nick` da #395 não muda.

## Comportamento escolhido

Quando `whisper` corre e a origem ou o destino não está em `m_clients`:

- a chamada regressa sem `MapException`;
- nenhum cliente é criado;
- `ServerNick` continua `server`;
- uma origem ausente que não seja `ServerConnectionId` não entrega a mensagem e não cria fila;
- um destino ausente, incluindo `ServerConnectionId`, não recebe fila;
- `ServerConnectionId` continua uma origem válida de `adminWhisper`.

Um sussurro entre dois clientes ligados continua a chegar aos dois. `/w server` continua a responder `No such nick server`. `/nick` com origem de servidor continua consumido, sem `renick` nesse handler.

## O que o tip fazia

No tip `ba6e68450d4793bba6e1f4bdb0779280f9b075b1`, `ChatProcessor::whisper` obtinha a alcunha da origem com `connectionNick` e, depois de `handleCommand`, fazia `m_clients.get` na origem (salvo `ServerConnectionId`) e no destino. `ServerConnectionId` vale `0` e nunca entra em `connectClient`. `findNick("server")` devolve essa origem. `UniverseServer::adminWhisper` e o binding Lua `universe.adminWhisper` passam o `ConnectionId` a `whisper`.

`/w` em `handleCommand` usa `m_nicks.contains`. `server` não está nesse mapa, portanto `/w server` não chama `whisper`.

Uma origem ausente que não seja `ServerConnectionId` lançava já em `connectionNick`, também com `m_clients.get`.

## Alteração

- `whisper` lê a alcunha da origem com `m_clients.ptr`, excepto `ServerConnectionId`, que continua a usar `ServerNick`.
- Origem ausente que não seja o servidor regressa sem alterar mapas.
- A fila da origem e a do destino só recebem a mensagem se o cliente existir.
- O teste `universe_world_locks` ganha `WhisperDoesNotThrowWhenAChatClientIsMissing`, com o preview ligado e desligado. O caso chama `adminWhisper` para `ServerConnectionId` e para `findNick("server")`, exige que a chamada volte, que nenhum jogador novo exista e que `/w server` continue `No such nick server`. Depois um `adminWhisper` e um `/w` entre clientes ligados têm de chegar. O `/nick` de um cliente ligado ainda muda a alcunha.

`handleCommand` de `/nick` e de `/w` não muda. `StarCommandProcessor.cpp` e `StarServerClientContext.cpp` não mudam.

## Compatibilidade

Mods, formato de saves, protocolo multiplayer e a API Lua não mudam de assinatura. O fallback de CPU e o caminho com `logicalWindowPreview` desligado usam o mesmo `ChatProcessor`. Não há caminho GPU nesta correção.

O comportamento observável muda quando `whisper` ou `adminWhisper` aponta para um destino sem cliente, ou quando a origem não é um cliente: o servidor continua, em vez de lançar. Um jogador que escreve `/w` para outro jogador ligado continua a sussurrar.

## Evidência e limites

Leitura do código no tip `ba6e68450d4793bba6e1f4bdb0779280f9b075b1`: `ChatProcessor::whisper`, `adminWhisper`, `connectionNick`, `findNick`, `handleCommand` (`/nick` e `/w`), `UniverseServer::adminWhisper`, `processChat` e o relatório da #395.

Compilação local com g++ 13.3.0, `-std=c++17 -c`, de `source/game/StarChatProcessor.cpp`, e `-fsyntax-only` de `source/test/universe_world_locks_test.cpp`. Código de saída 0 nos dois. A configuração CMake local falhou: `c++` sem `libstdc++`; com g++, faltou `imgui`. Não se ligou o binário `universe_world_locks_tests` e o caso novo não correu.

Ficam de fora:

- a execução local do teste `universe_world_locks`;
- o CI desta cabeça;
- o jogo;
- o disparo de GitHub Actions;
- a resposta de um comando de origem servidor, que continua sem cliente de destino;
- o defeito antigo de `renick`, que calcula uma alcunha única e depois grava o nome pedido.

A checklist registra esta correção à espera de revisão independente.
