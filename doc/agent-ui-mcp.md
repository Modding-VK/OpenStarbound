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
| `world.transient.ScriptPane.<entityId>` | live script UI |
| `options.child.<Name>` | `options.child.GraphicsMenu` · `…KeybindingsMenu` · `…VoiceSettingsMenu` · `…BindingsMenu` · `…ExplorationProfilingMenu` · `…ShadersMenu` |
| `options.child.<Name>.widget.<path>` | widgets inside open options child |
| `action.*` | see actions below |

Inventory source: Project store `internal/extra4-ui-inventory-h4.md`.

## Actions (invoke without mouse)

| ID | Host | Notes |
| --- | --- | --- |
| `action.title.back` / `title.state.*` | Title | `switchState` / `back` |
| `action.char.plate.{1..4}` | Title + World (CharacterSwap) | |
| `action.char.selectByName` | Title + World | `args.name` |
| `action.char.search` | Title + World | `args.text` |
| `action.char.create` | Title | createCharButton |
| `action.charcreate.randomize` / `randomizeName` / `save` / `cancel` | Title | CharCreationPane |
| `action.multiplayer.setAddress/Port/Account/Password` | Title | mirrors TitleScreen setters |
| `action.multiplayer.connect` | Title | connect button |
| `action.sectors.*` | World | grid / heatmap / dock / view |
| `action.chat.set` / `action.chat.send` | World | `args.text` → Chat / `doChat` |
| `options.child.<Name>` | Title + World | `open`/`dismiss` (+ widget actions) |
| `world.transient.<Name>` | World | `dismiss`/`focus` + widgets when live |

### Widget actions

`click`/`activate` (Button + LargeCharPlate), `setText`/`set` (TextBox), `focus`, `setVal`/`setValue`/`setSelected`/`setChecked` (`args.value` / `index` / `checked`).

## Bridge protocol (game ↔ MCP)

Directory: `<storage>/agent-ui/` (`Root::toStoragePath("agent-ui")`).

1. MCP writes `request.json`
2. Client polls each Title/World tick, consumes request, writes `response.json`

### Request

```json
{"id":"1","method":"ui.list","params":{"context":"title","filter":"char"}}
{"id":"2","method":"ui.invoke","params":{"id":"title.state.SinglePlayerSelectCharacter","action":"switchState"}}
{"id":"3","method":"ui.invoke","params":{"id":"options.child.GraphicsMenu","action":"open"}}
{"id":"4","method":"ui.invoke","params":{"id":"action.char.selectByName","args":{"name":"arrowspear"}}}
{"id":"5","method":"ui.invoke","params":{"id":"action.chat.send","args":{"text":"/ui list"}}}
{"id":"6","method":"screenshot","params":{}}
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

Stub + smoke: `tools/agent-ui-mcp/` (`npm run smoke:dry`).

## In-game chat (world)

- `/ui list [filter]`
- `/ui invoke <id> [action] [key=value...]`
- `/ui sectors <grid|heatmap|open|close|dock left|dock right|cpu|queue>`
- Documented in `/help` (`openSbCommands.ui`) + Extra 3 autocomplete (`ui` public builtin)

## Known limits

- Cockpit/Tech: listed `reserved_unregistered` (DenseUint32 OFF — do not fake-register)
- Screenshot: typed `screenshot_unavailable` until game capture lands
- Bridge: single `request.json` (no multi-queue yet)
- ErrorScreen / Cinematic: not AgentUi hosts yet
