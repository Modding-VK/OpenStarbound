# Revalidação do RPC depois da espera pelo mundo

**Data:** 30/12/2026. **Branch:** `cursor/rpc-revalidation-result-b520`, a partir do tip `ee9dd6043e90649e8b25e225c13352caa9197f2c` de `cursor/integration-sector-runtime-7342`. Sem merge.

Contexto: residual da revisão da [PR #389](https://github.com/Modding-VK/OpenStarbound/pull/389). A #389 já copia `m_worldThread`, solta o mutex de `ServerClientContext` e espera o mundo. A [PR #393](https://github.com/Modding-VK/OpenStarbound/pull/393) trata outro residual e não entra nesta mudança. `logicalWindowPreview` continua desligado por padrão.

## Objetivo

Depois de `executeAction`, `world.containerPutItems` e `universe.setFlag` voltavam a ler `m_worldThread`. Se o jogador já não estava nesse mundo, o ponteiro local era largado. A ação no mundo copiado já tinha corrido, e o resultado do RPC continuava a ser o dessa ação. Um `containerPutItems` podia devolver o overflow de um contentor do mundo antigo. Um `setFlag` ficava aplicado mesmo depois de o jogador ter saído durante a espera.

O critério é o da #389: não prender o mutex do cliente nem o do universo durante a espera pelo mundo, e não largar o mutex do `LuaEngine` a meio de uma chamada Lua. A revalidação passa a decidir se a ação corre.

## O que o tip ainda fazia

No tip `ee9dd6043e90649e8b25e225c13352caa9197f2c`, cada handler copiava o mundo, soltava `m_mutex`, chamava `executeAction` no mundo copiado e só então comparava o mundo atual com o copiado. Essa comparação não alterava o overflow nem o `setFlag`. A warp do universo larga o mundo do jogador antes de voltar a pedir o mutex do mundo, portanto a ação podia correr depois de o jogador já ter saído.

`executeAction` corre no thread que chama, depois de obter o mutex do mundo. A espera é essa obtenção. O mutex do cliente já estava solto nesse intervalo.

## Alteração

- Os dois handlers continuam a copiar `m_worldThread` e a esperar sem `m_mutex`.
- Dentro da ação, já com o mutex do mundo, o handler volta a tomar `m_mutex` só para comparar o mundo atual com o copiado e larga-o antes de escrever no contentor ou de chamar `setFlag`.
- Se o jogador já não está nesse mundo, `containerPutItems` não coloca itens e devolve a lista original. `setFlag` não aplica a flag. O resultado vazio de `setFlag` mantém-se, porque esse RPC já devolvia `Json()` quando não havia mundo.
- Se o jogador continua no mesmo mundo, o overflow e a flag ficam como no tip.
- O mutex do `LuaEngine` não é largado por esta mudança. A escrita no contentor continua a correr com o mutex do mundo, no mesmo thread que chamou `executeAction`.

### Ordem do modo padrão

No modo padrão o jogador não muda de mundo a meio do RPC. O overflow e a flag mantêm-se. Saves, protocolo e API Lua não mudam. Se o jogador sai durante a espera, o RPC deixa de tratar o mundo antigo como o mundo atual.

## Compatibilidade

Mods, formato de saves e protocolo multiplayer não mudam. Um cliente que envia `world.containerPutItems` depois de já ter saído do mundo recebe de volta os itens que não foram colocados, em vez do overflow de uma colocação no mundo anterior. `player.setUniverseFlag` continua a ignorar a resposta. O fallback de CPU e o caminho com `logicalWindowPreview` desligado usam os mesmos handlers. Não há caminho GPU nesta correção.

A comparação e a escrita não são um só passo: depois de confirmar o mundo, o mutex do cliente é largado e a escrita segue. Uma saída nesse intervalo curto ainda pode aplicar a ação. Fechar esse intervalo prenderia o mutex do cliente durante a escrita no mundo, o que esta correção evita.

## Evidência e limites

Leitura do código no tip `ee9dd6043e90649e8b25e225c13352caa9197f2c`, confirmado no remoto `cursor/integration-sector-runtime-7342` antes da edição, e da revisão da #389.

O teste `universe_world_locks` ganha o caso `RpcDoesNotApplyOnAWorldThePlayerAlreadyLeft`, com o preview ligado e desligado. O caso segura o mutex de um `WorldServerThread` da fixture, envia o RPC, confirma que `isAdmin` e `writeUpdate` voltam enquanto o RPC espera, limpa o mundo do jogador e só então solta o mundo. Sem a correção, `rpc-left-world` fica nas flags desse mundo. Com a correção, a flag não entra, `containerPutItems` devolve o item pedido, e um `setFlag` posterior, já com o jogador de novo nesse mundo, aplica `rpc-stayed-world`.

A fixture deste caso não cria um contentor. O overflow devolvido também seria a lista original se a entidade não existisse. A prova de que a ação não correu é a flag, que o tip aplicava no mundo copiado.

Compilação local com g++ 13.3.0: `-std=c++17 -c` de `source/game/StarServerClientContext.cpp` gerou o objeto, código de saída 0; `-fsyntax-only` de `source/test/universe_world_locks_test.cpp` também saiu 0. Não houve ligação do binário, execução do teste, jogo, Tracy nem disparo de GitHub Actions.

Ficam de fora:

- a janela entre a comparação do mundo e a escrita, descrita acima;
- o resultado de `userCommand` com origem `ServerConnectionId`, que é o tema da #393;
- `TeamManager::getTeam` continua sem tomar o mutex do `TeamManager`.

## Próximos passos

Revisão independente desta branch, e o CI da cabeça quando alguém o pedir. Não há merge para `main` nem para a integração sem essa revisão. O teste `universe_world_locks` ainda não correu nesta máquina.

A checklist registra esta correção à espera de revisão independente.
