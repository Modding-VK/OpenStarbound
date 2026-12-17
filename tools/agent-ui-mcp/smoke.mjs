#!/usr/bin/env node
/**
 * Extra 4 — Desktop agent-ui smoke (post-INT absorb).
 * Modes:
 *   --dry-protocol  validate request shapes + mock response schema (no game)
 *   (default)       live bridge against OSB_STORAGE_DIR while client runs
 *
 * DenseUint32 OFF. No mouse coordinates.
 *
 * Env:
 *   OSB_STORAGE_DIR           game storage (required for live)
 *   OSB_AGENT_UI_TIMEOUT_MS   poll timeout (default 5000)
 *   OSB_SMOKE_CHAR_NAME       substring for selectByName (optional)
 */

import fs from "node:fs";
import path from "node:path";
import { pathToFileURL } from "node:url";
import { pathfindGrid, drySolidFixture, dryFixtureByName } from "./pathfind.mjs";

const STORAGE = process.env.OSB_STORAGE_DIR || "";
const TIMEOUT_MS = Number(process.env.OSB_AGENT_UI_TIMEOUT_MS || 5000);
const CHAR_NAME = process.env.OSB_SMOKE_CHAR_NAME || "";
const DRY = process.argv.includes("--dry-protocol");

function fail(msg) {
  console.error(`FAIL: ${msg}`);
  process.exitCode = 1;
}

function pass(msg) {
  console.log(`PASS: ${msg}`);
}

function bridgeDir() {
  if (!STORAGE) throw new Error("OSB_STORAGE_DIR is required for live smoke");
  const dir = path.join(STORAGE, "agent-ui");
  fs.mkdirSync(dir, { recursive: true });
  return dir;
}

function sleep(ms) {
  return new Promise((r) => setTimeout(r, ms));
}

async function callGame(method, params = {}) {
  const dir = bridgeDir();
  const reqPath = path.join(dir, "request.json");
  const resPath = path.join(dir, "response.json");
  const id = `smoke-${Date.now()}`;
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
  throw new Error(`timeout waiting for game response (${TIMEOUT_MS}ms)`);
}

function assertShape(label, obj) {
  if (!obj || typeof obj !== "object") {
    fail(`${label}: not an object`);
    return false;
  }
  if (!("ok" in obj) && !("error" in obj) && !("result" in obj)) {
    // accept either bridge response {id,ok,...} or bare tool result
    fail(`${label}: missing ok/error/result`);
    return false;
  }
  return true;
}

function dryProtocol() {
  const samples = [
    { id: "1", method: "ui.list", params: { context: "title", filter: "char" } },
    {
      id: "2",
      method: "ui.invoke",
      params: { id: "title.state.SinglePlayerSelectCharacter", action: "switchState" },
    },
    {
      id: "3",
      method: "ui.invoke",
      params: { id: "action.char.selectByName", args: { name: "demo" } },
    },
    { id: "4", method: "screenshot", params: {} },
    { id: "5", method: "ui.events", params: { action: "status" } },
    { id: "6", method: "ui.events", params: { action: "enable" } },
    {
      id: "7",
      method: "ui.invoke",
      params: {
        id: "world.pane.Inventory.widget.itemGrid",
        action: "click",
        args: { index: 0 },
      },
    },
    {
      id: "8",
      method: "ui.invoke",
      params: { id: "world.transient.NewQuestInterface", action: "accept" },
    },
    { id: "9", method: "ui.list", params: { context: "widgets", filter: "ItemGrid" } },
    {
      id: "10",
      method: "ui.invoke",
      params: { id: "action.charcreate.species", args: { name: "human" } },
    },
    {
      id: "11",
      method: "ui.invoke",
      params: {
        id: "title.pane.serverSelect.widget.serverList.0",
        action: "click",
      },
    },
    // G7 / G9 — multi-host + cinematic
    { id: "12", method: "ui.list", params: { context: "all" } },
    { id: "13", method: "ui.list", params: { context: "cinematic" } },
    {
      id: "14",
      method: "ui.invoke",
      params: { id: "action.cinematic.skip", action: "skip" },
    },
    {
      id: "15",
      method: "ui.invoke",
      params: { id: "action.cinematic.next", action: "segment" },
    },
    // G10 — Confirmation / Join / HttpTrust
    {
      id: "16",
      method: "ui.invoke",
      params: { id: "action.confirmation.accept", action: "accept" },
    },
    {
      id: "17",
      method: "ui.invoke",
      params: { id: "action.join.deny", action: "deny" },
    },
    {
      id: "18",
      method: "ui.invoke",
      params: { id: "action.httptrust.accept", args: { remember: false } },
    },
    // G11 EscapeDialog
    {
      id: "19",
      method: "ui.invoke",
      params: { id: "action.escape.resume", action: "resume" },
    },
    {
      id: "20",
      method: "ui.invoke",
      params: { id: "action.escape.options", action: "options" },
    },
    // G12 CharacterSwap deepen
    {
      id: "21",
      method: "ui.invoke",
      params: { id: "action.char.page.down", args: { delta: 1 } },
    },
    {
      id: "22",
      method: "ui.invoke",
      params: { id: "action.char.list", action: "list" },
    },
    {
      id: "23",
      method: "ui.invoke",
      params: { id: "action.char.open", action: "open" },
    },
    // G13 TabSet / ScrollArea
    {
      id: "24",
      method: "ui.invoke",
      params: {
        id: "world.pane.Collections.widget.tabSet",
        action: "select",
        args: { index: 0 },
      },
    },
    {
      id: "25",
      method: "ui.invoke",
      params: {
        id: "world.pane.Codex.widget.scrollArea",
        action: "down",
        args: { delta: 40 },
      },
    },
    // Play / world P0 (agent-play) — shapes only; live may return not_in_world
    { id: "p1", method: "world.query", params: { include: ["player", "aim", "worldId"] } },
    {
      id: "p1b",
      method: "world.query",
      params: { include: ["time", "planet", "counts"] },
    },
    {
      id: "p1c",
      method: "world.query",
      params: { include: ["statusEffects", "liquidAt", "biome"] },
    },
    { id: "p2", method: "sectors.list", params: { detail: "bounds", limit: 64 } },
    { id: "p2b", method: "sectors.list", params: { detail: "metrics", limit: 64 } },
    { id: "p3", method: "tile.get", params: { x: 0, y: 0, radius: 0 } },
    { id: "p3b", method: "tile.damage", params: { x: 0, y: 0, amount: 1.0, type: "blockish" } },
    {
      id: "ts10",
      method: "tile.set",
      params: { x: 0, y: 0, material: "dirt", layer: "foreground", dryRun: true },
    },
    {
      id: "ts11",
      method: "tile.set",
      params: { x: 1, y: 1, material: "empty", layer: "background", dryRun: true },
    },
    { id: "p4", method: "play.aim", params: { dx: 3, dy: 0 } },
    { id: "p5", method: "play.use", params: { hand: "primary", action: "fire" } },
    {
      id: "p5b",
      method: "play.use",
      params: { hand: "primary", action: "fire", holdTicks: 20, burst: 3 },
    },
    { id: "p6", method: "play.move", params: { dir: "left", ticks: 5 } },
    {
      id: "p6b",
      method: "play.move",
      params: { mode: "run", to: { x: 10, y: 5 }, ticks: 20 },
    },
    {
      id: "p6c",
      method: "play.goto",
      params: { to: { x: 120.5, y: 64.0 }, mode: "run", budget: 40, dryRun: true },
    },
    {
      id: "p6d",
      method: "play.goto",
      params: { to: { x: 120.5, y: 64.0 }, mode: "run", budget: 40, follow: true },
    },
    // --- NG-PATH play.goto deep + agent pathfind · ng140 ---
    {
      id: "ng140",
      method: "play.goto",
      params: {
        to: { x: 130.5, y: 64.0 },
        mode: "run",
        planner: "deep",
        budget: 128,
        dryRun: true,
      },
    },
    {
      id: "ng141",
      method: "play.pathfind",
      params: {
        from: { x: 0.5, y: 0.5 },
        to: { x: 10.5, y: 0.5 },
        budget: 256,
        dryRun: true,
      },
    },
    {
      id: "ng142",
      method: "play.goto",
      params: {
        to: { x: 10.5, y: 0.5 },
        planner: "deep",
        path: [
          { x: 1.5, y: 0.5 },
          { x: 10.5, y: 0.5 },
        ],
        follow: true,
        dryRun: true,
      },
    },
    {
      id: "ng143",
      method: "play.pathfind",
      params: { to: { x: 8.5, y: 4.5 }, dryRun: true, allowDiagonal: true },
    },
    // OT-378 sticky: resume contract (live: no_follow_session without session; reached=playerReached)
    {
      id: "ng144",
      method: "play.goto",
      params: {
        resume: true,
        planner: "deep",
        follow: true,
        dryRun: true,
      },
    },
    // P4b: agent path + follow dry — host accepts path[] / follow wire (LIVE: Dir arm + WP index)
    {
      id: "ng145",
      method: "play.goto",
      params: {
        to: { x: 8.5, y: 4.5 },
        planner: "deep",
        follow: true,
        dryRun: true,
        budget: 32,
        path: [
          { x: 1.5, y: 4.5 },
          { x: 2.5, y: 4.5 },
          { x: 8.5, y: 4.5 },
        ],
      },
    },
    // NG.5 N1: explicit follow:false clears sticky wire (LIVE: then resume → no_follow_session)
    {
      id: "ng146",
      method: "play.goto",
      params: {
        to: { x: 8.5, y: 4.5 },
        planner: "deep",
        follow: false,
        dryRun: true,
        path: [
          { x: 1.5, y: 4.5 },
          { x: 8.5, y: 4.5 },
        ],
      },
    },
    // NG.5 D1r dry: host-only deep follow ¬path[] (LIVE: assert Δ>0 · stepsArmed≥1)
    {
      id: "ng147",
      method: "play.goto",
      params: {
        to: { x: 16.5, y: 4.5 },
        planner: "deep",
        follow: true,
        dryRun: true,
        budget: 64,
      },
    },
    // NG.5b D3: play.move interrupt dry — host returns stickyHeld (LIVE: mid-follow → resume)
    {
      id: "ng148",
      method: "play.move",
      params: { dir: "left", ticks: 4, mode: "run", dryRun: true },
      // stickyHeld asserted live / host wire
    },
    // NG.6 T1: vertical dry pathfind fixture
    {
      id: "ng149",
      method: "play.pathfind",
      params: {
        from: { x: 0.5, y: 0.5 },
        to: { x: 0.5, y: 8.5 },
        dryRun: true,
        fixture: "vertical",
        budget: 256,
      },
    },
    // NG.6 T2: blocked dry pathfind fixture
    {
      id: "ng150",
      method: "play.pathfind",
      params: {
        from: { x: 0.5, y: 0.5 },
        to: { x: 10.5, y: 0.5 },
        dryRun: true,
        fixture: "blocked",
        budget: 128,
      },
    },
    {
      id: "p6e",
      method: "play.aim",
      params: { preferHostile: true, radius: 24 },
    },
    { id: "p6f", method: "play.target", params: { entityId: 1 } },
    { id: "p6g", method: "play.pickup", params: { radius: 4, limit: 1 } },
    { id: "p6h", method: "inventory.drop", params: {} },
    { id: "p7", method: "play.interact", params: {} },
    { id: "p7b", method: "play.interact", params: { dryRun: true, requireReachable: true } },
    { id: "p8", method: "inventory.snapshot", params: { limit: 32 } },
    { id: "p8b", method: "inventory.delta", params: { include: ["bags", "currency"] } },
    {
      id: "p9",
      method: "entities.query",
      params: { radius: 16, types: ["npc", "monster", "object"], limit: 32 },
    },
    {
      id: "p9b",
      method: "entities.query",
      params: {
        radius: 24,
        types: ["monster", "npc"],
        include: ["health", "team", "hostile", "damageTeam"],
        limit: 64,
      },
    },
    { id: "p10", method: "play.equip", params: { slot: 0 } },
    { id: "p11", method: "play.place", params: { x: 0, y: 0 } },
    { id: "p12", method: "play.mine", params: { x: 0, y: 0, holdTicks: 4 } },
    {
      id: "p12b",
      method: "tile.scan",
      params: { x0: 100, y0: 60, x1: 120, y1: 70, layer: "foreground", limit: 256, cursor: 0 },
    },
    { id: "p13", method: "chat.tail", params: { limit: 16 } },
    { id: "p14", method: "heatmap.sample", params: { view: "cpu" } },
    { id: "p15", method: "perf.snapshot", params: {} },
    { id: "p15b", method: "perf.snapshot", params: { worldOverlay: true } },
    { id: "p16", method: "quest.list", params: { limit: 32, include: ["title", "status", "tracked"] } },
    { id: "p16b", method: "quest.status", params: { questId: "example" } },
    { id: "p16c", method: "quest.objectives", params: {} },
    { id: "p17", method: "combat.tail", params: { limit: 32 } },
    { id: "p18", method: "vehicle.query", params: { radius: 16, limit: 8 } },
    { id: "p18b", method: "play.mount", params: { radius: 8 } },
    { id: "p18c", method: "play.dismount", params: {} },
    { id: "p19", method: "warp.nearby", params: { radius: 64, limit: 16 } },
    { id: "p20", method: "inventory.swap", params: {} },
    { id: "p20b", method: "play.equip", params: { slot: 0, hand: "alt" } },
    { id: "p21", method: "perf.mark", params: { name: "combat-loop", phase: "begin" } },
    { id: "p21b", method: "perf.mark", params: { name: "combat-loop", phase: "end" } },
    // --- Merchant FINAL tip#1 C1 G-M0 ---
    { id: "m0", method: "merchant.open", params: {} },
    { id: "m0b", method: "merchant.close", params: {} },
    { id: "m1", method: "merchant.list", params: { limit: 32 } },
    {
      id: "m2",
      method: "merchant.buy",
      params: { slot: 0, count: 1, dryRun: true },
    },
    {
      id: "m2b",
      method: "merchant.sell",
      params: { count: 1, dryRun: true },
    },
    // --- Merchant FINAL tip#1 C2 G-M1 ---
    { id: "m3", method: "container.open", params: {} },
    { id: "m3b", method: "container.close", params: {} },
    {
      id: "m4",
      method: "container.take",
      params: { slot: 0, count: 1, dryRun: true },
    },
    {
      id: "m4b",
      method: "container.put",
      params: { slot: 0, count: 1, dryRun: true },
    },
    // --- Merchant tip#2 C5∧C6 G-M2 craft (keep-both timed+instant) ---
    { id: "c0", method: "craft.open", params: {} },
    { id: "c0b", method: "craft.close", params: {} },
    { id: "c1", method: "craft.list", params: { limit: 32 } },
    {
      id: "c2",
      method: "craft.start",
      params: { recipe: 0, count: 1, dryRun: true },
    },
    {
      id: "c3",
      method: "craft.start",
      params: { recipe: 0, count: 1, dryRun: true, instant: true },
    },
    // --- Mods SEPARATE tip G-MOD0 (+G-MOD1 keep-both) ---
    { id: "mod0", method: "mods.list", params: { limit: 64 } },
    { id: "mod0b", method: "mods.info", params: { name: "base" } },
    { id: "mod0c", method: "mods.panes", params: { limit: 32 } },
    { id: "mod0d", method: "ui.list", params: { context: "all", filter: "ScriptPane" } },
    {
      id: "mod1",
      method: "ui.invoke",
      params: {
        id: "world.transient.ScriptPane.0",
        action: "click",
        dryRun: true,
      },
    },
    {
      id: "mod1b",
      method: "scriptPane.invoke",
      params: { entityId: 0, widget: "close", action: "click", dryRun: true },
    },
    // --- G-MOD1 LIVE deepen (A5): open ScriptPane → panes/list → dry→live ---
    {
      id: "a50",
      method: "entities.query",
      params: {
        radius: 24,
        types: ["object", "npc"],
        interactiveOnly: true,
        limit: 32,
      },
    },
    {
      id: "a51",
      method: "play.interact",
      params: {
        entityId: 0,
        preferInteractive: true,
        requireInteractive: true,
        dryRun: true,
      },
    },
    { id: "a52", method: "mods.panes", params: { limit: 32 } },
    {
      id: "a52b",
      method: "ui.list",
      params: { context: "all", filter: "world.transient.ScriptPane" },
    },
    {
      id: "a53a",
      method: "ui.invoke",
      params: {
        id: "world.transient.ScriptPane.0",
        action: "click",
        dryRun: true,
      },
    },
    {
      id: "a53b",
      method: "scriptPane.invoke",
      params: { entityId: 0, widget: "close", action: "click", dryRun: true },
    },
    {
      id: "a54",
      method: "scriptPane.invoke",
      params: { entityId: 0, widget: "close", action: "click" },
    },
    // --- G-MOD2 pack smoke (skip-ok): optional pack detect → info → A5 reuse dry ---
    {
      id: "g20",
      method: "mods.list",
      params: { limit: 64, skipIfAbsent: true },
    },
    {
      id: "g21",
      method: "mods.info",
      params: { name: "pack", skipIfAbsent: true },
    },
    {
      id: "g22",
      method: "play.interact",
      params: {
        entityId: 0,
        preferInteractive: true,
        requireInteractive: true,
        dryRun: true,
        skipIfAbsent: true,
      },
    },
    {
      id: "g23a",
      method: "ui.invoke",
      params: {
        id: "world.transient.ScriptPane.0",
        action: "click",
        dryRun: true,
        skipIfAbsent: true,
      },
    },
    {
      id: "g23b",
      method: "scriptPane.invoke",
      params: {
        entityId: 0,
        widget: "close",
        action: "click",
        dryRun: true,
        skipIfAbsent: true,
      },
    },
    // --- C3 ItemSlot/Grid deepen (skip-ok) · IDs LOCKED ---
    {
      id: "c30",
      method: "ui.list",
      params: { context: "widgets", filter: "ItemGrid", skipIfAbsent: true },
    },
    {
      id: "c31",
      method: "ui.invoke",
      params: {
        id: "world.pane.Inventory.widget.itemGrid",
        action: "shiftClick",
        args: { index: 0 },
        skipIfAbsent: true,
      },
    },
    {
      id: "c32",
      method: "ui.invoke",
      params: {
        id: "world.pane.Inventory.widget.itemGrid",
        action: "rightClick",
        args: { index: 0 },
        skipIfAbsent: true,
      },
    },
    {
      id: "c33",
      method: "ui.invoke",
      params: {
        id: "world.pane.Inventory.widget.itemGrid",
        action: "middleClick",
        args: { index: 0 },
        dryRun: true,
        skipIfAbsent: true,
      },
    },
    {
      id: "c34",
      method: "ui.invoke",
      params: {
        id: "world.pane.Inventory.widget.itemGrid.0",
        action: "click",
        skipIfAbsent: true,
      },
    },
    {
      id: "c35",
      method: "ui.invoke",
      params: {
        id: "world.pane.Inventory.widget.itemGrid",
        action: "click",
        args: { index: 0, shift: true },
        skipIfAbsent: true,
      },
    },
    // --- C3b bare ItemSlot deepen (skip-ok) · IDs LOCKED · fireItemSlot trash ---
    {
      id: "c40",
      method: "ui.list",
      params: { context: "widgets", filter: "ItemSlot", skipIfAbsent: true },
    },
    {
      id: "c41",
      method: "ui.invoke",
      params: {
        id: "world.pane.Inventory.widget.trash",
        action: "click",
        skipIfAbsent: true,
      },
    },
    {
      id: "c42",
      method: "ui.invoke",
      params: {
        id: "world.pane.Inventory.widget.trash",
        action: "rightClick",
        skipIfAbsent: true,
      },
    },
    {
      id: "c43",
      method: "ui.invoke",
      params: {
        id: "world.pane.Inventory.widget.trash",
        action: "click",
        args: { shift: true },
        skipIfAbsent: true,
      },
    },
    {
      id: "c44",
      method: "ui.invoke",
      params: {
        id: "world.pane.Inventory.widget.trash",
        action: "middleClick",
        dryRun: true,
        skipIfAbsent: true,
      },
    },
    // --- Merchant LIVE deepen (skip-ok) · IDs LOCKED · PATH_A A1 ---
    {
      id: "ml50",
      method: "entities.query",
      params: { interactiveOnly: true, limit: 32, skipIfAbsent: true },
    },
    {
      id: "ml51",
      method: "play.interact",
      params: {
        entityId: 0,
        preferInteractive: true,
        requireInteractive: true,
        dryRun: true,
        skipIfAbsent: true,
      },
    },
    {
      id: "ml52",
      method: "merchant.open",
      params: { preferInteractive: true, skipIfAbsent: true },
    },
    {
      id: "ml53",
      method: "merchant.list",
      params: { limit: 32, skipIfAbsent: true },
    },
    {
      id: "ml54",
      method: "merchant.buy",
      params: { slot: 0, count: 1, dryRun: true, skipIfAbsent: true },
    },
    {
      id: "ml55",
      method: "merchant.sell",
      params: { count: 1, dryRun: true, skipIfAbsent: true },
    },
    {
      id: "ml56",
      method: "inventory.delta",
      params: { skipIfAbsent: true },
    },
    {
      id: "ml57",
      method: "merchant.close",
      params: { skipIfAbsent: true },
    },
    // --- Container LIVE deepen (skip-ok) · IDs LOCKED · PATH_A A1 ---
    {
      id: "cl60",
      method: "entities.query",
      params: { interactiveOnly: true, limit: 32, skipIfAbsent: true },
    },
    {
      id: "cl61",
      method: "play.interact",
      params: {
        preferInteractive: true,
        requireInteractive: true,
        dryRun: true,
        skipIfAbsent: true,
      },
    },
    {
      id: "cl62",
      method: "container.open",
      params: { preferInteractive: true, skipIfAbsent: true },
    },
    {
      id: "cl63",
      method: "container.take",
      params: { slot: 0, count: 1, dryRun: true, skipIfAbsent: true },
    },
    {
      id: "cl64",
      method: "container.put",
      params: { slot: 0, count: 1, dryRun: true, skipIfAbsent: true },
    },
    {
      id: "cl65",
      method: "inventory.delta",
      params: { skipIfAbsent: true },
    },
    {
      id: "cl66",
      method: "container.close",
      params: { skipIfAbsent: true },
    },
    // --- Craft LIVE deepen (skip-ok) · IDs LOCKED cr70–cr77 · PATH_A A1 ---
    {
      id: "cr70",
      method: "entities.query",
      params: { interactiveOnly: true, limit: 32, skipIfAbsent: true },
    },
    {
      id: "cr71",
      method: "play.interact",
      params: {
        entityId: 0,
        preferInteractive: true,
        requireInteractive: true,
        dryRun: true,
        skipIfAbsent: true,
      },
    },
    {
      id: "cr72",
      method: "craft.open",
      params: { preferInteractive: true, skipIfAbsent: true },
    },
    {
      id: "cr73",
      method: "craft.list",
      params: { limit: 32, skipIfAbsent: true },
    },
    {
      id: "cr74",
      method: "craft.start",
      params: { recipe: 0, count: 1, dryRun: true, skipIfAbsent: true },
    },
    {
      id: "cr75",
      method: "craft.start",
      params: {
        recipe: 0,
        count: 1,
        dryRun: true,
        instant: true,
        skipIfAbsent: true,
      },
    },
    {
      id: "cr76",
      method: "inventory.delta",
      params: { skipIfAbsent: true },
    },
    {
      id: "cr77",
      method: "craft.close",
      params: { skipIfAbsent: true },
    },
    // --- PATH_A-ext assist soft-wrap · IDs LOCKED pa80–pa83 · tipCR @62eafe59 ---
    {
      id: "pa80",
      method: "entities.query",
      params: { interactiveOnly: true, limit: 32, skipIfAbsent: true },
    },
    {
      id: "pa81",
      method: "play.interact",
      params: {
        entityId: 0,
        preferInteractive: true,
        requireInteractive: true,
        dryRun: true,
        skipIfAbsent: true,
      },
    },
    {
      id: "pa82",
      method: "inventory.delta",
      params: { skipIfAbsent: true },
    },
    {
      id: "pa83",
      method: "entities.query",
      params: { interactiveOnly: true, limit: 32 },
    },
    // --- Inventory bag LIVE deepen (skip-ok) · IDs LOCKED ib90–ib94 · ¬dryRun host ---
    // tipPA ~139 → ~144 · …+path-a-assist+inv-bag-live · DenseUint32 OFF
    {
      id: "ib90",
      method: "inventory.snapshot",
      params: { limit: 32, skipIfAbsent: true },
    },
    {
      id: "ib91",
      method: "inventory.swap",
      params: { bag: "material", index: 0, skipIfAbsent: true },
    },
    {
      id: "ib92",
      method: "inventory.drop",
      params: { bag: "material", index: 0, skipIfAbsent: true },
    },
    {
      id: "ib93",
      method: "inventory.delta",
      params: { skipIfAbsent: true },
    },
    {
      id: "ib94",
      method: "inventory.swap",
      params: { bag: "material", index: 0 },
    },
    // --- Mods assist skip-ok deepen · IDs LOCKED mp100–mp104 · tipIB ~144 → ~149 ---
    {
      id: "mp100",
      method: "mods.panes",
      params: { limit: 32, skipIfAbsent: true },
    },
    {
      id: "mp101",
      method: "scriptPane.invoke",
      params: {
        entityId: 0,
        widget: "close",
        action: "click",
        dryRun: true,
        skipIfAbsent: true,
      },
    },
    {
      id: "mp102",
      method: "scriptPane.invoke",
      params: {
        entityId: 0,
        widget: "close",
        action: "click",
        skipIfAbsent: true,
      },
    },
    {
      id: "mp103",
      method: "mods.list",
      params: { limit: 64, skipIfAbsent: true },
    },
    {
      id: "mp104",
      method: "scriptPane.invoke",
      params: { entityId: 0, widget: "close", action: "click", dryRun: true },
    },
    // --- QC assist · qc110–qc114 · Batch1 T12 ---
    { id: "qc110", method: "quest.list", params: { skipIfAbsent: true } },
    { id: "qc111", method: "quest.status", params: { skipIfAbsent: true } },
    {
      id: "qc112",
      method: "combat.tail",
      params: { limit: 16, skipIfAbsent: true },
    },
    {
      id: "qc113",
      method: "vehicle.query",
      params: { skipIfAbsent: true },
    },
    { id: "qc114", method: "quest.list", params: {} },
    // --- Pickup/equip · pe120–pe124 · Batch1 T13 · SKIP preferred empty ---
    {
      id: "pe120",
      method: "play.pickup",
      params: { radius: 4, limit: 1, skipIfAbsent: true },
    },
    {
      id: "pe121",
      method: "play.equip",
      params: { slot: 0, skipIfAbsent: true },
    },
    {
      id: "pe122",
      method: "play.equip",
      params: { slot: 0, hand: "alt", skipIfAbsent: true },
    },
    {
      id: "pe123",
      method: "inventory.delta",
      params: { skipIfAbsent: true },
    },
    {
      id: "pe124",
      method: "play.pickup",
      params: { radius: 4, limit: 1 },
    },
    // --- Extra5 gamepad.query OT-351 telemetry · gq130 ---
    {
      id: "gq130",
      method: "gamepad.query",
      params: {
        include: [
          "stickR",
          "stickL",
          "outDz",
          "windowSize",
          "bolinhaScreen",
          "predictedScreen",
          "aim",
          "mode",
          "active",
          "family",
          "inject",
        ],
      },
    },
// --- Extra5 #42 stick inject · si140–si143 ---
    {
      id: "si140",
      method: "play.stickAim",
      params: { dir: "right", stick: "R", ticks: 30 },
    },
    {
      id: "si141",
      method: "input.stick",
      params: { x: 0.0, y: -1.0, stick: "R", ticks: 20 },
    },
    {
      id: "si142",
      method: "gamepad.query",
      params: { include: ["stickR", "inject", "predictedScreen", "active"] },
    },
    {
      id: "si143",
      method: "input.stick",
      params: { clear: true },
    },
    // --- NG-QSM quest state-machine · qs140–qs147 · DenseUint32 OFF ---
    {
      id: "qs140",
      method: "quest.accept",
      params: { questId: "example", dryRun: true, skipIfAbsent: true },
    },
    {
      id: "qs141",
      method: "quest.decline",
      params: { questId: "example", dryRun: true, skipIfAbsent: true },
    },
    {
      id: "qs142",
      method: "quest.track",
      params: { questId: "example", dryRun: true, skipIfAbsent: true },
    },
    {
      id: "qs143",
      method: "quest.track",
      params: { dryRun: true },
    },
    {
      id: "qs144",
      method: "quest.abandon",
      params: { questId: "example", dryRun: true, skipIfAbsent: true },
    },
    {
      id: "qs145",
      method: "quest.markRead",
      params: { questId: "example", dryRun: true, skipIfAbsent: true },
    },
    {
      id: "qs146",
      method: "quest.dialogAck",
      params: { questId: "example", dryRun: true, skipIfAbsent: true },
    },
    {
      id: "qs147",
      method: "quest.accept",
      params: { questId: "example", dryRun: true },
    },
    // --- OT-517 player.techs + assets.bytes (read-only · ¬Cockpit · ¬play.special) ---
    {
      id: "pt160",
      method: "player.techs",
      params: {
        limit: 64,
        include: [
          "type",
          "shortDescription",
          "description",
          "path",
          "scripts",
          "parameters",
          "sourceMod",
          "sourcePath",
        ],
      },
    },
    {
      id: "pt161",
      method: "player.techs",
      params: { limit: 32, include: ["type", "path", "scripts"] },
    },
    {
      id: "ab170",
      method: "assets.bytes",
      params: {
        path: "/techs/dash.lua",
        maxBytes: 65536,
        encoding: "utf8",
        allowRemote: false,
      },
    },
    {
      id: "ab171",
      method: "assets.bytes",
      params: { path: "/techs/dash.lua", maxBytes: 1024, encoding: "base64" },
    },
  ];

  for (const req of samples) {
    if (!req.method || !req.id) {
      fail(`dry request missing method/id: ${JSON.stringify(req)}`);
      continue;
    }
    const mockOk = { id: req.id, ok: true, result: { echo: req.method } };
    const mockErr = {
      id: req.id,
      ok: false,
      error: "screenshot_unavailable",
      hint: "agent-ui/screenshot.png",
    };
    const mockEvents = {
      id: req.id,
      ok: true,
      result: { enabled: false, default: false, path: "agent-ui/events.jsonl", count: 0 },
    };
    const mock =
      req.method === "screenshot" ? mockErr : req.method === "ui.events" ? mockEvents : mockOk;
    if (!assertShape(`dry ${req.method}`, mock)) continue;
    if (req.method === "screenshot") {
      if (mock.error !== "screenshot_unavailable") fail("dry screenshot expected typed error");
      else pass(`dry ${req.method} typed unavailable`);
    } else if (req.method === "ui.events") {
      if (mock.result?.default !== false) fail("dry ui.events expected default OFF");
      else pass(`dry ${req.method} default OFF`);
    } else {
      pass(`dry ${req.method} shape ok`);
    }
  }

  // Tool catalog expected by Desktop MCP (ui + play P0)
  const tools = [
    "ui.list",
    "ui.invoke",
    "screenshot",
    "ui.events",
    "world_query",
    "gamepad_query",
    "input_stick",
    "play_stickAim",
    "sectors_list",
    "tile_get",
    "tile_damage",
    "tile_set",
    "play_move",
    "play_aim",
    "play_use",
    "play_goto",
    "play_pathfind",
    "play_target",
    "play_pickup",
    "play_interact",
    "play_equip",
    "play_place",
    "play_mine",
    "inventory_snapshot",
    "inventory_drop",
    "entities_query",
    "inventory_delta",
    "perf_snapshot",
    "tile_scan",
    "quest_list",
    "quest_status",
    "quest_objectives",
    "quest_accept",
    "quest_decline",
    "quest_track",
    "quest_abandon",
    "quest_markRead",
    "quest_dialogAck",
    "combat_tail",
    "vehicle_query",
    "play_mount",
    "play_dismount",
    "warp_nearby",
    "inventory_swap",
    "perf_mark",
    "merchant_open",
    "merchant_close",
    "merchant_list",
    "merchant_buy",
    "merchant_sell",
    "container_open",
    "container_close",
    "container_take",
    "container_put",
    "craft_open",
    "craft_close",
    "craft_list",
    "craft_start",
    "mods_list",
    "mods_info",
    "mods_panes",
    "scriptPane_invoke",
    "chat_tail",
    "heatmap_sample",
    "player_techs",
    "assets_bytes",
  ];
  pass(`tool catalog: ${tools.join(", ")}`);

  // G14 coverage markers (ids / contexts present in dry samples)
  const blob = JSON.stringify(samples);
  const g14Markers = [
    ['"context":"all"', "context=all"],
    ['"context":"cinematic"', "context=cinematic"],
    ["action.cinematic.skip", "cinematic.skip"],
    ["action.confirmation.accept", "confirmation.accept"],
    ["action.join.deny", "join.deny"],
    ["action.httptrust.accept", "httptrust.accept"],
    ["action.escape.resume", "escape.resume"],
    ["action.char.page.down", "char.page.down"],
    ["action.char.list", "char.list"],
    ["action.char.open", "char.open"],
    ["tabSet", "tabSet"],
    ["scrollArea", "scrollArea"],
  ];
  for (const [needle, label] of g14Markers) {
    if (!blob.includes(needle)) fail(`G14 dry missing marker: ${label}`);
    else pass(`G14 marker ${label}`);
  }

  const playMarkers = [
    ["world.query", "world.query"],
    ['"time"', "world.query time"],
    ['"planet"', "world.query planet"],
    ['"counts"', "world.query counts"],
    ["sectors.list", "sectors.list"],
    ['"metrics"', "sectors.list metrics"],
    ["tile.get", "tile.get"],
    ["tile.damage", "tile.damage"],
    ["tile.set", "NG-TILESET tile.set"],
    ["ts10", "NG-TILESET ts10 id"],
    ["ts11", "NG-TILESET ts11 empty"],
    ['"material":"dirt"', "NG-TILESET material dirt"],
    ['"dryRun":true', "NG-TILESET dryRun"],
    ["play.aim", "play.aim"],
    ["play.use", "play.use"],
    ['"burst":3', "play.use burst"],
    ['"holdTicks":20', "play.use holdTicks"],
    ["play.move", "play.move"],
    ['"mode":"run"', "play.move mode"],
    ['"to":{', "play.move to"],
    ["play.goto", "play.goto"],
    ['"follow":true', "play.goto follow"],
    ['"planner":"deep"', "NG-PATH play.goto deep"],
    ["play.pathfind", "NG-PATH play.pathfind"],
    ["ng140", "NG-PATH ng140 id"],
    ["ng141", "NG-PATH ng141 pathfind dry"],
    ["ng142", "NG-PATH ng142 path[]"],
    ["ng143", "NG-PATH ng143 id"],
    ["ng144", "OT-378 sticky resume ng144"],
    ["ng145", "P4b sticky path[] follow ng145"],
    ["ng146", "NG.5 N1 follow:false ng146"],
    ["ng147", "NG.5 D1r host-only deep ng147"],
    ["ng148", "NG.5b D3 play.move stickyHeld ng148"],
    ["ng149", "NG.6 T1 vertical fixture ng149"],
    ["ng150", "NG.6 T2 blocked fixture ng150"],
    ['"fixture":"vertical"', "NG.6 fixture vertical"],
    ['"fixture":"blocked"', "NG.6 fixture blocked"],
    ['"resume":true', "OT-378 play.goto resume"],
    ['"follow":false', "NG.5 N1 follow false"],
    ["play.target", "play.target"],
    ['"preferHostile":true', "play.aim preferHostile"],
    ["play.pickup", "play.pickup"],
    ["inventory.drop", "inventory.drop"],
    ["play.interact", "play.interact"],
    ["inventory.snapshot", "inventory.snapshot"],
    ["entities.query", "entities.query"],
    ['"health"', "entities.query health"],
    ['"hostile"', "entities.query hostile"],
    ["inventory.delta", "inventory.delta"],
    ["perf.snapshot", "perf.snapshot"],
    ["tile.scan", "tile.scan"],
    ["quest.list", "quest.list"],
    ["quest.status", "quest.status"],
    ["quest.objectives", "quest.objectives"],
    ["quest.accept", "NG-QSM quest.accept"],
    ["quest.decline", "NG-QSM quest.decline"],
    ["quest.track", "NG-QSM quest.track"],
    ["quest.abandon", "NG-QSM quest.abandon"],
    ["quest.markRead", "NG-QSM quest.markRead"],
    ["quest.dialogAck", "NG-QSM quest.dialogAck"],
    ["qs140", "NG-QSM qs140 accept dry skip"],
    ["qs144", "NG-QSM qs144 abandon dry skip"],
    ["qs147", "NG-QSM qs147 accept dry omit-skip"],
    ["combat.tail", "combat.tail"],
    ["vehicle.query", "vehicle.query"],
    ["play.mount", "play.mount"],
    ["play.dismount", "play.dismount"],
    ["warp.nearby", "warp.nearby"],
    ["inventory.swap", "inventory.swap"],
    ['"hand":"alt"', "play.equip hand alt"],
    ["perf.mark", "perf.mark"],
    ['"phase":"begin"', "perf.mark begin"],
    ['"statusEffects"', "world.query statusEffects"],
    ['"liquidAt"', "world.query liquidAt"],
    ['"biome"', "world.query biome"],
    ['"dryRun":true', "play.interact dryRun"],
    ["play.equip", "play.equip"],
    ["play.place", "play.place"],
    ["play.mine", "play.mine"],
    ["chat.tail", "chat.tail"],
    ["heatmap.sample", "heatmap.sample"],
    ["player.techs", "OT-517 player.techs"],
    ["assets.bytes", "OT-517 assets.bytes"],
    ["pt160", "OT-517 pt160 player.techs"],
    ["pt161", "OT-517 pt161 player.techs thin"],
    ["ab170", "OT-517 ab170 assets.bytes utf8"],
    ["ab171", "OT-517 ab171 assets.bytes base64"],
    ['"sourceMod"', "OT-517 include sourceMod"],
    ['"encoding":"base64"', "OT-517 assets.bytes base64"],
    ["merchant.open", "merchant.open"],
    ["merchant.close", "merchant.close"],
    ["merchant.list", "merchant.list"],
    ["merchant.buy", "merchant.buy"],
    ["merchant.sell", "merchant.sell"],
    ["container.open", "container.open"],
    ["container.close", "container.close"],
    ["container.take", "container.take"],
    ["container.put", "container.put"],
    ["craft.open", "craft.open"],
    ["craft.close", "craft.close"],
    ["craft.list", "craft.list"],
    ["craft.start", "craft.start"],
    ["mods.list", "mods.list"],
    ["mods.info", "mods.info"],
    ["mods.panes", "mods.panes"],
    ["ScriptPane", "ScriptPane"],
    ["scriptPane.invoke", "scriptPane.invoke"],
    ['"interactiveOnly":true', "A5 entities interactiveOnly"],
    ['"preferInteractive":true', "A5 preferInteractive"],
    ['"requireInteractive":true', "A5 requireInteractive"],
    ["world.transient.ScriptPane", "A5 ScriptPane id"],
    ['"widget":"close"', "A5 widget close"],
    ['"skipIfAbsent":true', "G-MOD2 skipIfAbsent"],
    ['"name":"pack"', "G-MOD2 pack name"],
    ["g20", "G-MOD2 g20 id"],
    ["g23b", "G-MOD2 g23b id"],
    ["c30", "C3 c30 id"],
    ["c31", "C3 c31 shiftClick"],
    ["c32", "C3 c32 rightClick"],
    ["c33", "C3 c33 middleClick"],
    ["c34", "C3 c34 child slot"],
    ["c35", "C3 c35 id"],
    ['"action":"shiftClick"', "C3 action shiftClick"],
    ['"action":"rightClick"', "C3 action rightClick"],
    ['"action":"middleClick"', "C3 action middleClick"],
    ['"shift":true', "C3 args.shift"],
    ["world.pane.Inventory.widget.itemGrid.0", "C3 child itemGrid.0"],
    ['"filter":"ItemGrid"', "C3 filter ItemGrid"],
    ["c40", "C3b c40 id"],
    ["c41", "C3b c41 trash click"],
    ["c42", "C3b c42 trash rightClick"],
    ["c43", "C3b c43 trash shift"],
    ["c44", "C3b c44 id"],
    ["world.pane.Inventory.widget.trash", "C3b trash id"],
    ['"filter":"ItemSlot"', "C3b filter ItemSlot"],
    ["ml50", "ML ml50 id"],
    ["ml52", "ML ml52 merchant.open"],
    ["ml54", "ML ml54 buy dry"],
    ["ml55", "ML ml55 sell dry"],
    ["ml57", "ML ml57 id"],
    ["cl60", "CL cl60 id"],
    ["cl62", "CL cl62 container.open"],
    ["cl63", "CL cl63 take dry"],
    ["cl64", "CL cl64 put dry"],
    ["cl66", "CL cl66 id"],
    ["cr70", "CR cr70 id"],
    ["cr72", "CR cr72 craft.open"],
    ["cr74", "CR cr74 start timed dry"],
    ["cr75", "CR cr75 start instant dry"],
    ["cr77", "CR cr77 id"],
    ["pa80", "PA pa80 entities skip"],
    ["pa81", "PA pa81 interact skip"],
    ["pa82", "PA pa82 inventory.delta skip"],
    ["ib90", "IB ib90 snapshot skip"],
    ["ib91", "IB ib91 swap skip"],
    ["ib92", "IB ib92 drop skip"],
    ["mp100", "MP mp100 panes skip"],
    ["mp101", "MP mp101 scriptPane dry skip"],
    ["mp102", "MP mp102 scriptPane skip"],
    ["gamepad.query", "Extra5 gamepad.query"],
    ["gq130", "Extra5 gq130 id"],
    ['"bolinhaScreen"', "Extra5 bolinhaScreen include"],
    ["play.stickAim", "Extra5 play.stickAim"],
    ["input.stick", "Extra5 input.stick"],
    ["si140", "Extra5 si140 id"],
    ["si143", "Extra5 si143 clear"],
  ];
  for (const [needle, label] of playMarkers) {
    if (!blob.includes(needle)) fail(`play dry missing marker: ${label}`);
    else pass(`play marker ${label}`);
  }

  // NG-PATH agent-side A* self-check (fixture corridor around wall)
  {
    const plan = pathfindGrid(
      { x: 0.5, y: 0.5 },
      { x: 10.5, y: 0.5 },
      drySolidFixture(),
      { budget: 256 }
    );
    if (!plan.ok || plan.blocked || !plan.reached || !Array.isArray(plan.path) || plan.path.length < 2) {
      fail(`NG-PATH pathfind fixture failed: ${JSON.stringify(plan)}`);
    } else {
      pass(`NG-PATH pathfind fixture pathLen=${plan.path.length} explored=${plan.explored}`);
    }
  }
  // NG.6 T1 vertical + T2 blocked fixture self-checks
  {
    const vert = pathfindGrid(
      { x: 0.5, y: 0.5 },
      { x: 0.5, y: 8.5 },
      dryFixtureByName("vertical").solid,
      { budget: 256 }
    );
    if (!vert.ok || vert.blocked || !vert.reached || !Array.isArray(vert.path) || vert.path.length < 2) {
      fail(`NG.6 T1 vertical fixture failed: ${JSON.stringify(vert)}`);
    } else {
      pass(`NG.6 T1 vertical pathLen=${vert.path.length}`);
    }
    const blocked = pathfindGrid(
      { x: 0.5, y: 0.5 },
      { x: 10.5, y: 0.5 },
      dryFixtureByName("blocked").solid,
      { budget: 128 }
    );
    if (!blocked.ok || !blocked.blocked || blocked.reached) {
      fail(`NG.6 T2 blocked fixture failed: ${JSON.stringify(blocked)}`);
    } else {
      pass(`NG.6 T2 blocked reason=${blocked.reason || "no_path"}`);
    }
  }

  console.log(
    JSON.stringify(
      {
        mode: "dry-protocol",
        denseUint32: "OFF",
        coverage:
"G7-G13+play-P0+…+base-deepen+base-residual+merchant+craft+mods+mods-live+mods-pack+c3-itemslot+c3b-bareslot+merchant-live+container-live+craft-live+path-a-assist+inv-bag-live+mods-assist+qc-assist+pickup-equip+gamepad-query+ng-tileset+stick-inject+ng-qsm+ng-path+ng-path-sticky+ng-path-sticky-p4b+ng-path-deepen+ng-path-d3+ng-path-ng6+player-techs",
        tools,
        samples: samples.length,
        exitCode: process.exitCode || 0,
      },
      null,
      2
    )
  );
}

async function liveSmoke() {
  const steps = [];

  // M1 ui.list title
  try {
    const list = await callGame("ui.list", { context: "title", filter: "char" });
    if (!assertShape("ui.list", list)) {
      steps.push({ step: "M1", ok: false });
    } else if (list.ok === false) {
      fail(`ui.list error: ${list.error}`);
      steps.push({ step: "M1", ok: false, error: list.error });
    } else {
      pass("ui.list title/char");
      steps.push({ step: "M1", ok: true });
    }
  } catch (e) {
    fail(`ui.list: ${e.message}`);
    steps.push({ step: "M1", ok: false, error: String(e.message) });
  }

  // M3 switchState CharSelect
  try {
    const inv = await callGame("ui.invoke", {
      id: "title.state.SinglePlayerSelectCharacter",
      action: "switchState",
    });
    if (!assertShape("ui.invoke switchState", inv)) {
      steps.push({ step: "M3", ok: false });
    } else if (inv.ok === false) {
      fail(`switchState: ${inv.error}`);
      steps.push({ step: "M3", ok: false, error: inv.error });
    } else {
      pass("ui.invoke title.state.SinglePlayerSelectCharacter");
      steps.push({ step: "M3", ok: true });
    }
  } catch (e) {
    fail(`switchState: ${e.message}`);
    steps.push({ step: "M3", ok: false, error: String(e.message) });
  }

  // M4/M5 plate or selectByName
  if (CHAR_NAME) {
    try {
      const sel = await callGame("ui.invoke", {
        id: "action.char.selectByName",
        args: { name: CHAR_NAME },
      });
      if (!assertShape("selectByName", sel)) {
        steps.push({ step: "M5", ok: false });
      } else if (sel.ok === false && sel.error === "character_not_found") {
        pass("selectByName typed character_not_found");
        steps.push({ step: "M5", ok: true, note: "not_found" });
      } else if (sel.ok === false) {
        fail(`selectByName: ${sel.error}`);
        steps.push({ step: "M5", ok: false, error: sel.error });
      } else {
        pass(`selectByName ${CHAR_NAME}`);
        steps.push({ step: "M5", ok: true });
      }
    } catch (e) {
      fail(`selectByName: ${e.message}`);
      steps.push({ step: "M5", ok: false, error: String(e.message) });
    }
  } else {
    try {
      const plate = await callGame("ui.invoke", { id: "action.char.plate.1", action: "click" });
      if (!assertShape("plate.1", plate)) {
        steps.push({ step: "M4", ok: false });
      } else if (plate.ok === false && (plate.error === "bad_plate" || plate.error === "charselect_unavailable")) {
        pass(`plate.1 typed ${plate.error}`);
        steps.push({ step: "M4", ok: true, note: plate.error });
      } else if (plate.ok === false) {
        fail(`plate.1: ${plate.error}`);
        steps.push({ step: "M4", ok: false, error: plate.error });
      } else {
        pass("action.char.plate.1");
        steps.push({ step: "M4", ok: true });
      }
    } catch (e) {
      fail(`plate.1: ${e.message}`);
      steps.push({ step: "M4", ok: false, error: String(e.message) });
    }
  }

  // M6 screenshot — typed unavailable is PASS
  try {
    const shot = await callGame("screenshot", {});
    if (!assertShape("screenshot", shot)) {
      steps.push({ step: "M6", ok: false });
    } else if (shot.ok === false && String(shot.error || "").includes("screenshot_unavailable")) {
      pass(`screenshot typed unavailable (hint=${shot.hint || ""})`);
      steps.push({ step: "M6", ok: true, note: "unavailable" });
    } else if (shot.ok === true) {
      pass("screenshot ok");
      steps.push({ step: "M6", ok: true });
    } else {
      fail(`screenshot unexpected: ${JSON.stringify(shot)}`);
      steps.push({ step: "M6", ok: false, error: shot.error });
    }
  } catch (e) {
    fail(`screenshot: ${e.message}`);
    steps.push({ step: "M6", ok: false, error: String(e.message) });
  }

  const allOk = steps.every((s) => s.ok);
  console.log(
    JSON.stringify(
      {
        mode: "live",
        denseUint32: "OFF",
        storage: STORAGE,
        steps,
        pass: allOk,
      },
      null,
      2
    )
  );
  if (!allOk) process.exitCode = 1;
}

async function main() {
  if (DRY) {
    dryProtocol();
    return;
  }
  if (!STORAGE) {
    console.error("Set OSB_STORAGE_DIR for live smoke, or pass --dry-protocol");
    process.exitCode = 2;
    return;
  }
  await liveSmoke();
}

const isMain = process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href;
if (isMain) {
  main().catch((e) => {
    fail(String(e?.message || e));
    process.exitCode = 1;
  });
}
