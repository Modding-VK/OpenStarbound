# H4 GPU m75 — criteria proposal (GPU-01…04 → 75%)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Status:** **ACCEPTED** by Project (2026-11-28) as official m75 bar  
**Claim 75%:** **CLAIMED** 2026-11-28 (auto; §6 cloud+Desktop 100% verde)  
**Store packet:** `internal/h4-m75-criteria-proposal-2026-11-28.md`  
**DenseUint32:** refused  
**Share default-on:** out of scope  

## Summary

Concrete, testable bar for the panel’s **75%** rubric (integration /
equivalence / recovery) on GPU-01…04, with cloud gtests + Desktop headless
checks. Full checklist and per-contract IDs live in the store packet.

Cloud tip: [m75 cloud G01–G04](sector-runtime-h4-gpu-m75-cloud-checklist-g01-g04-2026-11-28.md).  
Claim tip: [m75 claim 75%](sector-runtime-h4-gpu-m75-claim-2026-11-28.md).

## Hard exclusions

- No DenseUint32 invent/share  
- No product share default-on  
- No mouse / GUI enter-world as a 75% gate  

## Claim gate

Bar accepted. §6 cloud + Desktop headless both green → **auto-claim 75%**
executed (front-status/ledger/progress) without asking the user for "liberado".

## §6 status (claimed)

Cloud: G01-A..D · G02-A..E · G03-A..E (E=N/A) · G04-A/C/D · T1..T4 ·
gtest `M75CloudChecklistG01ThroughG04` (+ Owner/Pump/Staging) PASS · tip report.  
Desktop: G01-C/D · G03-C equal=1 · G04-B · T3 · T5 @ `09dbcfe3` / `46188551978`.

## Next

1. ~~Project accept/adjust §5~~ — accepted  
2. ~~Cloud m75 filter~~ — shipped  
3. ~~Desktop headless tip-final evidence~~ — PASS  
4. ~~On §6 green → **auto-claim 75%**~~ — **CLAIMED**  
5. Integrator absorb docs tip (no Build)  
