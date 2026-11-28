# H4 GPU milestone-50 — BaseTiles / tile mapping (limited overlay plan)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Base INT:** `79b6651e` (+ pending activation-blocked `84d8e5a6`)  
**Milestone:** **25%** (not claimed)  
**DenseUint32:** refused  
**Desktop:** cloud-safe tip — RTX probe **não necessário** para este passo  

## Scope

| Does | Does not |
| --- | --- |
| Name overlay plan: kernel → BaseTile field bits / kind | Materialize `ServerTileSectorArray` |
| BiomeIdBucket → `BlockBiome` plan bit | Install into WorldStorage / live world |
| TerrainField* → kind only (`plannedFields=0`) | Claim semantic uint32≡ServerTile |
| Shape check vs `expectedValueCount` (e.g. 32²) | Claim H4 50% |
| Opt-in `baseTilesMappingLimited` (default off) | DenseUint32 |

## API

- `WorldGenerationComputeBaseTilesMapping` + Offer/Record/verdicts  
- Runtime: `baseTilesMapping()`, `mapBaseTilesOverlay()`, config `baseTilesMappingLimited`  
- `sectorTileWordCount()` = `WorldSectorSize²` (1024)

## Cloud

- Test `BaseTilesMappingOverlayPlanNeverInstalls`  
- Full `WorldGenerationComputeTest.*`

## Desktop

Não despachar probe local para este tip (sem install / sem GL novo). Auth RTX
até 2026-11-29 permanece para um tip futuro de materialize auditado.

## Non-claims

- Not real BaseTiles materialization / tile write  
- Not 50% (Project review + materialize + share activation + setores/s)
