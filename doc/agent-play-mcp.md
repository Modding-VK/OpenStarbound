# Extra 4 — Agent Play MCP (P0)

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
| `play.interact` | `entityId?` (omit = best nearby) | `{entityId,queued}` · `nothing_in_range` |
| `inventory.snapshot` | `bag?` · `limit?` · `include?:bags\|hands\|swap\|currency` | slots / hands / swap / currency |

### P1 (G-W7a)

| Method | Params (essência) | Result / errors |
|--------|-------------------|-----------------|
| `entities.query` | `x?,y?` (omit = player) · `radius?` (≤64, default 16) · `types?` · `interactiveOnly?` · `limit?` (≤128) | `entities[{id,type,pos,name?,interactive,distance}]` · `count` · `truncated` · `not_in_world` |

Typed errors: `not_in_world` · `not_loaded` · `missing_param` · `input_blocked` · `nothing_in_range` · `unknown_method`.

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
| `inventory_snapshot` | `inventory.snapshot` |
| `entities_query` | `entities.query` |

Smoke: `npm run smoke:dry` (play P0 + G-W7a shapes + UI G7–G13 markers).

## Thin WorldClient

`loadedSectors` · `loadedSectorCount` · `sectorLoaded` · `tileLoaded` · `sectorForTile` · `sectorCornerTile` — read-only wrappers over `m_tileArray`. **¬** Extra1 heatmap sampler (`heatmap.sample` = later G-W6).

## Out of P0 / residual

`heatmap.sample` · `tile.set` · `play.place`/`play.mine` wrappers · DenseUint32 / Cockpit-Tech · mouse tools.
