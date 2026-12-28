# Templates emprestados na janela lógica

**Data:** 28/12/2026. **Branch:** `cursor/logical-template-pool-4d5a`, sobre a integração `a339399c`.

[Janela lógica](sector-runtime/janela-logica-filas-thread.md) · [Checklist](regional-runtime-execution-checklist.md)

## Objetivo

Com `logicalWindowPreview` ligado, cada sector thread guardava uma cópia privada do `WorldTemplate` até acabar. O número de cópias seguia o número de threads.

Esta mudança troca essas cópias por um conjunto limitado, emprestado por etapa. Reduz uma parte da memória. **Não resolve o consumo todo observado em jogo.**

## Decisão

`LogicalTemplatePool` empresta templates, cada um a uma thread de cada vez.

- **Cálculo:** um lugar por núcleo, até 8.
- **Commit:** mais um lugar, reservado.
- **Âmbito:** um conjunto por mundo. Um conjunto do processo faria o commit de um mundo esperar pelo de outro com o live lock seguro.
- As cópias são criadas à medida que são precisas. Um mundo pequeno não cria nove.

O empréstimo dura só a parte da etapa que consulta o template. O cache dentro de cada lugar continua a comparar a fonte e `generationRevision`, por isso uma mudança do template do mundo substitui a cópia no uso seguinte.

### Porque 8 e não mais

Uma cópia vazia tem 28 a 32 MB e chega a 53–63 MB depois de 24 regiões. Nove cópias ficam perto de 0,5 GB por mundo. Mais lugares do que núcleos não aceleram o cálculo.

Em máquinas com mais de 8 núcleos, o limite passa a restringir o cálculo simultâneo que usa o template. Isso não foi medido.

### Bloqueio

| Risco | Porque não acontece |
| --- | --- |
| Esperar por um template com o live lock seguro | O cálculo pede o template sem lock. O commit usa o lugar reservado e nunca espera |
| Quem tem o template esperar pelo live lock | O cálculo devolve o template antes do commit |
| Dois commits a pedir o lugar reservado | Os commits de um mundo são serializados pelo live lock. Se isso mudar, o segundo usa uma cópia temporária acima do limite, em vez de esperar |
| `activateSector` dentro de um commit | Só a thread do mundo chega a `generateRegion`. No commit, `signalRegion` apenas anota interesse |
| Ordem com `m_logicalStageMutex` | É tomado com o empréstimo na mão, mas nunca se pede um template com ele seguro |
| Espera sem fim | A fila é por ordem de chegada e o lugar passa direto ao primeiro. `close()` acorda todos |

Ao parar as sector threads, o conjunto fecha primeiro. Quem esperava sai sem template e o setor não avança. Quem já calculou ainda pode fazer o commit. Depois do `join`, as cópias paradas são libertadas.

### O que continua por thread

As sector threads já não usam o cache `thread_local` de `workerWorldTemplate`. Nos `thread_local` de `source/game` e `source/core` não sobrou outro estado pesado que elas preencham, por isso não foi precisa uma libertação à parte antes da saída. Resta o estado XXH32 dos bindings Lua, com dezenas de bytes, e o heap do rpmalloc de cada thread.

## Compatibilidade

- Com `logicalWindowPreview` desligado, o conjunto nunca é usado. `workerWorldTemplate` e os workers do pool auxiliar ficam como estavam.
- Mods, saves e rede: sem mudança de formato nem de ordem de commit.
- `prepareLogicalBaseTiles` passa a devolver `bool`. `false` significa descartar o array.
- O tempo de cálculo por etapa das métricas passa a incluir a espera por um template.

## Medições

Harness Linux x64, 4 núcleos, fora do repositório: `WorldTemplate`, `WorldLayout`, seletores e biomas reais, o rpmalloc do repositório e `Root` mínimo. Não corre masmorras, entidades, Lua, assets do jogo nem snapshots.

96 sector threads vivas, 5 rondas, 2 corridas por desenho. Commit do rpmalloc, com a ordem de saída do Windows emulada:

| Desenho | Vivas | Depois de sair | Tempo por ronda |
| --- | ---: | ---: | ---: |
| Uma cópia por thread | 4602–4693 MB | igual | 2,8–3,6 s; primeiras 4,3 e 7,0 s |
| Uma cópia por thread, libertada antes de sair | 4474–4630 MB | 926–1007 MB | 3,0–3,8 s |
| Emprestadas, 4 + 1 | 1054–1255 MB | 946–1040 MB | 3,1–4,0 s |
| Emprestadas, 8 + 1 | 1490–1694 MB | 1353–1412 MB | 2,8–4,0 s |

- Uma thread com cópia própria custa cerca de 48 MB. Sem ela ficam cerca de 10 MB. São **cerca de 40 MB a menos por thread acima do limite**.
- O terreno amostrado foi igual em todos os desenhos, ronda a ronda.
- Os tempos têm ruído e sobrepõem-se. Não provam ganho nem perda. Com 4 núcleos, o limite real nesta máquina seria 4 + 1.

Artefacto de entrada: `template.json`, extraído de um save, 28/12/2026, 778475 bytes, SHA-256 `d4f21ca907d900d404819582844a8d61d5bef80744380f9442d285e06135f149`. Fica fora do Git.

## Limites da evidência

- Num teste em jogo com 25,7 GiB e 247 sector threads, o template explicaria 11 a 12 GiB. **Cerca de 14 GiB continuam sem dono identificado.**
- A ordem de saída das threads no Windows foi emulada, chamando a finalização do rpmalloc antes dos `thread_local`. **Não foi confirmada num Windows real.**
- Sem teste em jogo e sem medição em máquinas com mais de 4 núcleos.

## Validação

- `LogicalTemplatePoolTest`, 9 testes: limite sob carga, lugar nunca partilhado, commit sem espera, ordem de chegada, exceção, `stop()` com threads à espera e invalidação. Passam em 200 repetições. O ThreadSanitizer não acusou corrida em 10.
- `LentTemplatesMatchOneTemplatePerThread`, no alvo opcional com `Root` real: 16 threads com 3 cópias emprestadas dão os mesmos blocos que 16 cópias próprias. Passa em 20 repetições.
- Compilação isolada em gcc dos ficheiros alterados e de `StarWorldServer.cpp`. O build completo e o Windows ficam para o CI.

## Próximos passos

1. Num dump do Windows, contar os spans por `size_class` num heap de sector thread, para achar o dono dos 14 GiB restantes.
2. Repetir o teste em jogo com o preview ligado e comparar memória privada e tempo de geração.
3. Medir o limite numa máquina com mais de 8 núcleos antes de o rever.
