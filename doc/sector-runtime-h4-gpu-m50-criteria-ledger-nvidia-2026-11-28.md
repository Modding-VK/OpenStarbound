# H4 GPU milestone-50 — criteria ledger (multi-vendor, no claim)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**H4 tip:** Path C `cd95c4ac` · tip-final `de0dcc41` LIVE INSTALL Desktop PASS  
**Milestone percentage:** **25%** — **not claimed as 50%**

## Contract ruling

Multi-driver PASS does **not** authorize 50%. Share engineering, opt-in product
flag, Path C observability, and tip-final installer live-deploy are Desktop PASS.
Project review + ServerTile semanticComplete remain required for 50%.

## Criteria still OPEN / PARTIAL (blocks 50%)

| Criterion | Status | Notes |
| --- | --- | --- |
| Tip-final installer live-deploy | **PASS** | Desktop `46172682824` @ `de0dcc41` (no mouse) |
| In-game LiveInstall gated API | PARTIAL — earlier Desktop PASS | tip `69b7fc8a` |
| Renderer↔compute **share activation** | PARTIAL — opt-in default-off | tip `4c3eece9` + Path C [doc](sector-runtime-h4-gpu-m50-path-c-claim-observation-2026-11-28.md) |
| Full ServerTile materialize | PARTIAL — private safe | semanticComplete=false (parallel; do not invent) |
| Measured GPU-05 / setores/s | PARTIAL — Desktop PASS | tips `200a6b66` / `01b32e10` |
| Project review | **OPEN** | blocks 50% claim |

## Share engineering ladder (done)

| Tip | Desktop |
| --- | --- |
| `aeec0a81` donor hook | PASS |
| `b59eda42` SHARE_WITH sync | PASS unclaimed |
| `1bc1fba7` headless claimed | PASS |
| `4ef6ba4c` shared-sibling compute+fence | PASS `donor_makecurrent_ok=32` |
| `4c3eece9` opt-in + republish harden | PASS |
| `cd95c4ac` Path C claim observation | tip-final `de0dcc41` LIVE INSTALL PASS |

## 50% evaluation

| Question | Answer |
| --- | --- |
| Claim H4 **50%** now? | **No** |
| Why not | Project review OPEN; ServerTile semanticComplete=false; pós-install Path C smoke pending |

## Next

1. **Desktop** headless Path C smoke on Instalaveis@`de0dcc41` (no mouse)  
2. ServerTile semanticComplete = parallel backlog (do not invent)  
3. Project review before any 50% claim  
**Sem claim 50%.** **No mouse.** **No new H4 code tip until smoke or new residual.**
