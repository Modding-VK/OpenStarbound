#!/usr/bin/env node
/**
 * Extra 4 — OpenStarbound Agent UI + Play MCP stub (Desktop).
 * Tools: ui.* + world_query, sectors_list, tile_get, play_*, inventory_snapshot
 * Bridge: <storage>/agent-ui/inbox|outbox (F8 queue) + legacy request/response.json
 * Event log: events.jsonl (toggle default OFF)
 * DenseUint32 OFF · ¬mouse (play coords = world/tile).
 *
 * Env:
 *   OSB_STORAGE_DIR  — game storage directory (required for bridge)
 *   OSB_AGENT_UI_TIMEOUT_MS — poll timeout (default 8000; screenshots need a frame)
 */

import fs from "node:fs";
import path from "node:path";
import readline from "node:readline";
import { pathfindGrid, dryFixtureByName } from "./pathfind.mjs";

const STORAGE = process.env.OSB_STORAGE_DIR || "";
const TIMEOUT_MS = Number(process.env.OSB_AGENT_UI_TIMEOUT_MS || 8000);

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

function sanitizeId(id) {
  return String(id).replace(/[^a-zA-Z0-9._-]/g, "_");
}

async function callGame(method, params = {}) {
  const dir = ensureBridge();
  const inbox = path.join(dir, "inbox");
  const outbox = path.join(dir, "outbox");
  fs.mkdirSync(inbox, { recursive: true });
  fs.mkdirSync(outbox, { recursive: true });

  const id = `mcp-${Date.now()}-${Math.random().toString(16).slice(2, 8)}`;
  const safe = sanitizeId(id);
  const inboxPath = path.join(inbox, `${safe}.json`);
  const outPath = path.join(outbox, `${safe}.json`);
  const legacyRes = path.join(dir, "response.json");
  try {
    fs.unlinkSync(outPath);
  } catch {}
  try {
    fs.unlinkSync(legacyRes);
  } catch {}

  // F8: prefer inbox queue (concurrent-safe); also write legacy request.json for older builds.
  const body = JSON.stringify({ id, method, params }, null, 2);
  fs.writeFileSync(inboxPath, body);
  fs.writeFileSync(path.join(dir, "request.json"), body);

  const start = Date.now();
  while (Date.now() - start < TIMEOUT_MS) {
    for (const candidate of [outPath, legacyRes]) {
      if (!fs.existsSync(candidate)) continue;
      let parsed;
      try {
        parsed = JSON.parse(fs.readFileSync(candidate, "utf8"));
      } catch {
        continue;
      }
      if (parsed?.id && parsed.id !== id) continue;
      try {
        fs.unlinkSync(candidate);
      } catch {}
      return parsed;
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
      "Invoke UI by stable id (no mouse coords). action=switchState|display|dismiss|toggle|click|setText|focus|rightClick|middleClick|shiftClick. ItemSlot/Grid (C3): world.pane.Inventory.widget.itemGrid[.N] · args.index/slot · args.shift · skipIfAbsent OK. CharSelect: action.char.selectByName / action.char.plate.N / title.pane.charSelectionMenu.widget.charSelectorN",
    inputSchema: {
      type: "object",
      properties: {
        id: { type: "string" },
        action: { type: "string" },
        args: { type: "object" },
        dryRun: { type: "boolean" },
        skipIfAbsent: { type: "boolean" },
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
  {
    name: "ui.events",
    description:
      "Toggle/read agent-ui event log (focus/click/value → events.jsonl). Default OFF. action=enable|disable|status|clear|tail.",
    inputSchema: {
      type: "object",
      properties: {
        action: {
          type: "string",
          description: "enable | disable | status | clear | tail",
        },
        limit: { type: "number", description: "tail limit (default 50, max 500)" },
      },
      required: ["action"],
    },
  },
  {
    name: "world_query",
    description:
      "P0+G-W1b/G-W1e play: query player/aim/camera/worldId/time/planet/counts/statusEffects/liquidAt/biome. DenseUint32 OFF · ¬mouse.",
    inputSchema: {
      type: "object",
      properties: {
        include: {
          type: "array",
          items: { type: "string" },
          description:
            "player|aim|camera|worldId|time|planet|counts|statusEffects|liquidAt|biome",
        },
      },
    },
  },
  {
    name: "gamepad_query",
    description:
      "Extra5 OT-351/OT-383: read stick/outDz/windowSize/bolinhaScreen/predictedScreen/aim/mode/active/family/inject/aimControlMode. DenseUint32 OFF · ¬mouse.",
    inputSchema: {
      type: "object",
      properties: {
        include: {
          type: "array",
          items: { type: "string" },
          description:
            "stickR|stickL|outDz|windowSize|bolinhaScreen|predictedScreen|aim|mode|active|family|inject|aimControlMode",
        },
      },
    },
  },
  {
    name: "input_aimMode",
    description:
      "Extra5 OT-383: get/set aimControlMode Mouse|Bolinha (toggle:true). DPadLeft bind sibling. ¬trackpad toggle. DenseUint32 OFF.",
    inputSchema: {
      type: "object",
      properties: {
        mode: { type: "string", description: "Mouse|Bolinha (aliases kbm|stick|joystick)" },
        aimControlMode: { type: "string", description: "alias of mode" },
        toggle: { type: "boolean", description: "flip Mouse ↔ Bolinha" },
      },
    },
  },
  {
    name: "play_aimMode",
    description:
      "Extra5 OT-383: same as input_aimMode (play.* alias). DenseUint32 OFF · ¬trackpad.",
    inputSchema: {
      type: "object",
      properties: {
        mode: { type: "string" },
        aimControlMode: { type: "string" },
        toggle: { type: "boolean" },
      },
    },
  },
  {
    name: "input_query",
    description:
      "OT-382: snapshot keyboard/pad/sticks/arms/inject/camera/mode/aimControlMode (mouse pos opt-in via include). DenseUint32 OFF · Game Bar sync.",
    inputSchema: {
      type: "object",
      properties: {
        include: {
          type: "array",
          items: { type: "string" },
          description:
            "keyboard|mouse|pad|sticks|arms|inject|camera|mode|active|windowSize|osd|aimControlMode",
        },
      },
    },
  },
  {
    name: "input_events",
    description:
      "OT-382: toggle input-events.jsonl (enable|disable|status|clear|tail). Default OFF. ¬double-log ui.events.",
    inputSchema: {
      type: "object",
      properties: {
        action: {
          type: "string",
          description: "enable | disable | status | clear | tail",
        },
        limit: { type: "number", description: "tail limit (default 50, max 500)" },
      },
      required: ["action"],
    },
  },
  {
    name: "input_osd",
    description:
      "OT-382: Game Bar OSD overlay mode off|compact|debug (default off). Soft visual; ¬ACEITA_MIN gate.",
    inputSchema: {
      type: "object",
      properties: {
        mode: { type: "string", description: "off|compact|debug" },
        osd: { type: "string", description: "alias of mode" },
      },
    },
  },
  {
    name: "input_stick",
    description:
      "Extra5 #42: inject stick axes for N ticks (SDL overwrite). HybridDeck ON · works without physical pad via latch. x,y|dx,dy|dir · stick R|L|BOTH · clear. DenseUint32 OFF.",
    inputSchema: {
      type: "object",
      properties: {
        x: { type: "number", description: "stick X [-1..1]; SDL Y+ down" },
        y: { type: "number", description: "stick Y [-1..1]; SDL Y+ down" },
        dx: { type: "number", description: "alias of x (stick-space, ≠ world)" },
        dy: { type: "number", description: "alias of y (stick-space, ≠ world)" },
        dir: {
          type: "string",
          description: "left|right|up|down|ne|nw|se|sw",
        },
        stick: { type: "string", description: "R|L|BOTH (default R)" },
        ticks: { type: "number", description: "1–600; default 45" },
        clear: { type: "boolean", description: "disarm inject immediately" },
      },
    },
  },
  {
    name: "play_stickAim",
    description:
      "Extra5 #42: HybridDeck stick-aim inject (same arm as input.stick). Preferred for bolinha path. DenseUint32 OFF · ¬play.aim world substitute.",
    inputSchema: {
      type: "object",
      properties: {
        x: { type: "number" },
        y: { type: "number" },
        dx: { type: "number" },
        dy: { type: "number" },
        dir: { type: "string" },
        stick: { type: "string" },
        ticks: { type: "number" },
        clear: { type: "boolean" },
      },
    },
  },
  {
    name: "sectors_list",
    description:
      "P0+G-W1c play: list loaded sectors. detail=metrics attaches Extra1 heat when ON (never forces ON).",
    inputSchema: {
      type: "object",
      properties: {
        radius: { type: "number", description: "world units from player; omit = all (cap)" },
        detail: { type: "string", description: "ids | bounds (default) | metrics" },
        limit: { type: "number", description: "max sectors (default 256)" },
      },
    },
  },
  {
    name: "tile_get",
    description: "P0 play: material/mod/liquid at tile x,y (world/tile coords). not_loaded if unloaded.",
    inputSchema: {
      type: "object",
      properties: {
        x: { type: "number" },
        y: { type: "number" },
        layer: { type: "string", description: "foreground | background" },
        radius: { type: "number", description: "Chebyshev half-extent ≤7" },
        include: { type: "array", items: { type: "string" } },
      },
      required: ["x", "y"],
    },
  },
  {
    name: "play_move",
    description:
      "P0+G-W4b play: arm move intents (dir|dx,dy|to). mode=walk|run|jump. No mouse.",
    inputSchema: {
      type: "object",
      properties: {
        dir: { type: "string", description: "left|right|up|down|jump" },
        dx: { type: "number" },
        dy: { type: "number" },
        to: {
          type: "object",
          properties: { x: { type: "number" }, y: { type: "number" } },
          description: "world target (mutually exclusive with dir/dx,dy)",
        },
        mode: { type: "string", description: "walk|run|jump" },
        ticks: { type: "number" },
        budget: { type: "number", description: "cap ticks ≤60" },
        shift: { type: "boolean" },
      },
    },
  },
  {
    name: "tile_damage",
    description:
      "G-W2b play: player-path damageTiles at x,y. DenseUint32 OFF.",
    inputSchema: {
      type: "object",
      properties: {
        x: { type: "number" },
        y: { type: "number" },
        layer: { type: "string" },
        amount: { type: "number" },
        type: { type: "string", description: "blockish|plantish|…" },
        harvestLevel: { type: "number" },
        radius: { type: "number", description: "≤3" },
      },
      required: ["x", "y"],
    },
  },
  {
    name: "tile_set",
    description:
      "NG-TILESET play: write material at tile x,y via PlaceMaterial/modifyTile. dryRun validates. DenseUint32 OFF · ¬mouse.",
    inputSchema: {
      type: "object",
      properties: {
        x: { type: "number" },
        y: { type: "number" },
        material: {
          description: "material name (e.g. dirt) | empty | numeric id",
          oneOf: [{ type: "string" }, { type: "number" }],
        },
        layer: { type: "string", description: "foreground | background" },
        hueShift: { type: "number" },
        allowOverlap: { type: "boolean" },
        dryRun: { type: "boolean", description: "validate without modifyTile" },
      },
      required: ["x", "y", "material"],
    },
  },
  {
    name: "perf_snapshot",
    description:
      "G-WP0: client fps/frameMs + loadedSectors + entity count. worldOverlay reads overlay only if already ON.",
    inputSchema: {
      type: "object",
      properties: {
        include: {
          type: "array",
          items: { type: "string" },
          description: "client|world|counts|overlay",
        },
        worldOverlay: { type: "boolean" },
      },
    },
  },
  {
    name: "inventory_delta",
    description:
      "G-W5b: diff vs last inventory.snapshot/delta (in-process bagHash) · skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        bag: { type: "string" },
        limit: { type: "number" },
        include: { type: "array", items: { type: "string" } },
        since: { type: "string" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "play_aim",
    description:
      "P0+G-W7d play: aim world x,y|dx,dy|entityId|preferHostile.",
    inputSchema: {
      type: "object",
      properties: {
        x: { type: "number" },
        y: { type: "number" },
        dx: { type: "number" },
        dy: { type: "number" },
        entityId: { type: "number" },
        preferHostile: { type: "boolean" },
        radius: { type: "number" },
      },
    },
  },
  {
    name: "play_use",
    description:
      "P0+G-W3b play: primary/alt fire or trigger. holdTicks continuous · burst 1–8. action=fire|end|trigger|endTrigger.",
    inputSchema: {
      type: "object",
      properties: {
        hand: { type: "string" },
        action: { type: "string" },
        holdTicks: { type: "number" },
        burst: { type: "number", description: "1–8 fire/end cycles (G-W3b)" },
      },
    },
  },
  {
    name: "play_goto",
    description:
      "G-W4c/G-W4d/NG-PATH play.goto: thin|deep planner + optional agent path[] + sticky follow/resume. DenseUint32 OFF · ¬tile.set · ¬PlatformerA*.",
    inputSchema: {
      type: "object",
      properties: {
        to: {
          type: "object",
          properties: { x: { type: "number" }, y: { type: "number" } },
        },
        mode: { type: "string", description: "walk|run|jump" },
        planner: { type: "string", description: "thin|deep (NG-PATH)" },
        path: {
          type: "array",
          description: "agent-side waypoints from play_pathfind",
          items: {
            type: "object",
            properties: { x: { type: "number" }, y: { type: "number" } },
          },
        },
        budget: { type: "number", description: "max steps ≤120 thin · ≤512 deep" },
        stepTicks: { type: "number" },
        tolerance: { type: "number" },
        dryRun: { type: "boolean" },
        follow: { type: "boolean", description: "sticky re-arm across ticks (G-W4d)" },
        resume: { type: "boolean", description: "continue session dest without to" },
      },
    },
  },
  {
    name: "play_pathfind",
    description:
      "NG-PATH agent-side A* on tile.scan collision (¬tile.set · ¬QSM · DenseUint32 OFF). Returns path[] for play.goto.",
    inputSchema: {
      type: "object",
      properties: {
        from: {
          type: "object",
          properties: { x: { type: "number" }, y: { type: "number" } },
        },
        to: {
          type: "object",
          properties: { x: { type: "number" }, y: { type: "number" } },
          required: ["x", "y"],
        },
        budget: { type: "number", description: "explore cap ≤2048" },
        margin: { type: "number", description: "tile.scan pad around from/to (default 8)" },
        dryRun: { type: "boolean", description: "plan on fixture solids (no bridge)" },
        fixture: {
          type: "string",
          description: "dryRun fixture: default|vertical|blocked (NG.6 T1/T2)",
        },
        allowDiagonal: { type: "boolean" },
      },
      required: ["to"],
    },
  },
  {
    name: "play_target",
    description: "G-W7d play: aim at entityId or nearest hostile (preferHostile).",
    inputSchema: {
      type: "object",
      properties: {
        entityId: { type: "number" },
        preferHostile: { type: "boolean" },
        radius: { type: "number" },
      },
    },
  },
  {
    name: "play_pickup",
    description:
      "G-W5c play: take nearest ItemDrop(s) via player path (¬admin). · skipIfAbsent OK",
    inputSchema: {
      type: "object",
      properties: {
        radius: { type: "number" },
        limit: { type: "number" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "inventory_drop",
    description:
      "G-W5c play: drop held / hotbar slot / bag index / name (player throw path). skipIfAbsent OK · ¬dryRun host.",
    inputSchema: {
      type: "object",
      properties: {
        slot: { type: "number" },
        bag: { type: "string" },
        index: { type: "number" },
        name: { type: "string" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "quest_objectives",
    description:
      "G-WQ1 play: read-only quest objectives/progress/compass (default tracked). · skipIfAbsent OK",
    inputSchema: {
      type: "object",
      properties: {
        questId: { type: "string" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "quest_accept",
    description:
      "NG-QSM: Offer→Active (start). dryRun OK · skipIfAbsent OK · ¬admin complete/fail",
    inputSchema: {
      type: "object",
      properties: {
        questId: { type: "string" },
        id: { type: "string" },
        dryRun: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "quest_decline",
    description:
      "NG-QSM: Offer→New (declineOffer). dryRun OK · skipIfAbsent OK",
    inputSchema: {
      type: "object",
      properties: {
        questId: { type: "string" },
        id: { type: "string" },
        dryRun: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "quest_track",
    description:
      "NG-QSM: setAsTracked(questId) or clear when omitted/null. dryRun OK · skipIfAbsent OK",
    inputSchema: {
      type: "object",
      properties: {
        questId: { type: "string" },
        id: { type: "string" },
        dryRun: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "quest_abandon",
    description:
      "NG-QSM: Active→Failed (abandon) when canBeAbandoned. dryRun OK · skipIfAbsent OK",
    inputSchema: {
      type: "object",
      properties: {
        questId: { type: "string" },
        id: { type: "string" },
        dryRun: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "quest_markRead",
    description: "NG-QSM: markAsRead(questId). dryRun OK · skipIfAbsent OK",
    inputSchema: {
      type: "object",
      properties: {
        questId: { type: "string" },
        id: { type: "string" },
        dryRun: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "quest_dialogAck",
    description:
      "NG-QSM: Complete|Failed setDialogShown (dismiss dialog flag). dryRun OK · skipIfAbsent OK",
    inputSchema: {
      type: "object",
      properties: {
        questId: { type: "string" },
        id: { type: "string" },
        dryRun: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "combat_tail",
    description:
      "G-WD0: recent damage taken/dealt events (StatusController streams). DenseUint32 OFF. · skipIfAbsent OK",
    inputSchema: {
      type: "object",
      properties: {
        limit: { type: "number" },
        clear: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "vehicle_query",
    description: "G-WV0: list nearby vehicles (lounge anchors). · skipIfAbsent OK",
    inputSchema: {
      type: "object",
      properties: {
        radius: { type: "number" },
        limit: { type: "number" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "play_mount",
    description: "G-WV0: lounge/mount vehicle by entityId or nearest.",
    inputSchema: {
      type: "object",
      properties: {
        entityId: { type: "number" },
        anchor: { type: "number" },
        radius: { type: "number" },
        anyLoungeable: { type: "boolean" },
      },
    },
  },
  {
    name: "play_dismount",
    description: "G-WV0: stop lounging / dismount.",
    inputSchema: { type: "object", properties: {} },
  },
  {
    name: "warp_nearby",
    description: "G-WW0: nearby WarpTargetEntity teleporters + teleport bookmarks + beam status.",
    inputSchema: {
      type: "object",
      properties: {
        radius: { type: "number" },
        limit: { type: "number" },
      },
    },
  },
  {
    name: "inventory_swap",
    description:
      "G-W8b: shiftSwap held or bag+index with swap slot. skipIfAbsent OK · ¬dryRun host.",
    inputSchema: {
      type: "object",
      properties: {
        bag: { type: "string" },
        index: { type: "number" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "perf_mark",
    description: "G-WP3: mark begin/end timing spans for harness.",
    inputSchema: {
      type: "object",
      properties: {
        name: { type: "string" },
        phase: { type: "string", description: "begin|end" },
      },
      required: ["name"],
    },
  },
  {
    name: "merchant_open",
    description:
      "G-M0: focus MerchantPane if open, else interact nearest/entityId (¬mouse). skipIfAbsent OK · DenseUint32 OFF.",
    inputSchema: {
      type: "object",
      properties: {
        entityId: { type: "number" },
        dryRun: { type: "boolean" },
        preferInteractive: { type: "boolean" },
        includeNearby: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, missing MerchantPane / no nearby merchant → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "merchant_close",
    description: "G-M0: dismiss MerchantPane if displayed · skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, missing MerchantPane → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "merchant_list",
    description: "G-M0: list MerchantPane buy slots {index,name,count,price} · skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        limit: { type: "number" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, missing MerchantPane → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "merchant_buy",
    description: "G-M0: buy MerchantPane slot×count (¬mouse). dryRun plans only · skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        slot: { type: "number" },
        count: { type: "number" },
        dryRun: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, missing MerchantPane → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "merchant_sell",
    description: "G-M0: sell MerchantPane bag (¬mouse). dryRun plans only · skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        count: { type: "number" },
        dryRun: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, missing MerchantPane → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "container_open",
    description:
      "G-M1: focus ContainerPane if open, else interact nearest/entityId (¬mouse). skipIfAbsent OK · DenseUint32 OFF.",
    inputSchema: {
      type: "object",
      properties: {
        entityId: { type: "number" },
        dryRun: { type: "boolean" },
        preferInteractive: { type: "boolean" },
        includeNearby: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, missing ContainerPane / no nearby container → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "container_close",
    description: "G-M1: dismiss ContainerPane if displayed · skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, missing ContainerPane → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "container_take",
    description:
      "G-M1: takeFromContainerSlot(slot,count) (¬mouse). dryRun plans only · skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        slot: { type: "number" },
        count: { type: "number" },
        dryRun: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, missing ContainerPane → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "container_put",
    description:
      "G-M1: addToContainer from swap or bag+index (¬mouse). dryRun plans only · skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        slot: { type: "number" },
        count: { type: "number" },
        bag: { type: "string" },
        index: { type: "number" },
        dryRun: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, missing ContainerPane → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "craft_open",
    description:
      "G-M2: focus CraftingPane if open, else open CraftingPlain (default) or station via entityId (¬mouse). skipIfAbsent OK · DenseUint32 OFF.",
    inputSchema: {
      type: "object",
      properties: {
        entityId: { type: "number" },
        dryRun: { type: "boolean" },
        preferInteractive: { type: "boolean" },
        includeNearby: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, missing CraftingPane / no nearby station → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "craft_close",
    description: "G-M2: dismiss CraftingPane / CraftingPlain if displayed · skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, missing CraftingPane → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "craft_list",
    description:
      "G-M2: list CraftingPane recipes {index,outputName,outputCount,name,friendlyName,count,available,duration} · skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        limit: { type: "number" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, missing CraftingPane → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "craft_start",
    description:
      "G-M2: start craft recipe×count (¬mouse). dryRun plans only. instant=true → ¬timer agentCraft; else timed-aware agentStartCraft. skipIfAbsent OK · ¬btnUpgrade.",
    inputSchema: {
      type: "object",
      properties: {
        recipe: { type: "number" },
        slot: { type: "number" },
        count: { type: "number" },
        dryRun: { type: "boolean" },
        instant: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, missing CraftingPane → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "mods_list",
    description:
      "G-MOD0/G2: list loaded assetSources {path,name,author?,version?} (¬mouse). G-MOD2 pack smoke skip-ok. DenseUint32 OFF.",
    inputSchema: {
      type: "object",
      properties: {
        limit: { type: "number" },
        skipIfAbsent: { type: "boolean" },
      },
    },
  },
  {
    name: "mods_info",
    description:
      "G-MOD0/G2: resolve mod by path∨name → metadata + display name (¬mouse). Pack smoke skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        path: { type: "string" },
        name: { type: "string" },
        skipIfAbsent: { type: "boolean" },
      },
    },
  },
  {
    name: "mods_panes",
    description:
      "G-MOD0/A5.2: list live world.transient.ScriptPane.* rows (ui.list filter) after open (¬mouse). skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        limit: { type: "number" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "scriptPane_invoke",
    description:
      "G-MOD1 keep-both / A5: thin wrap ui.invoke on world.transient.ScriptPane.{entityId}[.widget.*] (¬mouse). dryRun→live OK · skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        entityId: { type: "number" },
        widget: { type: "string" },
        action: { type: "string" },
        dryRun: { type: "boolean" },
        args: { type: "object" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
      required: ["entityId"],
    },
  },
  {
    name: "tile_scan",
    description:
      "G-W2c play: paginated tile region dump (bbox ≤1024 cells, page ≤256). ¬tile.set. DenseUint32 OFF.",
    inputSchema: {
      type: "object",
      properties: {
        x0: { type: "number" },
        y0: { type: "number" },
        x1: { type: "number" },
        y1: { type: "number" },
        layer: { type: "string" },
        include: { type: "array", items: { type: "string" } },
        limit: { type: "number" },
        cursor: { type: "number" },
      },
      required: ["x0", "y0", "x1", "y1"],
    },
  },
  {
    name: "quest_list",
    description: "G-WQ0 play: read-only quest list (accept/decline stays ui.*). · skipIfAbsent OK",
    inputSchema: {
      type: "object",
      properties: {
        limit: { type: "number" },
        include: { type: "array", items: { type: "string" } },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "quest_status",
    description: "G-WQ0 play: read-only single quest status by questId. · skipIfAbsent OK",
    inputSchema: {
      type: "object",
      properties: {
        questId: { type: "string" },
        id: { type: "string" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "play_interact",
    description:
      "G-W7b play: interact with best nearby or entityId. dryRun/preferInteractive/includeNearby/requireReachable/requireInteractive · skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        entityId: { type: "number" },
        preferInteractive: { type: "boolean" },
        includeNearby: { type: "boolean" },
        requireReachable: { type: "boolean" },
        requireInteractive: { type: "boolean" },
        dryRun: { type: "boolean" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "play_equip",
    description:
      "G-W8/G-W8b play: select hotbar slot/essential/name. hand=primary|alt prefers secondary link. · skipIfAbsent OK",
    inputSchema: {
      type: "object",
      properties: {
        slot: { type: "number" },
        essential: { type: "string" },
        name: { type: "string" },
        hand: { type: "string", description: "primary|alt" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "play_place",
    description: "G-W0.5 play: aim tile center (x,y) or dx,dy then primary/alt fire (place).",
    inputSchema: {
      type: "object",
      properties: {
        x: { type: "number" },
        y: { type: "number" },
        dx: { type: "number" },
        dy: { type: "number" },
        hand: { type: "string" },
        holdTicks: { type: "number" },
      },
    },
  },
  {
    name: "play_mine",
    description: "G-W0.5 play: aim tile center then fire (mine). Default holdTicks=8.",
    inputSchema: {
      type: "object",
      properties: {
        x: { type: "number" },
        y: { type: "number" },
        dx: { type: "number" },
        dy: { type: "number" },
        hand: { type: "string" },
        holdTicks: { type: "number" },
      },
    },
  },
  {
    name: "inventory_snapshot",
    description:
      "P0 play: read-only inventory slots/hands/swap/currency. skipIfAbsent OK.",
    inputSchema: {
      type: "object",
      properties: {
        bag: { type: "string" },
        limit: { type: "number" },
        include: { type: "array", items: { type: "string" } },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "entities_query",
    description:
      "P1+G-W7c play: spatial entity query. include=health|team|hostile|damageTeam. skipIfAbsent OK · DenseUint32 OFF · ¬mouse.",
    inputSchema: {
      type: "object",
      properties: {
        x: { type: "number", description: "center x (omit = player)" },
        y: { type: "number", description: "center y (omit = player)" },
        radius: { type: "number", description: "world units ≤64 (default 16)" },
        types: {
          type: "array",
          items: { type: "string" },
          description: "npc|monster|object|itemDrop|player|projectile|vehicle|plant|any",
        },
        include: {
          type: "array",
          items: { type: "string" },
          description: "health|team|hostile|damageTeam (G-W7c)",
        },
        interactiveOnly: { type: "boolean" },
        limit: { type: "number", description: "max entities ≤128 (default 32)" },
        skipIfAbsent: {
          type: "boolean",
          description:
            "If true, absence / nothing_in_range / out_of_range → SKIP_CLEAN (¬fail). Default false.",
        },
      },
    },
  },
  {
    name: "chat_tail",
    description: "G-W9 play: read-only recent chat log messages.",
    inputSchema: {
      type: "object",
      properties: {
        limit: { type: "number" },
      },
    },
  },
  {
    name: "heatmap_sample",
    description: "G-W6: Extra1 heatmap snapshot. OFF → heatmap_off (zero sampling).",
    inputSchema: {
      type: "object",
      properties: {
        view: { type: "string", description: "cpu|queue" },
      },
    },
  },
  {
    name: "player_techs",
    description:
      "OT-517 read-only: list owned/enabled/equipped techs via PlayerTech+TechDatabase (any mod · ¬hardcode). scripts[]=paths only · parameters JSON · sourceMod/sourcePath best-effort. DenseUint32 OFF · ¬Cockpit · ¬play.special.",
    inputSchema: {
      type: "object",
      properties: {
        limit: { type: "number", description: "max techs ≤512 (default 128)" },
        include: {
          type: "array",
          items: { type: "string" },
          description:
            "type|shortDescription|description|path|scripts|parameters|sourceMod|sourcePath (default all)",
        },
      },
    },
  },
  {
    name: "assets_bytes",
    description:
      "OT-517 opt-in asset bytes fetch (e.g. tech Lua from player.techs scripts[]). Cap maxBytes (default 64KiB, ≤256KiB). encoding utf8|base64. allowRemote default false. ¬inline in player.techs list.",
    inputSchema: {
      type: "object",
      properties: {
        path: { type: "string", description: "asset path (e.g. /techs/dash.lua)" },
        maxBytes: { type: "number", description: "1..262144 (default 65536)" },
        encoding: { type: "string", description: "utf8 | base64 (default utf8)" },
        allowRemote: {
          type: "boolean",
          description: "Allow remote:// assets (default false)",
        },
      },
      required: ["path"],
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
  if (name === "ui.events") {
    return await callGame("ui.events", {
      action: args?.action || "status",
      limit: args?.limit,
    });
  }
  // NG-PATH — agent-side pathfind (compose tile.scan → A* → path[] for play.goto).
  if (name === "play_pathfind") {
    const to = args?.to;
    if (!to || typeof to.x !== "number" || typeof to.y !== "number") {
      return { ok: false, error: "missing_param", hint: "to:{x,y} required" };
    }
    const budget = args?.budget;
    const allowDiagonal = args?.allowDiagonal;
    if (args?.dryRun === true) {
      const from = args?.from || { x: 0.5, y: 0.5 };
      const fix = dryFixtureByName(args?.fixture);
      const plan = pathfindGrid(from, to, fix.solid, { budget, allowDiagonal });
      return { ok: true, result: { ...plan, dryRun: true, fixture: fix.name } };
    }
    let from = args?.from;
    if (!from || typeof from.x !== "number" || typeof from.y !== "number") {
      const wq = await callGame("world.query", { include: ["player"] });
      const pos = wq?.result?.player?.pos || wq?.result?.player?.position;
      if (!pos || typeof pos.x !== "number" || typeof pos.y !== "number") {
        return {
          ok: false,
          error: "not_in_world",
          hint: "from:{x,y} or world.query player pos required",
        };
      }
      from = { x: pos.x, y: pos.y };
    }
    const margin = Math.max(1, Math.min(32, Number(args?.margin ?? 8)));
    const x0 = Math.floor(Math.min(from.x, to.x) - margin);
    const y0 = Math.floor(Math.min(from.y, to.y) - margin);
    const x1 = Math.ceil(Math.max(from.x, to.x) + margin);
    const y1 = Math.ceil(Math.max(from.y, to.y) + margin);
    const cells = [];
    let cursor = 0;
    for (let page = 0; page < 8; page++) {
      const scan = await callGame("tile.scan", {
        x0,
        y0,
        x1,
        y1,
        cursor,
        limit: 256,
        include: ["collision"],
      });
      if (scan?.ok === false) return scan;
      const batch = scan?.result?.cells || [];
      for (const c of batch) cells.push(c);
      if (!scan?.result?.truncated) break;
      cursor = scan.result.nextCursor ?? cursor + batch.length;
    }
    const plan = pathfindGrid(from, to, cells, { budget, allowDiagonal });
    return {
      ok: true,
      result: {
        ...plan,
        dryRun: false,
        scanCells: cells.length,
        bbox: { x0, y0, x1, y1 },
      },
    };
  }
  const playMap = {
    world_query: "world.query",
    gamepad_query: "gamepad.query",
    input_query: "input.query",
    input_events: "input.events",
    input_osd: "input.osd",
    input_stick: "input.stick",
    play_stickAim: "play.stickAim",
    input_aimMode: "input.aimMode",
    play_aimMode: "play.aimMode",
    sectors_list: "sectors.list",
    tile_get: "tile.get",
    tile_damage: "tile.damage",
    tile_set: "tile.set",
    play_move: "play.move",
    play_aim: "play.aim",
    play_use: "play.use",
    play_goto: "play.goto",
    play_target: "play.target",
    play_pickup: "play.pickup",
    play_mount: "play.mount",
    play_dismount: "play.dismount",
    play_interact: "play.interact",
    play_equip: "play.equip",
    play_place: "play.place",
    play_mine: "play.mine",
    inventory_snapshot: "inventory.snapshot",
    inventory_drop: "inventory.drop",
    inventory_swap: "inventory.swap",
    entities_query: "entities.query",
    inventory_delta: "inventory.delta",
    perf_snapshot: "perf.snapshot",
    perf_mark: "perf.mark",
    merchant_open: "merchant.open",
    merchant_close: "merchant.close",
    merchant_list: "merchant.list",
    merchant_buy: "merchant.buy",
    merchant_sell: "merchant.sell",
    container_open: "container.open",
    container_close: "container.close",
    container_take: "container.take",
    container_put: "container.put",
    craft_open: "craft.open",
    craft_close: "craft.close",
    craft_list: "craft.list",
    craft_start: "craft.start",
    mods_list: "mods.list",
    mods_info: "mods.info",
    mods_panes: "mods.panes",
    scriptPane_invoke: "scriptPane.invoke",
    tile_scan: "tile.scan",
    quest_list: "quest.list",
    quest_status: "quest.status",
    quest_objectives: "quest.objectives",
    quest_accept: "quest.accept",
    quest_decline: "quest.decline",
    quest_track: "quest.track",
    quest_abandon: "quest.abandon",
    quest_markRead: "quest.markRead",
    quest_dialogAck: "quest.dialogAck",
    combat_tail: "combat.tail",
    vehicle_query: "vehicle.query",
    warp_nearby: "warp.nearby",
    chat_tail: "chat.tail",
    heatmap_sample: "heatmap.sample",
    player_techs: "player.techs",
    assets_bytes: "assets.bytes",
  };
  if (playMap[name]) {
    const method = playMap[name];
    const res = await callGame(method, args || {});
    // PATH_A A1: merchant_*|container_*|craft_* soft-wrap · skipIfAbsent → SKIP_CLEAN
    if (
      typeof method === "string" &&
      (method.startsWith("merchant.") ||
        method.startsWith("container.") ||
        method.startsWith("craft.")) &&
      args?.skipIfAbsent === true &&
      res?.ok === false &&
      (res.error === "not_found" ||
        res.error === "nothing_in_range" ||
        res.error === "out_of_range")
    ) {
      const absent = method.startsWith("craft.")
        ? "CraftingPane"
        : method.startsWith("container.")
          ? "ContainerPane"
          : "MerchantPane";
      return {
        ok: true,
        result: {
          skipped: true,
          reason: "skipIfAbsent",
          absent,
          method,
          priorError: res.error,
        },
      };
    }
    // PATH_A-ext A1: ASSIST soft-wrap · skipIfAbsent → SKIP_CLEAN
    const ASSIST_METHODS = new Set([
      "entities.query",
      "play.interact",
      "inventory.delta",
    ]);
    const ASSIST_ABSENT = {
      "entities.query": "entities",
      "play.interact": "interact",
      "inventory.delta": "Inventory",
    };
    if (
      ASSIST_METHODS.has(method) &&
      args?.skipIfAbsent === true &&
      res?.ok === false &&
      (res.error === "not_found" ||
        res.error === "nothing_in_range" ||
        res.error === "out_of_range")
    ) {
      return {
        ok: true,
        result: {
          skipped: true,
          reason: "skipIfAbsent",
          absent: ASSIST_ABSENT[method] || "assist",
          method,
          priorError: res.error,
        },
      };
    }
    // PATH_A-ext A1: INV_BAG soft-wrap · skipIfAbsent → SKIP_CLEAN · ¬dryRun host
    const INV_BAG_METHODS = new Set(["inventory.swap", "inventory.drop"]);
    if (
      INV_BAG_METHODS.has(method) &&
      args?.skipIfAbsent === true &&
      res?.ok === false &&
      (res.error === "not_found" ||
        res.error === "nothing_in_range" ||
        res.error === "out_of_range")
    ) {
      return {
        ok: true,
        result: {
          skipped: true,
          reason: "skipIfAbsent",
          absent: "Inventory",
          method,
          priorError: res.error,
        },
      };
    }
    // PATH_A-ext A1: MODS_ASSIST soft-wrap · skipIfAbsent → SKIP_CLEAN
    const MODS_ASSIST_METHODS = new Set(["mods.panes", "scriptPane.invoke"]);
    if (
      MODS_ASSIST_METHODS.has(method) &&
      args?.skipIfAbsent === true &&
      res?.ok === false &&
      (res.error === "not_found" ||
        res.error === "nothing_in_range" ||
        res.error === "out_of_range")
    ) {
      return {
        ok: true,
        result: {
          skipped: true,
          reason: "skipIfAbsent",
          absent: "ScriptPane",
          method,
          priorError: res.error,
        },
      };
    }
    // Batch1 T12: QC_ASSIST soft-wrap · skipIfAbsent → SKIP_CLEAN
    const QC_ASSIST_METHODS = new Set([
      "quest.list",
      "quest.status",
      "quest.objectives",
      "combat.tail",
      "vehicle.query",
    ]);
    const QC_ABSENT = {
      "quest.list": "Quest",
      "quest.status": "Quest",
      "quest.objectives": "Quest",
      "combat.tail": "Combat",
      "vehicle.query": "Vehicle",
    };
    if (
      QC_ASSIST_METHODS.has(method) &&
      args?.skipIfAbsent === true &&
      res?.ok === false &&
      (res.error === "not_found" ||
        res.error === "nothing_in_range" ||
        res.error === "out_of_range")
    ) {
      return {
        ok: true,
        result: {
          skipped: true,
          reason: "skipIfAbsent",
          absent: QC_ABSENT[method] || "Quest",
          method,
          priorError: res.error,
        },
      };
    }
    // Batch1 T13: PE_ASSIST soft-wrap · skipIfAbsent → SKIP_CLEAN
    const PE_ASSIST_METHODS = new Set(["play.pickup", "play.equip"]);
    const PE_ABSENT = { "play.pickup": "Pickup", "play.equip": "Equip" };
    if (
      PE_ASSIST_METHODS.has(method) &&
      args?.skipIfAbsent === true &&
      res?.ok === false &&
      (res.error === "not_found" ||
        res.error === "nothing_in_range" ||
        res.error === "out_of_range")
    ) {
      return {
        ok: true,
        result: {
          skipped: true,
          reason: "skipIfAbsent",
          absent: PE_ABSENT[method] || "assist",
          method,
          priorError: res.error,
        },
      };
    }
    // NG-QSM: quest state-machine soft-wrap · skipIfAbsent → SKIP_CLEAN
    const QSM_METHODS = new Set([
      "quest.accept",
      "quest.decline",
      "quest.track",
      "quest.abandon",
      "quest.markRead",
      "quest.dialogAck",
    ]);
    if (
      QSM_METHODS.has(method) &&
      args?.skipIfAbsent === true &&
      res?.ok === false &&
      (res.error === "not_found" ||
        res.error === "nothing_in_range" ||
        res.error === "out_of_range")
    ) {
      return {
        ok: true,
        result: {
          skipped: true,
          reason: "skipIfAbsent",
          absent: "Quest",
          method,
          priorError: res.error,
        },
      };
    }
    return res;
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
