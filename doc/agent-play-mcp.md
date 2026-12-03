# Extra 4 — Agent Play MCP (P0 → base-residual)

DenseUint32 **OFF** · ¬mouse (coords = **world/tile**) · bridge methods SEPARATE from `ui.*`.

Same envelope as [`agent-ui-mcp.md`](agent-ui-mcp.md). Bridge: `<storage>/agent-ui/`.

## Core play surface

`world.query` (time/planet/counts/statusEffects/liquidAt/biome) · `sectors.list` · `tile.get`/`tile.damage`/`tile.scan` · `play.move`/`goto`/`aim`/`target`/`use`/`interact`/`equip`/`place`/`mine`/`pickup`/`mount`/`dismount` · `inventory.snapshot`/`delta`/`drop`/`swap` · `entities.query` · `perf.snapshot`/`mark` · `quest.list`/`status`/`objectives` · `combat.tail` · `vehicle.query` · `warp.nearby` · `chat.tail` · `heatmap.sample`

## Residual batch (R9)

| Method | ID | Notes |
|--------|-----|-------|
| `combat.tail` | G-WD0 | taken/dealt DamageNotification streams |
| `vehicle.query` · `play.mount`/`dismount` | G-WV0 | lounge vehicles |
| `warp.nearby` | G-WW0 | teleporters + bookmarks + beam canDeploy/deployed |
| `inventory.swap` · `play.equip` `hand` | G-W8b | shiftSwap · alt secondary |
| `perf.mark` | G-WP3 | begin/end durationMs |

Smoke: `npm run smoke:dry` · Harness T0–T14: `node tools/agent-ui-mcp/perf-harness.mjs --dry`

## Out / FINAL

Merchant / Container / crafting live UI · mods · `tile.set` · DenseUint32 / Cockpit-Tech · mouse · **Merchant/mods FINAL após este residual**.
