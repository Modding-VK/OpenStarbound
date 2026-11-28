# H4 GPU M50 — Project review request (no 50% claim)

**Date:** 2026-11-28  
**Branch tip (H4):** BaseTiles EnvironmentBiome channel (this tip)  
**INT reference:** `0a47f55a` (merge `497ad143`) · tip-final Build `46178157858` in flight  
**Requested action:** Project review of H4 milestone-50 readiness  
**Claim 50% by authors:** **Forbidden** until Project explicitly authorizes  

## Evidence summary (headless / no mouse)

| Area | Status | Tip / evidence |
| --- | --- | --- |
| Multi-driver gain | PASS | NVIDIA + AMD |
| Share engineering ladder | PASS | donor → SHARE_WITH → claim → sibling compute |
| Opt-in `rendererShareSupported` | PASS default-off | `4c3eece9` |
| Path C obs + first-wired fix | PASS | `cd95c4ac` / `c3888af3` |
| Path C pós-install smoke | PASS | tip-final `fb4a06df` |
| LiveInstall gated API | PARTIAL Desktop PASS | `69b7fc8a` |
| ServerTile private biomes | PARTIAL | Block+Env; `semanticComplete=false` |
| BaseTiles private biomes | PARTIAL | Block+Env channel lists |
| setores/s + transport | PARTIAL Desktop PASS | harnesses measured |
| DenseUint32 share | refused | permanent under current contract |
| RendererShared role | not used | WorldThreadHidden |

## Explicit non-claims

- Not H4 **50%**.
- Not ServerTile `semanticComplete`.
- Not product share default-on.
- Not GUI enter-world validation.

## Ask to Project

Review whether residual OPEN items (semanticComplete, product share posture,
any remaining install/smoke gates) still block the **50%** milestone, and
state the exact remaining acceptance criteria if any.
