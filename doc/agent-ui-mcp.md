# Agent UI MCP (Extra 4)

Stable UI surface for Desktop agents controlling OpenStarbound **without mouse coordinates**.

DenseUint32 **OFF**.

## ID scheme (H4 inventory)

| Pattern | Example |
| --- | --- |
| `title.state.<TitleState>` | `title.state.SinglePlayerSelectCharacter` |
| `title.pane.<stringId>` | `title.pane.charSelectionMenu` |
| `title.pane.<id>.widget.<path>` | `title.pane.charSelectionMenu.widget.charSelector4` |
| `world.pane.<MainInterfacePanesNames>` | `world.pane.Inventory` |
| `world.pane.<id>.widget.<path>` | `world.pane.Chat.widget...` |
| `world.transient.<Class>` | `world.transient.MerchantPane` (+ live `.widget.*`) |
| `world.transient.NewQuestInterface` / `QuestCompleteInterface` / `QuestFailedInterface` | quest modals (G3) · absent|displayed |
| `world.transient.ScriptPane.<entityId>` | live script UI |
| `options.child.<Name>` | `options.child.GraphicsMenu` · `…KeybindingsMenu` · `…VoiceSettingsMenu` · `…BindingsMenu` · `…ExplorationProfilingMenu` · `…ShadersMenu` |
| `options.child.<Name>.widget.<path>` | widgets inside open options child |
| `widget.type.<WidgetClass>` | G2 discovery catalog (context=`widgets`) |
| `action.*` | see actions below |

Inventory source: Project store `internal/extra4-ui-inventory-h4.md`.

## Actions (invoke without mouse)

| ID | Host | Notes |
| --- | --- | --- |
| `action.title.back` / `title.state.*` | Title | `switchState` / `back` |
| `action.char.plate.{1..4}` | Title + World (CharacterSwap) | |
| `action.char.selectByName` | Title + World | `args.name` |
| `action.char.search` | Title + World | `args.text` |
| `action.char.page.up` / `.page.down` / `.clearSearch` / `.list` | Title + World (G12) | shift plates · clear filter · visible names |
| `action.char.open` / `.close` / `.toggle` | World (G12) | CharacterSwap pane |
| `action.char.create` | Title | createCharButton |
| `action.charcreate.randomize` / `randomizeName` / `save` / `cancel` | Title | CharCreationPane |
| `action.charcreate.state` / `species` / `gender` / `mode` / `spinner[.name]` | Title | G5 curated · args.index/name/delta · spinner up/down |
| `action.multiplayer.setAddress/Port/Account/Password` | Title | mirrors TitleScreen setters |
| `action.multiplayer.connect` | Title | connect button |
| `action.sectors.*` | World | grid / heatmap / dock / view |
| `action.chat.set` / `action.chat.send` | World | `args.text` → Chat / `doChat` |
| `options.child.<Name>` | Title + World | `open`/`dismiss` (+ widget actions) |
| `world.transient.<Name>` | World | `dismiss`/`focus` + widgets when live |
| `world.transient.NewQuestInterface` | World | G3 · `accept`/`decline`/`close` (+ aliases yes/no/cancel) |
| `world.transient.QuestCompleteInterface` | World | G3 · `close` (completion cinema via pane close) |
| `world.transient.QuestFailedInterface` | World | G3 · `close` |
| `cinematic.overlay` / `action.cinematic.skip` | Client (G9) | `agentSkip()` · any app state |
| `action.cinematic.next` | Client (G9) | `agentSkipSegment()` · else full skip |
| `action.confirmation.accept` / `.deny` | World (G10) | `ConfirmationDialog::agentAccept/Deny` · also `world.pane.Confirmation` + action |
| `action.join.accept` / `.deny` / `.ignore` | World (G10) | `JoinRequestDialog` · also `world.pane.JoinRequest` |
| `action.httptrust.accept` / `.deny` | World (G10) | `HttpTrustDialog` · `args.remember` optional · also `world.pane.HttpTrustDialog` |
| `action.escape.toggle` / `.open` / `.resume` / `.options` / `.quit` | World (G11) | EscapeDialog · also `world.pane.EscapeDialog` + action |

### Widget actions

`click`/`activate` (Button + LargeCharPlate), `setText`/`set` (TextBox), `focus`, `setVal`/`setValue`/`setSelected`/`setChecked` (`args.value` / `index` / `checked`).

**ListWidget items (G6):** `ui.list` emits stable `….<listWidget>.N` entries typed `listItem` (index, not random child names). Invoke/select via `ui.invoke` on that id (or `setSelected` / `args.index` on the list).

**ItemSlot / ItemGrid (G1):** types `itemSlot` / `itemGrid` in `ui.list`. Invoke without mouse:

| Target | action | args |
| --- | --- | --- |
| `….widget.<grid>` | `click` / `rightClick` / `middleClick` / `shiftClick` | `index` or `slot` (grid-relative; child names `0..N`) · `shift:true` |
| `….widget.<grid>.<N>` | same | fires parent grid at slot `N` |
| bare `ItemSlot` (e.g. trash/equip) | `click` / `rightClick` / `middleClick` | optional `shift` |

Example: `ui.invoke` id=`world.pane.Inventory.widget.itemGrid` action=`click` args=`{"index":3}` · shift-move: action=`shiftClick` or `args.shift=true`.

**C3 deepen (smoke skip-ok):** samples `c30`–`c35` cover `ui.list` ItemGrid + Inventory `shiftClick`/`rightClick`/`middleClick`/child-slot/`args.shift` · `skipIfAbsent` · DenseUint32 OFF · see `doc/agent-play-mcp.md` §ItemSlot/Grid deepen.

**C3b bare ItemSlot (smoke skip-ok):** samples `c40`–`c44` · `ui.list` filter `ItemSlot` + `world.pane.Inventory.widget.trash` via AgentUi `fireItemSlot` (parent ≠ ItemGrid) · `click`/`rightClick`/`middleClick` ±`args.shift` · `skipIfAbsent` · see `doc/agent-play-mcp.md` §Bare ItemSlot deepen.

**Merchant LIVE deepen (smoke skip-ok):** samples `ml50`–`ml57` · `merchant.open`/`list`/`buy`/`sell`/`close` + assist `entities.query`/`play.interact`/`inventory.delta` · `skipIfAbsent` (PATH_A A1 schema+soft-wrap) · buy/sell dryRun · zero-mouse · see `doc/agent-play-mcp.md` §Merchant LIVE deepen.

**Container LIVE deepen (smoke skip-ok):** samples `cl60`–`cl66` · `container.open`/`take`/`put`/`close` + assist · `skipIfAbsent` (PATH_A A1 schema+soft-wrap extend `merchant.|container.`) · take/put dryRun · zero-mouse · see `doc/agent-play-mcp.md` §Container LIVE deepen.

**Craft LIVE deepen (smoke skip-ok):** samples `cr70`–`cr77` · `craft.open`/`list`/`start`/`close` + assist · `skipIfAbsent` (PATH_A A1 schema+soft-wrap extend `merchant.|container.|craft.`) · start dryRun keep-both timed+instant · zero-mouse · ¬btnUpgrade · see `doc/agent-play-mcp.md` §Craft LIVE deepen.

**PATH_A-ext assist (smoke skip-ok):** samples `pa80`–`pa83` · `entities.query`/`play.interact`/`inventory.delta` · `skipIfAbsent` (PATH_A-ext A1 schema+soft-wrap ASSIST · absent method-aware) · pa83 omit skip regress · zero-mouse · see `doc/agent-play-mcp.md` §PATH_A-ext assist.

**Inventory bag LIVE (smoke skip-ok):** samples `ib90`–`ib94` · `inventory.snapshot`/`swap`/`drop`/`delta` · `skipIfAbsent` (PATH_A-ext INV_BAG soft-wrap `swap`\|`drop` · absent=`Inventory`) · host ¬dryRun · ib94 omit skip regress · zero-mouse · see `doc/agent-play-mcp.md` §Inventory bag LIVE.

**Mods assist (smoke skip-ok):** samples `mp100`–`mp104` · `mods.panes`/`scriptPane.invoke` (+`mods.list` confirm) · `skipIfAbsent` (PATH_A-ext MODS_ASSIST soft-wrap · absent=`ScriptPane`) · mp104 omit skip regress · zero-mouse · see `doc/agent-play-mcp.md` §Mods assist.

**RadioMessagePopup (G16):** semantic interrupt / dismiss without mouse.

| Target | action | notes |
| --- | --- | --- |
| `action.radio.interrupt` / `action.radio.skip` | — | `RadioMessagePopup::interrupt` → AnimateOut (fail `radio_idle`) |
| `action.radio.dismiss` | — | dismiss registered pane |
| `world.pane.RadioMessagePopup` | `interrupt` / `skip` / `next` / `dismiss` / `close` | pane aliases |
**TabSet / ScrollArea (G13):** typed `tabSet` / `scrollArea` in `ui.list`.

| Target | action | args |
| --- | --- | --- |
| `….widget.<tabSet>` | `select` / `next` / `prev` / `click` · or `setVal` | `index` / `tab` / `value` |
| `….widget.<scrollArea>` | `up` / `down` / `left` / `right` / `pageUp` / `pageDown` / `scroll` | `delta`/`step` · or `dx`/`dy` · or `offset:{x,y}` · `setVal` `{x,y}` or `{dx,dy}` |


**StackWidget (G15):** typed `stack` in `ui.list`.

| Target | action | args |
| --- | --- | --- |
| `….widget.<stack>` | `select` / `next` / `prev` / `show` / `showPage` / `click` · or `setVal` | `index` / `page` / `value` (uint) · or `name` / `page` (string) |

**PopupInterface (G17):** semantic ok / dismiss without mouse (ok+close callbacks both dismiss).

| Target | action | notes |
| --- | --- | --- |
| `action.popup.ok` / `action.popup.accept` | — | dismiss displayed Popup (fail `popup_idle`) |
| `action.popup.dismiss` | — | same dismiss path |
| `world.pane.Popup` | `ok` / `accept` / `dismiss` / `close` | pane aliases |

**Songbook (G18):** `SongbookInterface::agentPlay` (was private `play`) without mouse; dismiss on success like `btnPlay`.

| Target | action | args |
| --- | --- | --- |
| `action.songbook.play` | — | optional `index`/`song`/`slot` · optional `group` |
| `world.pane.Songbook` | `play` / `btnPlay` / `start` | same |

**ActionBar (G19):** select / swap group / deselect / cycle without mouse.

| Target | action | args |
| --- | --- | --- |
| `action.actionbar.swap` | — | cycle custom bar group |
| `action.actionbar.select` | — | `index` / `slot` / `bar` (custom) |
| `action.actionbar.essential` | — | `index` / `slot` / `essential` (0..3) |
| `action.actionbar.deselect` | — | empty hands toggle |
| `action.actionbar.next` / `prev` | — | interleaved cycle ±1 (custom halves + essentials mid) · result.selected = CustomBarIndex\|essential\|null · result.customBarGroup |
| `world.pane.ActionBar` | `swap` / `select` / `essential` / `deselect` / `next` / `prev` | same |

**ActionBar link/clear (G20):** bind swap-slot item to custom bar / unlink without mouse.

| Target | action | args |
| --- | --- | --- |
| `action.actionbar.link` | — | `index`/`slot`/`bar` · `primary` bool or `side:left\|right` (needs swap-slot item) |
| `action.actionbar.clear` | — | same · unlinks primary/secondary (no Inventory pane gate) |
| `world.pane.ActionBar` | `link` / `clear` / `unlink` | same |

## Bridge protocol (game ↔ MCP)

Directory: `<storage>/agent-ui/` (`Root::toStoragePath("agent-ui")`).

1. MCP writes `inbox/<id>.json` (F8 queue; also legacy `request.json`)
2. Client polls each Title/World/Error tick, consumes **one** request, writes `response.json` + `outbox/<id>.json`
3. `screenshot`: deferred until after `render()` · PNG path under `agent-ui/` (F3)
4. `ui.events`: toggleable **event log** → `events.jsonl` (focus / click / value). **Default OFF.**

## Error host

When `MainAppState::Error`: `error.pane.error` · `action.error.ok` · widgets under `error.pane.error.widget.*`.

### Request

```json
{"id":"1","method":"ui.list","params":{"context":"title","filter":"char"}}
{"id":"2","method":"ui.invoke","params":{"id":"title.state.SinglePlayerSelectCharacter","action":"switchState"}}
{"id":"3","method":"ui.invoke","params":{"id":"options.child.GraphicsMenu","action":"open"}}
{"id":"4","method":"ui.invoke","params":{"id":"action.char.selectByName","args":{"name":"arrowspear"}}}
{"id":"5","method":"ui.invoke","params":{"id":"action.chat.send","args":{"text":"/ui list"}}}
{"id":"6","method":"screenshot","params":{}}
{"id":"7","method":"ui.events","params":{"action":"enable"}}
{"id":"8","method":"ui.events","params":{"action":"tail","limit":20}}
```

### UI event log (`events.jsonl`)

Toggle via `ui.events` (`enable` / `disable` / `status` / `clear` / `tail`). **Default OFF** — complements MCP without mouse by recording focus/click/value as JSONL lines:

- **Agent ops** (`ui.invoke` / focus / value): logged with the bridge id when successful.
- **G8 native mouse/keyboard**: `Widget::focus` and `ButtonWidget` release/`activate` also append lines with `"source":"native"` and the widget `fullName` (still **default OFF** with the toggle).

```json
{"t":1733145600123,"kind":"focus","id":"title.pane.charSelectionMenu.widget.search"}
{"t":1733145600456,"kind":"click","id":"title.pane.charSelectionMenu.widget.charSelector1"}
{"t":1733145600789,"kind":"value","id":"options.child.GraphicsMenu.widget.resSlider","value":2}
{"t":1733145601001,"kind":"click","id":"btnOk","source":"native"}
```

### Response

```json
{"id":"1","ok":true,"result":{...}}
{"id":"2","ok":false,"error":"...","hint":"..."}
```

## MCP tools

| Tool | Maps to |
| --- | --- |
| `ui.list` | `method=ui.list` · params `context`, `filter` |
| `ui.invoke` | `method=ui.invoke` · params `id`, `action`, `args` |
| `screenshot` | `method=screenshot` (game may return `screenshot_unavailable`; Desktop stub can OS-capture) |
| `ui.events` | `method=ui.events` · params `action`=`enable\|disable\|status\|clear\|tail` (+ `limit`) · **default OFF** |
| `input.query` | OT-382 · snapshot keyboard/pad/sticks/arms/inject/camera/mode · mouse **opt-in** via `include` |
| `input.events` | OT-382 · `input-events.jsonl` · same actions as `ui.events` · **default OFF** · ¬double-log UI |
| `input.osd` | OT-382 · Game Bar OSD `off\|compact\|debug` (default **off**; soft visual) |

Stub + smoke: `tools/agent-ui-mcp/` (`npm run smoke:dry` — G14 covers G7–G13 request shapes).

**Play / world P0** (SEPARATE methods on the same bridge): see [`agent-play-mcp.md`](agent-play-mcp.md) — `world.query` · `sectors.list` · `tile.get` · `play.*` · `inventory.snapshot` · `player.techs` · `assets.bytes` (DenseUint32 OFF · ¬mouse · ¬Cockpit).

## In-game chat (world)

- `/ui list [context|filter] [filter]` — contexts: `title|world|options|widgets|error|all|cinematic` (G7/G9)
- `/ui invoke <id> [action] [key=value...]`
- `/ui events <enable|disable|status|clear|tail> [limit]` — G4 · mirrors bridge `ui.events` (**default OFF**)
- `/input events <enable|disable|status|clear|tail> [limit]` — OT-382 · mirrors `input.events` (**default OFF**)
- `/input osd <off|compact|debug>` — OT-382 Game Bar overlay
- `/ui sectors <grid|heatmap|open|close|dock left|dock right|cpu|queue>`
- Documented in `/help` (`openSbCommands.ui`) + Extra 3 autocomplete (`ui` public builtin)

## Multi-host + cinematic (G7 / G9)

- `ui.list` `context=all`: merges live host catalogs (`error` / `title` / `world`) into one `items` array; response includes `hosts`.
- `ui.list` `context=cinematic` (or cinematic IDs under `all`): exposes `cinematic.overlay`, `action.cinematic.skip`, `action.cinematic.next` while a skippable overlay is playing.
- Invoke: `action.cinematic.skip` / `cinematic.overlay` → `Cinematic::agentSkip()`; `action.cinematic.next` (or action `next`/`segment`) → `agentSkipSegment()`. Idle overlay → `cinematic_idle`; non-skippable → `cinematic_not_skippable`.

## Modal dialogs accept·deny (G10)

- Catalog: `action.confirmation.accept|deny`, `action.join.accept|deny|ignore`, `action.httptrust.accept|deny` (detail shows displayed/hidden).
- Pane aliases: `world.pane.Confirmation` / `JoinRequest` / `HttpTrustDialog` with action `accept`/`deny` (plus yes/no/ok/cancel/allow/reject; JoinRequest also `ignore`).
- Idle (not displayed) → `confirmation_idle` / `join_idle` / `httptrust_idle`.
- HttpTrust allow: optional `args.remember` (or `trust`) bool to persist domain in `safe.luaHttp.trustedSites`.

## EscapeDialog (G11)

- Catalog: `action.escape.toggle|open|resume|options|quit` (detail shows displayed/hidden).
- Pane aliases: `world.pane.EscapeDialog` + action `toggle`/`open`/`resume`/`options`/`quit` (plus return/returnToGame/showOptions/saveAndQuit/dismiss/close/exit).
- Behavior mirrors GUI callbacks: resume → dismiss; options → dismiss + Options; quit → `ReturnToTitle` + dismiss. Idle → `escape_idle`.

## CharacterSwap deepen (G12)

- Title + World: `action.char.page.up|down` (optional `args.delta` on down), `action.char.clearSearch`, `action.char.list` → `{names, scroll}`.
- World only: `action.char.open|close|toggle` (and `world.pane.CharacterSwap` + action) — in-world create stays disabled (empty create callback).

## Known limits

- Cockpit/Tech: listed `reserved_unregistered`; invoke → `pane_reserved_dense_uint32_off` (F6 · DenseUint32 OFF)
- ItemSlot/ItemGrid: typed + invoke (G1); shift uses `GuiContext::setShiftHeld` for inventory/merchant/container callbacks
- `ui.list` context=`widgets`: G2 `widget.type.*` catalog + live instances with richer types (tabSet/stack/progress/portrait/fuel/layouts/itemSlot/itemGrid/…)
- Native UI → `events.jsonl` (G8): only while `ui.events` enabled; agent invoke/focus/value suppress the native hook to avoid double-log
