#!/usr/bin/env node
/**
 * Extra4 Agent Play — perf harness (T0–T14 + residual combat/vehicle/warp).
 * Live: requires OSB_STORAGE_DIR + running client (ORDER Desktop tip-9524ffbb).
 * Dry: node perf-harness.mjs --dry  (validates scenario file + shapes).
 *
 * DenseUint32 OFF · zero-mouse · ¬force Extra1 / WorldPerformanceOverlay ON.
 * Merchant/mods FINAL (após residual).
 */
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const STORAGE = process.env.OSB_STORAGE_DIR || "";
const TIMEOUT_MS = Number(process.env.OSB_AGENT_UI_TIMEOUT_MS || 5000);
const DRY = process.argv.includes("--dry");
const SCENARIO =
  process.env.OSB_PERF_SCENARIO || path.join(__dirname, "perf-scenarios.json");

function fail(msg) {
  console.error(`FAIL: ${msg}`);
  process.exitCode = 1;
}
function pass(msg) {
  console.log(`PASS: ${msg}`);
}
function sleep(ms) {
  return new Promise((r) => setTimeout(r, ms));
}

function bridgeDir() {
  if (!STORAGE) throw new Error("OSB_STORAGE_DIR required for live harness");
  const dir = path.join(STORAGE, "agent-ui");
  fs.mkdirSync(dir, { recursive: true });
  return dir;
}

async function callGame(method, params = {}) {
  const dir = bridgeDir();
  const reqPath = path.join(dir, "request.json");
  const resPath = path.join(dir, "response.json");
  const id = `perf-${Date.now()}`;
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
  throw new Error(`timeout waiting for ${method}`);
}

function loadScenario() {
  const raw = fs.readFileSync(SCENARIO, "utf8");
  return JSON.parse(raw);
}

function getPath(obj, dotted) {
  return dotted.split(".").reduce((a, k) => (a == null ? undefined : a[k]), obj);
}

async function runDry(scenario) {
  if (!scenario?.steps?.length) {
    fail("scenario missing steps");
    return;
  }
  pass(`scenario ${scenario.id} steps=${scenario.steps.length}`);
  if (scenario.zeroMouse !== true) fail("zeroMouse must be true");
  else pass("zeroMouse");
  if (scenario.denseUint32 !== "OFF") fail("denseUint32 must be OFF");
  else pass("DenseUint32 OFF");
  const methods = scenario.steps.filter((s) => s.method).map((s) => s.method);
  for (const m of [
    "perf.snapshot",
    "world.query",
    "sectors.list",
    "play.move",
    "heatmap.sample",
    "play.goto",
    "entities.query",
    "play.use",
    "tile.scan",
    "quest.list",
    "play.target",
    "inventory.drop",
    "play.pickup",
    "quest.objectives",
    "combat.tail",
    "vehicle.query",
    "warp.nearby",
    "perf.mark",
  ]) {
    if (!methods.includes(m)) fail(`missing step method ${m}`);
    else pass(`has ${m}`);
  }
  console.log(
    JSON.stringify(
      {
        mode: "dry",
        harness: scenario.id,
        cwdPin: scenario.cwdPin,
        steps: scenario.steps.length,
        exitCode: process.exitCode || 0,
      },
      null,
      2
    )
  );
}

async function runLive(scenario) {
  const report = {
    harness: scenario.id,
    cwdPin: scenario.cwdPin,
    zeroMouse: true,
    denseUint32: "OFF",
    steps: [],
  };
  let baseline = null;
  for (const step of scenario.steps) {
    if (step.phase === "dry") {
      report.steps.push({ id: step.id, ok: true, phase: "dry", note: step.note });
      pass(`${step.id} dry phase (skip live)`);
      continue;
    }
    if (!step.method) continue;
    let params = structuredClone(step.params || {});
    // Resolve $tile* / $goto* / $scan* from world.query if present
    const blob = JSON.stringify(params);
    if (/\$tile|\$goto|\$scan/.test(blob)) {
      try {
        const q = await callGame("world.query", { include: ["player", "aim"] });
        const aim = q?.result?.aim || q?.result?.player?.pos;
        if (aim) {
          const tx = Math.floor(aim.x);
          const ty = Math.floor(aim.y);
          const repl = (v) => {
            if (typeof v !== "string") return v;
            return (
              {
                $tileX: tx,
                $tileY: ty,
                $gotoX: aim.x + 8,
                $gotoY: aim.y,
                $scanX0: tx - 4,
                $scanY0: ty - 2,
                $scanX1: tx + 8,
                $scanY1: ty + 4,
              }[v] ?? v
            );
          };
          const walk = (obj) => {
            if (Array.isArray(obj)) return obj.map(walk);
            if (obj && typeof obj === "object") {
              const out = {};
              for (const [k, v] of Object.entries(obj)) out[k] = walk(v);
              return out;
            }
            return repl(obj);
          };
          params = walk(params);
        }
      } catch (e) {
        if (step.optional) {
          report.steps.push({ id: step.id, ok: true, skipped: true, note: String(e.message) });
          continue;
        }
        fail(`${step.id}: ${e.message}`);
        report.steps.push({ id: step.id, ok: false, error: String(e.message) });
        continue;
      }
    }
    const repeat = step.repeat || 1;
    let last = null;
    let ok = true;
    let err = null;
    for (let i = 0; i < repeat; i++) {
      try {
        last = await callGame(step.method, params);
        if (last?.ok === false && !step.accept) {
          ok = false;
          err = last.error;
          break;
        }
      } catch (e) {
        if (step.optional) {
          ok = true;
          err = `skipped: ${e.message}`;
          break;
        }
        ok = false;
        err = e.message;
        break;
      }
    }
    if (step.id === "T0" && last?.ok) {
      baseline = last.result;
      const fps = last.result?.client?.renderFps ?? 0;
      const sectors = last.result?.world?.loadedSectors ?? 0;
      const ents = last.result?.counts?.entities ?? 0;
      if (!(fps > 0 && sectors >= 1 && ents >= 1)) {
        ok = false;
        err = `T0 assert fail fps=${fps} sectors=${sectors} ents=${ents}`;
      }
    }
    if (step.id === "T2" && last?.ok && baseline && step.compareDelta) {
      const delta = {};
      for (const k of step.compareDelta) {
        delta[k] = {
          before: getPath(baseline, k.replace(/^client\./, "client.").replace(/^counts\./, "counts.").replace(/^world\./, "world.")),
          after: getPath(last.result, k),
        };
      }
      report.steps.push({ id: step.id, ok, delta, result: last?.result });
      if (ok) pass(`${step.id} delta logged`);
      else fail(`${step.id}: ${err}`);
      continue;
    }
    if (step.id === "T3" && last) {
      const status = last.result?.status;
      const accepted =
        last.ok === false
          ? false
          : !step.accept ||
            step.accept.includes(status) ||
            (status !== "heatmap_off" && Array.isArray(last.result?.cells));
      ok = !!accepted || last.ok === true;
    }
    if (step.id === "T4" && last?.ok) {
      // overlay null/omit when OFF is OK
      ok = true;
    }
    report.steps.push({
      id: step.id,
      ok,
      error: err || undefined,
      status: last?.result?.status,
    });
    if (ok) pass(`${step.id} ${step.method}`);
    else fail(`${step.id}: ${err || "assert"}`);
  }
  report.verdict = process.exitCode ? "FAIL" : "PASS";
  console.log(JSON.stringify(report, null, 2));
}

const scenario = loadScenario();
if (DRY) await runDry(scenario);
else await runLive(scenario);
process.exit(process.exitCode || 0);
