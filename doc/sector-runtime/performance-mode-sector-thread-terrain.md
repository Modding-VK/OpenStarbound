# Contrato: `performanceMode` e SectorThreadTerrain

[Índice](README.md) · [Janela lógica](janela-logica-filas-thread.md) · [Threads regionais](regional-threads.md)

Contrato da intensidade. A fatia 1 fixou as regras sem mudar código. A fatia 2
acrescenta a função pura de orçamento e os seus testes. A fatia 3 liga essa
função ao prazo da passagem da região e aos leases de um mundo novo, com
`logicalWindowPreview` ligado. A fatia 4 tira a leitura e a descodificação de
tiles do lock vivo, com o mesmo gate. Padrões empacotados, saves, mods e
multiplayer permanecem.

**Tip de referência:** `cursor/integration-sector-runtime-7342` @
`bdbca1a46b0a060c8f0d54764afefeaed8803471`. Nessa ponta o gate ainda se chama
`logicalWindowPreview`. Os símbolos vizinhos continuam com os nomes atuais,
entre eles `m_logicalWindowPreview`, `setLogicalWindowPreview` e
`logicalWindowPreviewEnabled()`. Este contrato não renomeia código.

**SectorThreadTerrain** é o nome desta função: a carga e a geração de terreno
feitas por cada thread de setor ou de região. Na tip, ligar
`logicalWindowPreview` é ligar SectorThreadTerrain. Desligar o gate, o padrão
empacotado, deixa o caminho legado.

## Estado observado na tip

Com SectorThreadTerrain desligado, `performanceMode` escolhe o orçamento da
fila única e `sectorWorkers` dimensiona o pool `WorldSectorGeneration` dessa
fila. Com SectorThreadTerrain ligado, as threads da janela carregam e geram o
terreno, `generateQueue` sai de imediato, e nem o prazo de 4 ms da passagem
nem o teto de leases de cálculo leem `performanceMode`. `sectorWorkers` não
entra nesse caminho. `LogicalSectorRuntime::publishLogicalRegions` abre uma
`std::thread` por região publicada. O clique de Extras que grava
`logicalWindowPreview` não altera `sectorWorkers`.

## O que `performanceMode` passa a governar com SectorThreadTerrain ligado

Com SectorThreadTerrain ligado, `performanceMode` governa o ritmo do trabalho
de terreno dessas threads: o prazo da passagem da região e o teto de leases
de cálculo. `legacy` continua o perfil mais contido. `adaptive`, `aggressive`
e `dynamic` podem alongar o prazo da passagem, do mesmo modo que já alongam o
orçamento da fila legada. O teto de leases continua limitado pelos núcleos e
pelo teto duro atual, enquanto não houver medição de memória.

`performanceMode` não escolhe o número de threads de SectorThreadTerrain.

## `sectorWorkers` fica na fila única legada

`sectorWorkers` continua a governar só a fila única legada, e só quando
SectorThreadTerrain está desligado. Esse é o fallback de CPU completo. Com
SectorThreadTerrain ligado, a fila central não gera o mesmo setor que a
thread da região, e `sectorWorkers` não dimensiona esse caminho.

Aplicar `sectorWorkers` a SectorThreadTerrain acrescentaria sobrecarga sem
necessidade: SectorThreadTerrain já faz a carga e a geração em filas de
threads lógicas. Despachar o mesmo trabalho outra vez para o pool de
`sectorWorkers` não entra neste contrato.

## Menu Extras

Quando SectorThreadTerrain for ativado no menu Extras, o controlo de
`sectorWorkers` será desmarcado e o valor gravado será `0`. Na tip, o clique
ainda passa por `logicalWindowPreview`, e `sectorWorkers` é a lista `0-32`,
em que `0` é o valor desligado desta regra.

Desligar SectorThreadTerrain não volta a marcar `sectorWorkers`. Enquanto
SectorThreadTerrain estiver ligado, esse controlo permanece desmarcado. Esta
fatia ainda não altera o menu.

## Uma thread por região publicada 2×2

O número de threads de SectorThreadTerrain continua a ser uma thread por
região lógica 2×2 publicada, até quatro setores físicos 32×32. A contagem
segue as regiões publicadas, a união das janelas e o recorte das bordas.
`performanceMode` e `sectorWorkers` não cortam essa contagem pelo número de
núcleos. Uma região publicada sem a sua thread deixa de ter dona.

## Fatia 2: função de orçamento

A função pura `logicalSectorPerformanceBudget` em
`source/game/StarLogicalSectorPerformanceBudget.hpp` recebe `performanceMode`
e o número de núcleos. Não recebe `sectorWorkers`. Devolve o prazo da
passagem da região, em milissegundos, e os leases de cálculo.

Prazos estáticos, sem profundidade de fila nem tempo já gasto no update:
`legacy` 4 ms, `adaptive` 8 ms, `aggressive` 12 ms, `dynamic` 8 ms. Esses
valores partem dos 4 ms atuais da passagem e das razões padrão da fila
legada (base 12, teto 24 em adaptive/dynamic, teto 36 em aggressive).

Leases: pelo menos 1, nunca acima dos núcleos, nunca acima do teto duro 8.
`legacy` usa teto 1. `adaptive`, `aggressive` e `dynamic` usam
`min(núcleos, 8)`. Modo desconhecido usa o perfil `legacy`. Núcleos 0 contam
como 1.

## Fatia 3: prazo e leases

Com `logicalWindowPreview` ligado, cada passagem publicada da região lê o
prazo de `logicalSectorPerformanceBudget` para o `performanceMode` atual.
Uma mudança de modo em jogo pode valer na passagem seguinte. O pool de
templates de um mundo novo usa os leases da mesma função, lidos na criação
do mundo. Uma mudança de modo depois disso não reconstrói um pool já em uso.

A publicação de regiões continua a abrir uma thread por região publicada.
`performanceMode` não corta essa contagem pelo número de núcleos.
`sectorWorkers` não entra neste caminho.

Com `logicalWindowPreview` desligado, `generateQueue` e o pool de
`sectorWorkers` permanecem o caminho legado.

## Fatia 4: carga de tiles fora do lock vivo

Com `logicalWindowPreview` ligado, a sector thread lê e descodifica os tiles
do setor sem o lock do mundo vivo. A instalação desses tiles no array vivo,
a carga de entidades e o commit de geração continuam serializados nesse lock.

Se a mesma thread já segura o lock, a carga permanece no caminho anterior,
para não soltar posses alheias. Com o gate desligado, `loadSector`,
`generateQueue` e o pool de `sectorWorkers` permanecem o caminho legado.
`logicalWindowPreview` não muda de nome.

## O que estas fatias não alteram

- Interface Extras e padrões empacotados.
- Fallback legado com SectorThreadTerrain desligado.
- Serialização das escritas no mundo vivo.
- Nome do gate `logicalWindowPreview` no código.
- Texto de Extras e desmarque automático de `sectorWorkers`. Essas regras
  descrevem fatias posteriores.

## Compatibilidade

Um save, um mod ou um cliente que não ligue SectorThreadTerrain continua no
caminho legado: mesma fila, mesmo orçamento de `performanceMode`, mesmo pool
de `sectorWorkers`. O padrão de SectorThreadTerrain permanece desligado. Com
o gate ligado, a dona da região continua a ser a thread dessa região, e as
escritas no mundo vivo continuam serializadas.
