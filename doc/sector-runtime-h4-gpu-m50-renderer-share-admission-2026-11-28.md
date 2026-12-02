# H4 GPU milestone-50 — renderer↔compute share admission (limited)

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Base INT:** `81809c0d` (`5bd21c58` sector-adopt absorbed; docs `33312bf8`)  
**Desktop adopt:** PASS (store `internal/h4-desktop-worldstorage-adopt-2026-11-28.md`)  
**Milestone:** **25%** (not claimed)  
**DenseUint32:** refused by share policy  
**GPU Desktop:** RTX adopt done; share **activation** still pending client renderer

## Scope (limited)

| Does | Does not |
| --- | --- |
| Name admission gates (donor token, same process, sync plan, WorldThread owner) | Activate SDL/WGL/GLX share lists |
| Keep `rendererShareSupported()=false` | Set `contextRole=RendererShared` |
| Refuse DenseUint32 share requests | Claim renderer-share criterion PASS |
| Cloud FakeHost / stub tests | Live client-renderer sharing |

## API

- `WorldGenerationComputeRendererShareGate` + `Offer` / `Record` / verdicts
- Runtime: `rendererShareGate()`, `evaluateRendererShare()`, `rendererShareAdmissionStatus()`
- Probe section: `renderer_share_admission` (GL probe)

## Cloud

- Test `RendererShareAdmissionGatedNeverActivates`
- Existing dual-context stubs still expect `renderer_share=unsupported`

## Desktop

Sector-adopt with Instalaveis remains owned by Desktop V Pessoal
(`bc-dcfaf34c`, RTX). Share **activation** is a later tip after client
renderer donor wiring — this tip only gates admission.

## Non-claims

- Not renderer↔compute share PASS  
- Not H4 / GPU-* **50%** (Project review + tile mapping + activation + setores/s)
