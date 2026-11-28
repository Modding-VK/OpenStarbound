# H4 GPU milestone-50 — criteria ledger (multi-vendor, no claim)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**H4 tip:** BaseTiles EnvBiome channel · INT `0a47f55a` · tip-final Build in flight  
**Milestone percentage:** **25%** — **not claimed as 50%**

## Contract ruling

Multi-driver PASS does **not** authorize 50%. Share ladder + Path C smoke PASS.
ServerTile + BaseTiles private Block+Env biome shipped; `semanticComplete` false.
Project review is the remaining 50% gate ([request](sector-runtime-h4-gpu-m50-project-review-request-2026-11-28.md)).

## Criteria still OPEN / PARTIAL (blocks 50%)

| Criterion | Status | Notes |
| --- | --- | --- |
| Tip-final installer + Path C smoke | **PASS** | `fb4a06df` |
| In-game LiveInstall gated API | PARTIAL — earlier Desktop PASS | tip `69b7fc8a` |
| Renderer↔compute **share activation** | PARTIAL — opt-in default-off | tip `4c3eece9` |
| Full ServerTile materialize | PARTIAL — private Block+Env | semanticComplete=false |
| BaseTiles private biomes | PARTIAL — Block+Env lists | aligns with mapping plan |
| Measured GPU-05 / setores/s | PARTIAL — Desktop PASS | tips `200a6b66` / `01b32e10` |
| Project review | **OPEN** | [request packet](sector-runtime-h4-gpu-m50-project-review-request-2026-11-28.md) |

## Share engineering ladder (done)

| Tip | Desktop |
| --- | --- |
| ladder through Path C smoke | PASS tip-final `fb4a06df` |
| `497ad143` ServerTile EnvBiome | INT `0a47f55a` |

## 50% evaluation

| Question | Answer |
| --- | --- |
| Claim H4 **50%** now? | **No** |
| Why not | Project review OPEN; ServerTile semanticComplete=false |

## Next

1. **Project review** of M50 readiness (authors must not self-claim 50%)  
2. Further channels only if Project asks (never invent semanticComplete)  
**Sem claim 50%.** **No mouse.**
