# `world.setTemplate` enquanto espera setores

**Data:** 29/12/2026. **Branch:** `cursor/lua-settemplate-mutex-wait-bf76`, a partir do tip `73caa14f8e293477bbf62776455d40a927b94405` de `cursor/integration-sector-runtime-7342`. Sem merge. A cabeça `3bf472b0` foi bloqueada pela revisão independente; esta nota descreve a correção seguinte.

Contexto: residuais depois da [PR #383](https://github.com/Modding-VK/OpenStarbound/pull/383), secção «Residuais depois da #383» do backlog. A [PR #389](https://github.com/Modding-VK/OpenStarbound/pull/389) soltou as travas do chat e do contexto do cliente e deixou `world.setTemplate` para uma mudança separada. `logicalWindowPreview` continua desligado por padrão.

## Objetivo

`world.setTemplate` por Lua mantinha o mutex do `LuaEngine` preso enquanto `addClient` esperava em `activateSector`. Uma thread de região que precise de Lua para iniciar uma entidade pede esse mutex. Cada lado espera pelo outro.

Dois riscos vizinhos, os dois com o preview ligado:

- um script de entidade dentro de `updateAllEntities` que chame `world.setTemplate` soltava a trava viva no meio do ciclo e podia deixar o mapa com uma referência invalidada;
- um script de entidade numa thread de região que chamasse `world.setTemplate` com clientes presentes esperava em `activateSector` pelo setor que essa mesma thread ainda estava a confirmar.

O mutex do `LuaEngine` serializa um único `lua_State` partilhado pelos scripts de mundo e de entidade. Não se larga esse mutex a meio de uma chamada Lua.

## O que o tip ainda fazia

`WorldServer::setTemplate` troca o template e volta a adicionar cada cliente. `addClient` chama `generateRegion`, que chama `activateSector`. Com o preview ligado, essa espera solta a trava viva e deixa as threads de região avançar. O callback Lua, porém, corre dentro de `LuaEngine::callFunction`, que segura `m_stateMutex` até o script voltar.

`updateAllEntities` copia ponteiros para entradas do mapa. `activateSector` no meio desse ciclo deixa outra thread apagar uma dessas entradas.

A thread de região confirma o setor com a trava viva. Se o `init` chamar `world.setTemplate`, a espera pelo mesmo setor não pode terminar nessa thread.

A primeira versão desta branch, `3bf472b0`, soltava o mutex do Lua durante a espera. A revisão independente bloqueou-a: a thread de região passava a correr Lua no mesmo `lua_State` com a chamada do mundo ainda aberta.

## Alteração

- O callback Lua `world.setTemplate` chama `setTemplateFromLua`. Com o preview ligado, o template muda sob a trava viva e os clientes só voltam a ser adicionados depois de o callback Lua ter voltado. O mutex do `LuaEngine` permanece preso durante toda a chamada, e essa chamada já não espera setores.
- A thread do mundo faz `flushPendingTemplateRebind` depois do ciclo de entidades, no fim do update, no fim do tratamento de pacotes e no fim de `executeAction`. O flush corre já fora do callback Lua, por isso `generateRegion` pode esperar sem largar o mutex do Lua a meio da chamada.
- Uma thread de região que chame `setTemplate` também só troca o template. Não espera pelo setor que ainda está a confirmar.
- O pendente é escrito e lido sob a trava viva, para a thread do mundo ver a troca feita pela thread de região.
- Com o preview desligado, `world.setTemplate` continua a repor os clientes antes de o script voltar. Não há adiamento nesse modo.

Um pacote de admin continua a chamar `setTemplate` em C++, fora de Lua. Com o preview ligado, essa espera não segura o mutex do Lua, e a thread de região pode iniciar entidades.

### Ordem do modo padrão

Com o preview desligado, o caminho é o do tip: o template muda e os clientes são repostos antes de `setTemplate` voltar, incluindo quando o pedido vem de um script de entidade.

Com o preview ligado, o script Lua vê o template novo na hora; os clientes voltam a entrar depois de o callback ter voltado. Saves, protocolo e o nome da API Lua não mudam.

## Compatibilidade

Mods, formato de saves e protocolo multiplayer não mudam. A API Lua mantém `world.setTemplate` e `world.template`. O fallback de CPU e o caminho com `logicalWindowPreview` desligado geram o terreno na thread do mundo, como antes. Não há caminho GPU nesta correção.

A diferença observável, só com o preview ligado, é o adiamento da reposição dos clientes quando o pedido vem de Lua. O resto do mesmo script ainda vê os clientes antigos até esse callback voltar.

## Evidência e limites

Leitura do código no tip `73caa14f8e293477bbf62776455d40a927b94405`, da revisão da cabeça `3bf472b0` e de `doc/runtime-crash-remove-client-2026-12-28.md`.

O teste `logical_window_settemplate_wait` cobre três casos com o preview ligado, um cliente e o template reposto por Lua: script de mundo, `update` de stagehand e `init` de stagehand carregado por thread de região. Sem o adiamento, o primeiro caso prende o mutex do Lua e o terceiro prende a thread de região. A fixture precisa de `StagehandEntity` em `versioning.config`; sem essa chave, `unloadAll` falha e o caso da thread de região não chega a recarregar o stagehand. O caso da thread de região continua à espera de `stagehandInitTemplate` ficar falso; um erro do servidor falha o teste, mas não o torna sucesso.

O job Windows `162487260453` da cabeça `d51bbbc667c9e982d3331e5edce6c0bb523e981b` passou 177 testes e falhou 1 de 178. O caso do script de mundo passou em 524 ms. O caso de `update` passou em 382 ms; no fecho do mundo o log já mostrou `Key 'StagehandEntity' not found in Map::get()`. No caso da thread de região, `WorldServerThread::unloadAll` apanhou `(WorldStorageException) WorldStorage exception during unload`, causada por essa chave em `VersioningDatabase::makeCurrentVersionedJson` ao gravar o stagehand (`StarWorldStorage.cpp` `unloadAll` → `unloadSectorToLevel`). A espera seguinte não viu o `init` e o processo terminou aos 62 s com «Waiting for the region thread init to set the template did not return within 60 s».

Esta máquina não tem `VCPKG_ROOT` nem Ninja, por isso o binário do teste não foi ligado aqui depois desta correção da fixture. Não houve jogo, Tracy nem disparo de GitHub Actions.

Ficam de fora:

- copiar `EntityPtr` no mapa em vez de ponteiros para as entradas: o adiamento evita soltar a trava viva durante o ciclo quando o pedido vem de Lua, mas o mapa continua a não ser seguro para remoção concorrente se outro caminho soltar essa trava no meio da iteração;
- o mutex do `CommandProcessor` e a ordem `m_mainLock` / `m_luaLock` em `processChat`, já deixados de fora pela #389.

A checklist registra esta correção à espera de revisão independente.
