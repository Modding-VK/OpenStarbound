# Extra 4 — Agent Play MCP (P0 + G-W7a + deep base batch)

DenseUint32 **OFF** · ¬mouse (coords = **world/tile**) · bridge methods SEPARATE from `ui.*`.

Same envelope as [`agent-ui-mcp.md`](agent-ui-mcp.md): `{id,method,params}` → `{id,ok,result}` | `{id,ok:false,error,hint?}`.  
Same storage bridge: `<storage>/agent-ui/` inbox/outbox.

## Methods (P0)

| Method | Params (essência) | Result / errors |
|--------|-------------------|-----------------|
| `world.query` | `include?: ["player","aim","camera","worldId",…]` | player pos/vel/facing/hp/energy/mode · aim · camera window · worldId · `not_in_world` |
| `sectors.list` | `radius?` · `detail?:ids\|bounds` · `limit?` (≤256) | loaded sectors `{sx,sy[,x0,y0,x1,y1]}` · `sectorSize=32` |
| `tile.get` | `x,y` · `layer?` · `radius?` (≤7) · `include?` | `cells[]` · single unloaded → `not_loaded` |
| `play.move` | `dir` **or** `dx,dy` · `ticks?` · `shift?` | arms intents N ticks · `{armedTicks,pos}` · `input_blocked` |
| `play.aim` | `x,y` world **or** `dx,dy` relative | `{aim}` |
| `play.use` | `hand?:primary\|alt` · `action?:fire\|end\|trigger\|endTrigger` · `holdTicks?` | `{hand,action,aim}` |
| `play.interact` | `entityId?` · G-W7b: `preferInteractive?` · `includeNearby?` · `requireReachable?` · `requireInteractive?` · `dryRun?` | `{entityId,queued,reachable,interactive,interactRadius,…,name?}` · `nothing_in_range` · `out_of_range` |
| `inventory.snapshot` | `bag?` · `limit?` · `include?:bags\|hands\|swap\|currency` | slots / hands / swap / currency |

### P1 (G-W7a)

| Method | Params (essência) | Result / errors |
|--------|-------------------|-----------------|
| `entities.query` | `x?,y?` (omit = player) · `radius?` (≤64, default 16) · `types?` · `interactiveOnly?` · `limit?` (≤128) | `entities[{id,type,pos,name?,interactive,distance}]` · `count` · `truncated` · `not_in_world` |

## Methods (deep base batch · R9)

| Method | ID | Params | Result / errors |
|--------|-----|--------|-----------------|
| `play.equip` | G-W8 | `slot?` (0-based custom bar) **or** `essential?` (beamaxe\|wiretool\|painttool\|inspectiontool) **or** `name?` | `{selected,primary,alt}` · `not_found` · `out_of_range` |
| `play.place` | G-W0.5 | `x,y` tile **or** `dx,dy` · `hand?` · `holdTicks?` | aim tile center + fire |
| `play.mine` | G-W0.5 | same · default `holdTicks=8` | aim tile center + fire |
| `chat.tail` | G-W9 | `limit?` (≤256) | `{messages:[{mode,text,portrait}],count}` |
| `heatmap.sample` | G-W6 | `view?:cpu\|queue` | `{status:ok\|heatmap_off\|empty,…}` · Extra1 OFF → `heatmap_off` (**zero sampling**) |

Typed errors: `not_in_world` · `not_loaded` · `missing_param` · `input_blocked` · `nothing_in_range` · `out_of_range` · `not_found` · `unknown_method`.

**G-W7b note:** `dryRun:true` bypasses `input_blocked` (panes/cinematics) for inspection. Path `entityId` with defaults `requireReachable`/`requireInteractive` true is stricter than P0 (safer agents).

## MCP stub tools

`tools/agent-ui-mcp/server.mjs` maps:

| Tool | method |
|------|--------|
| `world_query` | `world.query` |
| `sectors_list` | `sectors.list` |
| `tile_get` | `tile.get` |
| `play_move` | `play.move` |
| `play_aim` | `play.aim` |
| `play_use` | `play.use` |
| `play_interact` | `play.interact` |
| `play_equip` | `play.equip` |
| `play_place` | `play.place` |
| `play_mine` | `play.mine` |
| `inventory_snapshot` | `inventory.snapshot` |
| `entities_query` | `entities.query` |
| `chat_tail` | `chat.tail` |
| `heatmap_sample` | `heatmap.sample` |

Smoke: `npm run smoke:dry` (play P0 + G-W7a + deep base shapes + UI G7–G13 markers).

## Thin WorldClient

`loadedSectors` · `loadedSectorCount` · `sectorLoaded` · `tileLoaded` · `sectorForTile` · `sectorCornerTile` — read-only wrappers over `m_tileArray`.

## Out of this batch (final fila)

Merchant / Container live UI · mods · `tile.set` admin · DenseUint32 / Cockpit-Tech · mouse tools.
