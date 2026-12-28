# Caches LRU sem reserva enquanto estão vazias

**Data:** 28/12/2026. **Branch:** `cursor/lru-cache-empty-storage-4d5a` (PR #368). As medições partem de `995195e8`, o commit final do PR #364, antes de ele entrar na integração em `a93ed84d`.

[Templates emprestados](sector-runtime-logical-template-pool-2026-12-28.md) · [Janela lógica](sector-runtime/janela-logica-filas-thread.md) · [Checklist](regional-runtime-execution-checklist.md)

## Objetivo

Numa medição em jogo, no Windows, com o preview da janela lógica ligado e a integração em `3f46f54e`, uma sector thread típica tinha cerca de 117 MB. Entre 70 e 72 MB eram caches de cavernas vazias: 429 `WormCaveSelector` e 30 `KarstCaveSelector`.

Esta mudança tira essa reserva e reduz o que uma cache de caverna gasta depois de usada. Não muda as entradas que cada cache guarda.

## Causa

`LruCache` e `HashLruCache` guardam as entradas num `std::list` com `BlockAllocator` de 1024 entradas por bloco.

- No MSVC, o `std::list` pede um nó sentinela ao alocador assim que nasce. O `BlockAllocator` responde com um bloco inteiro: cerca de 128 KiB por cache de setor de caverna e 384 KiB pela cache de camadas do Karst.
- No libstdc++, a sentinela fica dentro da própria lista. Por isso o harness Linux não mostrava este custo.

## Decisão

São dois commits.

1. **Reserva na primeira inserção.** `LruCacheBase` cria o mapa em `get` ou `set`. Até lá, as consultas respondem como uma cache vazia e `allocatorStorageBytes()` devolve 0. `clear()` continua a reter o bloco de uma cache já usada, como antes.
2. **Blocos de 32 entradas nas caches de cavernas.** `WormCave` e as duas caches de `KarstCave` passam a usar `SmallHashLruCache`. Na configuração medida guardam no máximo 16 entradas, por isso o bloco de 1024 ficava quase vazio. Um limite maior na configuração continua a funcionar: a cache pede mais blocos.

As outras caches mantêm os blocos de 1024.

## Compatibilidade

- Mods, saves e rede: sem mudança. A ordem de expulsão e os limites são os mesmos.
- `LruCacheBase` serve também `StarSpline`, `BTreeDatabase`, várias bases de dados do jogo, `TilePainter` e as caches com validade (`HashTtlCache`). Todas usam só a interface pública, que não mudou.
- O custo novo é um teste de "já existe mapa" por acesso.
- A estimativa de memória dos templates não mostra a poupança das cavernas. `WorldTemplate::generationCacheStorageBytes()` só conta `m_blockCache`; as caches de `WormCave` e `KarstCave` nunca entraram nessa conta. A poupança só aparece na memória do processo.

## Medições

**Todos os números vêm do harness Linux x64, com 4 núcleos e o nó inicial do MSVC emulado** numa cópia do código. Não são medições no Windows. É o mesmo harness do relatório dos templates emprestados, e memória é o commit do rpmalloc. 3 corridas por caso.

| | Antes (`995195e8`) | Só o commit 1 | Os dois commits |
| --- | ---: | ---: | ---: |
| Template acabado de construir | 88,0 MB | 26,5 MB | 26,5 MB |
| Depois de 300 regiões | 156,0 MB | 122,5 MB | 94,5 MB |
| Construção | 65,8–66,9 ms | 40,0–41,2 ms | 40,5–42,3 ms |
| Gerar 300 regiões | 3178–3194 ms | 3151–3156 ms | 3169–3189 ms |
| Acerto na cache | 10,4–11,0 ns | 10,5–10,9 ns | 10,8–11,5 ns |
| 96 threads, uma cópia por thread | 10808–10852 MB | 4630–4646 MB | 4119–4166 MB |
| 96 threads, emprestadas 4 + 1 (PR #364), vivas | 1479–1492 MB | 1191–1214 MB | 1140–1159 MB |
| O mesmo, depois de as threads saírem | 1278–1304 MB | 1010–1022 MB | 945–957 MB |

A coluna "Só o commit 1" vem de outra sessão, anterior. As outras duas foram alternadas na mesma sessão, por isso a comparação mais segura é entre elas.

Sem a emulação, na mesma sessão, gerar 300 regiões levou 3192–3227 ms antes e 3199–3229 ms com os dois commits. Os tempos sobrepõem-se: não provam ganho nem perda na geração.

### Terreno

`WorldTemplate::blockInfo` foi comparado em 76 345 344 posições, 99% de um mundo de 11000 × 7000, entre `995195e8` e os dois commits. 9 267 264 são de caverna. Materiais e mods, à frente e ao fundo, saíram iguais: hash `588f903abe71bc0f` nos dois, e igual em cada uma das 109 linhas de regiões. É um só mundo.

Artefacto de entrada: o mesmo `template.json` do relatório dos templates emprestados, SHA-256 `d4f21ca907d900d404819582844a8d61d5bef80744380f9442d285e06135f149`. Fica fora do Git.

## Limites da evidência

- O ganho no Windows não foi medido. A emulação reproduz a causa, não o alocador nem a biblioteca do MSVC.
- O harness não corre masmorras, entidades, Lua nem assets do jogo. Sem teste em jogo.
- O build completo e o Windows ficam para o CI.

## Validação

- `LruCacheTest`, 9 testes: sem reserva até à primeira inserção, expulsão, reutilização depois de `clear()`, cópias independentes, movimento e atribuição por movimento (com a cache vazia e com entradas), exceção do produtor, cache com validade vazia, e blocos pequenos com as mesmas entradas e a mesma ordem que os grandes em 1000 operações.
- Antes de juntar os dois testes de movimento, passaram os 33 testes de `lru_cache_test`, `ordered_map_test` e `world_generation_worker_cache_test`, com e sem o nó emulado. Compilação isolada em gcc.
- Com o cabeçalho anterior ao commit 1, dos 6 testes desse commit falha só `ReservesNothingUntilTheFirstInsertion`.

## Próximo passo

Repetir a medição em jogo no Windows e contar os blocos das caches de cavernas.
