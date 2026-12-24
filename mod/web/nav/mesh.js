// The navigation mesh being edited: its areas and links, the files it comes from and goes to, every change with undo, and
// the checks that find what's wrong with it. No page code here (it also runs in Node for its tests).
//   .nav      the game's version 5 file: areas, hiding spots, approach areas, encounter paths, places
//   .navtxt   the same areas as text (tools/botassist/gen_nav.py), with the lifts', trains' and teleports' "deck" and "ride" lines
//   .rides    those lines alone, beside a .nav (nav_tools.inl LoadRides)
//   .links    drawn links: points joined two by two (walk, jump, crouch, ladder, drop), and which way the map's ladders are taken
//   .poi      points of interest: spots bots like, places they hold (defend, sniper), places they avoid
"use strict";
(function (root) {
  const { zAt, STEP, JUMP_HEIGHT, MAX_DROP } = root.NavGen;
  const CROUCH = 1, JUMP = 2, PRECISE = 4, NO_JUMP = 8;
  const RISE_MAX = 80; // botassist's NAV_RISE_MAX
  const FALL_LONG = 320; // about 25 of health
  const KINDS = ["walk", "jump", "crouch", "ladder", "drop"];
  const opposite = (d) => (d + 2) % 4;
  const sides = () => [new Set(), new Set(), new Set(), new Set()];
  const num = (v) => (Math.abs(v) < 0.005 ? "0" : v.toFixed(2).replace(/0+$/, "").replace(/\.$/, ""));
  const clamp = (v, lo, hi) => Math.min(Math.max(v, lo), hi);
  const midOf = (a) => {
    const x = (a.x0 + a.x1) / 2, y = (a.y0 + a.y1) / 2;
    return [x, y, zAt(a, x, y)];
  };
  const cloneArea = (a) => ({ ...a, adj: a.adj.map((s) => new Set(s)), spots: a.spots.slice(), approach: a.approach.slice(), encounters: a.encounters.slice() });
  const newArea = (id, f) => ({ id, attr: 0, adj: sides(), spots: [], approach: [], encounters: [], place: 0, ...f });

  // ---------------------------------------------------------------- files
  function readNav(buffer) {
    const dv = new DataView(buffer), areas = [], places = [];
    let o = 0;
    const u8 = () => dv.getUint8(o++), u16 = () => ((o += 2), dv.getUint16(o - 2, true)), u32 = () => ((o += 4), dv.getUint32(o - 4, true)), f32 = () => ((o += 4), dv.getFloat32(o - 4, true));
    if (buffer.byteLength < 12 || u32() !== 0xfeedface) throw new Error("This isn't a navigation mesh (.nav).");
    const version = u32();
    if (version < 2 || version > 5) throw new Error("Navigation mesh version " + version + " isn't supported.");
    const bspSize = version >= 4 ? u32() : 0;
    if (version >= 5)
      for (let n = u16(); n > 0; n--) {
        const len = u16();
        places.push(new TextDecoder("latin1").decode(new Uint8Array(buffer, o, len)).replace(/\0.*$/, ""));
        o += len;
      }
    for (let n = u32(); n > 0; n--) {
      const a = newArea(u32(), { attr: u8() });
      [a.x0, a.y0, a.nw, a.x1, a.y1, a.se, a.ne, a.sw] = Array.from({ length: 8 }, f32);
      for (let d = 0; d < 4; d++) for (let k = u32(); k > 0; k--) a.adj[d].add(u32());
      for (let k = u8(); k > 0; k--) a.spots.push({ id: u32(), at: [f32(), f32(), f32()], flags: u8() });
      for (let k = u8(); k > 0; k--) a.approach.push([u32(), u32(), u8(), u32(), u8()]);
      for (let k = u32(); k > 0; k--) {
        const e = { from: u32(), fromDir: u8(), to: u32(), toDir: u8(), spots: [] };
        for (let s = u8(); s > 0; s--) e.spots.push([u32(), u8()]);
        a.encounters.push(e);
      }
      if (version >= 5) a.place = u16();
      areas.push(a);
    }
    return { areas, places, bspSize };
  }

  function writeNav(doc) {
    const parts = [];
    let size = 0;
    const raw = (n, fill) => {
      const b = new ArrayBuffer(n);
      fill(new DataView(b));
      parts.push(b);
      size += n;
    };
    const u8 = (v) => raw(1, (d) => d.setUint8(0, v)), u16 = (v) => raw(2, (d) => d.setUint16(0, v, true)), u32 = (v) => raw(4, (d) => d.setUint32(0, v, true)), f32 = (v) => raw(4, (d) => d.setFloat32(0, v, true));
    u32(0xfeedface);
    u32(5);
    u32(doc.bspSize);
    u16(doc.places.length);
    for (const p of doc.places) {
      u16(p.length + 1);
      for (let i = 0; i < p.length; i++) u8(p.charCodeAt(i) & 255);
      u8(0);
    }
    const ids = doc.areas, spotIds = new Set();
    for (const a of ids.values()) for (const s of a.spots) spotIds.add(s.id);
    u32(ids.size);
    for (const a of ids.values()) {
      u32(a.id);
      u8(a.attr);
      for (const v of [a.x0, a.y0, a.nw, a.x1, a.y1, a.se, a.ne, a.sw]) f32(v);
      for (const s of a.adj) {
        const to = [...s].filter((i) => ids.has(i));
        u32(to.length);
        to.forEach(u32);
      }
      const spots = a.spots.slice(0, 255);
      u8(spots.length);
      for (const s of spots) {
        u32(s.id);
        s.at.forEach(f32);
        u8(s.flags);
      }
      // what the game worked out about other areas stays only while they exist
      const approach = a.approach.filter((p) => [p[0], p[1], p[3]].every((i) => !i || ids.has(i))).slice(0, 255);
      u8(approach.length);
      for (const p of approach) {
        u32(p[0]);
        u32(p[1]);
        u8(p[2]);
        u32(p[3]);
        u8(p[4]);
      }
      const enc = a.encounters.filter((e) => ids.has(e.from) && ids.has(e.to));
      u32(enc.length);
      for (const e of enc) {
        u32(e.from);
        u8(e.fromDir);
        u32(e.to);
        u8(e.toDir);
        const es = e.spots.filter((s) => spotIds.has(s[0]));
        u8(es.length);
        for (const s of es) {
          u32(s[0]);
          u8(s[1]);
        }
      }
      u16(a.place <= doc.places.length ? a.place : 0);
    }
    const out = new Uint8Array(size);
    let o = 0;
    for (const b of parts) {
      out.set(new Uint8Array(b), o);
      o += b.byteLength;
    }
    return out;
  }

  function readRides(text) {
    const decks = [], rides = [];
    for (const line of text.split(/\r?\n/)) {
      const t = line.trim().split(/\s+/);
      const n = (i, c) => t.slice(i, i + c).map(Number);
      if (t[0] === "deck" && t.length >= 10) decks.push({ area: +t[1], cls: t[2], size: n(3, 3), at: n(6, 3), sink: +t[9] });
      if (t[0] === "ride" && t.length >= 10) rides.push({ kind: +t[1], from: +t[2], to: +t[3], on: n(4, 3), off: n(7, 3) });
    }
    return { decks, rides };
  }
  function ridesText(doc) {
    const L = [];
    for (const d of doc.decks) if (doc.areas.has(d.area)) L.push(["deck", d.area, d.cls, ...d.size.map(num), ...d.at.map(num), num(d.sink)].join(" "));
    for (const r of doc.rides) if (doc.areas.has(r.from) && doc.areas.has(r.to)) L.push(["ride", r.kind, r.from, r.to, ...r.on.map(num), ...r.off.map(num)].join(" "));
    return L;
  }
  const writeRides = (doc) => {
    const L = ridesText(doc);
    return L.length ? `# lifts, trains and teleports of ${doc.map}'s mesh (the navigation mesh editor)\nversion 5 bspsize ${doc.bspSize} areas ${doc.areas.size}\n` + L.join("\n") + "\n" : "";
  };

  function readNavtxt(text) {
    const areas = [];
    let bspSize = 0;
    for (const line of text.split(/\r?\n/)) {
      const t = line.trim().split(/\s+/);
      if (t[0] === "version") bspSize = +t[3] || 0;
      if (!/^\d+$/.test(t[0] || "") || t.length < 14) continue;
      const a = newArea(+t[0], { attr: +t[1] });
      [a.x0, a.y0, a.nw, a.x1, a.y1, a.se, a.ne, a.sw] = t.slice(2, 10).map(Number);
      for (let d = 0; d < 4; d++) if (t[10 + d] !== "-") for (const i of t[10 + d].split(",")) a.adj[d].add(+i);
      // its hiding spots, "id:x:y:z:flags" each (not in every file)
      for (const s of (t[14] || "").split(",")) {
        const v = s.split(":").map(Number);
        if (v.length === 5 && v.every(Number.isFinite)) a.spots.push({ id: v[0], at: v.slice(1, 4), flags: v[4] });
      }
      areas.push(a);
    }
    if (!areas.length) throw new Error("This isn't a .navtxt mesh.");
    return { areas, places: [], bspSize, ...readRides(text) };
  }
  function writeNavtxt(doc) {
    const L = [`# navigation mesh of ${doc.map}.bsp (the navigation mesh editor)`, `version 5 bspsize ${doc.bspSize} areas ${doc.areas.size}`];
    for (const a of doc.areas.values())
      L.push([a.id, a.attr, ...[a.x0, a.y0, a.nw, a.x1, a.y1, a.se, a.ne, a.sw].map(num),
        ...a.adj.map((s) => [...s].filter((i) => doc.areas.has(i)).sort((p, q) => p - q).join(",") || "-"),
        ...(a.spots.length ? [a.spots.map((s) => [s.id, ...s.at.map(num), s.flags].join(":")).join(",")] : [])].join(" "));
    return L.concat(ridesText(doc)).join("\n") + "\n";
  }

  function readLinks(text) {
    const points = [], links = [], ladderRules = [];
    for (const line of text.split(/\r?\n/)) {
      const t = line.trim().split(/\s+/);
      if (t[0] === "point" && t.length >= 4) points.push(t.slice(1, 4).map(Number));
      if (t[0] === "link" && KINDS.includes(t[3])) {
        const sp = t.indexOf("speed");
        links.push({ a: +t[1], b: +t[2], kind: t[3], oneway: t.includes("oneway"), speed: sp > 0 ? +t[sp + 1] || 0 : 0 });
      }
      if (t[0] === "ladder" && ["up", "down", "never"].includes(t[4])) ladderRules.push({ at: t.slice(1, 4).map(Number), way: t[4] });
    }
    return { points, links: links.filter((k) => points[k.a] && points[k.b] && k.a !== k.b), ladderRules };
  }
  const at1 = (p) => p.map((v) => v.toFixed(1)).join(" ");
  const writeLinks = (doc) => [
    ...doc.points.map((p) => "point " + at1(p)),
    ...doc.links.map((k) => `link ${k.a} ${k.b} ${k.kind}${k.oneway ? " oneway" : ""}${k.speed ? " speed " + Math.round(k.speed) : ""}`),
    ...(doc.ladderRules || []).map((r) => `ladder ${at1(r.at)} ${r.way}`),
  ].map((l) => l + "\n").join("");

  // the points: { kind, at, radius, name }, and for those bots hold (defend, sniper) also bots, team ("", "t", "ct"), look (degrees, or null)
  // and crouch
  const POINTS = ["spot", "defend", "sniper", "avoid"];
  function readPoi(text) {
    const out = [];
    for (const line of text.split(/\r?\n/)) {
      const t = line.trim().split(/\s+/), kind = t[0], at = t.slice(1, 4).map(Number);
      if (!POINTS.includes(kind) || t.length < 4 || at.some(isNaN)) continue;
      if (kind === "spot") out.push({ kind, at, radius: 0, name: t[4] || "" });
      else if (kind === "avoid") {
        if (t.length >= 5) out.push({ kind, at, radius: +t[4], name: t[5] || "" });
      } else {
        const p = { kind, at, radius: kind === "sniper" ? 64 : 160, bots: kind === "sniper" ? 1 : 2, team: "", look: null, crouch: false, name: "" };
        for (let i = 4; i < t.length; i++) {
          if (t[i] === "crouch") { p.crouch = true; continue; }
          const v = t[++i];
          if (v === undefined) break;
          if (t[i - 1] === "radius") p.radius = clamp(+v || 160, 32, 1024);
          if (t[i - 1] === "bots") p.bots = clamp(Math.round(+v) || 1, 1, 16);
          if (t[i - 1] === "team") p.team = v === "t" || v === "ct" ? v : "";
          if (t[i - 1] === "look") p.look = +v || 0;
          if (t[i - 1] === "name") p.name = v;
        }
        out.push(p);
      }
    }
    return out;
  }
  const writePoi = (doc) => doc.pois.map((p) => {
    const name = p.name.replace(/\s+/g, "_").slice(0, 60), out = [p.kind, at1(p.at)];
    if (p.kind === "spot" || p.kind === "avoid") out.push(...(p.kind === "avoid" ? [p.radius.toFixed(1)] : []), name);
    else {
      out.push("radius " + Math.round(p.radius), "bots " + p.bots);
      if (p.team) out.push("team " + p.team);
      if (p.look !== null) out.push("look " + Math.round(p.look));
      if (p.crouch) out.push("crouch");
      if (name) out.push("name " + name);
    }
    return out.join(" ") + "\n";
  }).join("");

  // ---------------------------------------------------------------- the document
  class Doc {
    constructor(map) {
      this.map = map;
      this.bspSize = 0;
      this.places = [];
      this.areas = new Map();
      this.decks = [];
      this.rides = [];
      this.points = [];
      this.links = [];
      this.pois = [];
      this.ladderRules = []; // the ladders with a way of the player's: { at (the middle), way: "up" | "down" | "never" }
      this.undoList = [];
      this.redoList = [];
      this.op = null;
      this.version = 0; // counts changes
      this.saved = 0;
    }
    load(m) {
      this.areas = new Map(m.areas.map((a) => [a.id, a]));
      this.places = m.places || [];
      this.decks = m.decks || [];
      this.rides = m.rides || [];
    }
    get dirty() { return this.version !== this.saved; }

    // a change: fn edits through touch / add / remove / set; undone as one
    edit(name, fn) {
      const lists = ["decks", "rides", "points", "links", "pois", "places", "ladderRules"];
      const before = Object.fromEntries(lists.map((k) => [k, this[k]]));
      this.op = { name, areas: new Map(), lists: before };
      let out;
      try {
        out = fn();
      } catch (e) {
        this.swap(this.op);
        this.op = null;
        throw e;
      }
      const op = this.op;
      this.op = null;
      if (out === false || (!op.areas.size && lists.every((k) => this[k] === before[k]))) {
        this.swap(op);
        return false;
      }
      this.undoList.push(op);
      if (this.undoList.length > 200) this.undoList.shift();
      this.redoList = [];
      this.version++;
      this.grid = null;
      return out === undefined ? true : out;
    }
    // puts an operation's other side in place, keeping this one in it
    swap(op) {
      for (const [id, a] of op.areas) {
        const now = this.areas.get(id) || null;
        if (a) this.areas.set(id, a);
        else this.areas.delete(id);
        op.areas.set(id, now);
      }
      for (const k of Object.keys(op.lists)) [op.lists[k], this[k]] = [this[k], op.lists[k]];
      this.grid = null;
    }
    undo() {
      const op = this.undoList.pop();
      if (!op) return null;
      this.swap(op);
      this.redoList.push(op);
      this.version++;
      return op.name;
    }
    redo() {
      const op = this.redoList.pop();
      if (!op) return null;
      this.swap(op);
      this.undoList.push(op);
      this.version++;
      return op.name;
    }
    touch(id) {
      const a = this.areas.get(id);
      if (!a || this.op.areas.has(id)) return a;
      this.op.areas.set(id, a);
      const c = cloneArea(a);
      this.areas.set(id, c);
      return c;
    }
    add(f) {
      let id = this.nextId || 1;
      if (!this.nextId) for (const k of this.areas.keys()) id = Math.max(id, k + 1);
      this.nextId = id + 1;
      const a = newArea(id, f);
      this.op.areas.set(id, null);
      this.areas.set(id, a);
      return a;
    }
    remove(id) {
      if (!this.areas.has(id)) return;
      for (const b of this.areas.values())
        if (b.adj.some((s) => s.has(id))) this.touch(b.id).adj.forEach((s) => s.delete(id));
      this.touch(id);
      this.areas.delete(id);
      if (this.decks.some((d) => d.area === id)) this.decks = this.decks.filter((d) => d.area !== id);
      if (this.rides.some((r) => r.from === id || r.to === id)) this.rides = this.rides.filter((r) => r.from !== id && r.to !== id);
    }
    removeMany(ids) {
      const gone = new Set(ids);
      for (const b of [...this.areas.values()])
        if (!gone.has(b.id) && b.adj.some((s) => [...s].some((i) => gone.has(i))))
          this.touch(b.id).adj.forEach((s) => [...s].forEach((i) => gone.has(i) && s.delete(i)));
      for (const id of gone) {
        this.touch(id);
        this.areas.delete(id);
      }
      if (this.decks.some((d) => gone.has(d.area))) this.decks = this.decks.filter((d) => !gone.has(d.area));
      if (this.rides.some((r) => gone.has(r.from) || gone.has(r.to))) this.rides = this.rides.filter((r) => !gone.has(r.from) && !gone.has(r.to));
    }

    // ---- where things are
    squares() {
      if (this.grid) return this.grid;
      this.grid = new Map();
      for (const a of this.areas.values())
        for (let x = Math.floor((a.x0 - 24) / 256); x <= Math.floor((a.x1 + 24) / 256); x++)
          for (let y = Math.floor((a.y0 - 24) / 256); y <= Math.floor((a.y1 + 24) / 256); y++) {
            const k = x + "," + y;
            if (!this.grid.has(k)) this.grid.set(k, []);
            this.grid.get(k).push(a.id);
          }
      return this.grid;
    }
    near(x0, y0, x1, y1) {
      const g = this.squares(), out = new Set();
      for (let x = Math.floor(x0 / 256); x <= Math.floor(x1 / 256); x++)
        for (let y = Math.floor(y0 / 256); y <= Math.floor(y1 / 256); y++) for (const id of g.get(x + "," + y) || []) if (this.areas.has(id)) out.add(id);
      return [...out].map((id) => this.areas.get(id));
    }
    areaAt(x, y, z, below, above) {
      let best = null, bd = 1e9;
      for (const a of this.near(x, y, x, y)) {
        if (x < a.x0 || x > a.x1 || y < a.y0 || y > a.y1) continue;
        const d = z - zAt(a, x, y);
        if (d >= -(below === undefined ? 24 : below) && d <= (above === undefined ? 80 : above) && Math.abs(d) < bd) {
          best = a;
          bd = Math.abs(d);
        }
      }
      return best;
    }
    dirTo(a, b) {
      const gx = Math.max(b.x0 - a.x1, a.x0 - b.x1), gy = Math.max(b.y0 - a.y1, a.y0 - b.y1);
      const ax = (a.x0 + a.x1) / 2, ay = (a.y0 + a.y1) / 2, bx = (b.x0 + b.x1) / 2, by = (b.y0 + b.y1) / 2;
      return gx > gy ? (bx >= ax ? 1 : 3) : by >= ay ? 2 : 0;
    }
    isLinked(a, b) { return a.adj.some((s) => s.has(b.id)); }
    link(a, b) {
      if (a.id !== b.id && !this.isLinked(a, b)) this.touch(a.id).adj[this.dirTo(a, b)].add(b.id);
    }
    unlink(a, b) {
      if (this.isLinked(a, b)) this.touch(a.id).adj.forEach((s) => s.delete(b.id));
    }

    // the middle of the edge two areas share: { dir from a, a point just inside each }, or null when they don't touch
    border(a, b, slack) {
      slack = slack === undefined ? 10 : slack;
      const gx = Math.max(b.x0 - a.x1, a.x0 - b.x1), gy = Math.max(b.y0 - a.y1, a.y0 - b.y1);
      if (gx > slack || gy > slack) return null;
      const dir = this.dirTo(a, b), out = [], inset = (lo, hi) => Math.min(12, (hi - lo) / 2);
      if (dir === 1 || dir === 3) {
        const lo = Math.max(a.y0, b.y0), hi = Math.min(a.y1, b.y1);
        if (hi - lo < 8) return null;
        for (const t of [0.5, 0.2, 0.8]) {
          const y = lo + (hi - lo) * t, e = dir === 1;
          out.push([[e ? a.x1 - inset(a.x0, a.x1) : a.x0 + inset(a.x0, a.x1), y], [e ? b.x0 + inset(b.x0, b.x1) : b.x1 - inset(b.x0, b.x1), y]]);
        }
      } else {
        const lo = Math.max(a.x0, b.x0), hi = Math.min(a.x1, b.x1);
        if (hi - lo < 8) return null;
        for (const t of [0.5, 0.2, 0.8]) {
          const x = lo + (hi - lo) * t, s = dir === 2;
          out.push([[x, s ? a.y1 - inset(a.y0, a.y1) : a.y0 + inset(a.y0, a.y1)], [x, s ? b.y0 + inset(b.y0, b.y1) : b.y1 - inset(b.y0, b.y1)]]);
        }
      }
      return { dir, samples: out };
    }
    // can a body go from a to b over their shared edge? "walk", "jump" or null (phys: a NavGen.Builder, or null: heights only)
    passes(a, b, phys) {
      const edge = this.border(a, b);
      if (!edge) return null;
      let jump = false;
      for (const [p, q] of edge.samples) {
        const za = zAt(a, p[0], p[1]), zb = zAt(b, q[0], q[1]);
        if (!phys) {
          if (zb - za <= STEP && za - zb <= MAX_DROP) return "walk";
          jump = jump || (zb > za && zb - za <= JUMP_HEIGHT);
          continue;
        }
        let z = phys.step(p[0], p[1], za + 0.5, q[0], q[1]);
        if (z !== null && Math.abs(z - zb) <= 12) return "walk";
        z = phys.jump(p[0], p[1], za + 0.5, q[0], q[1]);
        jump = jump || (z !== null && Math.abs(z - zb) <= 12);
      }
      return jump ? "jump" : null;
    }
    // links an area with those it touches, where a body can pass; how many ways were added
    connectAround(id, phys) {
      let made = 0;
      const a = this.areas.get(id);
      for (const b of this.near(a.x0 - 12, a.y0 - 12, a.x1 + 12, a.y1 + 12)) {
        if (b.id === id) continue;
        for (const [p, q] of [[a, b], [b, a]]) {
          if (this.isLinked(this.areas.get(p.id), q)) continue;
          const how = this.passes(p, q, phys);
          if (!how) continue;
          this.link(this.areas.get(p.id), q);
          if (how === "jump" && q.id === id) this.touch(id).attr |= JUMP;
          made++;
        }
      }
      return made;
    }

    // ---- changes the tools make
    // a rectangle's heights from the floor under its corners (floor(x, y, top) -> z or null)
    fitHeights(r, z, floor) {
      const at = (x, y) => {
        const cx = (r.x0 + r.x1) / 2, cy = (r.y0 + r.y1) / 2;
        for (const t of [0.02, 0.15, 0.4]) {
          const f = floor && floor(x + (cx - x) * t, y + (cy - y) * t, z + JUMP_HEIGHT);
          if (f !== null && f !== undefined && Math.abs(f - z) < 160) return f;
        }
        return z;
      };
      r.nw = at(r.x0, r.y0);
      r.ne = at(r.x1, r.y0);
      r.sw = at(r.x0, r.y1);
      r.se = at(r.x1, r.y1);
      return r;
    }
    split(id, vertical, at) {
      const a = this.areas.get(id);
      if (!a || (vertical ? at <= a.x0 + 4 || at >= a.x1 - 4 : at <= a.y0 + 4 || at >= a.y1 - 4)) return false;
      const h = (x, y) => zAt(a, x, y), old = cloneArea(a);
      const part = (x0, y0, x1, y1) => ({ x0, y0, x1, y1, nw: h(x0, y0), ne: h(x1, y0), sw: h(x0, y1), se: h(x1, y1), attr: a.attr, place: a.place });
      const [fa, fb] = vertical ? [part(a.x0, a.y0, at, a.y1), part(at, a.y0, a.x1, a.y1)] : [part(a.x0, a.y0, a.x1, at), part(a.x0, at, a.x1, a.y1)];
      const one = Object.assign(this.touch(id), fa, { adj: sides(), spots: [], approach: [], encounters: [] }), two = this.add(fb);
      const inTwo = (x, y) => (vertical ? x > at : y > at);
      for (const s of old.spots) (inTwo(s.at[0], s.at[1]) ? two : one).spots.push(s);
      // each neighbour goes with the half (or both) beside it
      const halves = (b, d) => {
        const cut = vertical ? d === 0 || d === 2 : d === 1 || d === 3;
        if (!cut) return [(vertical ? d === 1 : d === 2) ? two : one];
        const lo = vertical ? b.x0 : b.y0, hi = vertical ? b.x1 : b.y1, out = [];
        if (lo < at - 1) out.push(one);
        if (hi > at + 1) out.push(two);
        return out.length ? out : [one];
      };
      old.adj.forEach((s, d) => s.forEach((i) => this.areas.has(i) && halves(this.areas.get(i), d).forEach((half) => half.adj[d].add(i))));
      for (const b of [...this.areas.values()]) {
        if (b.id === id || b.id === two.id) continue;
        const d = b.adj.findIndex((s) => s.has(id));
        if (d < 0) continue;
        const t = this.touch(b.id);
        t.adj[d].delete(id);
        for (const half of halves(b, opposite(d))) t.adj[d].add(half.id);
      }
      one.adj[vertical ? 1 : 2].add(two.id);
      two.adj[vertical ? 3 : 0].add(one.id);
      return [one.id, two.id];
    }
    canMerge(a, b) {
      const same = (p, q) => Math.abs(p - q) <= 1;
      if (same(a.y0, b.y0) && same(a.y1, b.y1) && (same(a.x1, b.x0) || same(b.x1, a.x0))) return true;
      return same(a.x0, b.x0) && same(a.x1, b.x1) && (same(a.y1, b.y0) || same(b.y1, a.y0));
    }
    merge(ia, ib) {
      let a = this.areas.get(ia), b = this.areas.get(ib);
      if (!a || !b || !this.canMerge(a, b)) return false;
      const x0 = Math.min(a.x0, b.x0), y0 = Math.min(a.y0, b.y0), x1 = Math.max(a.x1, b.x1), y1 = Math.max(a.y1, b.y1);
      const corner = (x, y) => {
        const inA = Math.abs(x - clamp(x, a.x0, a.x1)) < 1.5 && Math.abs(y - clamp(y, a.y0, a.y1)) < 1.5;
        return zAt(inA ? a : b, x, y);
      };
      const h = { nw: corner(x0, y0), ne: corner(x1, y0), sw: corner(x0, y1), se: corner(x1, y1) };
      const from = b.adj.map((s) => [...s]), into = [];
      for (const c of this.areas.values()) c.adj.forEach((s, d) => s.has(ib) && c.id !== ia && into.push([c.id, d]));
      const spots = b.spots;
      this.remove(ib);
      a = Object.assign(this.touch(ia), { x0, y0, x1, y1 }, h);
      a.attr &= b.attr | ~(CROUCH | JUMP);
      a.spots = a.spots.concat(spots);
      from.forEach((l, d) => l.forEach((i) => i !== ia && this.areas.has(i) && !this.isLinked(a, { id: i }) && a.adj[d].add(i)));
      for (const [i, d] of into) if (!this.isLinked(this.areas.get(i), a)) this.touch(i).adj[d].add(ia);
      return ia;
    }
    resize(id, r, phys) {
      const a = Object.assign(this.touch(id), r);
      a.approach = [];
      a.encounters = [];
      a.spots = a.spots.filter((s) => s.at[0] >= a.x0 && s.at[0] <= a.x1 && s.at[1] >= a.y0 && s.at[1] <= a.y1);
      // ways to areas it no longer comes near to are gone
      const far = (b) => Math.max(b.x0 - a.x1, a.x0 - b.x1, b.y0 - a.y1, a.y0 - b.y1) > 40;
      for (const b of [...this.areas.values()])
        if (b.id !== id && far(b)) {
          this.unlink(this.areas.get(id), b);
          this.unlink(b, a);
        }
      this.connectAround(id, phys);
    }
    // the areas a generator made: everything (replace) or a filled hole
    addMesh(m, replace) {
      if (replace) {
        this.removeMany([...this.areas.keys()]);
        this.decks = [];
        this.rides = [];
      }
      const ids = m.areas.map((a) => this.add({ ...a, adj: sides() }).id);
      m.areas.forEach((a, i) => a.adj.forEach((s, d) => s.forEach((j) => this.areas.get(ids[i]).adj[d].add(ids[j]))));
      for (const j of m.joins || []) {
        const mine = this.areas.get(ids[j.area]), other = this.areas.get(j.to);
        if (!other) continue;
        if (j.way === 1) {
          if (!this.isLinked(mine, other)) mine.adj[j.dir].add(other.id);
        } else if (!this.isLinked(other, mine)) {
          this.touch(other.id).adj[opposite(j.dir)].add(mine.id);
          if (j.jump) mine.attr |= JUMP;
        }
      }
      if (replace) {
        this.decks = m.decks.map((d) => ({ ...d, area: ids[d.area] }));
        this.rides = m.rides.map((r) => ({ ...r, from: ids[r.from], to: ids[r.to] }));
      }
      return ids;
    }
    addLink(pa, pb, kind, oneway) {
      const at = (p) => {
        const i = this.points.findIndex((q) => Math.hypot(q[0] - p[0], q[1] - p[1], q[2] - p[2]) < 12);
        if (i >= 0) return i;
        this.points = this.points.concat([p]);
        return this.points.length - 1;
      };
      const a = at(pa), b = at(pb);
      if (a === b) return false;
      this.links = this.links.filter((k) => !((k.a === a && k.b === b) || (k.a === b && k.b === a))).concat([{ a, b, kind, oneway: oneway || kind === "drop", speed: 0 }]);
      return this.links.length - 1;
    }
    removeLink(i) {
      const links = this.links.filter((_, k) => k !== i), used = new Set(links.flatMap((k) => [k.a, k.b])), gone = [this.links[i].a, this.links[i].b].filter((p) => !used.has(p));
      const number = [];
      let n = 0;
      this.points.forEach((_, p) => (number[p] = gone.includes(p) ? -1 : n++));
      this.points = this.points.filter((_, p) => number[p] >= 0);
      this.links = links.map((k) => ({ ...k, a: number[k.a], b: number[k.b] }));
    }

    // ---------------------------------------------------------------- ways and checks
    // what the bots make of the map's ladders (BuildLadders and ladder_rules.inl do the same when the map loads) -> [{ ladder, at, height,
    //   bottom, top   the ids of the areas at its foot and its top (or a drawn point's, "p3"), null: no mesh there
    //   works, alone  alone: a small area at its top, and it leads nowhere else
    //   level         its foot and its top are on about the same floor: nothing to climb
    //   way           "both", or the only way the player lets it be taken: "up", "down", "never"
    //   over          the Ladders drawn over it, by number: not needed }]
    ladderStates(ladders) {
      const out = [], under = this.points.map((p) => this.areaAt(p[0], p[1], p[2], 24, 24));
      const away = (l, p) => Math.hypot(Math.max(l.lo[0] - p[0], p[0] - l.hi[0], 0), Math.max(l.lo[1] - p[1], p[1] - l.hi[1], 0));
      // a drawn end on the ladder's own floor, on the one beside it, or in the strip by the wall the mesh leaves out
      const same = (a, b, p) => a === b || (a && b && this.isLinked(a, b) && this.isLinked(b, a)) ||
        (!a && b && Math.hypot(Math.max(b.x0 - p[0], p[0] - b.x1, 0), Math.max(b.y0 - p[1], p[1] - b.y1, 0)) < 48 && Math.abs(zAt(b, clamp(p[0], b.x0, b.x1), clamp(p[1], b.y0, b.y1)) - p[2]) < 24);
      for (const l of ladders || []) {
        const height = l.hi[2] - l.lo[2], at = [0, 1, 2].map((k) => (l.lo[k] + l.hi[k]) / 2);
        if (height < 48) continue;
        let bottom = null, top = null, bb = 1e9, bt = 1e9;
        for (const a of this.near(l.lo[0] - 64, l.lo[1] - 64, l.hi[0] + 64, l.hi[1] + 64)) {
          const gap = Math.hypot(Math.max(a.x0 - l.hi[0], l.lo[0] - a.x1, 0), Math.max(a.y0 - l.hi[1], l.lo[1] - a.y1, 0));
          if (gap > 64) continue;
          const z = zAt(a, clamp(at[0], a.x0, a.x1), clamp(at[1], a.y0, a.y1)), lone = a.adj.every((s) => !s.size) ? 48 : 0;
          const db = gap + Math.abs(z - l.lo[2]) + lone, dt = gap + Math.abs(z - l.hi[2]) + lone;
          if (Math.abs(z - l.lo[2]) < 40 && db < bb) { bb = db; bottom = a; }
          if (z > l.hi[2] - 72 && z < l.hi[2] + 24 && dt < bt) { bt = dt; top = a; }
        }
        // the two floors about level: there's nothing to climb
        const mid = (a) => zAt(a, clamp(at[0], a.x0, a.x1), clamp(at[1], a.y0, a.y1)), level = !!bottom && !!top && bottom !== top && mid(top) - mid(bottom) < 40;
        if (level) bottom = top = null;
        const rule = this.ladderRules.find((r) => Math.hypot(r.at[0] - at[0], r.at[1] - at[1], r.at[2] - at[2]) < 40);
        const n = { ladder: l, at, height, bottom: bottom && bottom.id, top: top && top !== bottom ? top.id : null, way: rule ? rule.way : "both", level, over: [] };
        this.links.forEach((k, i) => {
          if (k.kind !== "ladder") return;
          const [lo, hi] = this.points[k.a][2] <= this.points[k.b][2] ? [k.a, k.b] : [k.b, k.a], p = this.points[lo], q = this.points[hi];
          if (away(l, p) > 96 || away(l, q) > 96 || Math.abs(p[2] - l.lo[2]) > 64 || q[2] < l.hi[2] - 96 || q[2] > l.hi[2] + 48) return;
          if (n.bottom === null || n.top === null) {
            if (q[2] - p[2] < 40) return;
            n.bottom = under[lo] ? under[lo].id : "p" + lo;
            n.top = under[hi] ? under[hi].id : "p" + hi;
            n.drawn = true;
          } else if (n.drawn || !same(under[lo], bottom, p) || !same(under[hi], top, q)) return;
          n.over.push(i);
          if (k.oneway && n.way === "both") n.way = lo === k.a ? "up" : "down";
        });
        n.works = n.bottom !== null && n.top !== null && n.way !== "never";
        const t = this.areas.get(n.top);
        n.alone = !!t && (t.x1 - t.x0) * (t.y1 - t.y0) < 6400 && t.adj.every((s) => !s.size) && !this.links.some((k, i) => !n.over.includes(i) && (under[k.a] === t || under[k.b] === t));
        out.push(n);
      }
      return out;
    }
    // floor to stand on at a ladder's foot or its top, on the ladder's own side of the walls: [x, y, z] or null
    ladderFloor(l, top, phys) {
      const tries = [];
      for (let x = l.lo[0] - 56; x <= l.hi[0] + 56; x += 8)
        for (let y = l.lo[1] - 56; y <= l.hi[1] + 56; y += 8) {
          const nx = clamp(x, l.lo[0], l.hi[0]), ny = clamp(y, l.lo[1], l.hi[1]), d = Math.hypot(x - nx, y - ny);
          if (d >= 8 && d <= 60) tries.push([Math.abs(d - 28), x, y, nx, ny]);
        }
      for (const [, x, y, nx, ny] of tries.sort((a, b) => a[0] - b[0])) {
        const z = phys.floor(x, y, top ? l.hi[2] + 24 : l.lo[2] + 24);
        if (z === null || (top ? z <= l.hi[2] - 72 || z >= l.hi[2] + 24 || z < l.lo[2] + 48 : Math.abs(z - l.lo[2]) >= 40)) continue;
        // nothing between them, at the height bots get on or off (a railing is stepped over)
        const h = top ? Math.max(z + 40, l.hi[2] + 4) : z + 40, t = phys.col.trace(0, x, y, h, nx, ny, h);
        if (!t.startsolid && t.fraction >= 0.9) return [x, y, z];
      }
      return null;
    }
    setLadderWay(at, way) {
      this.ladderRules = this.ladderRules.filter((r) => Math.hypot(r.at[0] - at[0], r.at[1] - at[1], r.at[2] - at[2]) >= 40).concat(way === "both" ? [] : [{ at, way }]);
    }
    // the ways botassist adds when the map loads: ladders (BuildLadders), drawn links, lifts and teleports -> [from, to, why]
    extraWays(ladders) {
      const out = [];
      for (const r of this.rides) if (this.areas.has(r.from) && this.areas.has(r.to)) out.push([r.from, r.to, ["lift", "train", "teleport"][r.kind] || "ride"]);
      const under = this.points.map((p) => this.areaAt(p[0], p[1], p[2], 24, 24));
      // a point off the mesh joins what its links reach
      const over = this.ladderStates(ladders).flatMap((n) => n.over);
      this.links.forEach((k, i) => {
        if (over.includes(i)) return; // drawn over one of the map's ladders: that one goes
        const a = under[k.a] ? under[k.a].id : "p" + k.a, b = under[k.b] ? under[k.b].id : "p" + k.b;
        out.push([a, b, k.kind]);
        if (!k.oneway) out.push([b, a, k.kind]);
      });
      for (const n of this.ladderStates(ladders)) {
        if (!n.works) continue;
        if (n.way !== "down") out.push([n.bottom, n.top, "ladder"]);
        if (n.way !== "up") out.push([n.top, n.bottom, "ladder"]);
      }
      return out;
    }
    // the parts of the mesh nothing joins, the largest first: [{ ids, size }], and which each area is in
    islands(ways) {
      const parent = new Map(), find = (i) => {
        let r = i;
        while (parent.get(r) !== r) r = parent.get(r);
        while (parent.get(i) !== r) [i] = [parent.get(i), parent.set(i, r)];
        return r;
      };
      const join = (a, b) => {
        for (const i of [a, b]) if (!parent.has(i)) parent.set(i, i);
        parent.set(find(a), find(b));
      };
      for (const id of this.areas.keys()) parent.set(id, id);
      for (const a of this.areas.values()) for (const s of a.adj) for (const i of s) if (this.areas.has(i)) join(a.id, i);
      for (const [a, b] of ways) join(a, b);
      const groups = new Map();
      for (const a of this.areas.values()) {
        const r = find(a.id);
        if (!groups.has(r)) groups.set(r, { ids: [], size: 0 });
        groups.get(r).ids.push(a.id);
        groups.get(r).size += (a.x1 - a.x0) * (a.y1 - a.y0);
      }
      const list = [...groups.values()].sort((p, q) => q.size - p.size), of = new Map();
      list.forEach((g, n) => g.ids.forEach((id) => of.set(id, n)));
      return { list, of };
    }
    // the shortest way from one area to another, as a bot would walk it: { cost, ids } or null
    route(from, to, ways) {
      const extra = new Map();
      for (const [a, b] of ways) {
        if (!extra.has(a)) extra.set(a, []);
        extra.get(a).push(b);
      }
      const at = (id) => (typeof id === "string" ? this.points[+id.slice(1)] : midOf(this.areas.get(id)));
      const dist = new Map([[from, 0]]), prev = new Map(), done = new Set(), heap = [[0, from]];
      const push = (e) => {
        let i = heap.push(e) - 1;
        while (i > 0) {
          const p = (i - 1) >> 1;
          if (heap[p][0] <= heap[i][0]) break;
          [heap[p], heap[i]] = [heap[i], heap[p]];
          i = p;
        }
      };
      const pop = () => {
        const top = heap[0], last = heap.pop();
        if (heap.length) {
          heap[0] = last;
          for (let i = 0; ;) {
            let c = i * 2 + 1;
            if (c >= heap.length) break;
            if (c + 1 < heap.length && heap[c + 1][0] < heap[c][0]) c++;
            if (heap[i][0] <= heap[c][0]) break;
            [heap[c], heap[i]] = [heap[i], heap[c]];
            i = c;
          }
        }
        return top;
      };
      while (heap.length) {
        const [cost, id] = pop();
        if (done.has(id)) continue;
        done.add(id);
        if (id === to) {
          const ids = [id];
          while (prev.has(ids[0])) ids.unshift(prev.get(ids[0]));
          return { cost, ids };
        }
        const p = at(id), next = (typeof id === "string" ? [] : this.areas.get(id).adj.flatMap((s) => [...s])).concat(extra.get(id) || []);
        for (const n of next) {
          if (done.has(n) || (typeof n !== "string" && !this.areas.has(n))) continue;
          const q = at(n), c = cost + Math.hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]) + 1;
          if (!dist.has(n) || c < dist.get(n)) {
            dist.set(n, c);
            prev.set(n, id);
            push([c, n]);
          }
        }
      }
      return null;
    }
    // how much higher b's floor is than a's where they meet (stairs: no more than a step)
    rise(a, b) {
      const edge = this.border(a, b, 32);
      if (edge) return Math.min(...edge.samples.map(([p, q]) => zAt(b, q[0], q[1]) - zAt(a, p[0], p[1])));
      return Math.min(b.nw, b.ne, b.sw, b.se) - Math.max(a.nw, a.ne, a.sw, a.se);
    }
    // links up a wall, higher than anybody jumps -> [[from id, to id]]. One with water at its foot, or where something of the map
    // takes a body up (a lift, a ladder, something that pushes or teleports: `aids`, their boxes), may be a real way: not counted
    // (the rule is Loner-Strike's)
    steepLinks(phys, aids) {
      const out = [];
      const helped = (a, b) => {
        const x = clamp((b.x0 + b.x1) / 2, a.x0, a.x1), y = clamp((b.y0 + b.y1) / 2, a.y0, a.y1), z = zAt(a, x, y), top = zAt(b, clamp(x, b.x0, b.x1), clamp(y, b.y0, b.y1));
        if (phys && phys.waterTop(x, y, z) !== null) return true;
        const u = clamp(x, b.x0, b.x1), v = clamp(y, b.y0, b.y1), X = [Math.min(x, u) - 48, Math.max(x, u) + 48], Y = [Math.min(y, v) - 48, Math.max(y, v) + 48]; // where the two meet
        return (aids || []).some((h) => h.lo[0] <= X[1] && h.hi[0] >= X[0] && h.lo[1] <= Y[1] && h.hi[1] >= Y[0] && (h.moves || (h.lo[2] <= top + 72 && h.hi[2] >= z - 8)));
      };
      for (const a of this.areas.values())
        for (const s of a.adj)
          for (const i of s) {
            const b = this.areas.get(i);
            if (b && this.rise(a, b) > RISE_MAX && !helped(a, b)) out.push([a.id, i]);
          }
      return out;
    }
    // links down a fall that takes a good part of the health, or all of it, with no water below -> [[from id, to id]]
    longFalls(phys) {
      const out = [];
      for (const a of this.areas.values())
        for (const s of a.adj)
          for (const i of s) {
            const b = this.areas.get(i);
            if (!b || -this.rise(a, b) <= FALL_LONG) continue;
            const x = clamp((a.x0 + a.x1) / 2, b.x0, b.x1), y = clamp((a.y0 + a.y1) / 2, b.y0, b.y1);
            if (phys.waterTop(x, y, zAt(b, x, y)) === null) out.push([a.id, i]);
          }
      return out;
    }
    // the links nothing can take: something of the map stands along the whole edge -> [[from id, to id]]
    blockedLinks(phys) {
      const out = [];
      for (const a of this.areas.values())
        for (const s of a.adj)
          for (const i of s) {
            const b = this.areas.get(i), edge = b && this.border(a, b, 32);
            if (!edge) continue;
            const open = edge.samples.some(([p, q]) => {
              const z = Math.max(zAt(a, p[0], p[1]), zAt(b, q[0], q[1]));
              // a line at the knees or the chest (not a body: areas made by the game end right at the walls, where a body
              // never fits, and bots walk their middles)
              for (const up of [STEP + 4, 40]) {
                const t = phys.col.trace(0, p[0], p[1], z + up, q[0], q[1], z + up);
                if (!t.startsolid && t.fraction >= 1) return true;
              }
              return false;
            });
            if (!open) out.push([a.id, i]);
          }
      return out;
    }
  }

  // what in a map takes a body up: the boxes steepLinks asks for
  const AIDS = { func_ladder: 0, trigger_push: 0, trigger_teleport: 0, func_plat: 1, func_platrot: 1, func_train: 1, func_tracktrain: 1 };
  function aidsOf(bsp) {
    const out = [];
    for (const e of bsp.entities) {
      const up = e.classname === "func_door" && (+e.angle === -1 || Math.abs((e.angles || "").trim().split(/\s+/).map(Number)[0]) === 90);
      const kind = up ? 1 : AIDS[e.classname], box = kind >= 0 ? bsp.boxOf(e) : null;
      if (box) out.push({ lo: box.lo, hi: box.hi, moves: kind === 1 });
    }
    return out;
  }
  root.NavMesh = { aidsOf, Doc, KINDS, RISE_MAX, POINTS, CROUCH, JUMP, PRECISE, NO_JUMP, zAt, midOf, readNav, writeNav, readNavtxt, writeNavtxt, readRides, writeRides, readLinks, writeLinks, readPoi, writePoi };
})(typeof self !== "undefined" ? self : globalThis);
