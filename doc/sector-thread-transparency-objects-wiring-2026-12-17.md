# Sector-thread transparency · Objects ↔ Wiring · 17/12/2026

**Branch:** `cursor/sector-thread-transparency-cbac`  
**Base INT:** `cursor/integration-sector-runtime-7342` @ `c962556f`  
**Prefs:** Library `docs/prefs-wiring-objects-setores.md` · ¬rewire global legado

## Objectivo

A thread de processo é setorial (região 2×2 / setor 32×32), não `WorldThread`. A infra deve fazer Objects↔Wiring **parecerem a mesma thread de antes** para o código de Object/Lua (níveis, ids, ordem update→Fase B, callbacks).

## Contrato «same-thread illusion»

| Superfície | Ilusão legada | Path sector-owned |
| --- | --- | --- |
| `getInputNodeLevel` | `nodeState` pós-`WireProcessor` do passo anterior | Prior Fase B + cold-start (`readInputColdStart`) |
| `getOutputNodeLevel` / `setOutputNodeLevel` | local imediato | local; late-output re-pass se pós Fase A/B |
| `get*NodeIds` | `atTile` no mesmo passo | Prior WirePeer (Fase A); remote loaded = discovery |
| `onInputNodeChange` | após `update`, no `evaluate` | `applyInputNodeChange` na Fase B do dono |
| Spawn / wire mutate | directo no script | IntentHop → apply na barreira WT |
| Container / ITD / cropshipper | sync no mesmo `updateAllEntities` | **gap:** `BindingId::Container` força residual WT |

## (a) Bugs sync/ordering vs (b) gaps de API

### (a) Concretos

1. **Cold-start prior** — MERGED #334 (`ed1d3a43`).
2. **Late-output** — MERGED #332.
3. **`processExcluding` + `loadNetwork`** — peers `sectorOwned` excluídos do seed → `readInputConnection=false` e `removeNodeConnection` em arestas residual→owner (**este PR**).
4. **Orphans sem prior context** — sectorOwned sem região válida tickavam sem `SectorNodeRead`/`WirePeer` (**este PR**).

### (b) Gaps (código Object ainda «sente» sectores / WT)

| Gap | Efeito | Destino |
| --- | --- | --- |
| `BindingId::Container` → WT serial | ITD/FU router hop ≠ mesma fila que peers sectorOwned | ORDER-C residual Container |
| SectorCall binder embalado inactivo | `callScriptedEntity` cross-região sem inbox/lote | ORDER-A |
| WirePeer script path incompleto | discovery depende de publish; fallback `atTile` se contexto off | ORDER-B |
| `loadNetwork` legado no residual | ainda pode `loadSector` / TTL copy no path phaseApply=off | etapa border |

## Patch deste PR (cirúrgico)

- `WireProcessor::processExcluding`: fotografia peers excluídos vivos; `evaluate` salta `excludeIds`; `loadNetwork(excludeIds)` ¬apaga aresta nem re-avalia grafo owner.
- `WorldServer` orphans: arma prior node-read + WirePeer quando `ownerPhaseAB`.
- Teste NoAssets `SectorWireExcludingBridgeTest.*`.

¬assume rewire ritual; ¬SectorCall binder flip; ¬Container IntentHop.
