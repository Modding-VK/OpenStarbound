# H4 GPU milestone-50 — criteria ledger (multi-vendor, no claim)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**H4 tip:** Path C claim observability (after opt-in `4c3eece9` Desktop PASS)  
**Milestone percentage:** **25%** — **not claimed as 50%**

## Contract ruling

Multi-driver PASS does **not** authorize 50%. Share engineering + opt-in product
flag shipped; Path C claim is now queryable without GUI. Project review and
live-install evidence remain required for 50%.

## Criteria still OPEN / PARTIAL (blocks 50%)

| Criterion | Status | Notes |
| --- | --- | --- |
| Live BaseTiles / WorldStorage **install** | PARTIAL — Desktop evidence | next=`desktop_live_install_no_mouse_evidence` |
| Renderer↔compute **share activation** | PARTIAL — opt-in default-off | tip `4c3eece9`; Path C obs [doc](sector-runtime-h4-gpu-m50-path-c-claim-observation-2026-11-28.md) |
| Full ServerTile materialize | PARTIAL — private safe | semanticComplete=false (parallel) |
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
| Path C claim observation | cloud gtest; probe lines for Desktop |

## 50% evaluation

| Question | Answer |
| --- | --- |
| Claim H4 **50%** now? | **No** |
| Why not | Project review OPEN; live-install evidence OPEN; ServerTile semanticComplete=false |

## Next

1. **Desktop live-install** evidence (no mouse) — primary remaining share/install gate  
2. ServerTile semanticComplete = parallel backlog  
3. Project review before any 50% claim  
**Sem claim 50%.** **No mouse.**
