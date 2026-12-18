# Residual output snapshot · outra região · 18/12/2026

**Branch:** `cursor/residual-cross-region-snapshot-96aa`  
**Base INT:** `cursor/integration-sector-runtime-7342` @ `6bb65e00` (#340)  
**Escolha:** alargar o snapshot ORDER-C ao contentor/ITD de outra região 2×2. Não é ORDER-A.

## Problema

ORDER-C publica os outputs de um residual da world thread na Fase A da região dos owners. O filtro `*remoteRegion != region` deixava de fora um contentor/ITD cuja âncora está noutra região 2×2. O input do owner sector-owned ficava no nível anterior. `processExcluding` não reavalia esse owner.

## Alteração

`includeResidualOutputSnapshot` aceita o produtor quando não é sector-owned e a região dele é conhecida. A identidade da região 2×2 não entra na decisão. Os pins de output entram na Fase A do consumidor. O residual não recebe `onInputNodeChange`. Take/add continua na world thread. O binder de SectorCall não é ligado.

## Fora deste PR

- ORDER-A: retorno síncrono de `callScriptedEntity` cross-região. Sem corte seguro.
- Contentor não muda de thread.

## Evidência

`SectorWirePhase.ResidualSnapshotIgnoresRegionIdentity`  
`SectorWirePhase.CrossRegionResidualSectorUnsticksConsumer` (setor `(0,0)` ← tile do setor `(2,0)`, `SectorsPerRegion = 2`)

## Compatibilidade

Mods, saves e multiplayer: o fio residual→owner passa a ver o nível do contentor de outra região no mesmo `wiringUpdate`, em vez de um passo atrasado. O caminho com `wiringOwnerPhaseAB` desligado não usa este repass.
