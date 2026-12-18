# Residual output snapshot · ORDER-C · 17/12/2026

**Branch:** `cursor/residual-output-snapshot-cbac`  
**Base INT:** `cursor/integration-sector-runtime-7342` @ `ef03f37d` (#339)  
**Escolha:** ORDER-C, não ORDER-A.

## Problema

Um contentor / ITD residual fica na world thread (`BindingId::Container`, OT-492). A Fase A da região só publica outputs dos Objects sector-owned. A Fase B, sem o tile do residual, mantém o nível anterior. `processExcluding` não reavalia o owner. O fio residual→owner fica preso.

## Alteração

Depois de `updateAllEntities`, no mesmo `wiringUpdate`, cada região com owners sector-owned corre outra Fase A/B. Outputs de produtores WT **na mesma região 2×2**, ligados a um input do lote, entram como snapshot sem inputs. A Fase B actualiza o owner. O residual não recebe `onInputNodeChange` neste passo; `processExcluding` continua a tratar os inputs dele. `admitOpen` não muda.

## Fora deste PR

- ORDER-A: activar o SectorCall cross-região devolve vazio no mesmo `callScriptedEntity`.
- Contentor não muda de thread. Take/add continua síncrono na WT.

## Evidência

`SectorWirePhase.ResidualOutputSnapshotUnsticksConsumer`.
