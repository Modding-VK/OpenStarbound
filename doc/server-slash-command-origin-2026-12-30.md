# Origem `ServerConnectionId` em `userCommand`

**Data:** 30/12/2026. **Branch:** `cursor/server-slash-command-101c`, a partir do tip `ee9dd6043e90649e8b25e225c13352caa9197f2c` de `cursor/integration-sector-runtime-7342`. Sem merge.

Contexto: residual deixado pelas revisões da [PR #391](https://github.com/Modding-VK/OpenStarbound/pull/391) e registado em [mutex do CommandProcessor](command-processor-world-waits-2026-12-29.md) e [ordem de processChat](process-chat-lock-order-2026-12-29.md). A #391 já solta o mutex do processador antes de um comando esperar o mundo. A [PR #392](https://github.com/Modding-VK/OpenStarbound/pull/392) já solta `m_mainLock` antes de `processChat` tomar `m_luaLock`. `logicalWindowPreview` continua desligado por padrão.

## Objetivo

`CommandProcessor::userCommand` recusava `ServerConnectionId`. `ChatProcessor::adminBroadcast` envia o texto com essa origem. Se o texto começa por `/`, `handleCommand` chama o processador e a chamada lançava. O `pcall` dos testes da #391 engolia o erro: o ciclo do mutex deixava de fechar, mas o comando de servidor não corria.

O critério é o de `adminCommand`: a origem de servidor corre o comando como o servidor. O mutex do `CommandProcessor` não pode ficar preso enquanto um comando espera o mundo. O mutex do `LuaEngine` não se larga a meio de uma chamada Lua.

## O que o tip ainda fazia

No tip `ee9dd6043e90649e8b25e225c13352caa9197f2c`, `userCommand` tomava o mutex recursivo e, se a origem fosse `ServerConnectionId`, lançava `CommandProcessor::userCommand called with ServerConnectionId`. `adminCommand` já corria `handleCommand(ServerConnectionId, …)` sem essa recusa. `adminCheck` e `localCheck` já tratam essa origem como autorizada.

O caminho do chat:

1. `universe.adminBroadcast("/…")` chama `ChatProcessor::adminBroadcast`.
2. `broadcast(ServerConnectionId, text)` vê a barra e entra em `handleCommand`.
3. O handler é `CommandProcessor::userCommand`.
4. A recusa lança depois de obter o mutex do processador.

`/nick` e `/w` continuam no `ChatProcessor` e não passam por `userCommand`.

## Alteração

- `userCommand` deixa de recusar `ServerConnectionId` e corre `handleCommand` com essa origem, como `adminCommand`.
- A largada do mutex do processador em `executeForClient` e no `setWeather` que espera um mundo mantém-se. A reentrada no mesmo thread continua a usar o mutex recursivo; agora o comando aninhado corre.
- O script Lua do processador continua a correr com o mutex do processador e com o mutex do `LuaEngine` presos até a chamada voltar. Esta mudança não larga o mutex do Lua a meio da chamada. `LuaEngine::m_stateMutex` é recursivo, portanto a reentrada no mesmo thread toma de novo essa trava sem a largar a meio da chamada exterior.

A resposta do comando de origem servidor continua sem cliente de destino: `ChatProcessor::handleCommand` não a entrega quando `fromConnection` não está em `m_clients`. O comando corre; o texto do resultado não aparece no chat.

### Ordem do modo padrão

No modo padrão a thread do universo trata o chat em sequência. Um `adminBroadcast` de texto sem barra continua a chegar aos clientes como mensagem do servidor. Um texto com barra passa a correr o comando no mesmo thread que pediu o broadcast. Saves, protocolo e API Lua não mudam.

## Compatibilidade

Mods, formato de saves, protocolo multiplayer e a API Lua não mudam de assinatura. O fallback de CPU e o caminho com `logicalWindowPreview` desligado usam o mesmo `CommandProcessor`. Não há caminho GPU nesta correção.

Um script de comando, de mundo ou de universo que chame `universe.adminBroadcast` com texto a começar por `/` passa a executar esse comando com privilégio de servidor, o mesmo de `adminCommand`. Antes, essa chamada lançava. Um `adminBroadcast` de texto controlado por um jogador, se o texto começar por `/`, também passa a correr o comando. Os `adminBroadcast` do processador para PVP usam frases fixas sem barra inicial.

`rcon` `say` / `broadcast` com texto a começar por `/` passa a correr o comando em vez de falhar no handler. O resultado continua a ser `OK: said …`; o resultado do comando não volta pelo rcon. Quem precisa do resultado continua a usar o comando rcon directo, que chama `adminCommand`.

Comandos que precisam de um jogador, como os que passam por `executeForClient`, continuam a falhar com origem de servidor, porque não há cliente. Comandos de administração que não precisam de jogador, como `/setweather` com coordenada, passam a poder correr a partir desse broadcast.

## Evidência e limites

Leitura do código no tip `ee9dd6043e90649e8b25e225c13352caa9197f2c`, confirmado no remoto `cursor/integration-sector-runtime-7342` antes da edição, do relatório da #391 e da revisão `internal/pr-391-revisao-39041799.md`.

O teste `universe_world_locks` deixa de envolver o `adminBroadcast` com barra em `pcall`. O comando `/fixturerecordserver` só marca `serverSlashCommand` como `ran` quando a origem é `0`. Três casos, com o preview ligado e desligado:

- o script de comando faz `adminBroadcast("/fixturerecordserver")` e o caso exige `broadcast` e a marca `ran`;
- `universe->adminBroadcast("/fixturerecordserver")` exige a marca `ran`;
- `/setweather` espera o planeta e o `init` faz o mesmo `adminBroadcast`; o caso exige que a marca ainda não exista com o portão fechado, e depois a marca, `broadcastDone` e `set weather for … to clear`.

Sem esta correção, o `adminBroadcast` com barra lança, `broadcastDone` não fica verdadeiro e a marca não aparece. Com a correção antiga da #391 e o `pcall`, o ciclo do mutex não fechava, mas a marca também não aparecia.

A checklist registra esta correção à espera de revisão independente.

Compilação local com g++ 13.3.0, `-std=c++17 -c`, de `source/game/StarCommandProcessor.cpp`, e `-fsyntax-only` de `source/test/universe_world_locks_test.cpp`, com includes de `source/` e `lib/linux/include`. Código de saída 0 nos dois. Não houve ligação do binário, execução do teste, jogo, Tracy nem disparo de GitHub Actions.

## O que não foi verificado

O teste `universe_world_locks` não correu nesta máquina. O jogo, Tracy e GitHub Actions também não. O preset `linux-release` não foi usado: esta máquina não tem `VCPKG_ROOT` nem Ninja.

Ficam de fora:

- `/nick` com origem de servidor, que `ChatProcessor::handleCommand` trata antes de `userCommand` e que chama `renick` num cliente que não existe;
- a entrega da resposta de um comando de origem servidor a um cliente ou ao rcon;
- a revalidação do RPC da #389, que continua a não alterar o resultado.

## Próximos passos

Revisão independente desta branch, e o CI da cabeça quando alguém o pedir. Não há merge para `main` nem para a integração sem essa revisão.
