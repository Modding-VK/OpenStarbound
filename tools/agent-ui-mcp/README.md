# openstarbound-agent-ui-mcp

Desktop MCP stub for Extra 4 Agent UI (DenseUint32 OFF).

## Run MCP

```bash
export OSB_STORAGE_DIR=/path/to/OpenStarbound/storage   # or Instalaveis storage-*
node tools/agent-ui-mcp/server.mjs
# or: npm run mcp --prefix tools/agent-ui-mcp
```

Point an MCP client at this stdio server. Tools: `ui.list`, `ui.invoke`, `screenshot`, `ui.events` (event log toggle, **default OFF**).

## Smoke (pós-absorb INT)

Protocol-only (no game):

```bash
npm run smoke:dry --prefix tools/agent-ui-mcp
```

Live bridge (client must be running on Title/World):

```bash
export OSB_STORAGE_DIR=/path/to/OpenStarbound/storage
export OSB_SMOKE_CHAR_NAME=optionalSubstring   # else uses action.char.plate.1
npm run smoke --prefix tools/agent-ui-mcp
```

Checklist: Project store `internal/extra4-desktop-mcp-smoke-checklist.md`.  
Protocol: [`doc/agent-ui-mcp.md`](../../doc/agent-ui-mcp.md).

## Cursor Desktop MCP host

Example server entry: [`mcp.desktop.example.json`](./mcp.desktop.example.json).  
Set `OSB_STORAGE_DIR` to the live client storage before connecting. DenseUint32 OFF.
