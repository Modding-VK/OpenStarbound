# Extra 4 — Agent Play MCP (P0 → merchant tip#2)

DenseUint32 **OFF** · ¬mouse (coords = **world/tile**) · bridge methods SEPARATE from `ui.*`.

Same envelope as [`agent-ui-mcp.md`](agent-ui-mcp.md). Bridge: `<storage>/agent-ui/`.

## Core play surface

`world.query` (time/planet/counts/statusEffects/liquidAt/biome) · `sectors.list` · `tile.get`/`tile.damage`/`tile.scan` · `play.move`/`goto`/`aim`/`target`/`use`/`interact`/`equip`/`place`/`mine`/`pickup`/`mount`/`dismount` · `inventory.snapshot`/`delta`/`drop`/`swap` · `entities.query` · `perf.snapshot`/`mark` · `quest.list`/`status`/`objectives` · `combat.tail` · `vehicle.query` · `warp.nearby` · `chat.tail` · `heatmap.sample` · `merchant.open`/`close`/`list`/`buy`/`sell` · `container.open`/`close`/`take`/`put` · `craft.open`/`close`/`list`/`start` · `mods.list`/`info`/`panes`

## Residual batch (R9)

| Method | ID | Notes |
|--------|-----|-------|
| `combat.tail` | G-WD0 | taken/dealt DamageNotification streams |
| `vehicle.query` · `play.mount`/`dismount` | G-WV0 | lounge vehicles |
| `warp.nearby` | G-WW0 | teleporters + bookmarks + beam canDeploy/deployed |
| `inventory.swap` · `play.equip` `hand` | G-W8b | shiftSwap · alt secondary |
| `perf.mark` | G-WP3 | begin/end durationMs |

## Merchant tip#1 (G-M0→G-M1)

| Method | ID | Notes |
|--------|-----|-------|
| `merchant.open`/`close`/`list`/`buy`/`sell` | G-M0 | MerchantPane live · dryRun on buy/sell · zero-mouse |
| `container.open`/`close`/`take`/`put` | G-M1 | ContainerInteractor slot+count · swap or bag+index put |

## Merchant tip#2 (G-M2)

| Method | ID | Notes |
|--------|-----|-------|
| `craft.open`/`close`/`list`/`start` | G-M2 | CraftingPlain default · station via `entityId` · `world.transient.CraftingPane` · dryRun on start · timed `agentStartCraft` + instant `agentCraft` (`instant:true`) · zero-mouse |

## Mods batch (G-MOD0→G-MOD1)

| Method | ID | Notes |
|--------|-----|-------|
| `mods.list`/`info`/`panes` | G-MOD0 | Assets `assetSources`+metadata · name=`bestModName` shape · panes → ScriptPane catalog (or `ui.list`) · zero-mouse |
| `ui.invoke` (existing) | G-MOD1 | ScriptPane widget invoke · dryRun OK · ¬Workshop links |

Smoke: `npm run smoke:dry` · coverage `…+base-residual+merchant+craft+mods` · samples ≈88 · Harness T0–T14: `node tools/agent-ui-mcp/perf-harness.mjs --dry`

## Out / later

ItemSlot/Grid deepen (C3/C4 OMIT) · G-MOD2 pack smoke (skip-if-absent) · `tile.set` · DenseUint32 / Cockpit-Tech · mouse · `btnUpgrade`
