# Mutex do `CommandProcessor` enquanto um comando espera um mundo

**Data:** 29/12/2026. **Branch:** `cursor/command-processor-mutex-wait-9ff7`, a partir do tip `fa547b4f33ca8678c41b4c0d0fd50c2f5cad4dc6` de `cursor/integration-sector-runtime-7342`. Sem merge.

Contexto: residuais 3 e 4 depois da [PR #389](https://github.com/Modding-VK/OpenStarbound/pull/389), secção «Residuais depois da #389» do backlog, e [travas do chat e do contexto](chat-client-context-world-waits-2026-12-29.md). A [PR #390](https://github.com/Modding-VK/OpenStarbound/pull/390) já tratou `world.setTemplate`. `logicalWindowPreview` continua desligado por padrão.

## Objetivo

O mutex do `CommandProcessor` ficava preso durante o comando inteiro. Vários comandos esperam o mundo do jogador em `executeForClient`, ou criam e esperam um mundo em `setWeather`. Um script desse mundo pode chamar `universe.adminBroadcast`. Se o texto começa por `/`, o chat volta a entrar em `handleCommand` e pede o mesmo mutex. O comando espera o mundo e o mundo espera o mutex.

O critério é o da #389: soltar a trava do processador antes da espera pelo mundo. A reentrada não pode fechar deadlock no mesmo thread. O mutex do `LuaEngine` não se larga a meio de uma chamada Lua.

## O que o tip ainda fazia

`CommandProcessor::userCommand` e `adminCommand` tomavam um `Mutex` não recursivo e só o largavam no regresso. `handleCommand` corria o comando C++ ou o script Lua com essa trava presa.

A #389 já solta o mutex do `ChatProcessor` antes de `userCommand`. A espera pelo mundo, porém, continuava dentro do `CommandProcessor`. Um `adminBroadcast("/")` no mesmo thread, por exemplo a partir de um script de comando, tentava tomar de novo o mutex não recursivo e parava aí. Noutro thread, o script do mundo esperava o mutex que o comando ainda segurava.

`userCommand` recusa `ServerConnectionId`. Um `adminBroadcast` cujo texto começa por `/` chega ao processador com essa origem e lança depois de obter o mutex. O ciclo desta correção é a espera pelo mutex, não o resultado desse comando de servidor.

## Alteração

- O mutex do `CommandProcessor` passa a ser recursivo, para a reentrada no mesmo thread não ficar presa em `lock`.
- `executeForClient` e o `setWeather` que espera um mundo soltam todas as posses desse mutex antes da espera e voltam a tomá-las depois, mesmo se a espera lançar. Um comando Lua que reentrou noutro comando larga também a posse exterior.
- O script Lua do processador continua a correr com o mutex do processador e com o mutex do `LuaEngine` presos até a chamada voltar. Esta mudança não larga o mutex do Lua a meio da chamada.

`/nick` e `/w` continuam no `ChatProcessor` e não passam por aqui.

### Ordem do modo padrão

No modo padrão a thread do universo trata o chat em sequência. O comando continua a correr no mundo do jogador e a resposta continua a ser enfileirada depois. Saves, protocolo e API Lua não mudam.

Com o mutex do processador solto durante a espera, outro comando pode entrar enquanto o primeiro espera o mundo. É isso que impede o ciclo. No modo padrão, com um cliente e sem esse script, a sequência visível mantém-se.

## Compatibilidade

Mods, formato de saves, protocolo multiplayer e a API Lua não mudam. O fallback de CPU e o caminho com `logicalWindowPreview` desligado usam o mesmo `CommandProcessor`. Não há caminho GPU nesta correção.

Um script de comando ou de mundo que chame `universe.adminBroadcast` com texto a começar por `/` deixa de poder fechar o ciclo nestes dois sítios. O `userCommand` continua a recusar a origem de servidor.

## Evidência e limites

Leitura do código no tip `fa547b4f33ca8678c41b4c0d0fd50c2f5cad4dc6`, do relatório da #389 e dos residuais 3 e 4 da revisão independente dessa PR.

O teste `universe_world_locks` ganha dois casos, com o preview ligado e desligado: um script de comando que faz `adminBroadcast` de um texto a começar por `/`, e `/setweather` com coordenada à espera do planeta enquanto o `init` desse mundo faz o mesmo `adminBroadcast`. Sem a correção, o primeiro caso prende o mesmo thread e o segundo prende o mundo e o comando.

O job Windows `162534041017` da cabeça `2ecc539b625de7a07c958a5065ac2d2921d05826` passou 177 testes e falhou 1 de 178. `/enablespawning` lançou `(JsonException) Improper conversion to bool from null` em `adminCheck`, porque o `Root` da fixture não traz `allowAdminCommands`. A fixture passou a definir `allowAdminCommands` e `allowAdminCommandsFromAnyone`.

O job Windows `162545632457` da cabeça `ce3e4ef5656c14a0730727978ff6db760113d361` voltou a falhar `universe_world_locks`, já sem o timeout. Os casos da espera receberam `enabling monster spawning failed`. `executeForClient` só corre a ação se `clientPlayer` existir, e o cliente da fixture nunca envia o `EntityCreate` do jogador. A ação nem chegou a `setSpawningEnabled`. O `JsonException` «Improper conversion to bool from string» desse log está em `WorldServer::addClient`, no warp falhado que o próprio teste já espera; esses casos passaram. O caso da espera passa a usar `/setweather clear` com a coordenada do planeta, que espera o mundo sem jogador. A ligação do cliente já começa esse planeta, por isso o portão `init planet` fecha antes da ligação. Antes de abrir o portão, o teste exige que a resposta ainda não tenha saído e que o `init` ainda não tenha marcado `broadcastDone`. Depois exige as duas coisas e a resposta `set weather for … to clear`.

Compilação local com g++ 13, `-std=c++17 -c`, de `source/game/StarCommandProcessor.cpp` e, de novo depois da troca para `/setweather`, de `source/test/universe_world_locks_test.cpp`. Os objetos foram gerados, código de saída 0. Nesta máquina não houve ligação do binário nem execução do teste. Não houve jogo, Tracy nem disparo de GitHub Actions a partir desta sessão.

O CI da cabeça `390417990bf4a312b02b08c1b3ecd4ebbc1077dc` passou. O job Windows `162556540814` (`CI Sector Runtime`, corrida `52540420202`) passou 178 de 178 testes; `universe_world_locks` passou em 62,02 s. O job Linux Tracy `162556573893` (corrida `52540420182`) também passou 178 de 178; `universe_world_locks` passou em 32,00 s. O CTest, quando o binário passa, não lista os casos; a evidência é o binário inteiro, incluindo os casos da espera. Os logs ficam fora do Git:

- job Windows `162556540814`, recolhido em 29/12/2026, 2639057 bytes, SHA-256 `4adc2f7560dd7497f427e4f659de87efa289fbac9909acea99504ea6b76bd9b5`;
- job Linux `162556573893`, recolhido em 29/12/2026, 4350943 bytes, SHA-256 `2f8b811e82fd56038984fd118373c54d91433e902b0721f07d75f6f3add38512`.

Não houve jogo nem medição de desempenho. A revisão independente continua em falta.

Ficam de fora:

- a ordem `m_mainLock` e depois `m_luaLock` em `processChat`;
- o resultado de `userCommand` quando a origem é `ServerConnectionId`;
- a revalidação do RPC da #389, que continua a não alterar o resultado.

A checklist registra esta correção à espera de revisão independente.
