# H4 GPU milestone-50 — BaseTiles materialize limited (private BlockBiome)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Base INT:** `d8c5f3c5` (absorveu `fd8fe4fd`)  
**Milestone:** **25%** (not claimed)  
**DenseUint32:** refused  
**Desktop:** cloud-safe — RTX probe **não necessário** neste tip  

## Safety ruling

**Safe enough** for a private channel only:

| Allowed | Blocked |
| --- | --- |
| BiomeIdBucket → `List<BiomeIndex>` (32² words) | Full `ServerTileSectorArray` from uint32 |
| Opt-in `baseTilesMaterializeLimited` | WorldStorage / live install |
| Clamp to uint8 BiomeIndex | TerrainField* materialize |
| Cloud FakeHost tests | DenseUint32 |

Full ServerTile materialize remains **semantically blocked** (uint32 ≠ tile struct).

## API

- `WorldGenerationComputeBaseTilesMaterialize`
- Runtime: `baseTilesMaterialize()`, `materializeBaseTilesBlockBiome()`
- Verdict `MaterializedBlockBiomePrivate`; `installedToLive=false`

## Cloud

- Test `BaseTilesMaterializeBlockBiomePrivateNeverInstalls`
- Full `WorldGenerationComputeTest.*`

## Non-claims

- Not complete BaseTiles product / identity  
- Not live tile install  
- Not H4 **50%** (Project review + full materialize + share activation + setores/s)
