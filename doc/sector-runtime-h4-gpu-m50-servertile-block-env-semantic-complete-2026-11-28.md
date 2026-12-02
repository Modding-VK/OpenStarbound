# H4 GPU M50 — ServerTile Block+Env semanticComplete

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Base tip:** `903f6444` LiveInstall optional EnvBiome  
**Claim 50%:** **No**  
**DenseUint32:** refused  

## Contract change (user-authorized EnvBiome continuation)

Private BiomeIdBucket ServerTile materialize that applies **BlockBiome +
EnvironmentBiome** now sets `semanticComplete=true` for the **biome-index
contract** of that private sector.

Still out of scope: materials, collision, liquid, dungeon, live invent from
TerrainField/DenseUint32. `installedToLive` remains false on this API.

## Evidence

- GTest ServerTile merge/default + Runtime wiring expect `semanticComplete`
- Gate marker `servertile_block_env_semantic_complete`
- Project review pack remains standby (`next=awaiting_project_review_for_m50`)

## Non-claims

Not H4 **50%**. Not product share default-on. Not full-tile product completeness
beyond Block+Env indexes.

## Tip-final

HOLD until Build `46178157858` terminal → Integrator 1 Build @ INT `897275f8`
(then this tip after merge). Sem claim 50%.
