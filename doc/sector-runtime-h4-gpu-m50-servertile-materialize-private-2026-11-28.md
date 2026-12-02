# H4 — Full ServerTile materialize (private, non-destructive)

**Date:** 2026-11-28 · Branch `cursor/h4-gpu-shadow-9f77`  
**Milestone:** 25% — **sem claim 50%** · **DenseUint32:** refused  

## Safety design

| Rule | Behavior |
| --- | --- |
| Ownership | Private `ServerTileSectorArray::Array` only |
| Global/live | **Never** writes WorldStorage / caller live buffers |
| Base | `DefaultConstruct` or **MergeFromBase** (copy-in) |
| Applied channel | BlockBiome from BiomeIdBucket only |
| Invent | TerrainField/DenseUint32 → **Refused** |
| Install | `requestInstallToLive` → **Refused** |
| Completeness | `semanticComplete=false` until more channels exist |

## API

`WorldGenerationComputeServerTileMaterialize`  
Verdict `MaterializedPrivateServerTileSector`.

## Cloud

- `ServerTileMaterializePrivateMergePreservesBaseFields`
- `ServerTileMaterializeDefaultPrivateSector`

## Non-claims

Not live install. Not semantic-complete BaseTiles product. Not H4 **50%**.
Not share activation (Gap 3).
