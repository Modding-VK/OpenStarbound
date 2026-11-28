# H4 GPU milestone-50 — criteria ledger (multi-vendor, no claim)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**H4 tip:** Path C smoke PASS `fb4a06df`/`c3888af3` · next ServerTile EnvironmentBiome  
**Milestone percentage:** **25%** — **not claimed as 50%**

## Contract ruling

Multi-driver PASS does **not** authorize 50%. Share engineering ladder + Path C
pós-install smoke are Desktop PASS. Project review + ServerTile semanticComplete
remain required for 50%.

## Criteria still OPEN / PARTIAL (blocks 50%)

| Criterion | Status | Notes |
| --- | --- | --- |
| Tip-final installer live-deploy | **PASS** | `fb4a06df` / Installer `15275737729` |
| Path C pós-install smoke | **PASS** | `claimed_handoff` + `already_wired/worldserver` |
| In-game LiveInstall gated API | PARTIAL — earlier Desktop PASS | tip `69b7fc8a` |
| Renderer↔compute **share activation** | PARTIAL — opt-in default-off | tip `4c3eece9`; Path C closed headless |
| Full ServerTile materialize | PARTIAL — private Block+Env biome | semanticComplete=false (do not invent) |
| Measured GPU-05 / setores/s | PARTIAL — Desktop PASS | tips `200a6b66` / `01b32e10` |
| Project review | **OPEN** | blocks 50% claim |

## Share engineering ladder (done)

| Tip | Desktop |
| --- | --- |
| `aeec0a81` … `4ef6ba4c` | PASS (ladder) |
| `4c3eece9` opt-in + republish harden | PASS |
| `cd95c4ac` / `c3888af3` Path C obs + first-wired fix | tip-final `fb4a06df` Path C smoke **PASS** |

## 50% evaluation

| Question | Answer |
| --- | --- |
| Claim H4 **50%** now? | **No** |
| Why not | Project review OPEN; ServerTile semanticComplete=false |

## Next

1. ServerTile private EnvironmentBiome tip (this advance)  
2. Project review before any 50% claim  
3. Further ServerTile channels only if justified (never invent semanticComplete)  
**Sem claim 50%.** **No mouse.**
