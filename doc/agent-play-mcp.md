# Extra 4 — Agent Play MCP (P0 + G-W7a + deep base + perf + post-perf)

DenseUint32 **OFF** · ¬mouse (coords = **world/tile**) · bridge methods SEPARATE from `ui.*`.

Same envelope as [`agent-ui-mcp.md`](agent-ui-mcp.md): `{id,method,params}` → `{id,ok,result}` | `{id,ok:false,error,hint?}`.  
Same storage bridge: `<storage>/agent-ui/` inbox/outbox.

## Methods (P0)

| Method | Params (essência) | Result / errors |
|--------|-------------------|-----------------|
| `world.query` | `include?: ["player","aim","camera","worldId","time","planet","counts"]` | player · aim · camera · worldId · **G-W1b** time/planet/counts · `not_in_world` |
| `sectors.list` | `radius?` · `detail?:ids\|bounds\|metrics` · `limit?` (≤256) | loaded sectors · **G-W1c** metrics when Extra1 ON (`metricsAvailable`) · ¬force heat ON |
| `tile.get` | `x,y` · `layer?` · `radius?` (≤7) · `include?` | `cells[]` · single unloaded → `not_loaded` |
| `play.move` | `dir` **or** `dx,dy` **or** `to:{x,y}` · `mode?:walk\|run\|jump` · `ticks?` · `budget?` · `shift?` | arms intents · `{armedTicks,pos,mode?,target?,reached?}` · `input_blocked` |
| `play.aim` | `x,y` world **or** `dx,dy` relative | `{aim}` |
| `play.use` | `hand?:primary\|alt` · `action?:fire\|end\|trigger\|endTrigger` · `holdTicks?` · `burst?` | `{hand,action,aim,holdTicks,burst}` · **G-W3b** |
| `play.interact` | `entityId?` · G-W7b: `preferInteractive?` · `includeNearby?` · `requireReachable?` · `requireInteractive?` · `dryRun?` | `{entityId,queued,reachable,interactive,…}` |
| `inventory.snapshot` | `bag?` · `limit?` · `include?:bags\|hands\|swap\|currency` | slots / hands / swap / currency |

### P1 (G-W7a + G-W7c)

| Method | Params (essência) | Result / errors |
|--------|-------------------|-----------------|
| `entities.query` | `x?,y?` · `radius?` · `types?` · `interactiveOnly?` · `limit?` · `include?:health\|team\|hostile\|damageTeam` | `entities[{id,type,pos,name?,interactive,distance,health?,damageTeam?,hostile?}]` · `not_in_world` |

## Methods (deep base batch)

| Method | ID | Params | Result / errors |
|--------|-----|--------|-----------------|
| `play.equip` | G-W8 | `slot?` **or** `essential?` **or** `name?` | `{selected,primary,alt}` |
| `play.place` | G-W0.5 | `x,y` **or** `dx,dy` · `hand?` · `holdTicks?` | aim tile center + fire |
| `play.mine` | G-W0.5 | same · default `holdTicks=8` | aim tile center + fire |
| `chat.tail` | G-W9 | `limit?` (≤256) | `{messages,count}` |
| `heatmap.sample` | G-W6 | `view?:cpu\|queue` | OFF → `heatmap_off` (**zero sampling**) |

## Methods (perf batch · R9)

| Method | ID | Params | Result / errors |
|--------|-----|--------|-----------------|
| `perf.snapshot` | G-WP0 | `include?:client\|world\|counts\|overlay` · `worldOverlay?` | fps/frameMs/updateHz/framesSkipped · loadedSectors · entities · overlay **only if already ON** |
| `tile.damage` | G-W2b | `x,y` · `layer?` · `amount?` · `type?` · `harvestLevel?` · `radius?`≤3 | `{damageResult:none\|normal\|protected}` · `not_loaded` · ¬`tile.set` |
| `inventory.delta` | G-W5b | `bag?` · `include?` · `since?` | `{bagHash,added,removed,changed,currencyDelta}` vs last snapshot/delta |

## Methods (post-perf batch · R9)

| Method | ID | Params | Result / errors |
|--------|-----|--------|-----------------|
| `play.goto` | G-W4c | `to:{x,y}` · `mode?` · `budget?`≤120 · `stepTicks?` · `tolerance?` · `dryRun?` | `{path[],stepsArmed,reached,blocked,pos}` · thin planner ¬A* |
| `tile.scan` | G-W2c | `x0,y0,x1,y1` · `layer?` · `include?` · `limit?`≤256 · `cursor?` | `{cells,count,nextCursor,truncated,skippedUnloaded}` · bbox ≤1024 |
| `quest.list` | G-WQ0 | `limit?` · `include?:title\|status\|tracked` | `{quests[],count}` read-only |
| `quest.status` | G-WQ0 | `questId` | single quest · `not_found` |

Typed errors: `not_in_world` · `not_loaded` · `missing_param` · `input_blocked` · `nothing_in_range` · `out_of_range` · `not_found` · `unknown_method`.

**G-W7b note:** `dryRun:true` bypasses `input_blocked` for inspection.  
**G-W4c note:** `dryRun:true` plans `path` without arming move intents.

## MCP stub tools

`tools/agent-ui-mcp/server.mjs` maps:

| Tool | method |
|------|--------|
| `world_query` | `world.query` |
| `sectors_list` | `sectors.list` |
| `tile_get` | `tile.get` |
| `tile_damage` | `tile.damage` |
| `tile_scan` | `tile.scan` |
| `play_move` | `play.move` |
| `play_aim` | `play.aim` |
| `play_use` | `play.use` |
| `play_goto` | `play.goto` |
| `play_interact` | `play.interact` |
| `play_equip` | `play.equip` |
| `play_place` | `play.place` |
| `play_mine` | `play.mine` |
| `inventory_snapshot` | `inventory.snapshot` |
| `entities_query` | `entities.query` |
| `inventory_delta` | `inventory.delta` |
| `perf_snapshot` | `perf.snapshot` |
| `quest_list` | `quest.list` |
| `quest_status` | `quest.status` |
| `chat_tail` | `chat.tail` |
| `heatmap_sample` | `heatmap.sample` |

Smoke: `npm run smoke:dry`  
Harness (ORDER Desktop): `node tools/agent-ui-mcp/perf-harness.mjs` · dry: `--dry` · scenario `perf-scenarios.json` (T0–T8).

## Thin WorldClient

`loadedSectors` · `loadedSectorCount` · `sectorLoaded` · `tileLoaded` · `sectorForTile` · `sectorCornerTile` · `entityCount` — read-only wrappers.

## Out of this batch (final fila)

Merchant / Container live UI · mods · `tile.set` admin · DenseUint32 / Cockpit-Tech · mouse tools · Merchant/mods FINAL.
