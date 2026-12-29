# Travas do chat e do contexto do cliente enquanto um comando ou um RPC espera um mundo

**Data:** 29/12/2026. **Branch:** `cursor/chat-client-lock-wait-e8c1`, a partir do tip `59692ca30c3e600719abf573fc1d0b7850948308` de `cursor/integration-sector-runtime-7342`. Sem merge.

Contexto: acompanhamento 2 depois da [PR #383](https://github.com/Modding-VK/OpenStarbound/pull/383), secção «Residuais depois da #383» do backlog. A [PR #388](https://github.com/Modding-VK/OpenStarbound/pull/388) já soltou `m_mainLock` e `m_clientsLock` em `executeForClient`. `logicalWindowPreview` continua desligado por padrão.

## Objetivo

Um comando de chat e os RPCs `world.containerPutItems` e `universe.setFlag` ainda esperavam um mundo com outra trava presa. Um script desse mundo que chame `universe.clientNick`, `findNick`, `adminBroadcast`, `adminWhisper`, `isAdmin`, `isPvp`, `setPvp` ou `clientWorld` pede essa trava. Cada lado espera pelo outro e o servidor pode parar sem mensagem no log.

O critério é o mesmo da #385 e da #388: soltar a trava antes da espera e revalidar o cliente depois, sem mudar a ordem observável do modo padrão.

## O que o tip ainda fazia

A #388 deixou `executeForClient` a copiar o mundo, a soltar as travas do universo e a correr a ação sem as retomar. Quem ainda segurava trava durante essa espera:

| Caminho | Trava presa durante a espera pelo mundo |
| --- | --- |
| Comando de chat | `ChatProcessor::m_mutex`. `processChat` já solta `m_mainLock` antes de `broadcast` / `message`. Essas funções tomam o mutex do chat e chamam `handleCommand`, que chama `CommandProcessor::userCommand` e, daí, `executeForClient`. |
| RPC `world.containerPutItems` | `ServerClientContext::m_mutex`. A thread de rede chama `readUpdate`, que tomava esse mutex e só então `JsonRpc::receive`, que corre o handler. O handler voltava a tomar o mesmo mutex e esperava em `executeAction`. |
| RPC `universe.setFlag` | o mesmo mutex, no mesmo `readUpdate`. |

`packetsReceived` corre nas threads de rede, não na thread do universo. `writeUpdate` corre na thread do universo. O mutex do contexto serializa os dois. Um script que consulte o mesmo cliente toma esse mutex em `isAdmin`, `team` e `playerWorldId`.

`/nick` e `/w` não esperam um mundo. O mutex do `CommandProcessor` continua preso durante o comando, porque serializa a raiz Lua desse processador. Um script de entidade não pede essa trava.

## Alteração

- `ChatProcessor::handleCommand` solta o mutex do chat antes de chamar o handler do comando e volta a tomá-lo depois. Se o cliente saiu durante a espera, a resposta não é enfileirada. `updatePromises` também ignora um cliente que já não está na lista.
- `ServerClientContext::readUpdate` deixa de segurar `m_mutex` à volta de `m_rpc.receive`. Os handlers `world.containerPutItems` e `universe.setFlag` copiam `m_worldThread`, soltam o mutex, esperam o mundo e voltam a tomar o mutex para revalidar se o cliente ainda está nesse mundo. O resultado do RPC continua a ser o da ação no mundo copiado antes da espera.
- `JsonRpc` passa a ter mutex próprio. O handler corre sem esse mutex, para a thread do universo poder chamar `send()` em `writeUpdate` enquanto um RPC espera o mundo. Sem isto, `sendClientContextUpdates` ficaria à espera do RPC com `m_mainLock` presa, e um script que pedisse essa trava voltaria a fechar o ciclo.

### Ordem do modo padrão

No modo padrão a thread do universo trata o chat em sequência, e a thread de rede de um cliente só entrega o pacote seguinte depois de o anterior terminar. O comando continua a correr no mundo do jogador e a resposta continua a ser enfileirada depois do comando. O RPC continua a devolver o overflow de `containerPutItems` ou o resultado vazio de `setFlag`. Saves, protocolo e API Lua não mudam.

Com o mutex do chat solto, um script pode obter um nick ou enviar chat de admin enquanto o comando espera. Isso é o que impede o ciclo. No modo padrão, com um cliente e sem esse script, a sequência visível mantém-se.

## Compatibilidade

Mods, formato de saves, protocolo multiplayer e a API Lua não mudam. O fallback de CPU e o caminho com `logicalWindowPreview` desligado usam o mesmo código de chat, de RPC e de `JsonRpc`. Não há caminho GPU nesta correção.

Mods cujos scripts chamem as funções de universo listadas acima deixam de poder fechar o ciclo nestes três caminhos. `JsonRpc` no cliente também serializa as próprias filas; o formato dos pedidos e das respostas não muda.

## Evidência e limites

Leitura do código no tip `59692ca30c3e600719abf573fc1d0b7850948308`, do relatório `doc/universe-lock-remaining-waits-2026-12-29.md` e da revisão da #383.

Compilação local com g++ 13.3.0, `-std=c++17 -c`, de `source/core/StarJsonRpc.cpp`, `source/game/StarChatProcessor.cpp` e `source/game/StarServerClientContext.cpp`. Os três objetos foram gerados, código de saída 0. Não houve ligação do binário, teste, jogo, Tracy nem disparo de GitHub Actions.

Ficam de fora, como pedido:

- `world.setTemplate`: o mutex do `LuaEngine` e o risco 2 de `updateAllEntities` pedem uma mudança separada. Esta PR não os trata. A continuação está em [lua-settemplate-world-waits-2026-12-29.md](lua-settemplate-world-waits-2026-12-29.md).
- o mutex do `CommandProcessor` durante o comando;
- a ordem `m_mainLock` e depois `m_luaLock` em `processChat`;
- um `adminBroadcast` cujo texto comece por `/`, que voltaria a entrar em `handleCommand` e esperaria o mutex do `CommandProcessor` ainda preso pelo comando em curso.

A checklist registra esta correção à espera de revisão independente.
