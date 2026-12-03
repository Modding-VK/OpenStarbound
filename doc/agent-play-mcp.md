# Extra 4 — Agent Play MCP (P0 → base-deepen)

DenseUint32 **OFF** · ¬mouse (coords = **world/tile**) · bridge methods SEPARATE from `ui.*`.

Same envelope as [`agent-ui-mcp.md`](agent-ui-mcp.md): `{id,method,params}` → `{id,ok,result}` | `{id,ok:false,error,hint?}`.  
Same storage bridge: `<storage>/agent-ui/` inbox/outbox.

## Methods (P0)

| Method | Params (essência) | Result / errors |
|--------|-------------------|-----------------|
| `world.query` | `include?: player\|aim\|camera\|worldId\|time\|planet\|counts\|statusEffects\|liquidAt\|biome` | **G-W1b/G-W1e** · `not_in_world` |
| `sectors.list` | `radius?` · `detail?:ids\|bounds\|metrics` · `limit?` | **G-W1c** metrics when Extra1 ON |
| `tile.get` | `x,y` · `layer?` · `radius?` · `include?` | `cells[]` · `not_loaded` |
| `play.move` | `dir` **or** `dx,dy` **or** `to` · `mode?` · `ticks?` · `budget?` | arms intents |
| `play.aim` | `x,y` **or** `dx,dy` **or** `entityId` **or** `preferHostile` | `{aim,locked?,entityId?}` · **G-W7d** |
| `play.use` | `hand?` · `action?` · `holdTicks?` · `burst?` | **G-W3b** |
| `play.interact` | G-W7b dryRun/filters | interact |
| `inventory.snapshot` | `bag?` · `limit?` · `include?` | slots / hands / swap / currency |

### P1 entities

| Method | Params | Result |
|--------|--------|--------|
| `entities.query` | + `include?:health\|team\|hostile\|damageTeam` | **G-W7a/G-W7c** |

## Deep base / perf / post-perf / base-deepen

| Method | ID | Notes |
|--------|-----|-------|
| `play.equip` / `place` / `mine` | G-W8 / G-W0.5 | |
| `chat.tail` / `heatmap.sample` | G-W9 / G-W6 | |
| `perf.snapshot` | G-WP0 | |
| `tile.damage` / `inventory.delta` | G-W2b / G-W5b | |
| `play.goto` | G-W4c/G-W4d | thin planner + **follow/resume sticky** |
| `tile.scan` | G-W2c | paginated |
| `quest.list` / `quest.status` / `quest.objectives` | G-WQ0/G-WQ1 | read-only |
| `play.target` | G-W7d | aim hostile/entityId |
| `play.pickup` / `inventory.drop` | G-W5c | player-path loot |

Typed errors: `not_in_world` · `not_loaded` · `missing_param` · `input_blocked` · `nothing_in_range` · `out_of_range` · `not_found` · `unknown_method`.

## MCP stub tools

`tools/agent-ui-mcp/server.mjs` maps ui.* + play/world/tile/quest/perf tools including `play_goto`, `play_target`, `play_pickup`, `inventory_drop`, `quest_objectives`, `tile_scan`, `perf_snapshot`, …

Smoke: `npm run smoke:dry`  
Harness: `node tools/agent-ui-mcp/perf-harness.mjs` · `--dry` · scenarios T0–T11.

## Out of this batch (final fila)

Merchant / Container live UI · mods · `tile.set` admin · DenseUint32 / Cockpit-Tech · mouse tools · Merchant/mods FINAL.
