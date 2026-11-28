# H4 GPU milestone-50 — renderer share **activation BLOCKED**

**Date:** 2026-11-28  
**Branch:** `cursor/h4-gpu-shadow-9f77`  
**Base INT:** `79b6651e` (absorveu `9d925b90`)  
**tip-final hold:** `@81809c0d` (não forçar activation na fila tip-final)  
**Milestone:** **25%** — **sem claim 50%**  
**DenseUint32:** stop  

## Verdict

**Activation is not safe in this tip.** Keep
`rendererShareSupported()=false` and `contextRole≠RendererShared`.
Admission gates remain named (`GatesNamedShareInactive`); explicit
`requestActivation` → `RefusedActivationBlocked`.

## Why activation is blocked

| Blocker | Evidence |
| --- | --- |
| No public client GL donor API | `StarMainApplication_sdl` keeps `m_sdlGlContext` private; no share-with hook for WorldThread |
| Cross-thread GL | Application/render thread ≠ WorldThread; no audited MakeCurrent/fence plan between them |
| Hidden compute context | `WorldGenerationComputeGlDevice::createContext` uses its own hidden SDL window/context with no `SHARE_WITH` |
| High-impact surface | AGENTS.md: threading/rendering changes need independent review; mods/saves/multiplayer risk if contexts corrupt |
| Not cloud-safe | No client renderer / no RTX window in cloud workers |
| tip-final hold | Build tip-final parked `@81809c0d`; activation must not sneak into that hold |

Machine tags:
`WorldGenerationComputeRendererShareGate::activationBlockReasons()`.

## What this tip delivers

- Documented blocker (this report) + ledger update  
- `RefusedActivationBlocked` when `requestActivation=true`  
- `activation_blocked=1` in `admissionStatus()`  
- Tests/probe assert block reasons; **never** activate share  

## What would unblock (future, audited tip)

1. Public, opt-in donor handle from Application (opaque token, same process)  
2. Written sync plan: which thread MakesCurrent, fence ownership, shutdown order  
3. Desktop RTX validation with live client + Instalaveis (auth ≤ 2026-11-29)  
4. Independent review of the high-impact tip  
5. tip-final / INT absorb after review — not during hold `@81809c0d`  

## Non-claims

- Not renderer↔compute share PASS  
- Not H4 50% (Project review + BaseTiles mapping + activation + setores/s still open)  
