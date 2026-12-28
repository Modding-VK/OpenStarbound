# Caches LRU sem reserva enquanto estão vazias

**Data:** 28/12/2026. **Branch:** `cursor/lru-cache-empty-storage-4d5a`, sobre `995195e8` (PR #364).

[Templates emprestados](sector-runtime-logical-template-pool-2026-12-28.md) · [Janela lógica](sector-runtime/janela-logica-filas-thread.md) · [Checklist](regional-runtime-execution-checklist.md)

## Objetivo

Numa medição em jogo, no Windows, com o preview da janela lógica ligado e a integração em `3f46f54e`, uma sector thread típica tinha cerca de 117 MB. Entre 70 e 72 MB eram caches de cavernas vazias: 429 `WormCaveSelector` e 30 `KarstCaveSelector`.

Esta mudança tira essa reserva. Não muda o que cada cache guarda depois de usada.

## Causa

`LruCache` e `HashLruCache` guardam as entradas num `std::list` com `BlockAllocator` de 1024 entradas por bloco.

- No MSVC, o `std::list` pede um nó sentinela ao alocador assim que nasce. O `BlockAllocator` responde com um bloco inteiro: cerca de 128 KiB por cache de setor de caverna e 384 KiB pela cache de camadas do Karst.
- No libstdc++, a sentinela fica dentro da própria lista. Por isso o harness Linux não mostrava este custo.

## Decisão

`LruCacheBase` cria o mapa na primeira inserção, em `get` ou `set`. Até lá, as consultas respondem como uma cache vazia e `allocatorStorageBytes()` devolve 0.

`clear()` continua a reter o bloco de uma cache já usada, como antes.

## Compatibilidade

- Mods, saves e rede: sem mudança. A ordem de expulsão e os limites são os mesmos.
- A classe serve também `StarSpline`, `BTreeDatabase`, várias bases de dados do jogo, `TilePainter` e as caches com validade (`HashTtlCache`). Todas usam só a interface pública, que não mudou.
- O custo novo é um teste de "já existe mapa" por acesso.
- A estimativa de memória dos templates passa a contar 0 nas caches por usar, o que corresponde ao real.

## Medições

Harness Linux x64, 4 núcleos, o mesmo do relatório dos templates emprestados. **A sentinela do MSVC foi emulada** numa cópia do código, com um nó pedido ao alocador na construção. Memória é o commit do rpmalloc.

Um template, 3 corridas por caso, com a mesma memória em todas:

| Sentinela emulada | Antes | Depois |
| --- | ---: | ---: |
| Template acabado de construir | 88,0 MB | 26,5 MB |
| Depois de 300 regiões | 156,0 MB | 122,5 MB |
| Construção | 64,5–64,9 ms | 40,0–41,2 ms |
| Gerar 300 regiões | 3165–3173 ms | 3151–3156 ms |
| Acerto na cache | 10,2–10,7 ns | 10,5–10,9 ns |

Sem emulação, no Linux, a memória fica quase igual (27,0 e 26,5 MB). Gerar 300 regiões passa de 3152–3159 ms para 3177–3191 ms, menos de 1,5%. Com a emulação a diferença tem o sinal contrário, por isso não provo ganho nem perda na geração.

96 sector threads, 5 rondas, 3 corridas por caso, sentinela emulada:

| Desenho | Antes | Depois |
| --- | ---: | ---: |
| Uma cópia por thread | 10835–10921 MB | 4630–4646 MB |
| Emprestadas, 4 + 1 (PR #364), vivas | 1509–1522 MB | 1191–1214 MB |
| Emprestadas, 4 + 1 (PR #364), depois de sair | 1308–1319 MB | 1010–1022 MB |

Com cópias emprestadas são cerca de 60 MB a menos por cópia. Nove cópias dariam cerca de 0,5 GB a menos por mundo; é uma extrapolação, não uma medição.

O terreno amostrado foi igual em todos os casos.

Artefacto de entrada: o mesmo `template.json` do relatório dos templates emprestados, SHA-256 `d4f21ca907d900d404819582844a8d61d5bef80744380f9442d285e06135f149`. Fica fora do Git.

## Limites da evidência

- O ganho no Windows não foi medido. A emulação reproduz a causa, não o alocador nem a biblioteca do MSVC.
- Uma cache de caverna usada continua a gastar o bloco de 1024 entradas, embora guarde no máximo 16 na configuração medida. Por isso a diferença desce de 61,5 para 33,5 MB depois de 300 regiões.
- Sem teste em jogo. O build completo e o Windows ficam para o CI.

## Validação

- `LruCacheTest`, 6 testes: sem reserva até à primeira inserção, expulsão, reutilização depois de `clear()`, cópias independentes, exceção do produtor e cache com validade vazia.
- Com o cabeçalho antigo falha só `ReservesNothingUntilTheFirstInsertion`. Com o novo passam os 32 testes de `lru_cache_test`, `ordered_map_test` e `world_generation_worker_cache_test`, com e sem a sentinela emulada. Compilação isolada em gcc.

## Próximos passos

1. Repetir a medição em jogo no Windows e contar os blocos das caches de cavernas.
2. Decidir se as caches de cavernas passam a blocos de 32 entradas. No harness, isso tirou mais 28 MB por template depois de 300 regiões, sem mudar o tempo nem o terreno. Fica fora deste PR.
