# `world.setTemplate` enquanto espera setores

**Data:** 29/12/2026. **Branch:** `cursor/lua-settemplate-mutex-wait-bf76`, a partir do tip `73caa14f8e293477bbf62776455d40a927b94405` de `cursor/integration-sector-runtime-7342`. Sem merge.

Contexto: residuais depois da [PR #383](https://github.com/Modding-VK/OpenStarbound/pull/383), secção «Residuais depois da #383» do backlog. A [PR #389](https://github.com/Modding-VK/OpenStarbound/pull/389) soltou as travas do chat e do contexto do cliente e deixou `world.setTemplate` para uma mudança separada. `logicalWindowPreview` continua desligado por padrão.

## Objetivo

`world.setTemplate` por Lua mantinha o mutex do `LuaEngine` preso enquanto `addClient` esperava em `activateSector`. Uma thread de região que precise de Lua para iniciar uma entidade pede esse mutex. Cada lado espera pelo outro.

Dois riscos vizinhos, os dois com o preview ligado:

- um script de entidade dentro de `updateAllEntities` que chame `world.setTemplate` soltava a trava viva no meio do ciclo e podia deixar o mapa com uma referência invalidada;
- um script de entidade numa thread de região que chamasse `world.setTemplate` com clientes presentes esperava em `activateSector` pelo setor que essa mesma thread ainda estava a confirmar.

O critério do mutex é o da #389: soltar a trava antes da espera e repor a mesma profundidade depois.

## O que o tip ainda fazia

`WorldServer::setTemplate` troca o template e volta a adicionar cada cliente. `addClient` chama `generateRegion`, que chama `activateSector`. Com o preview ligado, essa espera solta a trava viva e deixa as threads de região avançar. O callback Lua, porém, corre dentro de `LuaEngine::callFunction`, que segura `m_stateMutex` até o script voltar.

`updateAllEntities` copia ponteiros para entradas do mapa. `activateSector` no meio desse ciclo deixa outra thread apagar uma dessas entradas.

A thread de região confirma o setor com a trava viva. Se o `init` chamar `world.setTemplate`, a espera pelo mesmo setor não pode terminar nessa thread.

## Alteração

- `RecursiveMutex` passa a contar as posses da thread atual. `LuaEngine` solta todas as posses do mutex do estado e repõe a mesma profundidade.
- `WorldServer::generateRegion` solta o mutex do `LuaEngine` antes de `activateSector` e volta a tomá-lo depois, também se a espera lançar. Qualquer espera de `generateRegion` feita a partir de Lua usa o mesmo caminho, não só `setTemplate`.
- Se `setTemplate` corre numa thread de região, ou durante `updateAllEntities` / `forAllEntities` do servidor, o template muda na hora e os clientes só voltam a ser adicionados quando essa thread já pode esperar. `flushPendingTemplateRebind` corre depois do ciclo de entidades, no fim do update, no fim do tratamento de pacotes e no fim de `executeAction`.

### Ordem do modo padrão

Com o preview desligado não há threads de região e `activateSector` não espera. Soltar e repor o mutex do Lua não muda o resultado. Um `setTemplate` fora de um ciclo de entidades continua a repor os clientes antes de voltar, como no tip.

Com o preview ligado, um script de mundo ou um pacote de admin ainda repõe os clientes antes de `setTemplate` voltar. Um script de entidade, no ciclo do mundo ou numa thread de região, vê o template novo na hora; os clientes voltam a entrar no mundo no fim desse ciclo ou desse tick. Saves, protocolo e o nome da API Lua não mudam.

## Compatibilidade

Mods, formato de saves e protocolo multiplayer não mudam. A API Lua mantém `world.setTemplate` e `world.template`. O fallback de CPU e o caminho com `logicalWindowPreview` desligado geram o terreno na thread do mundo, como antes. Não há caminho GPU nesta correção.

A diferença observável, só com o preview ligado, é o adiamento da reposição dos clientes quando o pedido vem de um ciclo de entidades ou de uma thread de região. O resto do mesmo script ainda vê os clientes antigos até esse ponto.

## Evidência e limites

Leitura do código no tip `73caa14f8e293477bbf62776455d40a927b94405`, do relatório `doc/chat-client-context-world-waits-2026-12-29.md` e de `doc/runtime-crash-remove-client-2026-12-28.md`.

O teste `logical_window_settemplate_wait` cobre três casos com o preview ligado, um cliente e o template reposto por Lua: script de mundo, `update` de stagehand e `init` de stagehand carregado por thread de região. Sem a correção, o primeiro caso prende o mutex do Lua e o terceiro prende a thread de região. Esta máquina não tem `VCPKG_ROOT` nem Ninja, por isso o binário do teste não foi ligado aqui. Não houve jogo, Tracy nem disparo de GitHub Actions.

Ficam de fora:

- copiar `EntityPtr` no mapa em vez de ponteiros para as entradas: o adiamento evita soltar a trava viva durante o ciclo, mas o mapa continua a não ser seguro para remoção concorrente se outro caminho soltar essa trava no meio da iteração;
- `activateSector` chamado diretamente, sem passar por `generateRegion`, ainda não solta o mutex do Lua;
- um `unlock` do mutex recursivo sem posse continua a ser um erro de quem chama;
- o mutex do `CommandProcessor` e a ordem `m_mainLock` / `m_luaLock` em `processChat`, já deixados de fora pela #389.

A checklist registra esta correção à espera de revisão independente.
