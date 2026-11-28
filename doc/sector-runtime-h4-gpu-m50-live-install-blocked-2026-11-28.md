# H4 GPU milestone-50 — live BaseTiles / WorldStorage **install BLOCKED**

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Base INT:** `f5c116fd` (absorveu `7db250dc`)  
**tip-final hold:** `@81809c0d`  
**Milestone:** **25%** — **sem claim 50%**  

## Verdict

**Live install is not contract-safe in this tip.** Keep
`installedToLive=false` / `tilesMutated=false` paths. Auth Desktop RTX até
2026-11-29 **não** autoriza mutação de WorldStorage sem review.

## Blockers

| Blocker | Detail |
| --- | --- |
| High-impact surface | AGENTS.md: tiles / `generateQueue` / generationLevel → mods/saves/multiplayer; independent review required |
| Incomplete product | Private BlockBiome channel ≠ full `ServerTileSectorArray` BaseTiles identity |
| tip-final hold | Build tip-final parked `@81809c0d` — do not sneak live writes into that hold |
| Semantic gap | TerrainField uint32 still has no ServerTile channel |

## What remains available

- Sector-adopt **receipt** (Desktop PASS)  
- BaseTiles **overlay plan** + **private BlockBiome materialize**  
- In-memory live **publish sink** (not WorldStorage)  

## Non-claims

Not live install PASS. Not H4 50%.
