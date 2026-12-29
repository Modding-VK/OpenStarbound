# Exceções das threads de região

**Data:** 29/12/2026. **Branch:** `cursor/region-thread-exceptions-3fde`, a partir do tip `d68305be187a1128de4f387f75cbf44e46f9b65f` de `cursor/integration-sector-runtime-7342`. Sem merge.

Contexto: acompanhamento 1 depois da [PR #384](https://github.com/Modding-VK/OpenStarbound/pull/384), secções 3 e 5 da revisão da cabeça `22972169`. `logicalWindowPreview` continua desligado por padrão.

## Objetivo

Uma exceção numa thread de região passa a ficar no log e deixa de ser repetida a cada milissegundo. Quem espera em `activateSector` volta com erro. `tick`, `sync` e `readChunks` recusam gravar o mundo depois dessa falha, como o caminho clássico fecha a base e devolve erro.

## Causa

Em `StarLogicalSectorRuntime.cpp`, `threadMain` apanhava qualquer exceção, não a registava e voltava a correr a região. A passagem interrompida não publicava o setor. `activateSector` esperava sem prazo. Uma falha a meio de `reapplyBiome` deixava o setor em `Terraform` com parte dos tiles já alterada; um save posterior podia gravar esse estado. Na tentativa seguinte, as plantas e os objetos dos tiles cuja marca `biomeTransition` já tinha sido limpa podiam faltar.

No caminho clássico, a mesma falha em `activateSector`, `generateQueue`, `tick` ou `sync` chama `closeAfterFailure` e lança `WorldStorageException`. `WorldServerThread` regista a exceção e marca o mundo em erro.

## Alteração

- `threadMain` regista a exceção com a região e a mensagem, marca a falha e sai do ciclo. As outras threads de região também param. Uma publicação nova não arranca outra thread enquanto a falha estiver marcada.
- Enquanto a trava viva ainda está presa, a saída por exceção das funções do anfitrião marca a falha. Assim `sync` não corre entre o desbloqueio e o `catch` de `threadMain`.
- `activateSector` deixa de esperar quando a falha está marcada, repõe as posses da trava viva e lança. O `catch` já existente fecha a base e envolve o erro em `WorldStorageException`.
- `tick`, `sync` e `readChunks` fazem a mesma verificação no início do `try` clássico.

O teste `ExceptionKeepsRegionThreadCollectable` descrevia a repetição e a recuperação. Passa a `ExceptionStopsRegionThreadAndRecordsFailure`. Não foi executado.

Arquivos: `StarLogicalSectorRuntime.{hpp,cpp}`, `StarWorldStorage.{hpp,cpp}`, `source/test/logical_window_runtime_test.cpp`.

## Compatibilidade

Mods, formato de saves, protocolo multiplayer e a API Lua não mudam. `logicalWindowPreview` continua desligado por padrão. Com o preview desligado, as threads de região não existem e o caminho clássico de geração, save e fallback de CPU permanece o mesmo. Não há caminho GPU nesta correção.

Com o preview ligado, uma falha persistente deixa de prender `activateSector` e o arranque do mundo. O mundo falha e a base fecha, em vez de continuar a servir um setor a meio da terraformação. Um save já concluído antes da falha não é reescrito por esta mudança. O estado parcial em memória deixa de poder ir para um save posterior, porque a base é fechada.

## Evidência e limites

Leitura do código no tip `d68305be187a1128de4f387f75cbf44e46f9b65f`. Compilação local só de sintaxe, `g++ -std=c++17 -fsyntax-only`, em `StarLogicalSectorRuntime.cpp`, `StarWorldStorage.cpp` e `logical_window_runtime_test.cpp`. Não houve teste, jogo, Tracy nem disparo de GitHub Actions.

Limites que ficam:

- O setor em memória pode ficar a meio de `reapplyBiome`. A base fecha antes do save seguinte; não há reversão dos tiles e entidades já mudados nessa passagem.
- A mensagem da falha fica no log do servidor. O jogador não recebe um texto novo além do erro de mundo já usado no caminho clássico.
- O teste atualizado não foi corrido. A revisão independente e o CI da integração ficam para depois desta PR. Sem merge.
