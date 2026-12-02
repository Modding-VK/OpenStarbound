# H4 GPU M50 — ServerTile private EnvironmentBiome channel

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Claim 50%:** **No**  
**DenseUint32:** refused · **Mouse:** forbidden · **RendererShared:** n/a  

## Context

Desktop Path C pós-install smoke **PASS** tip-final `fb4a06df` (fix `c3888af3`).
Share engineering ladder closed for headless. Next parallel M50 gap: expand
private ServerTile materialize without inventing `semanticComplete`.

## Tip

BiomeIdBucket private materialize applies **BlockBiome + EnvironmentBiome**
(same clamped id → `blockBiomeIndex` and `environmentBiomeIndex`), matching
common legacy pairing. Mapping plan bits include both fields.

`semanticComplete` remains **false** (materials/collision/liquid still absent).
No live WorldStorage install. No DenseUint32 invent path.

## Evidence

- GTest ServerTile merge/default assert both biome indexes + field bits
- Mapping plan `BlockBiome|EnvironmentBiome` for BiomeIdBucket
- Gate: `path_c_post_install_smoke_desktop_pass`; next=`servertile_env_biome_private_then_project_review`

## Non-claims

Not H4 50%. Not semanticComplete. Not Project review.
