# H4 GPU M50 — BaseTiles private EnvironmentBiome channel

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Claim 50%:** **No**  
**DenseUint32:** refused  

## Context

INT merge `0a47f55a` shipped ServerTile `BlockBiome|EnvironmentBiome`. Mapping
already planned both fields, but BaseTilesMaterialize only filled
`blockBiomeChannel` — contract gap closed here.

## Tip

BiomeIdBucket materialize fills **both** private lists:
`blockBiomeChannel` and `environmentBiomeChannel` (same clamped ids), with
`appliedBaseTileFields = BlockBiome|EnvironmentBiome`. Verdict name unchanged
(`MaterializedBlockBiomePrivate`) for probe compatibility.

No live install. No full ServerTile invent from this API. No 50%.

## Evidence

- GTest `BaseTilesMaterializeBlockBiomePrivateNeverInstalls` asserts both channels
- Gate markers: `servertile_env_biome_private_shipped`,
  `basetiles_env_biome_channel_private`, `next=awaiting_project_review_for_m50`

## Next

Project review for M50 (does not authorize self-claim of 50%).
