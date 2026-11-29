# H5 — MOD-02 content comparator m25 (fora-painel, cloud-safe)

**Date:** 2026-11-29 · Branch `cursor/h5-hardware-scale-9f77`  
**Base INT:** `4cea165c` (+ INT tip `2c934623`)  
**Critério:** `H5-MOD02-CONTENT-M25` ACEITA · **Desktop:** não · **Build:** sem dispatch  

## OUT

WorldStorage/save · MP · live world · DenseUint32 · Tracy normal-build · live GPU publish · streaming-real sole

## Entrega

`StarWorldGenerationContentComparatorNoAssets.hpp` — digests a partir de buffers sintéticos + `compareWorldGenerationSyntheticContent`.

| ID | Evidência |
| --- | --- |
| C25-A | `digestWorldGenerationSyntheticContent` |
| C25-B | buffers iguais → equivalent |
| C25-C | tiles divergentes → silent reject |
| C25-D | Identities + allow-mask → normalize |
| C25-E | OUT flags recusados |

## Validação

`WorldGenerationH5Mod02ContentM25Test.*` **5/5 PASS**.

## Painel

MOD-02 cloud-safe **100%** inalterado. Fecha residual L01-D (fora-painel).
