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
| `world.transient.<Class>` | `world.transient.MerchantPane` (catalog) |
| `options.child.<Name>` | `options.child.GraphicsMenu` (catalog) |
| `action.*` | `action.char.selectByName` · `action.sectors.heatmap.open` |

Inventory source: Project store `internal/extra4-ui-inventory-h4.md`.

## Bridge protocol (game ↔ MCP)

Directory: `<storage>/agent-ui/` (`Root::toStoragePath("agent-ui")`).

1. MCP writes `request.json`
2. Client polls each Title/World tick, consumes request, writes `response.json`

### Request

```json
{"id":"1","method":"ui.list","params":{"context":"title","filter":"char"}}
{"id":"2","method":"ui.invoke","params":{"id":"title.state.SinglePlayerSelectCharacter","action":"switchState"}}
{"id":"3","method":"ui.invoke","params":{"id":"title.pane.charSelectionMenu.widget.charSelector4","action":"click"}}
{"id":"4","method":"ui.invoke","params":{"id":"action.char.selectByName","args":{"name":"arrowspear"}}}
{"id":"5","method":"screenshot","params":{}}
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

Stub server: `tools/agent-ui-mcp/`.

## In-game chat (world)

- `/ui list [filter]`
- `/ui invoke <id> [action] [key=value...]`
- `/ui sectors <grid|heatmap|open|close|dock left|dock right|cpu|queue>`
- Documented in `/help` (`openSbCommands.ui`) + Extra 3 autocomplete (`ui` public builtin)
