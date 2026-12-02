#!/usr/bin/env node
/**
 * Extra 4 — OpenStarbound Agent UI MCP stub (Desktop).
 * Tools: ui.list, ui.invoke, screenshot
 * Bridge: <storage>/agent-ui/{request,response}.json
 * DenseUint32 OFF.
 *
 * Env:
 *   OSB_STORAGE_DIR  — game storage directory (required for bridge)
 *   OSB_AGENT_UI_TIMEOUT_MS — poll timeout (default 5000)
 */

import fs from "node:fs";
import path from "node:path";
import readline from "node:readline";

const STORAGE = process.env.OSB_STORAGE_DIR || "";
const TIMEOUT_MS = Number(process.env.OSB_AGENT_UI_TIMEOUT_MS || 5000);

function bridgeDir() {
  if (!STORAGE) throw new Error("OSB_STORAGE_DIR is required (OpenStarbound storage path)");
  return path.join(STORAGE, "agent-ui");
}

function ensureBridge() {
  const dir = bridgeDir();
  fs.mkdirSync(dir, { recursive: true });
  return dir;
}

function sleep(ms) {
  return new Promise((r) => setTimeout(r, ms));
}

async function callGame(method, params = {}) {
  const dir = ensureBridge();
  const reqPath = path.join(dir, "request.json");
  const resPath = path.join(dir, "response.json");
  const id = `mcp-${Date.now()}`;
  try {
    fs.unlinkSync(resPath);
  } catch {}
  fs.writeFileSync(reqPath, JSON.stringify({ id, method, params }, null, 2));

  const start = Date.now();
  while (Date.now() - start < TIMEOUT_MS) {
    if (fs.existsSync(resPath)) {
      const raw = fs.readFileSync(resPath, "utf8");
      try {
        fs.unlinkSync(resPath);
      } catch {}
      return JSON.parse(raw);
    }
    await sleep(50);
  }
  throw new Error(`timeout waiting for game response (${TIMEOUT_MS}ms) — is the client running?`);
}

const TOOLS = [
  {
    name: "ui.list",
    description:
      "List stable OpenStarbound UI ids (H4). context=title|world|options|widgets. Optional filter substring.",
    inputSchema: {
      type: "object",
      properties: {
        context: { type: "string", description: "title | world | options | widgets | all" },
        filter: { type: "string", description: "substring filter on ids" },
      },
    },
  },
  {
    name: "ui.invoke",
    description:
      "Invoke UI by stable id (no mouse coords). action=switchState|display|dismiss|toggle|click|setText|focus. CharSelect: action.char.selectByName / action.char.plate.N / title.pane.charSelectionMenu.widget.charSelectorN",
    inputSchema: {
      type: "object",
      properties: {
        id: { type: "string" },
        action: { type: "string" },
        args: { type: "object" },
      },
      required: ["id"],
    },
  },
  {
    name: "screenshot",
    description:
      "Request a screenshot. Game may return screenshot_unavailable; this stub can also note a path for Desktop OS capture.",
    inputSchema: {
      type: "object",
      properties: {
        path: { type: "string", description: "optional Desktop-side save hint" },
      },
    },
  },
];

function send(msg) {
  process.stdout.write(JSON.stringify(msg) + "\n");
}

async function handleToolCall(name, args) {
  if (name === "ui.list") {
    return await callGame("ui.list", {
      context: args?.context,
      filter: args?.filter,
    });
  }
  if (name === "ui.invoke") {
    return await callGame("ui.invoke", {
      id: args?.id,
      action: args?.action,
      args: args?.args || {},
    });
  }
  if (name === "screenshot") {
    try {
      return await callGame("screenshot", { path: args?.path });
    } catch (e) {
      const hint = args?.path || path.join(bridgeDir(), "screenshot.png");
      return {
        ok: false,
        error: "screenshot_unavailable",
        hint: `Desktop OS-capture the game window; optional path ${hint}. ${e.message}`,
      };
    }
  }
  throw new Error(`unknown tool ${name}`);
}

const rl = readline.createInterface({ input: process.stdin, crlfDelay: Infinity });

rl.on("line", async (line) => {
  if (!line.trim()) return;
  let msg;
  try {
    msg = JSON.parse(line);
  } catch {
    return;
  }

  const { id, method, params } = msg;
  try {
    if (method === "initialize") {
      send({
        jsonrpc: "2.0",
        id,
        result: {
          protocolVersion: "2024-11-05",
          capabilities: { tools: {} },
          serverInfo: { name: "openstarbound-agent-ui", version: "0.1.0" },
        },
      });
      return;
    }
    if (method === "notifications/initialized") return;
    if (method === "tools/list") {
      send({ jsonrpc: "2.0", id, result: { tools: TOOLS } });
      return;
    }
    if (method === "tools/call") {
      const name = params?.name;
      const args = params?.arguments || {};
      const result = await handleToolCall(name, args);
      send({
        jsonrpc: "2.0",
        id,
        result: {
          content: [{ type: "text", text: JSON.stringify(result, null, 2) }],
          isError: result?.ok === false,
        },
      });
      return;
    }
    if (method === "ping") {
      send({ jsonrpc: "2.0", id, result: {} });
      return;
    }
    send({
      jsonrpc: "2.0",
      id,
      error: { code: -32601, message: `Method not found: ${method}` },
    });
  } catch (e) {
    send({
      jsonrpc: "2.0",
      id,
      error: { code: -32000, message: String(e?.message || e) },
    });
  }
});
