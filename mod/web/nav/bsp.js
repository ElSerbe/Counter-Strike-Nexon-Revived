// The map's file (GoldSrc BSP, version 30) for the navigation mesh editor: its entities, what to draw (faces with their
// light maps) and what stops a body (the clip hulls the engine moves players with: hull 1 standing, 3 crouching; hull 0,
// a point, for the mouse). Also runs inside gen.js' worker. Tracing is the engine's SV_RecursiveHullCheck, like
// tools/botassist/gen_nav.py, where this comes from.
"use strict";
(function (root) {
  const SOLID = -2, EPS = 0.03125;
  const CROUCH_HALF = 18, STAND_HALF = 36;
  const HULL_POINT = 0, HULL_STAND = 1, HULL_CROUCH = 3;
  const SOLID_ENTITIES = new Set(["func_wall", "func_conveyor", "func_rotating", "func_guntarget", "func_mortar_field"]);
  // what can be stood on for a while: the floor search finds these too, where the map puts them at the start; the way
  // across doesn't (they open, break, move or fall into place)
  const FLOOR_ENTITIES = new Set(["func_door", "func_door_rotating", "func_train", "func_tracktrain", "func_breakable", "ze_breakable",
    "func_wall_toggle", "func_plat", "func_platrot", "func_pushable", "func_button", "func_rot_button", "ze_button", "func_pendulum", "momentary_door"]);
  const vec = (s) => (s || "0 0 0").trim().split(/\s+/).map(Number);

  class Bsp {
    constructor(buffer) {
      const dv = new DataView(buffer);
      this.size = buffer.byteLength;
      if (this.size < 128 || dv.getUint32(0, true) !== 30) throw new Error("This isn't a GoldSrc map (BSP version 30).");
      const L = (i) => [dv.getUint32(4 + 8 * i, true), dv.getUint32(8 + 8 * i, true)];
      const text = new TextDecoder("latin1").decode(new Uint8Array(buffer, ...L(0)));
      this.entities = [];
      for (const b of text.match(/\{[^{}]*\}/g) || []) {
        const e = {};
        for (const m of b.matchAll(/"([^"]*)"\s+"([^"]*)"/g)) e[m[1]] = m[2];
        this.entities.push(e);
      }
      let [o, n] = L(1);
      const np = n / 20 | 0;
      this.planes = new Float64Array(np * 4);
      this.planeType = new Int32Array(np);
      for (let i = 0; i < np; i++) {
        for (let k = 0; k < 4; k++) this.planes[i * 4 + k] = dv.getFloat32(o + i * 20 + k * 4, true);
        this.planeType[i] = dv.getInt32(o + i * 20 + 16, true);
      }
      const tree = (count) => ({ plane: new Int32Array(count), kids: new Int32Array(count * 2) });
      [o, n] = L(9);
      const nc = n / 8 | 0;
      this.clip = tree(nc);
      for (let i = 0; i < nc; i++) {
        this.clip.plane[i] = dv.getInt32(o + i * 8, true);
        this.clip.kids[i * 2] = dv.getInt16(o + i * 8 + 4, true);
        this.clip.kids[i * 2 + 1] = dv.getInt16(o + i * 8 + 6, true);
      }
      // hull 0: the drawn world's tree, its leaves as contents
      [o, n] = L(10);
      const leaf = new Int32Array(n / 28 | 0);
      for (let i = 0; i < leaf.length; i++) leaf[i] = dv.getInt32(o + i * 28, true);
      [o, n] = L(5);
      const nn = n / 24 | 0;
      this.nodes = tree(nn);
      const kid = (v) => (v >= 0 ? v : leaf[-v - 1] === undefined ? -1 : leaf[-v - 1]);
      for (let i = 0; i < nn; i++) {
        this.nodes.plane[i] = dv.getInt32(o + i * 24, true);
        this.nodes.kids[i * 2] = kid(dv.getInt16(o + i * 24 + 4, true));
        this.nodes.kids[i * 2 + 1] = kid(dv.getInt16(o + i * 24 + 6, true));
      }
      [o, n] = L(14);
      this.models = [];
      for (let p = o; p + 64 <= o + n; p += 64) {
        const f = (k) => dv.getFloat32(p + k * 4, true), i = (k) => dv.getInt32(p + k * 4, true);
        const head = [i(9), i(10), i(11), i(12)];
        if (head[0] < 0) head[0] = kid(head[0]);
        this.models.push({ mins: [f(0), f(1), f(2)], maxs: [f(3), f(4), f(5)], head, firstFace: i(14), faces: i(15) });
      }
      this.buffer = buffer;
      this.lump = L;
    }

    modelOf(e) {
      const m = e.model || "";
      if (m[0] !== "*") return 0;
      const i = parseInt(m.slice(1), 10);
      return i > 0 && i < this.models.length ? i : 0;
    }
    // a brush entity's box in the map
    boxOf(e) {
      const i = this.modelOf(e);
      if (!i) return null;
      const m = this.models[i], g = e.origin ? vec(e.origin) : [0, 0, 0];
      return { lo: m.mins.map((v, k) => v + g[k]), hi: m.maxs.map((v, k) => v + g[k]) };
    }

    // ---- what to draw: { atlas, width, height, pos, uv, tint, count }
    geometry() {
      const dv = new DataView(this.buffer), [vo] = this.lump(3), [eo] = this.lump(12), [so] = this.lump(13), [fo, fn] = this.lump(7),
        [to] = this.lump(6), [lo, ln] = this.lump(8), [xo, xn] = this.lump(2);
      const names = [];
      if (xn >= 4)
        for (let i = 0, c = dv.getInt32(xo, true); i < c; i++) {
          const q = dv.getInt32(xo + 4 + i * 4, true);
          let s = "";
          if (q >= 0)
            for (let k = 0; k < 16; k++) {
              const ch = dv.getUint8(xo + q + k);
              if (!ch) break;
              s += String.fromCharCode(ch);
            }
          names.push(s.toLowerCase());
        }
      const HIDDEN = /^(aaatrigger|clip|origin|skip|hint|null|sky|bevel)/;
      // the world, what stays put, what moves or breaks (tinted); triggers and water aren't drawn
      const groups = [{ model: 0, org: [0, 0, 0], tint: [1, 1, 1] }];
      const unseen = new Set(["func_ladder", "func_buyzone", "func_bomb_target", "func_hostage_rescue", "func_water", "func_illusionary"]);
      for (const e of this.entities) {
        const i = this.modelOf(e), cls = e.classname || "";
        if (!i || unseen.has(cls) || !(cls.startsWith("func_") || cls === "ze_breakable" || cls === "ze_button" || cls === "momentary_door")) continue;
        const tint = SOLID_ENTITIES.has(cls) ? [1, 1, 1] : /button/.test(cls) ? [1.1, 0.75, 1.2] : /breakable|pushable/.test(cls) ? [1.25, 0.9, 0.7] : [0.75, 0.95, 1.25];
        groups.push({ model: i, org: e.origin ? vec(e.origin) : [0, 0, 0], tint });
      }
      const faces = [];
      for (const g of groups) {
        const m = this.models[g.model];
        for (let f = m.firstFace; f < m.firstFace + m.faces && (f + 1) * 20 <= fn; f++) {
          const p = fo + f * 20, ne = dv.getInt16(p + 8, true), ti = to + dv.getInt16(p + 10, true) * 40;
          if (ne < 3 || HIDDEN.test(names[dv.getInt32(ti + 32, true)] || "")) continue;
          const v = [], first = dv.getInt32(p + 4, true);
          for (let k = 0; k < ne; k++) {
            const se = dv.getInt32(so + (first + k) * 4, true);
            const vi = dv.getUint16(eo + Math.abs(se) * 4 + (se < 0 ? 2 : 0), true);
            v.push([dv.getFloat32(vo + vi * 12, true), dv.getFloat32(vo + vi * 12 + 4, true), dv.getFloat32(vo + vi * 12 + 8, true)]);
          }
          const ax = [0, 1].map((r) => [0, 1, 2, 3].map((c) => dv.getFloat32(ti + r * 16 + c * 4, true)));
          const st = v.map((q) => ax.map((a) => a[0] * q[0] + a[1] * q[1] + a[2] * q[2] + a[3]));
          const s0 = [0, 1].map((r) => Math.floor(Math.min(...st.map((q) => q[r])) / 16));
          const s1 = [0, 1].map((r) => Math.ceil(Math.max(...st.map((q) => q[r])) / 16));
          const w = s1[0] - s0[0] + 1, h = s1[1] - s0[1] + 1, light = dv.getInt32(p + 16, true);
          const pl = dv.getUint16(p, true), side = dv.getUint16(p + 2, true) ? -1 : 1;
          const lit = light >= 0 && light + w * h * 3 <= ln && w <= 256 && h <= 256;
          faces.push({ v, st, s0, w, h, light: lit ? light : -1, g, nz: side * this.planes[pl * 4 + 2], nx: side * this.planes[pl * 4] });
        }
      }
      // the light maps on one picture, by rows of similar height
      const lit = faces.filter((f) => f.light >= 0).sort((a, b) => b.h - a.h), width = 2048;
      let x = 3, y = 0, row = 3;
      for (const f of lit) {
        if (x + f.w + 1 > width) {
          x = 0;
          y += row;
          row = 0;
        }
        f.ax = x;
        f.ay = y;
        x += f.w + 1;
        row = Math.max(row, f.h + 1);
      }
      let height = 256;
      while (height < y + row) height *= 2;
      const atlas = new Uint8Array(width * height * 4), src = new Uint8Array(this.buffer, lo, ln);
      for (let j = 0; j < 2; j++) for (let k = 0; k < 2; k++) atlas.set([150, 150, 150, 255], (j * width + k) * 4);
      for (const f of lit)
        for (let j = 0; j < f.h; j++)
          for (let i = 0; i < f.w; i++) {
            const a = ((f.ay + j) * width + f.ax + i) * 4, b = f.light + (j * f.w + i) * 3;
            atlas[a] = src[b];
            atlas[a + 1] = src[b + 1];
            atlas[a + 2] = src[b + 2];
            atlas[a + 3] = 255;
          }
      let count = 0;
      for (const f of faces) count += (f.v.length - 2) * 3;
      const pos = new Float32Array(count * 3), uv = new Float32Array(count * 2), tint = new Float32Array(count * 3);
      let t = 0;
      for (const f of faces) {
        const shade = 0.82 + 0.18 * f.nz + 0.06 * f.nx;
        for (let k = 1; k + 1 < f.v.length; k++)
          for (const c of [0, k, k + 1]) {
            for (let r = 0; r < 3; r++) {
              pos[t * 3 + r] = f.v[c][r] + f.g.org[r];
              tint[t * 3 + r] = f.g.tint[r] * shade;
            }
            uv[t * 2] = f.light < 0 ? 1 / width : (f.ax + f.st[c][0] / 16 - f.s0[0] + 0.5) / width;
            uv[t * 2 + 1] = f.light < 0 ? 1 / height : (f.ay + f.st[c][1] / 16 - f.s0[1] + 0.5) / height;
            t++;
          }
      }
      return { atlas, width, height, pos, uv, tint, count };
    }
  }

  // Point and line tests against the world and some brush entities, in one hull
  class Collision {
    constructor(bsp, classes, skip) {
      classes = classes || SOLID_ENTITIES;
      this.bsp = bsp;
      this.bodies = [{ idx: 0, org: [0, 0, 0] }];
      for (const e of bsp.entities) {
        const cls = e.classname, flags = parseInt(e.spawnflags || "0", 10) || 0;
        // not solid: arrows on the floor, a river's flow
        if ((cls === "func_conveyor" && flags & 2) || (cls === "func_rotating" && flags & 64) || !classes.has(cls)) continue;
        const idx = bsp.modelOf(e);
        if (idx && !(skip && skip.has(idx))) this.bodies.push({ idx, org: e.origin ? vec(e.origin) : [0, 0, 0] });
      }
      this.tr = { allsolid: true, startsolid: false, fraction: 1, x: 0, y: 0, z: 0, nx: 0, ny: 0, nz: 0 };
    }
    contents(tree, num, x, y, z) {
      const P = this.bsp.planes, T = this.bsp.planeType, plane = tree.plane, kids = tree.kids;
      while (num >= 0) {
        const p = plane[num], t = T[p], q = p * 4;
        const d = (t === 0 ? x : t === 1 ? y : t === 2 ? z : P[q] * x + P[q + 1] * y + P[q + 2] * z) - P[q + 3];
        num = kids[num * 2 + (d >= 0 ? 0 : 1)];
      }
      return num;
    }
    solid(hull, x, y, z) {
      const tree = hull === 0 ? this.bsp.nodes : this.bsp.clip;
      for (const b of this.bodies)
        if (this.contents(tree, this.bsp.models[b.idx].head[hull], x - b.org[0], y - b.org[1], z - b.org[2]) === SOLID) return true;
      return false;
    }
    rhc(tree, head, num, f1, f2, ax, ay, az, bx, by, bz, tr) {
      const P = this.bsp.planes, T = this.bsp.planeType;
      for (;;) {
        if (num < 0) {
          if (num !== SOLID) tr.allsolid = false;
          else tr.startsolid = true;
          return true;
        }
        const p = tree.plane[num], t = T[p], q = p * 4, dist = P[q + 3];
        let t1, t2;
        if (t === 0) { t1 = ax - dist; t2 = bx - dist; }
        else if (t === 1) { t1 = ay - dist; t2 = by - dist; }
        else if (t === 2) { t1 = az - dist; t2 = bz - dist; }
        else {
          t1 = P[q] * ax + P[q + 1] * ay + P[q + 2] * az - dist;
          t2 = P[q] * bx + P[q + 1] * by + P[q + 2] * bz - dist;
        }
        if (t1 >= 0 && t2 >= 0) { num = tree.kids[num * 2]; continue; }
        if (t1 < 0 && t2 < 0) { num = tree.kids[num * 2 + 1]; continue; }
        let frac = t1 < 0 ? (t1 + EPS) / (t1 - t2) : (t1 - EPS) / (t1 - t2);
        frac = frac < 0 ? 0 : frac > 1 ? 1 : frac;
        let mf = f1 + (f2 - f1) * frac, mx = ax + frac * (bx - ax), my = ay + frac * (by - ay), mz = az + frac * (bz - az);
        const side = t1 >= 0 ? 0 : 1, far = tree.kids[num * 2 + (side ^ 1)];
        if (!this.rhc(tree, head, tree.kids[num * 2 + side], f1, mf, ax, ay, az, mx, my, mz, tr)) return false;
        if (this.contents(tree, far, mx, my, mz) !== SOLID)
          return this.rhc(tree, head, far, mf, f2, mx, my, mz, bx, by, bz, tr);
        if (tr.allsolid) return false;
        const s = side === 0 ? 1 : -1;
        tr.nx = s * P[q];
        tr.ny = s * P[q + 1];
        tr.nz = s * P[q + 2];
        while (this.contents(tree, head, mx, my, mz) === SOLID) {
          frac -= 0.1;
          if (frac < 0) break;
          mf = f1 + (f2 - f1) * frac;
          mx = ax + frac * (bx - ax);
          my = ay + frac * (by - ay);
          mz = az + frac * (bz - az);
        }
        tr.fraction = mf;
        tr.x = mx;
        tr.y = my;
        tr.z = mz;
        return false;
      }
    }
    // the first hit of a body moving from a to b; through: a brush entity the body starts in is passed through (standing in
    // an open door's place), the world never is
    trace(hull, ax, ay, az, bx, by, bz, through) {
      const tree = hull === 0 ? this.bsp.nodes : this.bsp.clip, tr = this.tr;
      let best = null;
      for (const b of this.bodies) {
        const m = this.bsp.models[b.idx], g = b.org;
        if (b.idx &&
          (Math.max(ax, bx) < m.mins[0] + g[0] - 40 || Math.min(ax, bx) > m.maxs[0] + g[0] + 40 ||
            Math.max(ay, by) < m.mins[1] + g[1] - 40 || Math.min(ay, by) > m.maxs[1] + g[1] + 40 ||
            Math.max(az, bz) < m.mins[2] + g[2] - 40 || Math.min(az, bz) > m.maxs[2] + g[2] + 40)) continue;
        tr.allsolid = true;
        tr.startsolid = false;
        tr.fraction = 1;
        tr.nx = tr.ny = tr.nz = 0;
        tr.x = bx - g[0];
        tr.y = by - g[1];
        tr.z = bz - g[2];
        this.rhc(tree, m.head[hull], m.head[hull], 0, 1, ax - g[0], ay - g[1], az - g[2], bx - g[0], by - g[1], bz - g[2], tr);
        if (tr.allsolid) tr.startsolid = true;
        if (through && b.idx && tr.startsolid) continue;
        if (!best || tr.fraction < best.fraction || tr.startsolid) {
          best = { startsolid: tr.startsolid, fraction: tr.fraction, x: tr.x + g[0], y: tr.y + g[1], z: tr.z + g[2], nx: tr.nx, ny: tr.ny, nz: tr.nz };
          if (tr.startsolid) break;
        }
      }
      return best;
    }
  }

  root.NavBsp = { Bsp, Collision, SOLID_ENTITIES, FLOOR_ENTITIES, HULL_POINT, HULL_STAND, HULL_CROUCH, CROUCH_HALF, STAND_HALF, SOLID, vec };
})(typeof self !== "undefined" ? self : globalThis);
