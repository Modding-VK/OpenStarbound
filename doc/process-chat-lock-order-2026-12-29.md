# Ordem de `m_mainLock` e `m_luaLock` em `processChat`

**Data:** 29/12/2026. **Branch:** `cursor/process-chat-lock-order-4661`, a partir do tip `f03e07d11011962c2e52c08530429a40033131b6` de `cursor/integration-sector-runtime-7342`. Sem merge.

Contexto: residual deixado pelas revisões da [PR #389](https://github.com/Modding-VK/OpenStarbound/pull/389) e da [PR #391](https://github.com/Modding-VK/OpenStarbound/pull/391). A #389 já solta o mutex do `ChatProcessor` antes de um comando esperar o mundo. A #391 já solta o mutex do `CommandProcessor` antes dessa espera. `logicalWindowPreview` continua desligado por padrão.

## Objetivo

`UniverseServer::processChat` ainda tomava `m_mainLock` e, com essa trava presa, `m_luaLock`. Os scripts de chat correm com a trava Lua e podem pedir a trava principal. `acceptConnection` corre noutro thread: toma `m_luaLock` e o script `acceptConnection` pode chamar `universe.*`, que pede `m_mainLock`. A thread do universo ficava com a principal e à espera da Lua; o thread de entrada ficava com a Lua e à espera da principal.

O critério é o de `doDisconnection`: soltar `m_mainLock` antes de tomar `m_luaLock`. O mutex do `LuaEngine` não se larga a meio de uma chamada Lua. Mods, saves e multiplayer mantêm-se.

## O que o tip ainda fazia

No tip `f03e07d11011962c2e52c08530429a40033131b6`, `processChat` tomava `m_mainLock` no início da função. Para cada mensagem, tomava `m_luaLock` sem soltar a principal, corria `chatMessage`, soltava a Lua, e só soltava a principal à volta de `broadcast` / `message`.

Essa largada à volta do envio já existia. Com a #389 e a #391, `broadcast` e `message` também soltam os mutexes do chat e do processador antes de um comando esperar o mundo. O `processChat` do tip já não segurava `m_mainLock` nem `m_luaLock` durante essa espera. O defeito que restava era a ordem das duas travas à volta de `chatMessage`.

A inversão possível:

| Thread | Segura | Espera |
| --- | --- | --- |
| Universo, em `processChat` | `m_mainLock` | `m_luaLock` |
| Entrada, em `acceptConnection` | `m_luaLock` | `m_mainLock`, via `universe.*` no script |

`updateLua` também toma `m_luaLock` no início do tick, sem `m_mainLock`. Um cliente que entre enquanto a thread do universo ainda não passou `updateLua` só serializa na trava Lua. O ciclo aparece quando o chat é tratado no mesmo tick depois de `updateLua`, por exemplo com a thread do universo parada num warp.

`LuaEngine::callFunction` toma `m_stateMutex` e só o larga quando o `pcall` volta. Esta mudança não altera isso.

## Alteração

- `processChat` solta `m_mainLock` antes de tomar `m_luaLock` e volta a tomá-la depois de `chatMessage`, mesmo padrão de `doDisconnection`.
- `broadcast` e `message` continuam sem `m_mainLock`. O mundo do canal local passa a ser lido antes dessa largada, ainda com a trava principal, porque `playerWorldId` já não corre com ela solta no sítio antigo.
- A leitura do cliente, o log e `TeamManager::getTeam` continuam com `m_mainLock`. `getTeam` não toma o mutex do `TeamManager`.
- O mutex do `LuaEngine` continua preso durante cada `chatMessage`.

### Ordem do modo padrão

No modo padrão a thread do universo trata o chat em sequência, depois do warp e antes das atualizações de contexto. A mensagem continua a passar por `chatMessage` e só então pelo `ChatProcessor`. Saves, protocolo e API Lua não mudam.

Com a trava principal solta durante `chatMessage`, um script de entrada pode tomar `m_mainLock` enquanto o chat espera a trava Lua. É isso que impede o ciclo. Sem esse script, a sequência visível mantém-se.

## Compatibilidade

Mods, formato de saves, protocolo multiplayer e a API Lua não mudam. O fallback de CPU e o caminho com `logicalWindowPreview` desligado usam o mesmo `processChat`. Não há caminho GPU nesta correção.

Um script `acceptConnection` que chame `universe.*` deixa de poder fechar o ciclo com o tratamento do chat. Um script `chatMessage` que chame `universe.*` já podia tomar `m_mainLock`; agora essa chamada não encontra a trava principal presa pelo próprio `processChat`.

## Evidência e limites

Leitura do código no tip `f03e07d11011962c2e52c08530429a40033131b6`, confirmado no remoto `cursor/integration-sector-runtime-7342` antes da edição, e dos residuais das revisões da #389 e da #391.

O teste `universe_world_locks` ganha o caso `ChatScriptsDoNotTakeTheLuaLockWhileHoldingTheMainLock`, com o preview ligado e desligado. O warp pára no `update` da instância, para a thread do universo já ter passado `updateLua`. Um segundo cliente pára em `acceptConnection` com a trava Lua. O primeiro envia o texto `lock-order`. Depois de o portão do mundo abrir, o warp acaba e o mesmo tick trata o chat. Sem a correção, `processChat` espera a Lua com a principal presa e o `acceptConnection` espera a principal. Com a correção, o chat espera a Lua sem a principal, o script de entrada chama `universe.activeWorlds`, e o texto chega ao cliente.

Compilação local com g++ 13.3.0, `-std=c++17 -c`, de `source/game/StarUniverseServer.cpp`, e `-fsyntax-only` de `source/test/universe_world_locks_test.cpp`. Código de saída 0. Não houve ligação do binário, execução do teste, jogo, Tracy nem disparo de GitHub Actions.

Ficam de fora:

- o resultado de `userCommand` quando a origem é `ServerConnectionId`;
- a revalidação do RPC da #389, que continua a não alterar o resultado;
- `TeamManager::getTeam` continua sem tomar o mutex do `TeamManager`; `processChat` continua a chamá-lo com `m_mainLock`.

## Próximos passos

Revisão independente desta branch, e o CI da cabeça quando alguém o pedir. Não há merge para `main` nem para a integração sem essa revisão. O teste `universe_world_locks` ainda não correu nesta máquina.

A checklist registra esta correção à espera de revisão independente.
