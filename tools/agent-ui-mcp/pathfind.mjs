/**
 * NG-PATH — agent-side grid pathfind for play.goto deep (DenseUint32 OFF).
 * Pure JS A* on collision cells from tile.scan (¬tile.set · ¬PlatformerA*).
 */

const DEFAULT_BUDGET = 256;
const MAX_BUDGET = 2048;

function key(x, y) {
  return `${x},${y}`;
}

function chebyshev(ax, ay, bx, by) {
  return Math.max(Math.abs(ax - bx), Math.abs(ay - by));
}

/**
 * @param {{x:number,y:number}} from
 * @param {{x:number,y:number}} to
 * @param {Iterable<{x:number,y:number,collision?:string,loaded?:boolean}>|Set<string>} solidsOrCells
 * @param {{budget?:number, allowDiagonal?:boolean}} [opts]
 */
export function pathfindGrid(from, to, solidsOrCells, opts = {}) {
  const budget = Math.max(1, Math.min(MAX_BUDGET, opts.budget ?? DEFAULT_BUDGET));
  const allowDiagonal = opts.allowDiagonal !== false;
  const solid = new Set();
  if (solidsOrCells instanceof Set) {
    for (const k of solidsOrCells) solid.add(k);
  } else {
    for (const c of solidsOrCells || []) {
      if (!c) continue;
      const coll = c.collision;
      if (coll === "solid" || coll === true) solid.add(key(Math.floor(c.x), Math.floor(c.y)));
    }
  }

  const sx = Math.floor(from.x);
  const sy = Math.floor(from.y);
  const gx = Math.floor(to.x);
  const gy = Math.floor(to.y);

  if (sx === gx && sy === gy) {
    return {
      ok: true,
      path: [{ x: to.x, y: to.y }],
      reached: true,
      blocked: false,
      explored: 0,
      planner: "deep",
      side: "agent",
    };
  }

  const open = [];
  const came = new Map();
  const gScore = new Map();
  const fScore = new Map();
  const startK = key(sx, sy);
  gScore.set(startK, 0);
  fScore.set(startK, chebyshev(sx, sy, gx, gy));
  open.push({ x: sx, y: sy, f: fScore.get(startK) });

  const dirs = allowDiagonal
    ? [
        [1, 0],
        [-1, 0],
        [0, 1],
        [0, -1],
        [1, 1],
        [1, -1],
        [-1, 1],
        [-1, -1],
      ]
    : [
        [1, 0],
        [-1, 0],
        [0, 1],
        [0, -1],
      ];

  let explored = 0;
  let found = null;

  while (open.length && explored < budget) {
    open.sort((a, b) => a.f - b.f);
    const cur = open.shift();
    const ck = key(cur.x, cur.y);
    explored++;
    if (cur.x === gx && cur.y === gy) {
      found = ck;
      break;
    }
    for (const [dx, dy] of dirs) {
      const nx = cur.x + dx;
      const ny = cur.y + dy;
      const nk = key(nx, ny);
      if (solid.has(nk)) continue;
      // corner-cut guard for diagonals
      if (dx !== 0 && dy !== 0) {
        if (solid.has(key(cur.x + dx, cur.y)) || solid.has(key(cur.x, cur.y + dy))) continue;
      }
      const step = dx !== 0 && dy !== 0 ? 1.414 : 1;
      const tentative = (gScore.get(ck) ?? Infinity) + step;
      if (tentative >= (gScore.get(nk) ?? Infinity)) continue;
      came.set(nk, ck);
      gScore.set(nk, tentative);
      const f = tentative + chebyshev(nx, ny, gx, gy);
      fScore.set(nk, f);
      if (!open.some((n) => n.x === nx && n.y === ny)) open.push({ x: nx, y: ny, f });
      else {
        const node = open.find((n) => n.x === nx && n.y === ny);
        if (node) node.f = f;
      }
    }
  }

  if (!found) {
    return {
      ok: true,
      path: [],
      reached: false,
      blocked: true,
      explored,
      planner: "deep",
      side: "agent",
      reason: explored >= budget ? "budget" : "no_path",
    };
  }

  const rev = [];
  let cursor = found;
  while (cursor && cursor !== startK) {
    const [x, y] = cursor.split(",").map(Number);
    rev.push({ x: x + 0.5, y: y + 0.5 });
    cursor = came.get(cursor);
  }
  rev.reverse();
  if (rev.length) {
    rev[rev.length - 1] = { x: to.x, y: to.y };
  } else {
    rev.push({ x: to.x, y: to.y });
  }

  return {
    ok: true,
    path: rev,
    reached: true,
    blocked: false,
    explored,
    planner: "deep",
    side: "agent",
    from: { x: from.x, y: from.y },
    to: { x: to.x, y: to.y },
  };
}

/** Dry fixture: open corridor with one wall stub. */
export function drySolidFixture() {
  const solid = new Set();
  // wall at x=5 from y=0..3 leaving gap at y=4
  for (let y = 0; y <= 3; y++) solid.add(key(5, y));
  return solid;
}

/** NG.6 T1 dry: open vertical shaft (no solids) for +ΔY path. */
export function dryVerticalFixture() {
  return new Set();
}

/** NG.6 T2 dry: sealed wall between from/to — expect blocked (budget or no_path). */
export function dryBlockedFixture() {
  const solid = new Set();
  // tall seal at x=5 (no gap) — A* exhausts budget or fails before wrapping
  for (let y = -64; y <= 64; y++) solid.add(key(5, y));
  // also seal goal cell so reached cannot succeed
  solid.add(key(10, 0));
  return solid;
}

/** Resolve dry fixture by name (default|vertical|blocked). */
export function dryFixtureByName(name) {
  const n = String(name || "default").toLowerCase();
  if (n === "vertical" || n === "t1") return { name: "vertical", solid: dryVerticalFixture() };
  if (n === "blocked" || n === "t2") return { name: "blocked", solid: dryBlockedFixture() };
  return { name: "default", solid: drySolidFixture() };
}
