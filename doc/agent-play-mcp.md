# Extra 4 — Agent Play MCP (P0 → mods G-MOD0→G-MOD1)

DenseUint32 **OFF** · ¬mouse (coords = **world/tile**) · bridge methods SEPARATE from `ui.*`.

Same envelope as [`agent-ui-mcp.md`](agent-ui-mcp.md). Bridge: `<storage>/agent-ui/`.

## Core play surface

`world.query` (time/planet/counts/statusEffects/liquidAt/biome) · `gamepad.query` (stick/outDz/windowSize/bolinhaScreen/predictedScreen/aim/mode/active/family · Extra5 OT-351) · `sectors.list` · `tile.get`/`tile.damage`/`tile.set`/`tile.scan` · `play.move`/`goto`/`pathfind`/`aim`/`target`/`use`/`interact`/`equip`/`place`/`mine`/`pickup`/`mount`/`dismount` · `inventory.snapshot`/`delta`/`drop`/`swap` · `player.techs` · `assets.bytes` · `entities.query` · `perf.snapshot`/`mark` · `quest.list`/`status`/`objectives` · `quest.accept`/`decline`/`track`/`abandon`/`markRead`/`dialogAck` · `combat.tail` · `vehicle.query` · `warp.nearby` · `chat.tail` · `heatmap.sample` · `merchant.open`/`close`/`list`/`buy`/`sell` · `container.open`/`close`/`take`/`put` · `craft.open`/`close`/`list`/`start` · `mods.list`/`info`/`panes` · `scriptPane.invoke`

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

## Mods tip (G-MOD0→G-MOD1)

| Method | ID | Notes |
|--------|-----|-------|
| `mods.list`/`info`/`panes` | G-MOD0 | Assets `assetSources`+metadata · `ModsMenu::bestModName` · ScriptPane catalog via `ui.list` filter |
| `scriptPane.invoke` · `ui.invoke` ScriptPane | G-MOD1 keep-both | thin wrap `world.transient.ScriptPane.{entityId}[.widget.*]` · dryRun OK · zero-mouse |

## Mods LIVE deepen (G-MOD1 A5)

| Method | ID | Notes |
|--------|-----|-------|
| `entities.query` · `play.interact` | A5.0–A5.1 | find ScriptPane-capable interactable (`interactiveOnly`) · open pane ¬mouse (`preferInteractive` / `requireInteractive`) |
| `mods.panes` · `ui.list` ScriptPane | A5.2 | confirm `world.transient.ScriptPane.{eid}` after open |
| `ui.invoke` + `scriptPane.invoke` | A5.3–A5.4 | keep-both dryRun → optional one live (`close` prefer) · ¬re-ship thin wrap |

## Mods pack smoke (G-MOD2 · skip-ok)

| Method | ID | Notes |
|--------|-----|-------|
| `mods.list` / `mods.info` | G2.0–G2.1 | optional pack detect · `skipIfAbsent` · ¬fail CI when pack missing |
| `play.interact` · `ui.invoke` / `scriptPane.invoke` | G2.2–G2.3 | reuse A5 open+dry keep-both when pack present · ¬Desktop tip-final gate · ¬require pack |

Smoke: `npm run smoke:dry` · coverage `…+mods+mods-live+mods-pack` · samples ≈101 · Harness T0–T14: `node tools/agent-ui-mcp/perf-harness.mjs --dry` · skip-clean if pack/ScriptPane absent

## ItemSlot/Grid deepen (C3 · skip-ok)

| Method | ID | Notes |
|--------|-----|-------|
| `ui.list` | C3.0 | `context=widgets` · `filter=ItemGrid` · `skipIfAbsent` · catalog |
| `ui.invoke` ItemGrid | C3.1–C3.5 | `world.pane.Inventory.widget.itemGrid[.N]` · `click`/`shiftClick`/`rightClick`/`middleClick` · `args.index` · `args.shift` · dryRun OK · AgentUi G1 LIVE · ¬new host API |

Smoke: `npm run smoke:dry` · coverage `…+mods-pack+c3-itemslot` · samples ≈107 (c30–c35) · SKIP_CLEAN if Inventory/grid absent · ¬Desktop tip-final gate

## Bare ItemSlot deepen (C3b · skip-ok)

| Method | ID | Notes |
|--------|-----|-------|
| `ui.list` | C3b.0 | `context=widgets` · `filter=ItemSlot` · privilege bare slots · `skipIfAbsent` |
| `ui.invoke` trash | C3b.1–C3b.4 | `world.pane.Inventory.widget.trash` · `click`/`rightClick`/`middleClick` · `args.shift` · AgentUi `fireItemSlot` (parent ≠ ItemGrid) · dryRun OK |

Smoke: `npm run smoke:dry` · coverage `…+c3-itemslot+c3b-bareslot` · samples ≈112 (c40–c44) · SKIP_CLEAN if Inventory/trash absent · ¬require trash burn · ¬Desktop tip-final gate

## Merchant LIVE deepen (skip-ok)

| Method | ID | Notes |
|--------|-----|-------|
| `entities.query` · `play.interact` | ML.0–ML.1 | find/open assist · `interactiveOnly` / `preferInteractive` · `skipIfAbsent` |
| `merchant.open`/`list`/`buy`/`sell`/`close` | ML.2–ML.7 | reuse G-M0 LIVE · `skipIfAbsent` (default **false**) · buy/sell `dryRun` · PATH_A A1 soft-wrap SKIP_CLEAN |
| `inventory.delta` | ML.6 | opt confirm · `skipIfAbsent` |

`merchant.open`/`close`/`list`/`buy`/`sell` · `skipIfAbsent` (default false) · true → SKIP_CLEAN if MerchantPane / nearby merchant absent · ¬fail CI · DenseUint32 OFF · reuse G-M0 · ¬C4

Smoke: `npm run smoke:dry` · coverage `…+c3b-bareslot+merchant-live` · samples ≈120 (ml50–ml57) · SKIP_CLEAN if no merchant · ¬new thin · ¬Desktop tip-final gate

## Container LIVE deepen (skip-ok)

| Method | ID | Notes |
|--------|-----|-------|
| `entities.query` · `play.interact` | CL.0–CL.1 | find/open assist · `interactiveOnly` / `preferInteractive` · `skipIfAbsent` |
| `container.open`/`take`/`put`/`close` | CL.2–CL.6 | reuse G-M1 LIVE · `skipIfAbsent` (default **false**) · take/put `dryRun` · PATH_A A1 soft-wrap SKIP_CLEAN |
| `inventory.delta` | CL.5 | opt confirm · `skipIfAbsent` |

`container.open`/`close`/`take`/`put` · `skipIfAbsent` (default false) · true → SKIP_CLEAN if ContainerPane / nearby container absent · ¬fail CI · DenseUint32 OFF · reuse G-M1 · ¬C4

Smoke: `npm run smoke:dry` · coverage `…+merchant-live+container-live` · samples ≈127 (cl60–cl66) · SKIP_CLEAN if no container · ¬new thin · ¬Desktop tip-final gate

## Craft LIVE deepen (skip-ok)

| Method | ID | Notes |
|--------|-----|-------|
| `entities.query` · `play.interact` | CR.0–CR.1 | find/open assist · `interactiveOnly` / `preferInteractive` · `skipIfAbsent` |
| `craft.open`/`list`/`start`/`close` | CR.2–CR.7 | reuse G-M2 LIVE · `skipIfAbsent` (default **false**) · start `dryRun` keep-both timed+instant · PATH_A A1 soft-wrap SKIP_CLEAN |
| `inventory.delta` | CR.6 | opt confirm · `skipIfAbsent` |

`craft.open`/`close`/`list`/`start` · `skipIfAbsent` (default false) · true → SKIP_CLEAN if CraftingPane / nearby station absent · ¬fail CI · DenseUint32 OFF · reuse G-M2 keep-both · ¬C4 · ¬btnUpgrade

Smoke: `npm run smoke:dry` · coverage `…+container-live+craft-live` · samples ≈135 (cr70–cr77) · SKIP_CLEAN if no craft station · ¬new thin · ¬Desktop tip-final gate

## PATH_A-ext assist (skip-ok)

| Method | ID | Notes |
|--------|-----|-------|
| `entities.query` | PA.0 · PA.3 | skipIfAbsent · pa83 omit skip ≡ hard regress |
| `play.interact` | PA.1 | dryRun · prefer+requireInteractive · skipIfAbsent |
| `inventory.delta` | PA.2 | skipIfAbsent |

`entities.query` · `play.interact` · `inventory.delta` · `skipIfAbsent` (default false) · true → SKIP_CLEAN method-aware absent (`entities` / `interact` / `Inventory`) · ¬fail CI · DenseUint32 OFF · keep pane wraps merchant\|container\|craft · ¬re-ship ML/CL/CR

Smoke: `npm run smoke:dry` · coverage `…+craft-live+path-a-assist` · samples ≈139 (pa80–pa83) · SKIP_CLEAN if assist absent · ¬new thin · ¬Desktop tip-final gate

## Inventory bag LIVE (skip-ok)

| Method | ID | Notes |
|--------|-----|-------|
| `inventory.snapshot` | IB.0 | baseline · `skipIfAbsent` |
| `inventory.swap` / `inventory.drop` | IB.1–IB.2 | CORE · bag `material` index 0 · `skipIfAbsent` · **¬dryRun** host (mutates LIVE) |
| `inventory.delta` | IB.3 | confirm · reuse ASSIST wrap |
| `inventory.swap` omit skip | IB.4 | hard regress |

`inventory.swap` · `inventory.drop` · `skipIfAbsent` (default false) · true → SKIP_CLEAN absent=`Inventory` · PATH_A-ext INV_BAG soft-wrap (after ASSIST) · host **¬dryRun** · DenseUint32 OFF · keep ASSIST/pa* · ¬re-ship PA/ML/CL/CR

Smoke: `npm run smoke:dry` · coverage `…+path-a-assist+inv-bag-live` · samples ≈144 (ib90–ib94) · prefer empty bag → SKIP_CLEAN · ¬new thin · ¬Desktop tip-final gate

## Mods assist (skip-ok)

| Method | ID | Notes |
|--------|-----|-------|
| `mods.panes` | MP.0 | CORE · `skipIfAbsent` · SCHEMA_GAP fill |
| `scriptPane.invoke` | MP.1–MP.2 | dryRun ± skip · live-plan skip |
| `mods.list` | MP.3 | confirm · reuse pack schema |
| `scriptPane.invoke` omit skip | MP.4 | hard regress |

`mods.panes` · `scriptPane.invoke` · `skipIfAbsent` (default false) · true → SKIP_CLEAN absent=`ScriptPane` · PATH_A-ext MODS_ASSIST soft-wrap (after INV_BAG) · DenseUint32 OFF · keep list/info pack · ¬re-ship ib/pa/ml/cl/cr · ¬re-ship g20–g23

Smoke: `npm run smoke:dry` · coverage `…+inv-bag-live+mods-assist` · samples ≈149 (mp100–mp104) · SKIP_CLEAN if ScriptPane absent · ¬new thin · ¬Desktop tip-final gate

## QC assist (skip-ok) · Batch1 T12

| Method | ID | Notes |
|--------|-----|-------|
| `quest.list` | QC.0 | `skipIfAbsent` · omit-skip regress qc114 |
| `quest.status` | QC.1 | `skipIfAbsent` |
| `combat.tail` | QC.2 | `limit:16` + skip |
| `vehicle.query` | QC.3 | `skipIfAbsent` |
| `quest.objectives` | — | schema+wrap · cover via QC_ASSIST |

`quest.list` · `quest.status` · `quest.objectives` · `combat.tail` · `vehicle.query` · `skipIfAbsent` (default false) · true → SKIP_CLEAN absent=`Quest`/`Combat`/`Vehicle` · Batch1 **QC_ASSIST** soft-wrap (after MODS_ASSIST) · DenseUint32 OFF · ¬re-ship mp/ib · host `hasQuest` before `getQuest` so absent → typed `not_found` (not `host_exception`/MapException)

Smoke: `npm run smoke:dry` · coverage `…+mods-assist+qc-assist` · samples qc110–qc114

## NG-QSM · quest state-machine hooks (MCP 100%)

| Method | ID | Notes |
|--------|-----|-------|
| `quest.accept` | QS.0 | Offer→Active (`start`) · dryRun · skipIfAbsent |
| `quest.decline` | QS.1 | Offer→New (`declineOffer`) · dryRun · skipIfAbsent |
| `quest.track` | QS.2 | `setAsTracked(questId)` · omit/null clears · dryRun · skipIfAbsent |
| `quest.abandon` | QS.3 | Active→Failed (`abandon`) · `canBeAbandoned` · dryRun · skipIfAbsent |
| `quest.markRead` | QS.4 | `markAsRead` · dryRun · skipIfAbsent |
| `quest.dialogAck` | QS.5 | Complete\|Failed `setDialogShown` · dryRun · skipIfAbsent |

Player-facing SM only · **¬admin** `complete`/`fail` cheats · DenseUint32 **OFF** · FILESET `quest.*` only (¬`tile.set` · ¬pathfind) · soft-wrap QSM after PE_ASSIST · wrong-state → `denied` · host `hasQuest` → typed `not_found` so `skipIfAbsent` → SKIP_CLEAN (Map::get throw was `host_exception`)

Smoke: `npm run smoke:dry` · coverage `…+gamepad-query+ng-qsm` · samples qs140–qs147

## Pickup/equip assist (skip-ok) · Batch1 T13

| Method | ID | Notes |
|--------|-----|-------|
| `play.pickup` | PE.0 | radius/limit + skip · omit-skip pe124 |
| `play.equip` | PE.1–PE.2 | slot · hand=alt |
| `inventory.delta` | PE.3 | confirm · reuse ASSIST wrap |

`play.pickup` · `play.equip` · `skipIfAbsent` (default false) · true → SKIP_CLEAN absent=`Pickup`/`Equip` · Batch1 **PE_ASSIST** soft-wrap (after QC_ASSIST) · mutate-adjacent · SKIP preferred empty · host ¬dryRun on pickup/equip · DenseUint32 OFF

Smoke: `npm run smoke:dry` · coverage `…+mods-assist+qc-assist+pickup-equip` · samples pe120–pe124 · prefer empty → SKIP_CLEAN

## Extra5 · `gamepad.query` (OT-351 telemetry)

| Method | Notes |
|--------|-------|
| `gamepad.query` | Read-only stick R/L · `outDz` · `windowSize` px · `bolinhaScreen` · `predictedScreen` (`screenEdgeAimScreenPos`) · `aim` world · `mode`/`active`/`family` · `inject`. Tool `gamepad_query`. ¬`play.aim` substitute. Smoke dry `gq130`. |

## Extra5 · stick inject (`#42`)

| Method | Notes |
|--------|-------|
| `play.stickAim` | Preferred: HybridDeck stick-aim inject for bolinha path. Params `x,y`\|`dx,dy`\|`dir` · `stick` R\|L\|BOTH · `ticks` 1–600 · `clear`. SDL Y+ down. Tool `play_stickAim`. |
| `input.stick` | Same arm as `play.stickAim` (generic axis overwrite). Tool `input_stick`. |

DenseUint32 **OFF**. HybridDeck must be ON (`gamepad_mode_off` otherwise). Agent inject latch opens `GamepadExtra::active()` without a physical pad; ViGEm/hardware remains Desktop contrast path (coord Terraria). ¬mouse. `play.aim` remains world aim — not stick proof. Smoke dry `si140`–`si143` · coverage `+stick-inject`.

## NG-TILESET · `tile.set` (write material)

| Method | ID | Notes |
|--------|-----|-------|
| `tile.set` | NG-TILESET | `x,y` · `material` name\|id\|`empty` · `layer` foreground\|background · optional `hueShift` · `allowOverlap` · `dryRun` validates via `canModifyTile` · LIVE `modifyTile`/`PlaceMaterial` · errors `not_loaded`/`denied`/`not_found` · DenseUint32 OFF · ¬mouse · tool `tile_set` |

Smoke: `npm run smoke:dry` · coverage `…+gamepad-query+ng-tileset` · samples `ts10`/`ts11`

## NG-PATH · pathfind / `play.goto` deep (agent-side)

| Method | ID | Notes |
|--------|-----|-------|
| `play.pathfind` | NG.0–NG.1 | Agent-side A* on `tile.scan` collision · tool `play_pathfind` · `dryRun` fixture · returns `{path[],reached,blocked,planner:"deep",side:"agent"}` |
| `play.goto` `planner:deep` | NG.2 | Host bounded A* **or** consume agent `path[]` · sticky `follow`/`resume` · budget ≤512 · DenseUint32 OFF |
| `play.goto` + `path[]` | NG.3 | Walk agent waypoints (¬replan greedy) · `side:"agent"` |
| sticky OT-378 / P4b | NG.4 | `reached`/`playerReached` = player vs `to` · `pathReached` = path-cursor vs `to` · arm follow while `!playerReached` · `resume` sem sessão → `no_follow_session` · **F1** ¬clear agent `setMoveVector` · **F2** goto/sticky prefer `Dir` left/right · **F3** `pathIndex` = WP atual (avançar só perto do WP) |
| sticky deepen resume | NG.5 | `resume:true` com sessão ⇒ continua sticky (`follow` efetivo · `following:true`) · `follow:false` explícito limpa sessão (N1) · soft LIVE: D1r host-only Δ>0 · D3 interrupt+resume · DenseUint32 OFF |
| sticky D3 interrupt | NG.5b | `play.move` mid-follow ¬clears `gotoFollow` · result `stickyHeld` (+`pathIndex`) · sticky re-arms when move arm expires · `resume:true` also continues |
| terrain deepen | NG.6 | T1 vertical/jump path · T2 `blocked:true` honest · T3 poll to `playerReached` · dry fixtures `fixture=vertical\|blocked` on `play_pathfind` · DenseUint32 OFF · LIVE prove pós ADOPT |

¬quest SM (NG-QSM) · ¬PlatformerA* / NPC path · ¬mouse · stick Extra5 untouched.

Smoke: `npm run smoke:dry` · coverage `…+ng-path-d3+ng-path-ng6` · samples ng140–ng150

## OT-517 · `player.techs` / `assets.bytes` (read-only · any mod)

| Method | ID | Notes |
|--------|-----|-------|
| `player.techs` | PT.0 | Read-only owned+enabled+equipped via `PlayerTech` · join `TechDatabase` metadata (dynamic ids · **¬hardcode** FU/Arrowspear) · fields: `id`/`available`/`enabled`/`equipped`(+slots map Head\|Body\|Legs)/`type`/`shortDescription`/`description`/`path`/`scripts[]` **paths only**/`parameters` · `sourceMod`/`sourcePath` best-effort via `Assets::assetSource*` · tool `player_techs` |
| `assets.bytes` | PT.1 | Opt-in fetch of asset bytes (tech Lua from `scripts[]`) · `path` required · `maxBytes` default 65536 (≤262144) · `encoding` utf8\|base64 · `allowRemote` default **false** · returns `{content,size,returned,truncated}` · tool `assets_bytes` · **¬inline** Lua in `player.techs` list |

DenseUint32 **OFF** · **¬Cockpit** pane · **¬** `play.special` / activate (separate tip) · capability/locomotion inference = agent layer.

Smoke: `npm run smoke:dry` · coverage `…+player-techs` · samples `pt160`/`pt161`/`ab170`/`ab171`

## Out / later

C4 thin helpers · DenseUint32 / Cockpit-Tech · mouse · `btnUpgrade` · Workshop · admin quest complete/fail cheats · `play.special` / tech activate
