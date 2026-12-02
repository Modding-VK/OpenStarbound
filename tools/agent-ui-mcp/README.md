# openstarbound-agent-ui-mcp

Desktop MCP stub for Extra 4 Agent UI.

## Run

```bash
export OSB_STORAGE_DIR=/path/to/OpenStarbound/storage   # or Instalaveis storage-*
node tools/agent-ui-mcp/server.mjs
```

Point an MCP client at this stdio server. Tools: `ui.list`, `ui.invoke`, `screenshot`.

Protocol: [`doc/agent-ui-mcp.md`](../../doc/agent-ui-mcp.md).
