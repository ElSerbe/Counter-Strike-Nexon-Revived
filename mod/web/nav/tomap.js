// A Studio map as a .map for Hammer, TrenchBroom or J.A.C.K. (GoldSrc, Valve 220), from the blocks vxl.js read, and a .wad with a
// plain texture for each kind of block, so it compiles as it is and its textures can be replaced one by one in the editor.
// A block is 40 units. What is next to each other and of one kind becomes one brush; what nothing can see is joined to whatever is
// around it. Slopes are wedges; the ones drawn as stairs are three steps of 13.333. Water, breakable boxes, ladders, doors, portals,
// buy zones, lamps and spawns become the game's own entities; the other devices (signals, scripts, shops) have no counterpart.
// How a block is turned is in the high 4 bits of its cell, worked out from Nexon's own maps (2027-01-01: behind a slope's high side
// there is a wall 80 to 89 % of the times): 0 up towards -y, 1 +y, 2 -x, 3 +x; the upside-down ones the same; for the blocks half as
// high, 4 and more are at the top of their cell.
"use strict";
(function (root) {
  const B = 40, WILD = 0xffff;
  const UP = [[0, -1], [0, 1], [-1, 0], [1, 0]];
  const num = (v) => String(Math.round(v * 1000) / 1000);

  function texture(id, name, liquid) {
    return ((liquid ? "!" : "") + id + "_" + (name || "block").toLowerCase().replace(/[^a-z0-9_]/g, "")).slice(0, 15);
  }

  // a convex solid: its faces as three points each, turned to look outwards
  function brush(faces, tex) {
    let c = [0, 0, 0], n = 0;
    for (const f of faces) for (const p of f) { n++; for (let k = 0; k < 3; k++) c[k] += p[k]; }
    c = c.map((v) => v / n);
    let out = "{\n";
    for (const [p, q, r] of faces) {
      const a = q.map((v, k) => v - p[k]), b = r.map((v, k) => v - p[k]);
      const normal = [b[1] * a[2] - b[2] * a[1], b[2] * a[0] - b[0] * a[2], b[0] * a[1] - b[1] * a[0]];
      const away = normal.reduce((s, v, k) => s + v * (p[k] - c[k]), 0) > 0;
      const size = normal.map(Math.abs), main = size[2] >= size[0] && size[2] >= size[1] ? 2 : size[0] >= size[1] ? 0 : 1;
      const uv = main === 2 ? "[ 1 0 0 0 ] [ 0 -1 0 0 ]" : main === 0 ? "[ 0 1 0 0 ] [ 0 0 -1 0 ]" : "[ 1 0 0 0 ] [ 0 0 -1 0 ]";
      for (const at of away ? [p, q, r] : [p, r, q]) out += "( " + at.map(num).join(" ") + " ) ";
      out += tex + " " + uv + " 0 1.25 1.25\n";
    }
    return out + "}\n";
  }
  function box(lo, hi, tex) {
    const [x0, y0, z0] = lo, [x1, y1, z1] = hi;
    return brush([[[x0, y0, z0], [x0, y1, z0], [x0, y0, z1]], [[x1, y0, z0], [x1, y1, z0], [x1, y0, z1]], [[x0, y0, z0], [x1, y0, z0], [x0, y0, z1]],
      [[x0, y1, z0], [x1, y1, z0], [x0, y1, z1]], [[x0, y0, z0], [x1, y0, z0], [x0, y1, z0]], [[x0, y0, z1], [x1, y0, z1], [x0, y1, z1]]], tex);
  }
  // a slope from lo to hi, high towards `up`; over: hanging from the ceiling
  function wedge(lo, hi, up, over, tex) {
    const k = up[0] ? 0 : 1, high = up[k] > 0 ? hi[k] : lo[k], low = up[k] > 0 ? lo[k] : hi[k], o = 1 - k;
    const at = (along, side, z) => { const p = [0, 0, z]; p[k] = along; p[o] = side; return p; };
    const flat = over ? hi[2] : lo[2], tip = over ? lo[2] : hi[2];
    return brush([[at(low, lo[o], flat), at(high, lo[o], flat), at(low, hi[o], flat)], [at(high, lo[o], flat), at(high, hi[o], flat), at(high, lo[o], tip)],
      [at(low, lo[o], flat), at(low, hi[o], flat), at(high, lo[o], tip)], [at(low, lo[o], flat), at(high, lo[o], flat), at(high, lo[o], tip)],
      [at(low, hi[o], flat), at(high, hi[o], flat), at(high, hi[o], tip)]], tex);
  }
  function stairs(lo, hi, up, over, tex) {
    const k = up[0] ? 0 : 1;
    let out = "";
    for (let i = 0; i < 3; i++) {
      const a = lo.slice(), b = hi.slice(), from = (B * i) / 3, to = (B * (i + 1)) / 3;
      if (up[k] > 0) { a[k] = lo[k] + from; b[k] = lo[k] + to; } else { a[k] = hi[k] - to; b[k] = hi[k] - from; }
      if (over) a[2] = hi[2] - to; else b[2] = lo[2] + to;
      out += box(a, b, tex);
    }
    return out;
  }

  // world: a NavVxl.World made with the turns kept; csv: voxel_list.csv as text -> { map, wad, brushes, notes }
  function make(world, csv, name) {
    const info = new Map();
    for (const line of (csv || "").split(/\r?\n/).slice(1)) {
      const c = line.split(",");
      if (+c[0] > 0) info.set(+c[0], { name: (c[1] || "").toUpperCase(), category: +c[2], attribute: +c[7] });
    }
    const of = (id) => info.get(id) || { name: "BLOCK", category: 0, attribute: 0 };
    // the part of the world with something in it
    const lo = [1e9, 1e9, 1e9], hi = [-1, -1, -1];
    const each = (fn) => {
      for (const [key, cells] of world.chunks) {
        const cx = (key % 24) * 16, cy = (((key / 24) | 0) % 24) * 16, cz = ((key / 576) | 0) * 16, turns = world.turns.get(key);
        for (let i = 0; i < 4096; i++) if (cells[i]) fn(cx + (i & 15), cy + ((i >> 4) & 15), cz + (i >> 8), cells[i], turns ? turns[i] : 0);
      }
    };
    each((x, y, z) => [x, y, z].forEach((v, k) => { lo[k] = Math.min(lo[k], v); hi[k] = Math.max(hi[k], v); }));
    if (hi[0] < 0) throw new Error("This Studio map has no blocks.");
    const n = [0, 1, 2].map((k) => hi[k] - lo[k] + 1), index = (x, y, z) => (z * n[1] + y) * n[0] + x;
    const total = n[0] * n[1] * n[2], cube = new Uint16Array(total);
    // (the middle of what's built goes to the middle of the map: the editors' world is 8192 units)
    const org = [-Math.round(n[0] / 2) * B, -Math.round(n[1] / 2) * B, -Math.round(n[2] / 2) * B];
    const corner = (x, y, z) => [org[0] + x * B, org[1] + y * B, org[2] + z * B];
    const odd = new Map(), used = new Map(), lost = new Map(), spawns = [], lamps = [];
    const put = (kind, id, turn, x, y, z) => {
      const key = kind + ":" + id + ":" + turn;
      if (!odd.has(key)) odd.set(key, { kind, id, turn, cells: new Set() });
      odd.get(key).cells.add(index(x, y, z));
    };
    each((bx, by, bz, id, turn) => {
      const x = bx - lo[0], y = by - lo[1], z = bz - lo[2], b = of(id);
      if (id === 81) return void spawns.push([x, y, z]);
      if (b.attribute === 2) return put("water", id, 0, x, y, z);
      if (b.category < 2) {
        if (b.attribute === 9 || b.attribute === 10) return put(b.name.includes("STAIR") ? "stairs" : "slope", id, (turn & 3) + (b.attribute === 10 ? 4 : 0), x, y, z);
        if (b.attribute === 8) return put("half", id, turn > 2 ? 1 : 0, x, y, z);
        if (b.attribute === 1) lamps.push([x, y, z]);
        cube[index(x, y, z)] = id;
        return;
      }
      if (/LADDER/.test(b.name)) return put("ladder", id, 0, x, y, z);
      if (/UNBREAKABLE/.test(b.name)) return void (cube[index(x, y, z)] = id);
      if (/BREAK|WEAKBOX|STRONGBOX/.test(b.name)) return put("break", id, 0, x, y, z);
      if (/CLIP$/.test(b.name)) return put("clip", id, 0, x, y, z);
      if (/BUYZONE/.test(b.name)) return put("buy", id, 0, x, y, z);
      if (world.kinds.solid[id] === 1) return void (cube[index(x, y, z)] = id);
      if (!world.kinds.role[id]) lost.set(b.name, (lost.get(b.name) || 0) + 1);
    });

    let brushes = 0;
    const tex = (id, liquid) => {
      const t = texture(id, of(id).name, liquid);
      used.set(t, id);
      return t;
    };
    // boxes of cells that go together: take(cell) -> its kind, 0 = no; can: the axes it may grow along
    const boxes = (take, clear, from, axes, fn) => {
      const grow = [1, 1, 1];
      for (const start of from) {
        let kind = take(start);
        if (!kind) continue;
        const s = [start % n[0], ((start / n[0]) | 0) % n[1], (start / (n[0] * n[1])) | 0];
        grow.fill(1);
        for (const k of axes) {
          for (;;) {
            if (s[k] + grow[k] >= n[k]) break;
            const a = s.slice(), g = grow.slice();
            a[k] = s[k] + grow[k];
            g[k] = 1;
            let now = kind, good = true;
            for (let z = 0; z < g[2] && good; z++)
              for (let y = 0; y < g[1] && good; y++)
                for (let x = 0; x < g[0] && good; x++) {
                  const t = take(index(a[0] + x, a[1] + y, a[2] + z));
                  if (!t || (t !== WILD && now !== WILD && t !== now)) good = false;
                  else if (now === WILD) now = t;
                }
            if (!good) break;
            kind = now;
            grow[k]++;
          }
        }
        for (let z = 0; z < grow[2]; z++) for (let y = 0; y < grow[1]; y++) for (let x = 0; x < grow[0]; x++) clear(index(s[0] + x, s[1] + y, s[2] + z));
        fn(corner(...s), corner(s[0] + grow[0], s[1] + grow[1], s[2] + grow[2]), kind, start);
      }
    };
    // the cubes; the ones between six others can be of any kind
    const hidden = new Uint8Array(total), full = (x, y, z) => x < 0 || y < 0 || z < 0 || x >= n[0] || y >= n[1] || z >= n[2] || cube[index(x, y, z)] > 0;
    const all = [];
    for (let z = 0, i = 0; z < n[2]; z++)
      for (let y = 0; y < n[1]; y++)
        for (let x = 0; x < n[0]; x++, i++)
          if (cube[i]) {
            all.push(i);
            hidden[i] = full(x - 1, y, z) && full(x + 1, y, z) && full(x, y - 1, z) && full(x, y + 1, z) && full(x, y, z - 1) && full(x, y, z + 1) ? 1 : 0;
          }
    const own = cube.slice();
    let solid = "", entities = "";
    const entity = (keys, body) => { entities += "{\n" + Object.keys(keys).map((k) => '"' + k + '" "' + keys[k] + '"\n').join("") + (body || "") + "}\n"; };
    boxes((i) => (cube[i] ? (hidden[i] ? WILD : cube[i]) : 0), (i) => { cube[i] = 0; }, all, [0, 1, 2], (a, b, kind, start) => {
      solid += box(a, b, tex(kind === WILD ? own[start] : kind));
      brushes++;
    });
    for (const o of odd.values()) {
      const turn = UP[o.turn & 3], sloped = o.kind === "slope" || o.kind === "stairs";
      const axes = o.kind === "half" ? [0, 1] : sloped ? [turn[0] ? 1 : 0] : [0, 1, 2];
      const alone = o.kind === "break"; // (each box breaks by itself)
      boxes((i) => (o.cells.has(i) ? 1 : 0), (i) => o.cells.delete(i), Array.from(o.cells).sort((a, b) => a - b), alone ? [] : axes, (a, b) => {
        brushes++;
        if (o.kind === "half") {
          if (o.turn) a[2] += B / 2; else b[2] -= B / 2;
          solid += box(a, b, tex(o.id));
        } else if (o.kind === "slope") solid += wedge(a, b, turn, o.turn > 3, tex(o.id));
        else if (o.kind === "stairs") {
          brushes += 2;
          solid += stairs(a, b, turn, o.turn > 3, tex(o.id));
        } else if (o.kind === "clip") solid += box(a, b, "clip");
        else if (o.kind === "water") entity({ classname: "func_water", rendermode: 2, renderamt: 120, skin: -3, WaveHeight: 0 }, box(a, b, tex(o.id, true)));
        else if (o.kind === "ladder") entity({ classname: "func_ladder" }, box(a, b, "aaatrigger"));
        else if (o.kind === "buy") entity({ classname: "func_buyzone", team: 0 }, box(a, b, "aaatrigger"));
        else entity({ classname: "func_breakable", health: /STRONG/.test(of(o.id).name) ? 300 : 60, material: 1 }, box(a, b, tex(o.id)));
      });
    }
    // doors and portals, already found by vxl.js
    const shift = [0, 1, 2].map((k) => org[k] - (world.corner[k] + lo[k] * B)), moved = (p) => p.map((v, k) => v + shift[k]);
    for (const e of world.entities) {
      const b = world.boxOf(e);
      if (e.classname === "vxl_door" && b) {
        brushes++;
        entity({ classname: "func_door", angles: "-90 0 0", speed: 100, wait: 4, lip: 4 }, box(moved(b.lo), moved(b.hi), tex(world.at(...b.lo.map((v, k) => Math.floor((v - world.corner[k]) / B + 0.5))))));
      } else if (e.classname === "trigger_teleport" && b) {
        brushes++;
        entity({ classname: "trigger_teleport", target: e.target }, box(moved(b.lo), moved(b.hi), "aaatrigger"));
      } else if (e.classname === "info_teleport_destination") entity({ classname: e.classname, targetname: e.targetname, origin: moved(e.origin.split(" ").map(Number)).map(num).join(" ") });
    }
    spawns.forEach((s, i) => {
      const p = corner(...s);
      entity({ classname: i % 2 ? "info_player_deathmatch" : "info_player_start", origin: [p[0] + B / 2, p[1] + B / 2, p[2] + 37].join(" "), angles: "0 0 0" });
    });
    for (const l of lamps) {
      const p = corner(...l);
      if (!l[2] || own[index(l[0], l[1], l[2] - 1)]) continue;
      entity({ classname: "light", origin: [p[0] + B / 2, p[1] + B / 2, p[2] - 8].join(" "), _light: "255 240 210 150" });
    }
    // the sky around it, or the compiler calls it a leak
    const a = corner(-1, -1, -1), b = corner(n[0] + 1, n[1] + 1, n[2] + 8), T = 16;
    for (let k = 0; k < 3; k++)
      for (const end of [a, b]) {
        const p = a.map((v) => v - T), q = b.map((v) => v + T);
        if (end === a) q[k] = a[k]; else p[k] = b[k];
        solid += box(p, q, "sky");
        brushes++;
      }
    entity({ classname: "light_environment", origin: [0, 0, num(b[2] - 40)].join(" "), angles: "0 45 0", pitch: -60, _light: "255 246 226 180", _diffuse_light: "160 180 210 80" });
    const file = name.replace(/[^A-Za-z0-9_-]/g, "_");
    const map = '{\n"classname" "worldspawn"\n"mapversion" "220"\n"wad" "' + file + '.wad"\n"skyname" "desert"\n"MaxRange" "16384"\n' + solid + "}\n" + entities;
    const notes = [], most = Math.max(...n.map((v, k) => v * B + (k === 2 ? 9 : 2) * B));
    if (most > 8192) notes.push("it's " + most + " units across, more than the 8192 a GoldSrc map can have");
    if (brushes > 8192) notes.push(brushes + " brushes: too many for most compilers");
    if (lost.size) notes.push("left out: " + Array.from(lost.keys()).slice(0, 6).join(", ").toLowerCase() + (lost.size > 6 ? " and " + (lost.size - 6) + " more kinds" : ""));
    return { file, map, wad: wad(used, world.kinds.tone), brushes, notes, kinds: used.size };
  }

  // ---- WAD3: a flat colour for each kind of block, darker along its edge so that the blocks can be told apart
  function wad(used, tone) {
    const S = 32, list = Array.from(used), colours = new Map(list.map(([t, id]) => [t, [0, 1, 2].map((k) => tone[id * 3 + k] * 255)]));
    for (const [t, c] of [["sky", [110, 150, 200]], ["clip", [200, 40, 40]], ["aaatrigger", [255, 180, 0]]]) colours.set(t, c);
    const pixels = S * S + 256 + 64 + 16, one = 40 + pixels + 2 + 768 + 2, out = new Uint8Array(12 + colours.size * (one + 32)), dv = new DataView(out.buffer);
    const text = (at, s) => { for (let i = 0; i < s.length; i++) out[at + i] = s.charCodeAt(i); };
    text(0, "WAD3");
    dv.setUint32(4, colours.size, true);
    dv.setUint32(8, 12 + colours.size * one, true);
    let i = 0;
    for (const [t, c] of colours) {
      const at = 12 + i * one, dir = 12 + colours.size * one + i * 32;
      text(at, t);
      dv.setUint32(at + 16, S, true);
      dv.setUint32(at + 20, S, true);
      let p = 40;
      for (let mip = 0; mip < 4; mip++) {
        const s = S >> mip;
        dv.setUint32(at + 24 + mip * 4, p, true);
        for (let y = 0; y < s; y++) for (let x = 0; x < s; x++) out[at + p + y * s + x] = !x || !y || x === s - 1 || y === s - 1 ? 1 : (x ^ y) & 8 >> mip ? 2 : 0;
        p += s * s;
      }
      dv.setUint16(at + p, 256, true);
      [1, 0.72, 0.95].forEach((f, j) => c.forEach((v, k) => { out[at + p + 2 + j * 3 + k] = Math.min(255, v * f); }));
      dv.setUint32(dir, at, true);
      dv.setUint32(dir + 4, one, true);
      dv.setUint32(dir + 8, one, true);
      out[dir + 12] = 0x43;
      text(dir + 16, t);
      i++;
    }
    return out;
  }

  root.NavToMap = { make };
})(typeof self !== "undefined" ? self : globalThis);
