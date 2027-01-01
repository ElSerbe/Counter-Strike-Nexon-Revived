// A Studio map (.vxl, the game's voxel world) for the navigation mesh editor: the same things bsp.js gives for a
// GoldSrc map (what to draw, what stops a body, where players start), so gen.js, view.js and app.js work on both.
// Also runs inside gen.js' worker. The file (tools/gen_vxl.py has the format, from hw.dll's CVoxelDoc / CVoxelWorld):
//   "csov" "...." u32 20151001 | u32 size | 5 LZMA properties | LZMA stream
//   the text inside: [section] then key=value or key:<u32 length><bytes> lines, "+" for a key again
//   [chunk]: one blob for each 16 x 16 x 16 blocks: u16 0, u16 size, x, y, z, how it's packed
//     (0 no blocks, 7 as they are: 4096 u16, index z * 256 + y * 16 + x, 8 that packed by QuickLZ (level 3),
//      9 runs: [u32 air][u16 n][n blocks]... ending with air); a block's kind is its low 12 bits
// The world is 384 x 384 x 192 blocks of 40 units around the map's middle (hw.dll: the block's size 0x2b53e70, the
// sizes at 0x2df915c, the corner = -size * 40 / 2), so block (0, 0, 0) starts at -7680 -7680 -3840.
// What a kind of block is comes from the game's resource/voxel/voxel_list.csv (the launcher hands it over): cubes,
// steps and slopes (taken as half a block high: a body gets up them with a hop either way), water and the devices
// (spawns, areas, gates: nothing a body runs into).
// Devices: a device is a block of its kind in the grid plus a record in [entity] (hw.dll CVoxelWorld::Load 0x2247990,
// the record written by C_VoxelEntity's save 0x221b310): u32 place (x | y << 10 | (z | 0x400) << 20), a byte, then for
// the kinds that send signals 5 x u32, the places of the devices it is linked to (0 = none), a u32 0 and the kind's
// own fields. Read here:
//   - portals (PORTAL): a body that walks into one comes out at the portal it is linked to: a teleport of the mesh;
//   - doors (the ..DOOR.. blocks, gates, turnstiles): open to a body, as the mesh has to cross them; shown by name;
//   - pistons (PISTON): a solid block, shown by name (what it pushes when it gets a signal isn't worked out).
"use strict";
(function (root) {
  const BLOCK = 40, NX = 384, NY = 384, NZ = 192, X0 = -7680, Y0 = -7680, Z0 = -3840;
  const HALF = [[0, 0, 0], [16, 16, 36], [0, 0, 0], [16, 16, 18]]; // hulls: point, standing, -, crouching
  const EPS = 0.03125;
  const AIR = 0, CUBE = 1, LOW = 2;
  const MAP_BSP_SIZE = 5120; // maps/vxl_empty.bsp, what the game loads for every Studio map: the size a mesh's header has to say
  const SPAWN_BLOCK = 81; // PLAYER_SPAWN
  const DOOR = 1, PISTON = 2, PORTAL = 3;
  const DOOR_NAMES = /DOOR|PORTCULLIS|TURNSTILE|CROSSGATE|POLICE_B_GATE/, NOT_DOORS = /DOORTRAP/;
  // devices that are a block to a body (the others are places, switches, lights and the like)
  const SOLID_DEVICES = /^PISTON$|CLIP$|UNBREAKABLE|BREAK|WEAKBOX|STRONGBOX|CUSTOM_NORMAL_BLOCK|BARRICADE|_SURF|SURF\d/;

  // ---- LZMA (the reference decoder), one stream of a known size
  function lzma(props, src, pos, size) {
    let d = props[0];
    if (d >= 9 * 5 * 5) throw new Error("This Studio map's file is damaged.");
    const lc = d % 9;
    d = (d / 9) | 0;
    const lp = d % 5, pb = (d / 5) | 0;
    let dict = props[1] | (props[2] << 8) | (props[3] << 16) | (props[4] << 24);
    const out = new Uint8Array(size);
    let range = 0xffffffff, code = 0, at = pos + 1;
    for (let i = 0; i < 4; i++) code = ((code << 8) | src[at++]) >>> 0;
    const probs = (n) => new Uint16Array(n).fill(1024);
    const bit = (p, i) => {
      const bound = (range >>> 11) * p[i];
      let b;
      if (code < bound) {
        range = bound;
        p[i] += (2048 - p[i]) >> 5;
        b = 0;
      } else {
        range = (range - bound) >>> 0;
        code = (code - bound) >>> 0;
        p[i] -= p[i] >> 5;
        b = 1;
      }
      if (range < 0x1000000) {
        range = (range << 8) >>> 0;
        code = ((code << 8) | (at < src.length ? src[at++] : 0)) >>> 0;
      }
      return b;
    };
    const direct = (n) => {
      let r = 0;
      for (; n > 0; n--) {
        range >>>= 1;
        code = (code - range) >>> 0;
        const t = 0 - (code >>> 31);
        code = (code + (range & t)) >>> 0;
        if (range < 0x1000000) {
          range = (range << 8) >>> 0;
          code = ((code << 8) | (at < src.length ? src[at++] : 0)) >>> 0;
        }
        r = ((r << 1) + t + 1) >>> 0;
      }
      return r;
    };
    const tree = (p, base, bits) => {
      let m = 1;
      for (let i = 0; i < bits; i++) m = (m << 1) + bit(p, base + m);
      return m - (1 << bits);
    };
    const reverse = (p, base, bits) => {
      let m = 1, sym = 0;
      for (let i = 0; i < bits; i++) {
        const b = bit(p, base + m);
        m = (m << 1) + b;
        sym |= b << i;
      }
      return sym;
    };
    const lenCoder = () => ({ choice: probs(2), low: probs(16 << 3), mid: probs(16 << 3), high: probs(256) });
    const len = (c, ps) => {
      if (!bit(c.choice, 0)) return tree(c.low, ps << 3, 3);
      if (!bit(c.choice, 1)) return 8 + tree(c.mid, ps << 3, 3);
      return 16 + tree(c.high, 0, 8);
    };
    const lit = probs(0x300 << (lc + lp)), isMatch = probs(12 << 4), isRep = probs(12), isRepG0 = probs(12), isRepG1 = probs(12),
      isRepG2 = probs(12), isRep0Long = probs(12 << 4), posSlot = probs(4 << 6), posSpec = probs(1 + 128 - 14), align = probs(16),
      lenDec = lenCoder(), repLen = lenCoder();
    let rep0 = 0, rep1 = 0, rep2 = 0, rep3 = 0, state = 0, n = 0;
    while (n < size) {
      const ps = n & ((1 << pb) - 1);
      if (!bit(isMatch, (state << 4) + ps)) {
        const prev = n ? out[n - 1] : 0, base = 0x300 * (((n & ((1 << lp) - 1)) << lc) + (prev >> (8 - lc)));
        let sym = 1;
        if (state >= 7) {
          let mb = out[n - rep0 - 1];
          do {
            const m = (mb >> 7) & 1;
            mb <<= 1;
            const b = bit(lit, base + ((1 + m) << 8) + sym);
            sym = (sym << 1) | b;
            if (m !== b) break;
          } while (sym < 0x100);
        }
        while (sym < 0x100) sym = (sym << 1) | bit(lit, base + sym);
        out[n++] = sym & 0xff;
        state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
        continue;
      }
      let length;
      if (bit(isRep, state)) {
        if (!n) throw new Error("This Studio map's file is damaged.");
        if (!bit(isRepG0, state)) {
          if (!bit(isRep0Long, (state << 4) + ps)) {
            state = state < 7 ? 9 : 11;
            out[n] = out[n - rep0 - 1];
            n++;
            continue;
          }
        } else {
          let dist;
          if (!bit(isRepG1, state)) dist = rep1;
          else {
            if (!bit(isRepG2, state)) dist = rep2;
            else {
              dist = rep3;
              rep3 = rep2;
            }
            rep2 = rep1;
          }
          rep1 = rep0;
          rep0 = dist;
        }
        length = len(repLen, ps);
        state = state < 7 ? 8 : 11;
      } else {
        rep3 = rep2;
        rep2 = rep1;
        rep1 = rep0;
        length = len(lenDec, ps);
        state = state < 7 ? 7 : 10;
        const slot = tree(posSlot, (length < 4 ? length : 3) << 6, 6);
        if (slot < 4) rep0 = slot;
        else {
          const bits = (slot >> 1) - 1;
          let dist = (2 | (slot & 1)) << bits;
          if (slot < 14) dist += reverse(posSpec, dist - slot, bits);
          else {
            dist += direct(bits - 4) << 4;
            dist += reverse(align, 0, 4);
          }
          rep0 = dist >>> 0;
        }
        if (rep0 === 0xffffffff) break; // the end mark
      }
      length += 2;
      if (rep0 >= n) throw new Error("This Studio map's file is damaged.");
      for (let i = 0; i < length && n < size; i++, n++) out[n] = out[n - rep0 - 1];
    }
    if (n < size) throw new Error("This Studio map's file ends too soon.");
    return out;
  }

  // ---- QuickLZ 1.5, level 3 (how the game packs most chunks)
  function quicklz(src, pos) {
    const flags = src[pos];
    if (!(flags & 1) || !(flags & 2) || ((flags >> 2) & 3) !== 3) return null;
    const size = src[pos + 5] | (src[pos + 6] << 8) | (src[pos + 7] << 16) | (src[pos + 8] << 24);
    if (size !== 8192) return null;
    const out = new Uint8Array(size), lastMatch = size - 11;
    const u32 = (i) => (src[i] | (src[i + 1] << 8) | (src[i + 2] << 16) | ((src[i + 3] << 24) >>> 0)) >>> 0;
    let s = pos + 9, n = 0, cword = 1;
    for (;;) {
      if (cword === 1) {
        cword = u32(s);
        s += 4;
      }
      const fetch = u32(s);
      if (cword & 1) {
        cword >>>= 1;
        let off, len;
        if ((fetch & 3) === 0) { off = (fetch & 0xff) >> 2; len = 3; s += 1; }
        else if ((fetch & 2) === 0) { off = (fetch & 0xffff) >> 2; len = 3; s += 2; }
        else if ((fetch & 1) === 0) { off = (fetch & 0xffff) >> 6; len = ((fetch >> 2) & 15) + 3; s += 2; }
        else if ((fetch & 127) !== 3) { off = (fetch >>> 7) & 0x1ffff; len = ((fetch >> 2) & 0x1f) + 2; s += 3; }
        else { off = fetch >>> 15; len = ((fetch >>> 7) & 255) + 3; s += 4; }
        if (!off || off > n || n + len > size) return null;
        for (let i = 0; i < len; i++, n++) out[n] = out[n - off];
      } else if (n < lastMatch) {
        out[n++] = src[s++];
        cword >>>= 1;
      } else {
        while (n < size) {
          if (cword === 1) {
            s += 4;
            cword = 0x80000000;
          }
          out[n++] = src[s++];
          cword >>>= 1;
        }
        return out;
      }
    }
  }

  // voxel_list.csv -> what each kind of block is to a body, and a colour to draw it in
  const TONES = [[/RED|BLOOD|FLAME|LAVA/, [0.78, 0.3, 0.27]], [/ORANGE/, [0.85, 0.5, 0.25]], [/YELLOW|SAND|DUST|DESERT/, [0.8, 0.72, 0.45]],
    [/GREEN|GRASS|JUNGLE|LEAF|TREE/, [0.38, 0.62, 0.36]], [/BLUE|WATER|ICE|SNOW/, [0.36, 0.55, 0.8]], [/PURPLE|VIOLET|PINK/, [0.62, 0.42, 0.72]],
    [/BLACK|DARK|COAL/, [0.25, 0.25, 0.28]], [/WHITE|MARBLE/, [0.86, 0.86, 0.84]], [/WOOD|BOARD|BOX|BRIDGE/, [0.58, 0.44, 0.3]],
    [/IRON|METAL|STEEL|SPACE/, [0.55, 0.58, 0.63]], [/BRICK|TOWN/, [0.66, 0.42, 0.36]], [/GROUND|DIRT|MUD/, [0.52, 0.44, 0.34]]];
  function kinds(csv) {
    const solid = new Uint8Array(4096), tone = new Float32Array(4096 * 3).fill(0.62), role = new Uint8Array(4096);
    solid.fill(CUBE);
    solid[0] = AIR;
    if (!csv) return { solid, tone, role, known: false };
    for (const line of csv.split(/\r?\n/).slice(1)) {
      // (the first eight columns have no quoted commas)
      const c = line.split(","), id = parseInt(c[0], 10), category = parseInt(c[2], 10), attribute = parseInt(c[7], 10);
      if (!(id > 0 && id < 4096)) continue;
      const name = (c[1] || "").toUpperCase(), t = TONES.find((x) => x[0].test(name)), v = 0.92 + ((id * 37) % 17) / 100;
      solid[id] = category >= 2 || attribute === 2 ? AIR : category === 0 && (attribute === 8 || attribute === 9) ? LOW : CUBE;
      if (category === 3) {
        role[id] = name === "PORTAL" ? PORTAL : name === "PISTON" ? PISTON : DOOR_NAMES.test(name) && !NOT_DOORS.test(name) ? DOOR : 0;
        if (SOLID_DEVICES.test(name) && attribute !== 2) solid[id] = CUBE;
      }
      for (let k = 0; k < 3; k++) tone[id * 3 + k] = (t ? t[1][k] : 0.62) * v;
    }
    return { solid, tone, role, known: true };
  }

  class World {
    // buffer: the .vxl file; csv: the game's voxel_list.csv as text (without it every block is a cube)
    // turns: how each block is turned is kept too (tomap.js)
    constructor(buffer, csv, turns) {
      const raw = new Uint8Array(buffer), dv = new DataView(buffer);
      if (raw.length < 21 || String.fromCharCode(raw[0], raw[1], raw[2], raw[3]) !== "csov") throw new Error("This isn't a Studio map (.vxl).");
      const body = lzma(raw.subarray(16, 21), raw, 21, dv.getUint32(12, true));
      this.voxels = true;
      this.grid = 20; // half a block: the middle of a one-block passage is always on it
      this.size = MAP_BSP_SIZE;
      this.fileSize = raw.length;
      this.kinds = kinds(csv);
      this.chunks = new Map();
      this.turns = turns ? new Map() : null;
      this.corner = [X0, Y0, Z0];
      this.blocks = 0;
      this.readChunks(body);
      this.bounds();
      this.entities = [{ classname: "worldspawn" }];
      for (const [x, y, z] of this.spawns) this.entities.push({ classname: "info_player_start", origin: x + " " + y + " " + z });
      this.readDevices(body);
    }

    // doors, pistons and portals, as bsp.js would have a map's brush entities (a box each, in models)
    readDevices(body) {
      const role = this.kinds.role, cells = new Map(), key = (x, y, z) => x | (y << 10) | (z << 20);
      for (const [ck, data] of this.chunks) {
        const cx = (ck % 24) * 16, cy = (((ck / 24) | 0) % 24) * 16, cz = ((ck / 576) | 0) * 16;
        for (let i = 0; i < 4096; i++) if (role[data[i]]) cells.set(key(cx + (i & 15), cy + ((i >> 4) & 15), cz + (i >> 8)), data[i]);
      }
      this.devices = { doors: 0, pistons: 0, portals: 0, linked: 0 };
      if (!cells.size) return;
      const box = (lo, hi) => {
        this.models.push({ mins: [X0 + lo[0] * BLOCK, Y0 + lo[1] * BLOCK, Z0 + lo[2] * BLOCK], maxs: [X0 + (hi[0] + 1) * BLOCK, Y0 + (hi[1] + 1) * BLOCK, Z0 + (hi[2] + 1) * BLOCK], head: [0, 0, 0, 0], firstFace: 0, faces: 0 });
        return "*" + (this.models.length - 1);
      };
      const xyz = (k) => [k & 0x3ff, (k >> 10) & 0x3ff, (k >> 20) & 0x3ff];
      // a door of several blocks is one door: the blocks of one kind that touch
      const seen = new Set();
      for (const [k, id] of cells) {
        if (seen.has(k) || role[id] === PORTAL) continue;
        const lo = xyz(k), hi = xyz(k), todo = [k];
        seen.add(k);
        while (todo.length) {
          const c = xyz(todo.pop());
          for (let q = 0; q < 3; q++) {
            lo[q] = Math.min(lo[q], c[q]);
            hi[q] = Math.max(hi[q], c[q]);
          }
          for (const [dx, dy, dz] of [[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]]) {
            const n = key(c[0] + dx, c[1] + dy, c[2] + dz);
            if (role[id] === DOOR && cells.get(n) === id && !seen.has(n)) {
              seen.add(n);
              todo.push(n);
            }
          }
        }
        const door = role[id] === DOOR;
        this.devices[door ? "doors" : "pistons"]++;
        this.entities.push({ classname: door ? "vxl_door" : "vxl_piston", model: box(lo, hi) });
      }
      // the portals' links, from their records
      const links = new Map();
      const dv = new DataView(body.buffer, body.byteOffset, body.byteLength);
      let p = -1;
      for (let i = 0; i + 9 <= body.length; i++)
        if (body[i] === 0x5b && body[i + 1] === 0x65 && String.fromCharCode(...body.subarray(i, i + 9)) === "[entity]\n" && (i === 0 || body[i - 1] === 0x0a)) p = i + 9;
      while (p >= 0 && p < body.length && body[p] !== 0x5b) {
        let k = p;
        while (k < body.length && body[k] !== 0x3a && body[k] !== 0x3d && body[k] !== 0x0a) k++;
        if (k >= body.length) break;
        if (body[k] !== 0x3a) {
          while (k < body.length && body[k] !== 0x0a) k++;
          p = k + 1;
          continue;
        }
        const n = dv.getUint32(k + 1, true), b = k + 5;
        p = b + n + 1;
        if (n < 25 || b + n > body.length) continue;
        const at = dv.getUint32(b, true) & 0x3fffffff;
        if (role[cells.get(at)] !== PORTAL) continue;
        const out = [];
        for (let j = 0; j < 5; j++) {
          const to = dv.getUint32(b + 5 + j * 4, true) & 0x3fffffff;
          if (dv.getUint32(b + 5 + j * 4, true) && to !== at && role[cells.get(to)] === PORTAL) out.push(to);
        }
        links.set(at, out);
      }
      for (const [k, id] of cells) {
        if (role[id] !== PORTAL) continue;
        this.devices.portals++;
        const c = xyz(k), out = links.get(k) || [];
        this.entities.push({ classname: "info_teleport_destination", targetname: "portal" + k, origin: [X0 + (c[0] + 0.5) * BLOCK, Y0 + (c[1] + 0.5) * BLOCK, Z0 + (c[2] + 0.5) * BLOCK].join(" ") });
        if (out.length) this.devices.linked++;
        // (one teleport for each portal it leads to; the first one carries the name)
        if (!out.length) this.entities.push({ classname: "vxl_portal", model: box(c, c) });
        for (const to of out) this.entities.push({ classname: "trigger_teleport", model: box(c, c), target: "portal" + to });
      }
    }

    readChunks(body) {
      const find = (text, from) => {
        const t = Array.from(text, (c) => c.charCodeAt(0));
        outer: for (let i = from; i + t.length <= body.length; i++) {
          for (let k = 0; k < t.length; k++) if (body[i + k] !== t[k]) continue outer;
          return i;
        }
        return -1;
      };
      let p = find("[chunk]\n", 0);
      if (p < 0) throw new Error("This Studio map has no blocks section.");
      p += 8;
      const dv = new DataView(body.buffer, body.byteOffset, body.byteLength);
      this.spawns = [];
      while (p < body.length && body[p] !== 0x5b /* [ */) {
        let k = p;
        while (k < body.length && body[k] !== 0x3a /* : */ && body[k] !== 0x3d /* = */ && body[k] !== 0x0a) k++;
        if (k >= body.length) break;
        if (body[k] !== 0x3a) {
          // a text line (version=...)
          while (k < body.length && body[k] !== 0x0a) k++;
          p = k + 1;
          continue;
        }
        const n = dv.getUint32(k + 1, true), b = k + 5;
        p = b + n + 1;
        if (n < 8 || b + n > body.length) continue;
        const cx = body[b + 4], cy = body[b + 5], cz = body[b + 6], enc = body[b + 7];
        if (!enc || cx >= NX / 16 || cy >= NY / 16 || cz >= NZ / 16) continue;
        const cells = new Uint16Array(4096);
        if (enc === 7 && n >= 8 + 8192) for (let i = 0; i < 4096; i++) cells[i] = dv.getUint16(b + 8 + i * 2, true);
        else if (enc === 8) {
          const data = quicklz(body, b + 8);
          if (!data) throw new Error("A part of this Studio map is packed in a way the editor can't read.");
          for (let i = 0; i < 4096; i++) cells[i] = data[i * 2] | (data[i * 2 + 1] << 8);
        } else if (enc === 9) {
          let q = b + 8, i = 0;
          while (q + 4 <= b + n && i < 4096) {
            i += dv.getUint32(q, true);
            q += 4;
            if (q + 2 > b + n || i >= 4096) break;
            const c = dv.getUint16(q, true);
            q += 2;
            for (let j = 0; j < c && i < 4096 && q + 2 <= b + n; j++, q += 2) cells[i++] = dv.getUint16(q, true);
          }
        } else continue;
        let used = 0;
        const turned = this.turns && new Uint8Array(4096);
        for (let i = 0; i < 4096; i++) {
          if (turned) turned[i] = cells[i] >> 12;
          const id = (cells[i] &= 0xfff);
          if (!id) continue;
          used++;
          if (id === SPAWN_BLOCK)
            this.spawns.push([X0 + (cx * 16 + (i & 15) + 0.5) * BLOCK, Y0 + (cy * 16 + ((i >> 4) & 15) + 0.5) * BLOCK, Z0 + (cz * 16 + (i >> 8)) * BLOCK + 40]);
        }
        if (!used) continue;
        this.blocks += used;
        this.chunks.set((cz * 24 + cy) * 24 + cx, cells);
        if (turned) this.turns.set((cz * 24 + cy) * 24 + cx, turned);
      }
    }

    // the kind of block at a block's place (0 outside the world)
    at(bx, by, bz) {
      if (bx < 0 || by < 0 || bz < 0 || bx >= NX || by >= NY || bz >= NZ) return 0;
      const c = this.chunks.get(((bz >> 4) * 24 + (by >> 4)) * 24 + (bx >> 4));
      return c ? c[((bz & 15) << 8) | ((by & 15) << 4) | (bx & 15)] : 0;
    }
    // how high a body finds the block there: 0 nothing, 40 a cube, 20 a step or a slope
    height(bx, by, bz) {
      const k = this.kinds.solid[this.at(bx, by, bz)];
      return k === CUBE ? BLOCK : k === LOW ? BLOCK / 2 : 0;
    }

    bounds() {
      const lo = [NX, NY, NZ], hi = [0, 0, 0];
      for (const key of this.chunks.keys()) {
        const c = [key % 24, ((key / 24) | 0) % 24, (key / 576) | 0];
        for (let k = 0; k < 3; k++) {
          lo[k] = Math.min(lo[k], c[k] * 16);
          hi[k] = Math.max(hi[k], c[k] * 16 + 16);
        }
      }
      if (!this.chunks.size) lo.fill(0);
      const org = [X0, Y0, Z0];
      this.models = [{ mins: lo.map((v, k) => org[k] + v * BLOCK), maxs: hi.map((v, k) => org[k] + v * BLOCK + (k === 2 ? 120 : 0)), head: [0, 0, 0, 0], firstFace: 0, faces: 0 }];
    }

    modelOf(e) {
      const m = e.model || "";
      if (m[0] !== "*") return 0;
      const i = parseInt(m.slice(1), 10);
      return i > 0 && i < this.models.length ? i : 0;
    }
    boxOf(e) {
      const i = this.modelOf(e);
      return i ? { lo: this.models[i].mins.slice(), hi: this.models[i].maxs.slice() } : null;
    }
    makeCollision() { return new Collision(this); }

    // where a mesh can start besides the spawns: the top of a block every few blocks, all over the map
    seeds() {
      const pts = [];
      for (const [key, cells] of this.chunks) {
        const cx = key % 24, cy = ((key / 24) | 0) % 24, cz = (key / 576) | 0;
        // every few blocks, and the first top found on each level (a thin wall's top is between those)
        for (let z = 0; z < 16; z++) {
          let first = true;
          for (let y = 0; y < 16; y++)
            for (let x = 0; x < 16; x++) {
              const lattice = x % 6 === 2 && y % 6 === 2;
              if ((!lattice && !first) || !this.kinds.solid[cells[(z << 8) | (y << 4) | x]]) continue;
              const bx = cx * 16 + x, by = cy * 16 + y, bz = cz * 16 + z;
              if (this.height(bx, by, bz + 1) || this.height(bx, by, bz + 2)) continue;
              pts.push([X0 + (bx + 0.5) * BLOCK, Y0 + (by + 0.5) * BLOCK, Z0 + (bz + 1) * BLOCK + 30]);
              first = false;
            }
        }
      }
      return pts;
    }

    // ---- what to draw: the faces that have no cube against them, joined along their rows
    geometry() {
      const P = [], T = [], tone = this.kinds.tone, kind = this.kinds.solid;
      // the six sides: [the neighbour's step, the axis runs go along, the shade]
      const SIDES = [[[0, 0, 1], 0, 1.0], [[0, 0, -1], 0, 0.55], [[1, 0, 0], 1, 0.8], [[-1, 0, 0], 1, 0.7], [[0, 1, 0], 0, 0.86], [[0, -1, 0], 0, 0.64]];
      const quad = (id, side, bx, by, bz, run, h) => {
        const [n, along, shade] = SIDES[side], len = [1, 1, 1];
        len[along] = run;
        const x0 = X0 + bx * BLOCK, y0 = Y0 + by * BLOCK, z0 = Z0 + bz * BLOCK, x1 = x0 + len[0] * BLOCK, y1 = y0 + len[1] * BLOCK, z1 = z0 + h;
        let v;
        if (n[2] > 0) v = [[x0, y0, z1], [x1, y0, z1], [x1, y1, z1], [x0, y1, z1]];
        else if (n[2] < 0) v = [[x0, y0, z0], [x0, y1, z0], [x1, y1, z0], [x1, y0, z0]];
        else if (n[0] > 0) v = [[x1, y0, z0], [x1, y1, z0], [x1, y1, z1], [x1, y0, z1]];
        else if (n[0] < 0) v = [[x0, y0, z0], [x0, y0, z1], [x0, y1, z1], [x0, y1, z0]];
        else if (n[1] > 0) v = [[x0, y1, z0], [x0, y1, z1], [x1, y1, z1], [x1, y1, z0]];
        else v = [[x0, y0, z0], [x1, y0, z0], [x1, y0, z1], [x0, y0, z1]];
        for (const c of [0, 1, 2, 0, 2, 3]) {
          P.push(v[c][0], v[c][1], v[c][2]);
          T.push(tone[id * 3] * shade, tone[id * 3 + 1] * shade, tone[id * 3 + 2] * shade);
        }
      };
      const shown = (id, side, bx, by, bz) => {
        const n = SIDES[side][0], k = kind[id];
        if (!k) return false;
        if (k === LOW && side === 0) return true;
        return kind[this.at(bx + n[0], by + n[1], bz + n[2])] !== CUBE;
      };
      for (const [key, cells] of this.chunks) {
        const cx = (key % 24) * 16, cy = (((key / 24) | 0) % 24) * 16, cz = ((key / 576) | 0) * 16;
        for (let side = 0; side < 6; side++) {
          const along = SIDES[side][1];
          for (let z = 0; z < 16; z++)
            for (let a = 0; a < 16; a++) {
              // a row of the chunk along x (or y for the sides facing x)
              let start = -1, sid = 0;
              for (let b = 0; b <= 16; b++) {
                const x = along === 0 ? b : a, y = along === 0 ? a : b;
                const id = b < 16 ? cells[(z << 8) | (y << 4) | x] : 0;
                const on = id && shown(id, side, cx + x, cy + y, cz + z) ? id : 0;
                if (on === sid && on) continue;
                if (sid) {
                  const s = along === 0 ? [cx + start, cy + a] : [cx + a, cy + start];
                  quad(sid, side, s[0], s[1], cz + z, b - start, kind[sid] === LOW ? BLOCK / 2 : BLOCK);
                }
                sid = on;
                start = b;
              }
            }
        }
      }
      const count = P.length / 3, uv = new Float32Array(count * 2).fill(0.25);
      return { atlas: new Uint8Array(16).fill(255), width: 2, height: 2, pos: new Float32Array(P), uv, tint: new Float32Array(T), count };
    }
  }

  // A body's box against the blocks: the same answers as bsp.js' Collision
  class Collision {
    constructor(world) {
      this.w = world;
      this.bodies = [];
    }
    solid(hull, x, y, z) {
      const h = HALF[hull], w = this.w;
      const x0 = Math.floor((x - h[0] - X0) / BLOCK), x1 = Math.floor((x + h[0] - X0 - 1e-6) / BLOCK), y0 = Math.floor((y - h[1] - Y0) / BLOCK),
        y1 = Math.floor((y + h[1] - Y0 - 1e-6) / BLOCK), z0 = Math.floor((z - h[2] - Z0) / BLOCK), z1 = Math.floor((z + h[2] - Z0 - 1e-6) / BLOCK);
      for (let bz = z0; bz <= Math.max(z0, z1); bz++)
        for (let by = y0; by <= Math.max(y0, y1); by++)
          for (let bx = x0; bx <= Math.max(x0, x1); bx++) {
            const t = w.height(bx, by, bz);
            if (t && z - h[2] < Z0 + bz * BLOCK + t && (h[0] ? x + h[0] > X0 + bx * BLOCK && x - h[0] < X0 + (bx + 1) * BLOCK && y + h[1] > Y0 + by * BLOCK && y - h[1] < Y0 + (by + 1) * BLOCK && z + h[2] > Z0 + bz * BLOCK : true)) return true;
          }
      return false;
    }
    // one stretch of a move, short enough to look at every block around it
    piece(h, ax, ay, az, bx, by, bz, out) {
      const w = this.w, dx = bx - ax, dy = by - ay, dz = bz - az;
      const i0 = Math.floor((Math.min(ax, bx) - h[0] - X0) / BLOCK), i1 = Math.floor((Math.max(ax, bx) + h[0] - X0) / BLOCK),
        j0 = Math.floor((Math.min(ay, by) - h[1] - Y0) / BLOCK), j1 = Math.floor((Math.max(ay, by) + h[1] - Y0) / BLOCK),
        k0 = Math.floor((Math.min(az, bz) - h[2] - Z0) / BLOCK), k1 = Math.floor((Math.max(az, bz) + h[2] - Z0) / BLOCK);
      let best = 2, bn = 0, bs = 0;
      for (let k = k0; k <= k1; k++)
        for (let j = j0; j <= j1; j++)
          for (let i = i0; i <= i1; i++) {
            const t = w.height(i, j, k);
            if (!t) continue;
            // the block grown by the body: a point moving from a to b
            const lo = [X0 + i * BLOCK - h[0], Y0 + j * BLOCK - h[1], Z0 + k * BLOCK - h[2]], hi = [X0 + (i + 1) * BLOCK + h[0], Y0 + (j + 1) * BLOCK + h[1], Z0 + k * BLOCK + t + h[2]];
            const a = [ax, ay, az], d = [dx, dy, dz];
            let enter = -1, leave = 2, axis = -1, sign = 0, inside = true;
            for (let q = 0; q < 3; q++) {
              // (a point on the line between two blocks is in the one after it)
              const off = h[q] ? a[q] <= lo[q] || a[q] >= hi[q] : a[q] < lo[q] || a[q] >= hi[q];
              if (off) inside = false;
              if (d[q] === 0) {
                if (off) { enter = 3; break; }
                continue;
              }
              let t0 = (lo[q] - a[q]) / d[q], t1 = (hi[q] - a[q]) / d[q], s = -1;
              if (t0 > t1) { const u = t0; t0 = t1; t1 = u; s = 1; }
              if (t0 > enter) { enter = t0; axis = q; sign = s; }
              if (t1 < leave) leave = t1;
            }
            if (inside) { out.startsolid = true; out.fraction = 0; return true; }
            if (enter > leave || enter < 0 || enter > 1 || axis < 0) continue;
            if (enter < best) { best = enter; bn = axis; bs = sign; }
          }
      if (best > 1) return false;
      const len = Math.abs(bn === 0 ? dx : bn === 1 ? dy : dz), f = Math.max(0, best - (len > 0 ? EPS / len : 0));
      out.fraction = f;
      out.nx = bn === 0 ? bs : 0;
      out.ny = bn === 1 ? bs : 0;
      out.nz = bn === 2 ? bs : 0;
      return true;
    }
    trace(hull, ax, ay, az, bx, by, bz) {
      const h = HALF[hull], total = Math.hypot(bx - ax, by - ay, bz - az), parts = Math.max(1, Math.ceil(total / 80));
      const out = { startsolid: false, fraction: 1, x: bx, y: by, z: bz, nx: 0, ny: 0, nz: 0 }, hit = { startsolid: false, fraction: 1, nx: 0, ny: 0, nz: 0 };
      for (let p = 0; p < parts; p++) {
        const f0 = p / parts, f1 = (p + 1) / parts;
        const sx = ax + (bx - ax) * f0, sy = ay + (by - ay) * f0, sz = az + (bz - az) * f0, ex = ax + (bx - ax) * f1, ey = ay + (by - ay) * f1, ez = az + (bz - az) * f1;
        if (!this.piece(h, sx, sy, sz, ex, ey, ez, hit)) continue;
        if (hit.startsolid && p === 0) return { startsolid: true, fraction: 0, x: ax, y: ay, z: az, nx: 0, ny: 0, nz: 0 };
        const f = hit.startsolid ? f0 : f0 + (f1 - f0) * hit.fraction;
        out.fraction = f;
        out.x = ax + (bx - ax) * f;
        out.y = ay + (by - ay) * f;
        out.z = az + (bz - az) * f;
        out.nx = hit.nx;
        out.ny = hit.ny;
        out.nz = hit.startsolid ? 1 : hit.nz;
        return out;
      }
      return out;
    }
    contents() { return 0; }
  }

  root.NavVxl = { World, Collision, lzma, quicklz, BLOCK, X0, Y0, Z0, MAP_BSP_SIZE };
})(typeof self !== "undefined" ? self : globalThis);
