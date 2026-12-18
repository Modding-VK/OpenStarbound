# SectorCall binder no tick de Object · ORDER-A · 18/12/2026

**Branch:** `cursor/sector-call-binder-cbac`  
**Base INT:** `cursor/integration-sector-runtime-7342` @ `6266b8e4` (#341)

## Corte

`ObjectScriptCallGuard` arma o binder à volta do script de cada Object no path de admissão: owner da região, órfãos, e o residual na world thread (contentor / ITD). `depth` fica 1.

`submit` não muda. Mesma região 2×2, incluindo o mesmo sector 32×32, com depth 1: `ran` e o `callScriptedEntity` segue para `entity->callScript` com os argumentos Lua. O hop FU dentro dessa região devolve no mesmo update. Uma chamada reentrante na mesma região também, porque o depth não sobe.

## O que o retorno cross-região ainda não faz

Outra região: `queuedRemote`, `callScriptedEntity` devolve `{}`, `sendEntityMessage` cumpre `Json()` vazio. O item fica no outbox do guard e é descartado no fim do tick. Não há entrega, nem resposta, no passo seguinte. Cap 64 por objeto por tick: o excedente é `rejected` e também não corre.

Modo sem admissão (allowlist) não arma o guard.
