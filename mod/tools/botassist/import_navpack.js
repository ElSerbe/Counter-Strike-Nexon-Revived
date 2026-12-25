#!/usr/bin/env node
// botassist: a mesh made with the navigation mesh editor and shared as <map>.navpack (the project's nav mesh thread) into
// nav/, for everyone's bots.
//
//   nav/<map>.navtxt  its areas, with their hiding spots
//   nav/<map>.links   its drawn links, and after a "; added" line the ways up it lacks: areas nobody could get into in the mesh
//                     while the map's own floor (gen.js, the editor's generator) lets a player walk or jump there. Without them
//                     zombies never reach a human standing in such a place
//   nav/<map>.spots   its points, as places to hold out ("hold", gen_trails.py), only when the map has no such file. The .poi
//                     file is the player's own, so it is never shipped
//
// A mesh made again from nothing has no hiding spots, and without them bots don't camp: --hide takes the ones of the game's own mesh
// that stand on it.
//
// Usage: node import_navpack.js <map.navpack> <map.bsp> [--out nav] [--by name] [--hide the game's <map>.nav]
"use strict";
const fs = require("fs"), path = require("path"), WEB = path.join(__dirname, "../../web/nav/");
for (const f of ["bsp.js", "gen.js", "mesh.js"]) require(WEB + f);
const M = globalThis.NavMesh, STEP = 18, G = 16;
const args = process.argv.slice(2), opt = (n, d) => { const i = args.indexOf(n); return i < 0 ? d : args.splice(i, 2)[1]; };
const out = opt("--out", path.join(__dirname, "nav")), by = opt("--by", ""), hide = opt("--hide", ""), whole = (b) => b.buffer.slice(b.byteOffset, b.byteOffset + b.length);
const pack = JSON.parse(fs.readFileSync(args[0], "utf8")), map = String(pack.map);
if (pack.format !== "csnz-navpack" || !/^[\w-]+$/.test(map)) throw new Error("not a .navpack");
const file = fs.readFileSync(args[1]), bsp = new globalThis.NavBsp.Bsp(whole(file));
if (file.length !== pack.bspSize) throw new Error(`made for another version of the map (${pack.bspSize} bytes, this one has ${file.length})`);
const nav = M.readNav(whole(Buffer.from(pack.nav, "base64"))), A = nav.areas, { points, links, ladderRules } = M.readLinks(pack.links || "");
const doc = { map, bspSize: pack.bspSize, areas: new Map(A.map((a) => [a.id, a])), decks: [], rides: [], points, links, ladderRules, pois: M.readPoi(pack.poi || "") };
Object.assign(doc, M.readRides(pack.rides || ""));

// the area under a point, as botassist finds it (BuildLinkAreas)
const under = (x, y, z, far) => {
  let b = -1, best = far;
  A.forEach((a, i) => {
    if (x < a.x0 - 1 || x > a.x1 + 1 || y < a.y0 - 1 || y > a.y1 + 1) return;
    const d = Math.abs(z - M.zAt(a, x, y));
    if (d < best) { best = d; b = i; }
  });
  return b;
};
const index = new Map(A.map((a, i) => [a.id, i])), E = A.map((a) => new Set(a.adj.flatMap((s) => [...s]).map((i) => index.get(i)).filter((i) => i !== undefined)));
for (const k of links) {
  const a = under(...points[k.a], 24), b = under(...points[k.b], 24);
  if (a >= 0 && b >= 0) { E[a].add(b); if (!k.oneway && k.kind !== "drop") E[b].add(a); }
}
for (const r of doc.rides) if (index.has(r.from) && index.has(r.to)) E[index.get(r.from)].add(index.get(r.to));
const go = (from, edges) => {
  const seen = new Set(from), q = [...from];
  while (q.length) for (const y of edges[q.pop()]) if (!seen.has(y)) { seen.add(y); q.push(y); }
  return seen;
};
if (hide && !A.some((a) => a.spots.length))
  for (const s of M.readNav(whole(fs.readFileSync(hide))).areas.flatMap((a) => a.spots)) {
    const i = under(...s.at, 24);
    if (i >= 0) A[i].spots.push(s);
  }

// from the main part: the biggest set of areas that all reach each other
const back = A.map(() => new Set());
E.forEach((s, i) => s.forEach((j) => back[j].add(i)));
let main = new Set();
for (let i = 0, left = new Set(A.keys()); left.size; i++) {
  const s = left.values().next().value, f = go([s], E), b = go([s], back), both = new Set([...f].filter((x) => b.has(x)));
  if (both.size > main.size) main = both;
  both.forEach((x) => left.delete(x));
}
let reach = go(main, E);
const before = A.length - reach.size;

// "jump" areas on a flat floor with no step to any neighbour: the game's bots jump on each of them for nothing
const into = A.map((a, i) => [...E[i], ...back[i]]), mid = (p, q) => (p + q) / 2;
let flat = 0;
const drawn = new Set(points.map((p) => under(...p, 24)));
A.forEach((a, i) => {
  const z = [a.nw, a.ne, a.sw, a.se];
  if (!(a.attr & M.JUMP) || drawn.has(i) || Math.max(...z) - Math.min(...z) > STEP) return;
  for (const j of into[i]) {
    const b = A[j], x = mid(Math.max(a.x0, b.x0), Math.min(a.x1, b.x1)), y = mid(Math.max(a.y0, b.y0), Math.min(a.y1, b.y1));
    if (Math.abs(M.zAt(a, x, y) - M.zAt(b, x, y)) > STEP) return;
  }
  a.attr &= ~M.JUMP;
  flat++;
});

// the ways up: along the map's own floor, from a reached area to one that isn't, over floor the mesh has no area for
const B = new globalThis.NavGen.Builder(bsp, {});
B.build();
const at = (c) => [c.ix * G, c.iy * G, c.z], owner = B.cells.map((c) => under(...at(c), 12)), added = [];
const MAX = 10; // cells of such floor
for (;;) {
  const from = new Int32Array(B.cells.length).fill(-2), q = [];
  let end = -1;
  owner.forEach((o, i) => { if (o >= 0 && reach.has(o)) { from[i] = -1; q.push([i, 0]); } });
  for (let h = 0; h < q.length && end < 0; h++) {
    const [i, n] = q[h];
    for (const j of B.cells[i].edge) {
      if (j < 0 || from[j] !== -2) continue;
      from[j] = i;
      if (owner[j] >= 0) { end = j; break; }
      if (n < MAX) q.push([j, n + 1]);
    }
  }
  if (end < 0) break;
  let way = [end];
  while (from[way[0]] >= 0) way.unshift(from[way[0]]);
  // only the ends and where it climbs
  way = way.filter((c, i) => i === 0 || i === way.length - 1 || Math.abs(B.cells[way[i + 1]].z - B.cells[c].z) > STEP || Math.abs(B.cells[c].z - B.cells[way[i - 1]].z) > STEP);
  const n = points.length;
  way.forEach((c, i) => {
    points.push(at(B.cells[c]));
    if (i) {
      const rise = B.cells[c].z - B.cells[way[i - 1]].z;
      links.push({ a: n + i - 1, b: n + i, kind: rise > STEP ? "jump" : rise < -64 ? "drop" : "walk", oneway: rise > STEP || rise < -STEP, speed: 0 });
    }
  });
  const had = reach.size;
  E[owner[way[0]]].add(owner[end]);
  reach = go(main, E);
  added.push(n);
  console.log(`  way added: ${way.map((c) => at(B.cells[c]).map(Math.round).join(" ")).join(" -> ")} (+${reach.size - had} areas)`);
}

const head = `; ${map}: made with the navigation mesh editor${by ? " by " + by : ""} (import_navpack.js)`;
let text = M.writeLinks(doc);
if (added.length) {
  const L = text.split("\n"), mine = pack.links ? M.readLinks(pack.links).links.length : 0, p = added[0];
  const pts = L.filter((l) => l.startsWith("point")), lk = L.filter((l) => l.startsWith("link")), rules = L.filter((l) => l.startsWith("ladder"));
  text = [...pts.slice(0, p), ...lk.slice(0, mine), "; added: ways up the mesh lacked, found on the map's floor", ...pts.slice(p), ...lk.slice(mine), ...rules, ""].join("\n");
}
fs.writeFileSync(path.join(out, map + ".navtxt"), M.writeNavtxt(doc).replace(/^#.*\n/, head.replace(";", "#") + "\n"));
if (points.length || ladderRules.length) fs.writeFileSync(path.join(out, map + ".links"), head + "\n" + text);
const spots = path.join(out, map + ".spots"), hold = [];
for (const p of doc.pois) if ((p.kind === "spot" || p.kind === "defend") && hold.every((h) => Math.hypot(h[0] - p.at[0], h[1] - p.at[1]) > 100 || Math.abs(h[2] - p.at[2]) > 60)) hold.push(p.at);
if (hold.length && !fs.existsSync(spots)) fs.writeFileSync(spots, head + "\n" + hold.map((h) => `hold ${h.map((v) => v.toFixed(1)).join(" ")} 60\n`).join(""));
console.log(`${map}: ${A.length} areas, ${A.reduce((n, a) => n + a.spots.length, 0)} hiding spots, ${links.length} links (${added.length} ways added: ${before} areas out of reach -> ${A.length - reach.size}), ${hold.length} places to hold, ${flat} jump marks on flat floor taken off`);
