// Makes a navigation mesh from a map's collision: tools/botassist/gen_nav.py in the browser (same rules, same result), in a
// worker. From the spawn points and the mode's own places a flood fill walks a grid of 16 units with the engine's traces;
// blocks of cells on one plane become areas, linked by direction (one way for drops and jumps). New here: filling only a
// hole (from a point the mapper clicked), stopping at the areas already there and joining them.
"use strict";
if (typeof importScripts === "function") importScripts("bsp.js", "vxl.js");
(function (root) {
  const { Bsp, Collision, SOLID_ENTITIES, FLOOR_ENTITIES, HULL_STAND, HULL_CROUCH, CROUCH_HALF, STAND_HALF, SOLID, vec } = root.NavBsp;
  // the grid: 16 units on a GoldSrc map, 20 (half a block) on a Studio map; set by the map a Builder is made for
  let GRID = 16;
  const STEP = 18, JUMP_HEIGHT = 56, MAX_DROP = 220, FLOOR_SEARCH = 2000, MIN_NZ = 0.7;
  const GAP_CELLS = 7, GAP_RISE = 34, GAP_DROP = 100, GAP_AROUND = 640, GAP_APART = 128;
  let MAX_CELLS = 600000; // (a Studio map's world is far bigger: 2 million)
  const MAX_AREA = 16, TOLERANCE = 3;
  const CROUCH = 1, JUMP = 2;
  const DX = [0, 1, 0, -1], DY = [-1, 0, 1, 0]; // north -y, east +x, south +y, west -x
  const clamp = (v, lo, hi) => Math.min(Math.max(v, lo), hi);
  // halves to even, like Python's round
  const round = (v) => {
    const f = Math.floor(v);
    return v - f === 0.5 ? (f % 2 ? f + 1 : f) : Math.round(v);
  };
  const colKey = (ix, iy) => (ix + 32768) * 65536 + iy + 32768;

  // the floor's height on an area
  const zAt = (a, x, y) => {
    const w = a.x1 - a.x0, h = a.y1 - a.y0;
    const u = w > 0 ? clamp((x - a.x0) / w, 0, 1) : 0, v = h > 0 ? clamp((y - a.y0) / h, 0, 1) : 0;
    const n = a.nw + u * (a.ne - a.nw), s = a.sw + u * (a.se - a.sw);
    return n + v * (s - n);
  };

  class Builder {
    constructor(bsp, opts) {
      this.bsp = bsp;
      this.opts = opts || {};
      GRID = bsp.grid || 16;
      MAX_CELLS = bsp.voxels ? 2000000 : 600000;
      const collision = (classes, skip) => (bsp.makeCollision ? bsp.makeCollision() : new Collision(bsp, classes, skip));
      this.col = collision();
      this.movers = this.findMovers();
      this.ground = collision(new Set([...SOLID_ENTITIES, ...FLOOR_ENTITIES]), new Set(this.movers.map((m) => m.model)));
      this.water = [];
      this.deadly = [];
      for (const e of bsp.entities) {
        const i = bsp.modelOf(e);
        if (!i) continue;
        if (e.classname === "func_water") this.water.push(bsp.models[i]);
        if (e.classname === "trigger_hurt" && parseFloat(e.dmg || "0") >= 1000) this.deadly.push(bsp.models[i]);
      }
      this.gaps = this.opts.gaps ? [] : null;
      this.cols = new Map(); // column -> cells there
      this.cells = []; // { ix, iy, n, z, crouch, jump, edge: [4] }
      this.joins = []; // filling: [cell, direction, id of the area there, way: 1 into the area, 2 out of it, jump]
    }

    floor(x, y, top) {
      const tr = this.ground.trace(HULL_CROUCH, x, y, top + CROUCH_HALF, x, y, top + CROUCH_HALF - FLOOR_SEARCH, true);
      if (tr.startsolid || tr.fraction >= 1 || tr.nz < MIN_NZ) return null;
      const z = tr.z - CROUCH_HALF;
      for (const m of this.deadly)
        if (m.mins[0] - 16 <= x && x <= m.maxs[0] + 16 && m.mins[1] - 16 <= y && y <= m.maxs[1] + 16 && m.mins[2] - 72 <= z && z <= m.maxs[2]) return null;
      return z;
    }
    waterTop(x, y, fz) {
      for (const m of this.water)
        if (m.mins[0] <= x && x <= m.maxs[0] && m.mins[1] <= y && y <= m.maxs[1] && m.mins[2] - 4 <= fz + 8 && fz + 8 <= m.maxs[2]) return m.maxs[2];
      return null;
    }
    cellAt(ix, iy, fz) {
      const k = colKey(ix, iy);
      let list = this.cols.get(k);
      if (!list) this.cols.set(k, (list = []));
      for (const i of list) if (Math.abs(this.cells[i].z - fz) <= 6) return [i, false];
      const i = this.cells.length;
      this.cells.push({ ix, iy, n: list.length, z: fz, crouch: this.col.solid(HULL_STAND, ix * GRID, iy * GRID, fz + STAND_HALF + 0.5), jump: false, edge: [-1, -1, -1, -1] });
      list.push(i);
      return [i, true];
    }

    // lifts (func_door moving up or down, func_plat) and trains along their path_corners
    findMovers() {
      const bsp = this.bsp, named = new Map(), out = [];
      for (const e of bsp.entities) if (e.targetname !== undefined && !named.has(e.targetname)) named.set(e.targetname, e);
      for (const e of bsp.entities) {
        const cls = e.classname || "", idx = bsp.modelOf(e);
        if (!idx || !["func_door", "func_plat", "func_train", "func_tracktrain"].includes(cls)) continue;
        const { lo, hi } = bsp.boxOf(e), size = [0, 1, 2].map((k) => hi[k] - lo[k]);
        if (size[0] < 64 || size[1] < 64) continue; // a door, a bar: not something to ride
        let stops = [], kind = 0;
        if (cls === "func_door") {
          const pitch = vec(e.angles)[0];
          if (Math.abs(Math.abs(pitch) - 90) > 1) continue; // it slides sideways
          const dist = size[2] - 2 - (parseFloat(e.lip || "0") || 0);
          stops = [hi[2], hi[2] + (pitch < 0 ? 1 : -1) * dist].map((t) => [lo[0], lo[1], hi[0], hi[1], t]);
        } else if (cls === "func_plat") {
          const height = (parseFloat(e.height || "0") || 0) || size[2] - 8;
          stops = [hi[2], hi[2] - height].map((t) => [lo[0], lo[1], hi[0], hi[1], t]);
        } else {
          const seen = new Set();
          let name = e.target;
          while (name && !seen.has(name) && named.has(name) && stops.length < 64) {
            seen.add(name);
            const c = named.get(name);
            if (!c.origin) break;
            const [x, y, z] = vec(c.origin);
            stops.push([x - size[0] / 2, y - size[1] / 2, x + size[0] / 2, y + size[1] / 2, z + size[2] / 2]);
            name = c.target;
          }
          kind = 1;
        }
        if (stops.length < 2 || Math.max(...stops.flatMap((s) => [0, 1, 4].map((k) => Math.abs(s[k] - stops[0][k])))) < 24) continue;
        const sink = this.deckDepth(bsp.models[idx], idx, stops);
        stops = stops.map((s) => [s[0], s[1], s[2], s[3], s[4] - sink]);
        out.push({ cls, model: idx, size, stops, kind, sink });
      }
      return out;
    }
    // how far below its top the floor one stands on is (a train car's floor, not its roof)
    deckDepth(m, idx, stops) {
      const cx = (m.mins[0] + m.maxs[0]) / 2, cy = (m.mins[1] + m.maxs[1]) / 2;
      const solid = (hull, z) => this.col.contents(this.bsp.clip, m.head[hull], cx, cy, z) === SOLID;
      const sinks = [];
      for (let z = m.maxs[2] + CROUCH_HALF + 2; z > m.mins[2]; z -= 2)
        if (!solid(HULL_CROUCH, z) && solid(HULL_CROUCH, z - 2)) {
          const feet = z - CROUCH_HALF;
          if (!solid(HULL_STAND, feet + STAND_HALF + 1)) sinks.push(m.maxs[2] - feet);
        }
      if (!sinks.length) return 0;
      const around = new Collision(this.bsp, new Set([...SOLID_ENTITIES, ...FLOOR_ENTITIES]), new Set([idx]));
      const score = (s) => {
        let fit = 0, near = 0;
        for (const [x0, y0, x1, y1, top] of stops) {
          const floor = top - s, mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
          let any = false;
          for (let d = 0; d < 4; d++)
            for (const off of [8, 24, 48]) {
              const px = mx + DX[d] * ((x1 - x0) / 2 + off), py = my + DY[d] * ((y1 - y0) / 2 + off);
              const tr = around.trace(HULL_CROUCH, px, py, floor + JUMP_HEIGHT + CROUCH_HALF, px, py, floor - JUMP_HEIGHT + CROUCH_HALF, true);
              if (!tr.startsolid && tr.fraction < 1 && tr.nz >= MIN_NZ) {
                any = true;
                near++;
                break;
              }
            }
          if (any) fit++;
        }
        return [fit, near, -s];
      };
      let best = sinks[0], bs = score(best);
      for (const s of sinks.slice(1)) {
        const k = score(s);
        if (k[0] > bs[0] || (k[0] === bs[0] && (k[1] > bs[1] || (k[1] === bs[1] && k[2] > bs[2])))) {
          best = s;
          bs = k;
        }
      }
      return best;
    }

    seeds() {
      const pts = [], bsp = this.bsp;
      if (bsp.seeds) pts.push(...bsp.seeds()); // a Studio map: the tops of its blocks
      for (const m of this.movers)
        for (const [x0, y0, x1, y1, top] of m.stops)
          for (let d = 0; d < 4; d++) pts.push([(x0 + x1) / 2 + DX[d] * ((x1 - x0) / 2 + 32), (y0 + y1) / 2 + DY[d] * ((y1 - y0) / 2 + 32), top + 40]);
      const points = ["info_player_start", "info_player_deathmatch", "zombiespawn", "info_teleport_destination", "weaponbox_spawner"];
      const places = new Set(["ze_status", "ze_exit", "func_button", "ze_button", "func_rot_button", "ze_hotspot", "func_ladder", "trigger_once", "trigger_multiple"]);
      for (const e of bsp.entities) {
        const cls = e.classname || "";
        if ((points.includes(cls) || cls.startsWith("info_sudden_death_spawn_")) && e.origin) pts.push(vec(e.origin));
        else if (places.has(cls) && bsp.modelOf(e)) {
          const { mins: lo, maxs: hi } = bsp.models[bsp.modelOf(e)], mid = [0, 1, 2].map((k) => (lo[k] + hi[k]) / 2);
          pts.push(mid);
          if (cls === "func_ladder")
            for (let d = 0; d < 4; d++)
              for (const z of [lo[2] + 40, hi[2] + 40])
                pts.push([mid[0] + DX[d] * ((hi[0] - lo[0]) / 2 + 24), mid[1] + DY[d] * ((hi[1] - lo[1]) / 2 + 24), z]);
        }
      }
      return pts;
    }

    // filling: the areas there already, by 128 u squares
    setExisting(areas) {
      this.grid = new Map();
      for (const a of areas)
        for (let gx = Math.floor((a.x0 - 1) / 128); gx <= Math.floor((a.x1 + 1) / 128); gx++)
          for (let gy = Math.floor((a.y0 - 1) / 128); gy <= Math.floor((a.y1 + 1) / 128); gy++) {
            const k = colKey(gx, gy);
            if (!this.grid.has(k)) this.grid.set(k, []);
            this.grid.get(k).push(a);
          }
    }
    existingNear(x, y) {
      return (this.grid && this.grid.get(colKey(Math.floor(x / 128), Math.floor(y / 128)))) || [];
    }
    existingAt(x, y, z) {
      let best = null, bd = 20;
      for (const a of this.existingNear(x, y))
        if (x >= a.x0 && x <= a.x1 && y >= a.y0 && y <= a.y1) {
          const d = Math.abs(zAt(a, x, y) - z);
          if (d < bd) {
            bd = d;
            best = a;
          }
        }
      return best;
    }

    build(progress) {
      const queue = [], fill = this.opts.fill;
      for (const [sx, sy, sz] of fill ? [fill.at] : this.seeds()) {
        const ix = round(sx / GRID), iy = round(sy / GRID);
        for (const [ox, oy] of fill ? [[0, 0], [1, 0], [-1, 0], [0, 1], [0, -1], [1, 1], [-1, 1], [1, -1], [-1, -1]] : [[0, 0]]) {
          const x = (ix + ox) * GRID, y = (iy + oy) * GRID, fz = this.floor(x, y, sz);
          if (fz === null || sz - fz > 400 || this.existingAt(x, y, fz)) continue;
          const [i, fresh] = this.cellAt(ix + ox, iy + oy, fz);
          if (fresh) queue.push(i);
          break;
        }
      }
      const reach = fill && fill.radius ? fill.radius : Infinity;
      for (let h = 0; h < queue.length && this.cells.length < MAX_CELLS; h++) {
        const i = queue[h], c = this.cells[i], x = c.ix * GRID, y = c.iy * GRID;
        if (progress && h % 4096 === 0) progress(this.cells.length);
        for (let d = 0; d < 4; d++) {
          const nx = x + DX[d] * GRID, ny = y + DY[d] * GRID;
          let target = this.step(x, y, c.z, nx, ny), jump = false;
          if (target === null) {
            target = this.jump(x, y, c.z, nx, ny);
            jump = target !== null;
          }
          if (target === null) {
            const g = this.gaps && this.gap(x, y, c.z, DX[d], DY[d]);
            if (g) {
              const [j, fresh] = this.cellAt(c.ix + DX[d] * g[0], c.iy + DY[d] * g[0], g[1]);
              this.gaps.push([i, j, d]);
              if (fresh) queue.push(j);
            }
            continue;
          }
          const old = this.existingAt(nx, ny, target);
          if (old) {
            this.joins.push([i, d, old.id, 1, jump]);
            continue;
          }
          if (fill && Math.hypot(nx - fill.at[0], ny - fill.at[1]) > reach) continue;
          const [j, fresh] = this.cellAt(c.ix + DX[d], c.iy + DY[d], target);
          c.edge[d] = j;
          if (jump) this.cells[j].jump = true;
          if (fresh) queue.push(j);
        }
      }
      if (this.grid) this.joinBack();
      this.full = this.cells.length >= MAX_CELLS;
    }
    // filling: the ways from the areas there already into the new cells (walking, dropping or jumping)
    joinBack() {
      for (let i = 0; i < this.cells.length; i++) {
        const c = this.cells[i], x = c.ix * GRID, y = c.iy * GRID;
        for (let d = 0; d < 4; d++) {
          const nx = x + DX[d] * GRID, ny = y + DY[d] * GRID;
          for (const a of this.existingNear(nx, ny)) {
            if (nx < a.x0 || nx > a.x1 || ny < a.y0 || ny > a.y1) continue;
            const z = zAt(a, nx, ny);
            if (z < c.z - JUMP_HEIGHT || z > c.z + MAX_DROP) continue;
            let back = this.step(nx, ny, z + 0.5, x, y), up = false;
            if (back === null) {
              back = this.jump(nx, ny, z + 0.5, x, y);
              up = back !== null;
            }
            if (back !== null && Math.abs(back - c.z) <= 6) this.joins.push([i, d, a.id, 2, up]);
          }
        }
      }
    }

    step(x, y, fz, nx, ny) {
      let z = fz + STEP + CROUCH_HALF, tr = this.col.trace(HULL_CROUCH, x, y, z, nx, ny, z);
      if (tr.startsolid || tr.fraction < 1) {
        // under something so low that a crouching body passes but not a step up: flat floor only
        z = fz + CROUCH_HALF + 1;
        tr = this.col.trace(HULL_CROUCH, x, y, z, nx, ny, z);
        if (tr.startsolid || tr.fraction < 1) return null;
        const g = this.floor(nx, ny, fz + 1);
        return g !== null && Math.abs(g - fz) <= 1 ? g : null;
      }
      const g = this.floor(nx, ny, fz + STEP);
      if (g === null || g > fz + STEP + 0.5) return null;
      if (fz - g > MAX_DROP && this.waterTop(nx, ny, g) === null) return null; // a fall that hurts
      return g;
    }
    jump(x, y, fz, nx, ny) {
      let height = JUMP_HEIGHT;
      const top = this.waterTop(x, y, fz);
      if (top !== null) height = Math.max(height, top - fz + 24); // swims up and climbs out
      const up = fz + height + CROUCH_HALF;
      let tr = this.col.trace(HULL_CROUCH, x, y, fz + CROUCH_HALF + 1, x, y, up);
      if (tr.startsolid || tr.fraction < 1) return null;
      tr = this.col.trace(HULL_CROUCH, x, y, up, nx, ny, up);
      if (tr.startsolid || tr.fraction < 1) return null;
      const g = this.floor(nx, ny, fz + height);
      return g === null || g <= fz + STEP || g > fz + height ? null : g;
    }
    // [cells ahead, floor] of where a running jump lands, or null
    gap(x, y, fz, dx, dy) {
      if (this.waterTop(x, y, fz) !== null) return null;
      let z = fz + STEP + CROUCH_HALF;
      for (let k = 2; k <= GAP_CELLS; k++) {
        const nx = x + dx * GRID * k, ny = y + dy * GRID * k, tr = this.col.trace(HULL_CROUCH, x, y, z, nx, ny, z);
        if (tr.startsolid || tr.fraction < 1) break;
        const g = this.floor(nx, ny, fz + STEP);
        if (g === null || g < fz - GAP_DROP) continue;
        if (k < GAP_CELLS) {
          const further = this.floor(nx + dx * GRID, ny + dy * GRID, g + STEP);
          if (further === null || Math.abs(further - g) > STEP) continue;
          return [k + 1, further];
        }
        return [k, g];
      }
      z = fz + GAP_RISE + CROUCH_HALF;
      let tr = this.col.trace(HULL_CROUCH, x, y, fz + CROUCH_HALF + 1, x, y, z);
      if (tr.startsolid || tr.fraction < 1) return null;
      for (let k = 2; k < GAP_CELLS - 1; k++) {
        const nx = x + dx * GRID * k, ny = y + dy * GRID * k;
        tr = this.col.trace(HULL_CROUCH, x, y, z, nx, ny, z);
        if (tr.startsolid || tr.fraction < 1) return null;
        const g = this.floor(nx, ny, fz + GAP_RISE);
        if (g === null || g <= fz + STEP) continue;
        return [k, g];
      }
      return null;
    }

    // the gaps worth jumping: no short way around, one per GAP_APART of edge -> [{ a: [x,y,z], b: [x,y,z] }]
    links() {
      const C = this.cells, cmp = (a, b) => C[a].ix - C[b].ix || C[a].iy - C[b].iy || C[a].n - C[b].n;
      const around = (a, b) => {
        const seen = new Set([a]);
        let edge = [a];
        for (let s = 0; s < GAP_AROUND / GRID && edge.length; s++) {
          const next = [];
          for (const k of edge)
            for (const nk of C[k].edge) {
              if (nk < 0) continue;
              if (nk === b) return true;
              if (!seen.has(nk)) {
                seen.add(nk);
                next.push(nk);
              }
            }
          edge = next;
        }
        return false;
      };
      const runs = new Map();
      for (const [a, b, d] of this.gaps) {
        const line = DX[d] === 0 ? C[a].iy : C[a].ix, along = DX[d] === 0 ? C[a].ix : C[a].iy, k = d + "," + line + "," + round(C[a].z / 8);
        if (!runs.has(k)) runs.set(k, []);
        runs.get(k).push([along, a, b, d]);
      }
      const tries = [];
      for (const items of runs.values()) {
        items.sort((p, q) => p[0] - q[0]);
        let run = [items[0]];
        for (const it of items.slice(1).concat([[1e9]])) {
          if (it[0] - run[run.length - 1][0] > 1) {
            const lo = run[0][0], hi = run[run.length - 1][0];
            for (const [al, a, b, d] of run) tries.push([-Math.min(al - lo, hi - al, 4), Math.abs(al - (lo + hi) / 2), d, a, b]);
            run = [];
          }
          run.push(it);
        }
      }
      tries.sort((p, q) => p[0] - q[0] || p[1] - q[1] || p[2] - q[2] || cmp(p[3], q[3]) || cmp(p[4], q[4]));
      const kept = [];
      for (const [, , d, a, b] of tries) {
        const near = kept.some(([kd, ka]) => kd === d && Math.abs(C[ka].ix - C[a].ix) * GRID < GAP_APART &&
          Math.abs(C[ka].iy - C[a].iy) * GRID < GAP_APART && Math.abs(C[ka].z - C[a].z) < 64);
        if (!near && !around(a, b)) kept.push([d, a, b]);
      }
      const at = (k) => [C[k].ix * GRID, C[k].iy * GRID, Math.round(C[k].z * 100) / 100];
      return kept.map(([, a, b]) => ({ a: at(a), b: at(b) }));
    }

    // greedy rectangles of cells on one plane -> { areas, decks, rides, joins, links }
    mesh() {
      const C = this.cells, owner = new Int32Array(C.length).fill(-1), rects = [];
      const order = C.map((_, i) => i).sort((a, b) => C[a].iy - C[b].iy || C[a].ix - C[b].ix || C[a].z - C[b].z);
      const mutual = (a, d, b) => C[a].edge[d] === b && C[b].edge[(d + 2) % 4] === a;
      const flags = (i) => (C[i].crouch ? CROUCH : 0) | (C[i].jump ? JUMP : 0);
      const even = (row) => {
        if (row.length < 3) return true;
        const z0 = C[row[0]].z, z1 = C[row[row.length - 1]].z;
        return row.every((k, i) => Math.abs(C[k].z - (z0 + (z1 - z0) * i / (row.length - 1))) <= TOLERANCE);
      };
      const planar = (rows) => {
        const h = rows.length, w = rows[0].length;
        if (h < 2 || w < 2) return true;
        const z = (r, c) => C[rows[r][c]].z, nw = z(0, 0), ne = z(0, w - 1), sw = z(h - 1, 0), se = z(h - 1, w - 1);
        for (let r = 0; r < h; r++)
          for (let c = 0; c < w; c++) {
            const u = c / (w - 1), v = r / (h - 1);
            if (Math.abs(z(r, c) - ((nw + u * (ne - nw)) * (1 - v) + (sw + u * (se - sw)) * v)) > TOLERANCE) return false;
          }
        return true;
      };
      for (const start of order) {
        if (owner[start] >= 0) continue;
        const f = flags(start), row = [start];
        while (row.length < MAX_AREA && !(f & JUMP)) {
          const last = row[row.length - 1], n = C[last].edge[1];
          if (n < 0 || owner[n] >= 0 || flags(n) !== f || !mutual(last, 1, n) || Math.abs(C[n].z - C[last].z) > 8) break;
          row.push(n);
        }
        while (!even(row)) row.pop();
        const rows = [row];
        while (rows.length < MAX_AREA && !(f & JUMP)) {
          const prev = rows[rows.length - 1], nxt = [];
          for (const k of prev) {
            const n = C[k].edge[2];
            if (n < 0 || owner[n] >= 0 || flags(n) !== f || !mutual(k, 2, n) || (nxt.length && !mutual(nxt[nxt.length - 1], 1, n)) ||
              Math.abs(C[n].z - C[k].z) > 8) break;
            nxt.push(n);
          }
          if (nxt.length !== prev.length || !even(nxt) || !planar(rows.concat([nxt]))) break;
          rows.push(nxt);
        }
        for (const r of rows) for (const k of r) owner[k] = rects.length;
        rects.push(rows);
      }
      const half = GRID / 2, sides = () => [new Set(), new Set(), new Set(), new Set()];
      const areas = rects.map((rows) => {
        const w = rows[0].length - 1, h = rows.length - 1, a = C[rows[0][0]], b = C[rows[h][w]];
        return { x0: a.ix * GRID - half, y0: a.iy * GRID - half, nw: a.z, x1: b.ix * GRID + half, y1: b.iy * GRID + half, se: b.z,
          ne: C[rows[0][w]].z, sw: C[rows[h][0]].z, attr: flags(rows[0][0]), adj: sides() };
      });
      C.forEach((c, i) => c.edge.forEach((n, d) => {
        if (n >= 0 && owner[n] !== owner[i]) areas[owner[i]].adj[d].add(owner[n]);
      }));
      const joins = new Map();
      for (const [i, d, id, way, jump] of this.joins) joins.set(owner[i] + "," + d + "," + id + "," + way, { area: owner[i], dir: d, to: id, way, jump });
      const out = { areas, decks: [], rides: [], joins: [...joins.values()], cells: C.length, full: !!this.full };
      if (!this.opts.fill) this.movement(out, sides);
      out.links = this.gaps ? this.links() : [];
      return out;
    }

    // each stop of a lift or train as an area, the ways they carry, and the teleports
    movement(out, sides) {
      const { areas, decks, rides } = out, base = areas.length;
      const areaAt = (x, y, z) => {
        let best = null, bd = 0;
        for (let i = 0; i < base; i++) {
          const a = areas[i];
          if (a.x0 - 1 > x || x > a.x1 + 1 || a.y0 - 1 > y || y > a.y1 + 1) continue;
          const dz = z - zAt(a, x, y);
          if (dz >= -24 && dz <= 80 && (best === null || Math.abs(dz) < bd)) {
            best = i;
            bd = Math.abs(dz);
          }
        }
        return best;
      };
      for (const m of this.movers) {
        const ids = [];
        for (const [x0, y0, x1, y1, top] of m.stops) {
          const d = { x0: x0 + 4, y0: y0 + 4, nw: top, x1: x1 - 4, y1: y1 - 4, se: top, ne: top, sw: top, attr: 0, adj: sides() };
          const di = areas.length;
          areas.push(d);
          for (let i = 0; i < base; i++) {
            const a = areas[i], gx = Math.max(a.x0 - d.x1, d.x0 - a.x1, 0), gy = Math.max(a.y0 - d.y1, d.y0 - a.y1, 0);
            if (gx > 20 || gy > 20 || (gx > 0 && gy > 0)) continue;
            const x = clamp((d.x0 + d.x1) / 2, a.x0, a.x1), y = clamp((d.y0 + d.y1) / 2, a.y0, a.y1);
            const rise = top - zAt(a, x, y), overlap = gx <= 0 && gy <= 0;
            if (Math.abs(rise) > (overlap ? STEP : JUMP_HEIGHT)) continue;
            if (rise > STEP + 2) d.attr |= JUMP;
            const ax = (a.x0 + a.x1) / 2, ay = (a.y0 + a.y1) / 2, cx = (d.x0 + d.x1) / 2, cy = (d.y0 + d.y1) / 2;
            const dir = a.x0 >= d.x1 - 1 || (overlap && ax - cx >= Math.abs(ay - cy)) ? 1
              : a.x1 <= d.x0 + 1 || (overlap && cx - ax >= Math.abs(ay - cy)) ? 3
                : a.y0 >= d.y1 - 1 || (overlap && ay >= cy) ? 2 : 0;
            d.adj[dir].add(i);
            a.adj[(dir + 2) % 4].add(di);
          }
          ids.push(di);
          decks.push({ area: di, cls: m.cls, size: m.size, at: [(x0 + x1) / 2, (y0 + y1) / 2, top], sink: m.sink });
        }
        const centre = (s) => [(s[0] + s[2]) / 2, (s[1] + s[3]) / 2, s[4]];
        const pairs = m.kind === 0 ? [[0, 1], [1, 0]] : m.stops.slice(1).map((_, i) => [i, i + 1]);
        for (const [a, b] of pairs) rides.push({ kind: m.kind, from: ids[a], to: ids[b], on: centre(m.stops[a]), off: centre(m.stops[b]) });
      }
      const named = new Map();
      for (const e of this.bsp.entities) if (e.targetname !== undefined) named.set(e.targetname, e);
      for (const e of this.bsp.entities) {
        const mi = this.bsp.modelOf(e), dest = named.get(e.target || "");
        if (e.classname !== "trigger_teleport" || !mi || !dest || !dest.origin) continue;
        const { mins: lo, maxs: hi } = this.bsp.models[mi], [dx, dy, dz] = vec(dest.origin), gz = this.floor(dx, dy, dz);
        const b = gz !== null ? areaAt(dx, dy, gz) : null;
        let best = null;
        for (let i = 0; i < base; i++) {
          const a = areas[i], gx = Math.max(a.x0 - hi[0], lo[0] - a.x1, 0), gy = Math.max(a.y0 - hi[1], lo[1] - a.y1, 0);
          if (gx > 64 || gy > 64) continue;
          let x = clamp((lo[0] + hi[0]) / 2, a.x0, a.x1), y = clamp((lo[1] + hi[1]) / 2, a.y0, a.y1);
          const z = zAt(a, x, y);
          if (z < lo[2] - 72 || z > hi[2]) continue;
          if (!best || gx + gy < best.score) {
            x = hi[0] - lo[0] > 16 ? clamp(x, lo[0] + 8, hi[0] - 8) : (lo[0] + hi[0]) / 2;
            y = hi[1] - lo[1] > 16 ? clamp(y, lo[1] + 8, hi[1] - 8) : (lo[1] + hi[1]) / 2;
            best = { score: gx + gy, i, at: [x, y, z] };
          }
        }
        if (best && b !== null) rides.push({ kind: 2, from: best.i, to: b, on: best.at, off: [dx, dy, gz] });
      }
    }
  }

  root.NavGen = { Builder, zAt, STEP, JUMP_HEIGHT, MAX_DROP, CROUCH, JUMP, DX, DY };

  // the worker: { bsp: ArrayBuffer } (or { vxl: ArrayBuffer, blocks: the game's list of blocks } for a Studio map) once, then { id, opts, existing }
  if (typeof WorkerGlobalScope !== "undefined" && root instanceof WorkerGlobalScope) {
    let bsp = null;
    root.onmessage = (ev) => {
      const m = ev.data;
      try {
        if (m.bsp || m.vxl) {
          bsp = m.vxl ? new root.NavVxl.World(m.vxl, m.blocks) : new Bsp(m.bsp);
          return;
        }
        const b = new Builder(bsp, m.opts);
        if (m.existing) b.setExisting(m.existing);
        b.build((n) => root.postMessage({ id: m.id, cells: n }));
        root.postMessage({ id: m.id, mesh: b.mesh() });
      } catch (e) {
        root.postMessage({ id: m.id, error: e.message });
      }
    };
  }
})(typeof self !== "undefined" ? self : globalThis);
