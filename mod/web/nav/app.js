// The navigation mesh editor's page: opens a map with its mesh (from the launcher, launcher/NavEditor.cs), its tools, its
// checks, and saves. What a mesh is and how it's changed: mesh.js; making one: gen.js; drawing: view.js.
"use strict";
(function () {
  const $ = (id) => document.getElementById(id), M = NavMesh, { vec } = NavBsp;
  const el = (tag, props, ...kids) => {
    const e = Object.assign(document.createElement(tag), props || {});
    for (const k of kids.flat()) if (k !== null && k !== undefined && k !== false) e.append(k);
    return e;
  };
  const button = (text, click, cls, off) => el("button", { type: "button", className: "btn small " + (cls || ""), textContent: text, onclick: click, disabled: !!off });
  const plural = (n, one, many) => n.toLocaleString("en") + " " + (n === 1 ? one : many || one + "s");
  const key = location.hash.slice(1);

  const TOOLS = [
    { id: "select", name: "Select", icon: "M5 3l14 8-6 1.6L10 19z", hint: "Click an area. Shift adds more, and Shift + drag takes all in a box. Drag a yellow handle to move an edge." },
    { id: "draw", name: "Draw", icon: "M4 7h16v10H4zM9 12h6M12 9v6", hint: "Drag over the floor to draw an area. It links itself to the ones it touches." },
    { id: "fill", name: "Fill", icon: "M5 12l7-7 7 7-7 7zM19 15s2 2.5 2 4a2 2 0 01-4 0c0-1.500 2-4 2-4zM5 12h14", hint: "Click floor with no mesh: areas are made as far as a player can walk from there, joined to the mesh around." },
    { id: "connect", name: "Connect", icon: "M4 8h6v8H4zM14 8h6v8h-6zM10 12h4", hint: "Click an area, then another: links them, or takes their link away. One way: bots only go from the first to the second." },
    { id: "split", name: "Split", icon: "M4 5h16v14H4zM12 3v18", hint: "Click where to cut an area in two. R turns the cut." },
    { id: "link", name: "Jumps", icon: "M4 18c2-10 14-10 16 0M16 15l4 3 1.500-5", hint: "Click where the bot leaves the ground, then where it lands. Also drops and crawls: choose the kind on the right." },
    { id: "ladder", name: "Ladders", icon: "M8 3v18M16 3v18M8 7h8M8 12h8M8 17h8", hint: "The map's ladders and whether bots can use them. Click one to see it on the right." },
    { id: "point", name: "Points", icon: "M12 21s6-6.500 6-11a6 6 0 10-12 0c0 4.500 6 11 6 11zM12 8v4", hint: "Click the floor to add a place for the bots: one to defend, a sniper's post, one they like or one they avoid. Drag to say where they look. Click a point to change it." },
    { id: "route", name: "Route", icon: "M5 19a2 2 0 100-4 2 2 0 000 4zM19 9a2 2 0 100-4 2 2 0 000 4zM7 17h6a4 4 0 000-8h-2a3 3 0 010-3h6", hint: "Click a start and an end: shows the way a bot would walk, or that there is none." },
  ];
  const LINK_COLOURS = { walk: [0.3, 1, 0.4, 1], jump: [1, 0.9, 0.2, 1], crouch: [0.35, 0.6, 1, 1], ladder: [1, 0.6, 0.15, 1], drop: [0.85, 0.35, 1, 1] };
  const PARTS = [[0.35, 0.8, 0.45], [0.3, 0.65, 1], [1, 0.62, 0.2], [0.95, 0.4, 0.75], [0.6, 0.5, 1], [0.2, 0.85, 0.85], [0.9, 0.85, 0.3], [1, 0.4, 0.35]];

  let view, worker, bsp, phys, ladders = [], places = [], doc = null;
  let tool = TOOLS[0], selected = new Set(), hover = null, first = null, drag = null, cutVertical = true;
  let routeFrom = null, routeTo = null, routeFound = null, check = null, pickedLink = -1, pickedPoint = -1, pickedLadder = -1, ladderList = [];
  const POINT_KINDS = {
    defend: { name: "Defend", what: "Bots hold it", c: [0.35, 0.65, 1, 1] },
    sniper: { name: "Sniper's post", what: "A bot with a sniper rifle waits here", c: [0.8, 0.5, 1, 1] },
    spot: { name: "Like", what: "Bots like it", c: [0.35, 0.9, 0.45, 1] },
    avoid: { name: "Avoid", what: "Bots avoid it", c: [1, 0.35, 0.28, 1] },
  };
  // what the next point will be, for each kind
  const newPoint = { kind: "defend", name: "", defend: { radius: 160, bots: 2, team: "", look: null, crouch: false }, sniper: { radius: 64, bots: 1, team: "", look: null, crouch: false }, spot: { radius: 0 }, avoid: { radius: 128 } };
  const options = { colour: "kind", places: true, through: false, light: true, cut: 1, kind: "jump", oneway: false, connectOneway: false, fillRadius: 0 };
  let live = null, liveTimer = 0, dirtyAreas = true, dirtyOverlay = true, ways = null, parts = null, jobs = 0;
  const waiting = new Map(), keys = new Set();
  // Studio maps (the voxel worlds players build): "studio_<the map's id>", read by vxl.js instead of bsp.js
  const isStudio = (name) => /^studio_/i.test(name || "");
  let studioData = null; // the open one's file, for "To .map" (tomap.js)
  let studioMaps = [], blocks; // this PC's Studio maps; the game's list of blocks (voxel_list.csv)

  // ---------------------------------------------------------------- talking to the launcher
  async function api(path, opts) {
    let r;
    try {
      r = await fetch("/api/nav/" + path, { ...opts, headers: { "X-Nav-Key": key } });
    } catch (e) {
      throw new Error("The launcher isn't answering. Keep it open while you edit.");
    }
    if (!r.ok) {
      const why = await r.json().catch(() => ({}));
      throw Object.assign(new Error(why.error || "The launcher answered with an error (" + r.status + ")."), { status: r.status });
    }
    return r;
  }
  // a file, in parts; one that doesn't come whole in time is asked for again (an antivirus may cut it)
  async function bytes(path) {
    const parts = [];
    for (let from = 0, total = 1; from < total; ) {
      for (let tries = 0; ; tries++) {
        const stop = new AbortController(), timer = setTimeout(() => stop.abort(), from ? 5000 : 90000);
        try {
          const r = await api(path + (path.includes("?") ? "&" : "?") + "from=" + from, { signal: stop.signal }), b = await r.arrayBuffer();
          total = +r.headers.get("X-Total");
          if (!b.byteLength && total) throw new Error("The launcher sent an empty part.");
          parts.push(b);
          from += b.byteLength;
          break;
        } catch (e) {
          if (e.status || tries >= 3) throw e;
        } finally {
          clearTimeout(timer);
        }
      }
      if (!total) break;
    }
    return new Blob(parts).arrayBuffer();
  }
  // a file that may not be there
  const maybe = async (path) => {
    try {
      return await bytes(path);
    } catch (e) {
      if (e.status === 404) return null;
      throw e;
    }
  };
  const text = (b) => new TextDecoder().decode(b);

  let toastTimer = 0;
  function toast(message, bad) {
    $("toast").textContent = message;
    $("toast").className = "toast" + (bad ? " bad" : "");
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => $("toast").classList.add("hidden"), bad ? 9000 : 5000);
  }
  function busy(message) {
    $("busy").classList.toggle("hidden", !message);
    if (message) $("busy").firstElementChild.textContent = message;
  }
  const guard = (fn) => async (...a) => {
    try {
      return await fn(...a);
    } catch (e) {
      busy("");
      toast(e.message, true);
      console.error(e);
    }
  };

  // ---------------------------------------------------------------- opening a map
  const openMap = guard(async (name) => {
    name = (name || "").trim().replace(/\.bsp$/i, "");
    if (!name) return;
    if (doc && doc.dirty && !confirm("The changes to " + doc.map + " aren't saved. Open " + name + " anyway?")) return;
    const studio = isStudio(name), mine = studioMaps.find((m) => m.name.toLowerCase() === name.toLowerCase());
    busy(studio ? "Reading the Studio map…" : "Reading " + name + " from the game's files…");
    const data = await bytes((studio ? "vxl" : "bsp") + "?map=" + encodeURIComponent(name));
    if (studio && blocks === undefined) {
      const list = await maybe("blocks");
      blocks = list ? new TextDecoder("latin1").decode(list) : null;
    }
    await setMap(name, data);
    const at = (kind) => maybe(`file?map=${encodeURIComponent(name)}&kind=${kind}`);
    const [nav, navtxt, rides, links, poi] = await Promise.all(["nav", "navtxt", "rides", "links", "poi"].map(at));
    const game = nav || navtxt || studio ? null : await maybe("gamenav?map=" + encodeURIComponent(name));
    let m = null, from = "There's no mesh for this map yet: press Generate.", warn = true;
    if (nav) {
      m = M.readNav(nav);
      if (rides) Object.assign(m, M.readRides(text(rides)));
      // a Studio map saved again after its mesh was made: the blocks may not be where the mesh says
      warn = !!(mine && mine.changed);
      from = warn ? "Your mesh, from before the map was last saved in Studio: check it or press Generate" : "Your mesh";
    } else if (navtxt) {
      m = M.readNavtxt(text(navtxt));
      from = "The mod's mesh";
      warn = false;
    } else if (game) {
      m = M.readNav(game);
      warn = !!m.bspSize && Math.abs(m.bspSize - bsp.size) > 64;
      from = warn ? "The game's mesh, made for another version of the map: press Generate" : "The game's mesh";
    }
    if (m) doc.load(m);
    if (links) Object.assign(doc, M.readLinks(text(links)));
    if (poi) doc.pois = M.readPoi(text(poi));
    $("source").textContent = (mine && mine.title ? mine.title + " · " : "") + from + (m ? " · " + plural(doc.areas.size, "area") : "");
    if (studio && bsp.devices) {
      const d = bsp.devices, list = [d.doors && plural(d.doors, "door"), d.pistons && plural(d.pistons, "piston"), d.portals && plural(d.portals, "portal") + (d.linked < d.portals ? " (" + d.linked + " linked)" : "")].filter(Boolean);
      if (list.length) $("source").textContent += " · " + list.join(", ");
    }
    if (studio && blocks === null) toast("The game's list of blocks couldn't be read: every block counts as a full cube.", true);
    $("source").classList.toggle("warn", warn);
    $("map").value = name;
    history.replaceState(null, "", "?map=" + encodeURIComponent(name) + "#" + key);
    changed(true);
    busy("");
    $("view").focus();
  });

  async function setMap(name, data) {
    const studio = isStudio(name);
    bsp = studio ? new NavVxl.World(data, blocks) : new NavBsp.Bsp(data);
    phys = new NavGen.Builder(bsp);
    if (worker) worker.terminate();
    worker = new Worker("gen.js");
    worker.onmessage = (ev) => {
      const job = waiting.get(ev.data.id);
      if (!job) return;
      if (ev.data.cells) busy(job.what + " " + ev.data.cells.toLocaleString("en") + " steps walked");
      else {
        waiting.delete(ev.data.id);
        ev.data.error ? job.no(new Error(ev.data.error)) : job.yes(ev.data.mesh);
      }
    };
    worker.onerror = (e) => {
      for (const j of waiting.values()) j.no(new Error("The generator stopped: " + e.message));
      waiting.clear();
    };
    worker.postMessage(studio ? { vxl: data, blocks } : { bsp: data });
    view.setMap(bsp.geometry());
    doc = new M.Doc(name);
    doc.bspSize = bsp.size;
    selected = new Set();
    first = hover = routeFrom = routeTo = routeFound = check = null;
    pickedLink = pickedPoint = pickedLadder = -1;
    findPlaces();
    const start = places.find((p) => p.kind === "spawn") || places[0], w = bsp.models[0];
    options.cut = 1;
    view.cut = 1e6;
    Object.assign(view.cam, { yaw: 90, pitch: 40 });
    view.lookAt(start ? start.at : [0, 1, 2].map((k) => (w.mins[k] + w.maxs[k]) / 2), 700);
    $("welcome").classList.add("hidden");
    $("sample").classList.toggle("hidden", studio);
    $("tomap").classList.toggle("hidden", !studio);
    studioData = studio ? data : null;
  }

  // what the map wants bots to get to
  function findPlaces() {
    places = [];
    ladders = [];
    const add = (kind, label, at, box) => places.push({ kind, label, at, box });
    const zones = [];
    for (const e of bsp.entities) {
      const c = e.classname, b = bsp.boxOf(e), mid = b && [0, 1, 2].map((k) => (b.lo[k] + b.hi[k]) / 2), at = e.origin ? vec(e.origin) : null;
      if (c === "info_player_start" && at) add("spawn", "Counter-Terrorist start", at);
      else if (c === "info_player_deathmatch" && at) add("spawn", "Terrorist start", at);
      else if (c === "zombiespawn" && at) add("spawn", "Zombie start", at);
      else if (c === "func_ladder" && b) ladders.push(b);
      else if (c === "ze_status" && b) zones.push({ n: +e.id || 0, at: mid, box: b });
      else if (c === "ze_exit" && b) add("goal", "Exit", mid, b);
      else if ((c === "func_button" || c === "ze_button" || c === "func_rot_button") && b) add("button", "Button", mid, b);
      else if (c === "func_bomb_target" && b) add("goal", "Bomb site", mid, b);
      else if (c === "func_hostage_rescue" && b) add("goal", "Rescue zone", mid, b);
      else if (c === "hostage_entity" && at) add("goal", "Hostage", at);
      else if (c === "trigger_teleport" && b) add("door", bsp.voxels ? "Portal" : "Teleport", mid, b);
      // a Studio map's devices (vxl.js)
      else if (c === "vxl_door" && b) add("door", "Door", mid, b);
      else if (c === "vxl_piston" && b) add("door", "Piston", mid, b);
      else if (c === "vxl_portal" && b) add("door", "Portal with no link", mid, b);
    }
    zones.sort((a, b) => a.n - b.n);
    for (const z of zones) places.push({ kind: "zone", n: z.n, label: "Zone " + z.n, at: z.at, box: z.box });
  }
  // the areas a place stands on (a box: those inside it)
  function areasOf(p) {
    if (!p.box) {
      const a = doc.areaAt(p.at[0], p.at[1], p.at[2] - 36, 60, 120);
      return a ? [a] : [];
    }
    const { lo, hi } = p.box, pad = p.kind === "button" ? 48 : 0;
    return doc.near(lo[0] - pad, lo[1] - pad, hi[0] + pad, hi[1] + pad).filter((a) => {
      if (a.x1 < lo[0] - pad || a.x0 > hi[0] + pad || a.y1 < lo[1] - pad || a.y0 > hi[1] + pad) return false;
      const z = M.midOf(a)[2];
      return z >= lo[2] - (pad ? 80 : 48) && z <= hi[2] + (pad ? 24 : 0);
    });
  }

  // ---------------------------------------------------------------- after every change
  function changed(fresh) {
    for (const id of selected) if (!doc.areas.has(id)) selected.delete(id);
    if (first && first.id && !doc.areas.has(first.id)) first = null;
    if (pickedLink >= doc.links.length) pickedLink = -1;
    if (pickedPoint >= doc.pois.length) pickedPoint = -1;
    ladderList = doc.ladderStates(ladders);
    if (pickedLadder >= ladderList.length) pickedLadder = -1;
    ways = doc.extraWays(ladders);
    parts = doc.islands(ways);
    if (!fresh && check) runCheck(true);
    if (routeFrom && routeTo) findRoute();
    dirtyAreas = dirtyOverlay = true;
    $("undo").disabled = !doc.undoList.length;
    $("redo").disabled = !doc.redoList.length;
    $("save").disabled = !doc.dirty;
    document.title = (doc.dirty ? "• " : "") + doc.map + " · Navigation Mesh Editor";
    panel();
  }
  function edit(name, fn) {
    const out = doc.edit(name, fn);
    if (out !== false) changed();
    return out;
  }

  const job = (what, opts, existing) => new Promise((yes, no) => {
    const id = ++jobs;
    busy(what);
    waiting.set(id, { what, yes, no });
    worker.postMessage({ id, opts, existing });
  });
  const plain = () => [...doc.areas.values()].map(({ id, x0, y0, x1, y1, nw, ne, sw, se }) => ({ id, x0, y0, x1, y1, nw, ne, sw, se }));

  const generate = guard(async (gaps) => {
    if (doc.areas.size && !confirm("Generate makes the whole mesh again: the " + plural(doc.areas.size, "area") + " here are replaced (Undo brings them back). Jumps and points stay. Go on?")) return;
    const m = await job("Walking the map…", { gaps });
    busy("");
    if (!m.areas.length) throw new Error("No floor was found from this map's start points. Use Fill and click a floor.");
    edit("Generate", () => {
      doc.addMesh(m, true);
      for (const k of m.links) doc.addLink(k.a, k.b, "jump", true);
    });
    $("source").textContent = "Generated · " + plural(doc.areas.size, "area");
    $("source").classList.remove("warn");
    toast(plural(doc.areas.size, "area") + " made" + (m.links.length ? " and " + plural(m.links.length, "jump") + " over gaps" : "") + (m.full ? ". The map is huge: it stopped at the limit, use Fill for the rest." : ". The Check list on the right shows what's still apart."));
    runCheck();
  });

  const fill = guard(async (at) => {
    const m = await job("Filling…", { fill: { at: [at[0], at[1], at[2] + 24], radius: options.fillRadius } }, plain());
    busy("");
    if (!m.areas.length) throw new Error("Nothing to fill there: a player has no room on that floor, it's too steep, or it already has mesh.");
    const ids = edit("Fill", () => doc.addMesh(m, false));
    selected = new Set(ids);
    const joins = m.joins.length;
    changed();
    toast(plural(ids.length, "area") + " made" + (joins ? ", joined to the mesh around." : ". Nothing joins them to the rest yet: use Connect or Jumps."));
  });

  const save = guard(async () => {
    if (!doc || !doc.dirty) return;
    if (!doc.areas.size) throw new Error("There are no areas to save.");
    busy("Saving…");
    const nav = M.writeNav(doc);
    let s = "";
    for (let i = 0; i < nav.length; i += 32768) s += String.fromCharCode.apply(null, nav.subarray(i, i + 32768));
    const version = doc.version;
    await api("save?map=" + encodeURIComponent(doc.map), { method: "POST", body: JSON.stringify({ nav: btoa(s), rides: M.writeRides(doc), links: M.writeLinks(doc), poi: M.writePoi(doc) }) });
    doc.saved = version;
    busy("");
    $("source").textContent = "Your mesh · " + plural(doc.areas.size, "area");
    $("source").classList.remove("warn");
    changed();
    toast("Saved. Bots in a running match use it at once; the game's own zombies and bots, from the next match.");
  });

  const restore = guard(async () => {
    if (!confirm("Go back to the mesh that came with the mod or the game? Yours is kept as " + doc.map + ".nav.old in Bin\\botassist_nav.")) return;
    const r = await (await api("restore?map=" + encodeURIComponent(doc.map), { method: "POST" })).json();
    doc.saved = doc.version;
    await openMap(doc.map);
    toast(r.moved.length ? "Back to the mesh it came with." : "You had no mesh of your own saved for this map.");
  });

  // ---------------------------------------------------------------- files in and out
  function download(name, data) {
    const a = el("a", { href: URL.createObjectURL(new Blob([data])), download: name });
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 10000);
  }
  function exportPack() {
    const nav = M.writeNav(doc);
    let s = "";
    for (const b of nav) s += String.fromCharCode(b);
    download(doc.map + ".navpack", JSON.stringify({ format: "csnz-navpack", version: 1, map: doc.map, bspSize: bsp.size, nav: btoa(s), rides: M.writeRides(doc), links: M.writeLinks(doc), poi: M.writePoi(doc) }));
  }
  const importFiles = guard(async (files) => {
    for (const f of files) {
      const ext = f.name.split(".").pop().toLowerCase(), data = await f.arrayBuffer();
      if (ext === "bsp") {
        await setMap(f.name.replace(/\.bsp$/i, "").replace(/[^A-Za-z0-9_-]/g, "_"), data);
        $("source").textContent = "A map from a file: press Generate";
        changed(true);
        continue;
      }
      if (!doc) throw new Error("Open the map first, then add its mesh.");
      if (ext === "navpack") {
        const p = JSON.parse(text(data));
        if (p.format !== "csnz-navpack") throw new Error(f.name + " isn't a mesh made with this editor.");
        if (p.map.toLowerCase() !== doc.map.toLowerCase() && !confirm("This mesh is for " + p.map + ", and " + doc.map + " is open. Use it here anyway?")) continue;
        const m = { ...M.readNav(Uint8Array.from(atob(p.nav), (c) => c.charCodeAt(0)).buffer), ...M.readRides(p.rides || "") };
        replace("Import", m, M.readLinks(p.links || ""), M.readPoi(p.poi || ""));
      } else if (ext === "nav") replace("Import", M.readNav(data));
      else if (ext === "navtxt") replace("Import", M.readNavtxt(text(data)));
      else if (ext === "links") edit("Import", () => Object.assign(doc, M.readLinks(text(data))) && undefined);
      else if (ext === "poi") edit("Import", () => void (doc.pois = M.readPoi(text(data))));
      else throw new Error("Can't read " + f.name + ". It takes .navpack, .nav, .navtxt, .links, .poi and .bsp files.");
      toast(f.name + " added. Undo takes it back.");
    }
  });
  function replace(name, m, links, pois) {
    edit(name, () => {
      doc.removeMany([...doc.areas.keys()]);
      for (const a of m.areas) {
        doc.op.areas.set(a.id, doc.op.areas.get(a.id) || null);
        doc.areas.set(a.id, a);
      }
      doc.nextId = 0;
      doc.places = m.places || [];
      doc.decks = m.decks || [];
      doc.rides = m.rides || [];
      if (links) Object.assign(doc, links);
      if (pois) doc.pois = pois;
    });
  }

  // ---------------------------------------------------------------- checks
  const runCheck = guard(async (again) => {
    if (!doc) return;
    const c = { blocked: doc.blockedLinks(phys), steep: doc.steepLinks(phys, M.aidsOf(bsp)), falls: doc.longFalls(phys), trouble: check ? check.trouble : [], lost: [], steps: [], scraps: [] };
    // places with no mesh under them, and the route's zones in order
    for (const p of places) if (p.kind !== "door" && !areasOf(p).length) c.lost.push(p);
    const zones = places.filter((p) => p.kind === "zone").concat(places.filter((p) => p.label === "Exit"));
    const reach = (from, to) => from.some((a) => to.some((b) => a === b)) || from.slice(0, 3).some((a) => to.slice(0, 2).some((b) => doc.route(a.id, b.id, ways)));
    for (let i = 0; i + 1 < zones.length; i++) {
      const a = areasOf(zones[i]), b = areasOf(zones[i + 1]);
      if (a.length && b.length && !reach(a, b)) c.steps.push([zones[i], zones[i + 1]]);
    }
    // small parts nothing asks for
    const wanted = new Set(places.flatMap((p) => areasOf(p)).map((a) => parts.of.get(a.id)));
    c.scraps = parts.list.map((g, n) => ({ ...g, n })).filter((g) => g.n > 0 && g.size < 40000 && !wanted.has(g.n));
    check = c;
    if (!again) {
      c.trouble = (await (await api("trouble?map=" + encodeURIComponent(doc.map))).json()).spots;
      options.colour = "part";
    }
    dirtyAreas = dirtyOverlay = true;
    panel();
  });

  function findRoute() {
    const a = doc.areaAt(...routeFrom, 40, 80), b = doc.areaAt(...routeTo, 40, 80);
    routeFound = a && b ? doc.route(a.id, b.id, ways) || { none: true, back: !!doc.route(b.id, a.id, ways) } : { none: true, off: true };
    dirtyOverlay = true;
  }

  // ---------------------------------------------------------------- the panel on the right
  function field(label, input) { return el("label", { className: "field" }, label, input); }
  function tick(label, value, change, note) {
    return el("label", { className: "check" }, el("input", { type: "checkbox", checked: value, onchange: (e) => change(e.target.checked) }), el("span", {}, label, note ? el("small", { textContent: note }) : null));
  }
  function choice(values, value, change) {
    const s = el("select", { onchange: () => change(s.value) }, values.map(([v, t]) => el("option", { value: v, textContent: t, selected: v === value })));
    return s;
  }
  const goTo = (at, distance) => {
    view.lookAt(at, distance || 420);
    $("view").focus();
  };
  const partColour = (n) => (n < PARTS.length ? PARTS[n] : [0.55, 0.57, 0.6]);
  const css = (c) => `rgb(${c.slice(0, 3).map((v) => Math.round(v * 255)).join(",")})`;

  function panel() {
    const p = $("panel");
    if (!doc) return p.replaceChildren();
    const top = p.scrollTop, out = [];
    out.push(toolPanel());
    out.push(el("section", {}, el("h2", { textContent: "Whole mesh" }),
      el("div", { className: "row" }, button("Generate", () => generate(true)), button("Check", () => runCheck()), button("Import", () => $("file").click()), button("Export", exportPack, "", !doc.areas.size)),
      el("p", { textContent: "Export makes one file to share: whoever imports it on the same map gets your mesh, jumps and points." }),
      el("div", { className: "row" }, button("Back to the original", restore, "danger"))));
    if (check) out.push(checkPanel());
    out.push(el("section", {}, el("h2", { textContent: "View" }),
      field("Colour by", choice([["kind", "Kind of area"], ["part", "Separate parts"]], options.colour, (v) => { options.colour = v; dirtyAreas = true; })),
      field("Cut the roof", el("input", { type: "range", min: 0, max: 1, step: 0.005, value: options.cut, oninput: (e) => setCut(+e.target.value) })),
      tick("See the mesh through walls", options.through, (v) => (view.through = options.through = v)),
      tick("The map's own light", options.light, (v) => (view.light = (options.light = v) ? 1 : 0)),
      tick("Names of places", options.places, (v) => { options.places = v; dirtyOverlay = true; }),
      el("div", { className: "row" }, button("From above", () => { view.lookAt([view.cam.x, view.cam.y, view.cam.z], 0); view.cam.pitch = 89; }), live && live.me ? button("Go to me", () => goTo(live.me.at)) : null)));
    p.replaceChildren(...out);
    p.scrollTop = top;
  }
  function setCut(v) {
    const w = bsp.models[0];
    options.cut = v;
    view.cut = v >= 1 ? 1e6 : w.mins[2] + (w.maxs[2] - w.mins[2]) * v;
    dirtyOverlay = true;
  }

  function toolPanel() {
    const s = el("section", {}, el("h2", { textContent: tool.name }), el("p", { textContent: tool.hint }));
    if (tool.id === "select") s.append(...selectionPanel());
    if (tool.id === "fill")
      s.append(field("How far", choice([["0", "All it can reach"], ["256", "256 units"], ["512", "512 units"], ["1024", "1024 units"]], String(options.fillRadius), (v) => (options.fillRadius = +v))));
    if (tool.id === "connect")
      s.append(tick("One way", options.connectOneway, (v) => (options.connectOneway = v), "Only from the first area to the second, like a drop. Orange from the area it leaves, blue from the one it reaches: see them with Select."));
    if (tool.id === "link") {
      s.append(field("Kind", choice([["jump", "Jump"], ["drop", "Drop down"], ["ladder", "Ladder the map lacks"], ["crouch", "Crawl"], ["walk", "Walk"]], options.kind, (v) => { options.kind = v; panel(); })),
        tick("One way", options.oneway || options.kind === "drop", (v) => (options.oneway = v)));
      if (first) s.append(el("p", { textContent: "Now click where it ends. Esc starts over." }));
      if (doc.links.length)
        s.append(el("ul", { className: "list" }, doc.links.slice(0, 200).map((k, i) => el("li", {}, el("span", { className: "dot", style: "--c:" + css(LINK_COLOURS[k.kind]) }),
          el("span", { textContent: k.kind[0].toUpperCase() + k.kind.slice(1) + (k.oneway ? ", one way" : "") }),
          button("Go", () => { pickedLink = i; dirtyOverlay = true; goTo(doc.points[k.a]); }),
          button("Delete", () => edit("Delete link", () => doc.removeLink(i)), "danger")))));
      else s.append(el("p", { textContent: "This map has none yet." }));
    }
    if (tool.id === "ladder") s.append(...ladderPanel());
    if (tool.id === "point") s.append(...pointPanel());
    if (tool.id === "route" && routeFound) {
      const r = routeFound;
      s.append(r.none ? el("p", { className: "bad", textContent: r.off ? "One of the two ends has no mesh under it." : "There's no way from the start to the end." + (r.back ? " There is one back: something on the way works in one direction only, like a drop." : "") })
        : el("p", { className: "good", textContent: "There's a way: " + Math.round(r.cost).toLocaleString("en") + " units, through " + plural(r.ids.length, "area") + "." }));
    }
    return s;
  }

  // ---------------------------------------------------------------- the map's ladders
  const LADDER_COLOURS = { works: [0.35, 0.9, 0.45], broken: [1, 0.35, 0.28], off: [0.6, 0.62, 0.66] };
  // what's wrong with it, "" if nothing
  const ladderTrouble = (n) => (n.way === "never" || (n.level && !n.works) ? "" : n.bottom === null && n.top === null ? "no mesh at its foot or its top" : n.bottom === null ? "no mesh at its foot" : n.top === null ? "no mesh at its top" : n.alone ? "the mesh at its top isn't joined to anything" : "");
  const ladderLook = (n) => (n.way === "never" || (n.level && !n.works) ? "off" : ladderTrouble(n) ? "broken" : "works");
  const ladderEnd = (a, l) => {
    const x = Math.min(Math.max((l.lo[0] + l.hi[0]) / 2, a.x0), a.x1), y = Math.min(Math.max((l.lo[1] + l.hi[1]) / 2, a.y0), a.y1);
    return [x, y, NavGen.zAt(a, x, y)];
  };
  function pickLadder(i, stay) {
    pickedLadder = i;
    if (!stay) goTo(ladderList[i].at, Math.max(420, ladderList[i].height * 1.4));
    dirtyOverlay = true;
    panel();
  }
  // the ladder the ray goes through, if nothing of the map stands before it
  function ladderUnder(ray, h) {
    let best = -1, bt = h && !options.through ? Math.hypot(...h.at.map((v, k) => v - ray.o[k])) + 32 : 1e9;
    ladderList.forEach((n, i) => {
      let t0 = 0, t1 = 1e9;
      for (let k = 0; k < 3; k++) {
        const lo = n.ladder.lo[k] - 8, hi = n.ladder.hi[k] + 8, d = ray.d[k] || 1e-9, a = (lo - ray.o[k]) / d, b = (hi - ray.o[k]) / d;
        t0 = Math.max(t0, Math.min(a, b));
        t1 = Math.min(t1, Math.max(a, b));
      }
      if (t0 <= t1 && t0 < bt) { bt = t0; best = i; }
    });
    return best;
  }
  // mesh at the ends that have none: as much of that floor as can be walked around there, or a small area when it's a ledge
  const fixLadder = guard(async (i) => {
    const l = ladderList[i].ladder, missing = [], at = ladderList[i].at, cant = [];
    if (ladderList[i].bottom === null) missing.push(false);
    if (ladderList[i].top === null || ladderList[i].alone) missing.push(true);
    const now = () => ladderList.find((n) => n.ladder === l);
    for (const top of missing) {
      const p = doc.ladderFloor(l, top, phys);
      if (!p) { cant.push(top ? "top" : "foot"); continue; }
      const m = await job("Filling the floor at its " + (top ? "top" : "foot") + "…", { fill: { at: [p[0], p[1], p[2] + 24], radius: 512 } }, plain());
      busy("");
      if (m.areas.length) edit("Mesh for a ladder", () => void doc.addMesh(m, false));
      const n = now();
      if (n[top ? "top" : "bottom"] === null)
        edit("Mesh for a ladder", () => {
          const r = doc.fitHeights({ x0: p[0] - 20, y0: p[1] - 20, x1: p[0] + 20, y1: p[1] + 20 }, p[2], (x, y, z) => phys.floor(x, y, z)) || { x0: p[0] - 20, y0: p[1] - 20, x1: p[0] + 20, y1: p[1] + 20, nw: p[2], ne: p[2], sw: p[2], se: p[2] };
          doc.connectAround(doc.add(r).id, phys);
        });
      else if (n.alone && top) edit("Mesh for a ladder", () => void doc.connectAround(n.top, phys));
    }
    pickedLadder = ladderList.indexOf(now());
    dirtyOverlay = true;
    panel();
    const left = ladderTrouble(now());
    if (cant.length) toast("There's no floor to stand on beside its " + cant.join(" or its ") + ". Draw a Ladder with Jumps, from where bots get on to where they get off.", true);
    else if (left) toast("Still: " + left + ". Join it to the floor bots should go on to, with Connect or Jumps.", true);
    else toast("Bots can use this ladder now. Save to keep it.");
  });
  function ladderPanel() {
    const out = [el("p", {}, "Bots climb the map's ladders ", el("b", { textContent: "by themselves" }), " when there's mesh at the foot and at the top, within 64 units. There's nothing to connect: Connect is for floor they walk over.")];
    if (!ladderList.length) return out.concat(el("p", { textContent: "This map has no ladders. To make bots climb something else, draw a Ladder with Jumps." }));
    const good = ladderList.filter((n) => ladderLook(n) === "works").length;
    out.push(el("p", { className: good === ladderList.length ? "good" : "" , textContent: good + " of " + plural(ladderList.length, "ladder") + (ladderList.length === 1 ? " works." : " work.") }));
    const n = ladderList[pickedLadder];
    if (n) {
      const why = ladderTrouble(n), i = pickedLadder, stuck = check ? check.trouble.filter((t) => Math.hypot(t.x - n.at[0], t.y - n.at[1]) < 120 && t.z > n.ladder.lo[2] - 40 && t.z < n.ladder.hi[2] + 80).reduce((s, t) => s + t.times, 0) : 0;
      out.push(el("dl", { className: "facts" }, el("dt", { textContent: "Ladder" }), el("dd", { textContent: i + 1 }), el("dt", { textContent: "Height" }), el("dd", { textContent: Math.round(n.height) }),
        el("dt", { textContent: "Bots" }), el("dd", { className: why ? "bad" : n.way === "never" ? "" : "good", textContent: why ? (n.works ? "climb it, but " : "can't use it: ") + why : ladderLook(n) === "off" ? "don't use it" : "use it" })),
        field("They take it", choice([["both", "Up and down"], ["up", "Only up"], ["down", "Only down"], ["never", "Never"]], n.way, (v) => edit("Ladder's way", () => doc.setLadderWay(n.at, v)))));
      if (n.over.length)
        out.push(el("p", { textContent: n.drawn ? "It works thanks to the Ladder drawn over it." : "There's a Ladder drawn over it, which isn't needed." }));
      if (stuck) out.push(el("p", { textContent: "Bots got stuck around it " + plural(stuck, "time") + " the last time this map was played." }));
      out.push(el("div", { className: "row" }, why ? button("Fix it", () => fixLadder(i)) : null,
        n.over.length && !n.drawn ? button("Delete the drawn one", () => edit("Delete link", () => { for (const k of [...n.over].sort((a, b) => b - a)) doc.removeLink(k); }), "danger") : null,
        n.top !== null && n.bottom !== null ? button("Select its areas", () => { setTool("select"); selected = new Set([n.bottom, n.top].filter((id) => typeof id === "number")); changed(); }) : null));
    }
    out.push(el("ul", { className: "list" }, ladderList.map((m, i) => el("li", { className: i === pickedLadder ? "on" : "" }, el("span", { className: "dot", style: "--c:" + css(LADDER_COLOURS[ladderLook(m)]) }),
      el("span", {}, "Ladder " + (i + 1), el("small", { textContent: ladderTrouble(m) || (m.level && !m.works ? "the same floor at both ends" : m.way === "never" ? "not used" : m.way === "both" ? Math.round(m.height) + " units high" : "only " + m.way) })), button("Go", () => pickLadder(i))))));
    return out;
  }

  // ---------------------------------------------------------------- points
  const held = (p) => p.kind === "defend" || p.kind === "sniper";
  const pointText = (p) => p.name.replace(/_/g, " ") || (held(p) ? POINT_KINDS[p.kind].name + (p.bots > 1 ? " · " + p.bots : "") : "");
  // the point the mouse is making
  const aimed = () => {
    const f = newPoint[newPoint.kind];
    return { kind: newPoint.kind, at: drag.at, name: newPoint.name.trim().replace(/\s+/g, "_"), ...f, ...("look" in f && drag.look !== null ? { look: drag.look } : {}) };
  };
  function pointUnder(x, y) {
    let best = -1, bd = 14;
    doc.pois.forEach((p, i) => {
      const a = view.project(p.at), b = view.project(up(p.at, 64));
      if (!a || !b) return;
      const dx = b[0] - a[0], dy = b[1] - a[1], t = Math.min(Math.max(((x - a[0]) * dx + (y - a[1]) * dy) / (dx * dx + dy * dy || 1), 0), 1), d = Math.hypot(x - a[0] - dx * t, y - a[1] - dy * t);
      if (d < bd) { bd = d; best = i; }
    });
    return best;
  }
  function removePoint(i) {
    pickedPoint = -1;
    edit("Delete point", () => void (doc.pois = doc.pois.filter((_, k) => k !== i)));
  }
  // why no bot will get there, "" if they will
  function pointTrouble(p) {
    if (p.kind === "avoid") return "";
    const a = doc.areaAt(p.at[0], p.at[1], p.at[2], 40, 40);
    if (!a) return "There's no mesh under it: bots can't get there";
    const main = parts.list[0];
    return parts.of.get(a.id) === 0 || !main ? "" : "The floor it's on isn't joined to the rest of the mesh";
  }
  function pointPanel() {
    const p = doc.pois[pickedPoint], i = pickedPoint, now = p || { kind: newPoint.kind, name: newPoint.name, ...newPoint[newPoint.kind] };
    // a change to the point picked, or to the next one
    const set = (key, value) => {
      if (p) edit("Change a point", () => void (doc.pois = doc.pois.map((q, k) => (k === i ? { ...q, [key]: value } : q))));
      else {
        if (key === "name") newPoint.name = value;
        else newPoint[newPoint.kind][key] = value;
        dirtyOverlay = true;
        panel();
      }
    };
    const number = (label, key, min, max, step) => field(label, el("input", { type: "number", min, max, step, value: now[key], onchange: (e) => set(key, Math.min(Math.max(Math.round(+e.target.value) || min, min), max)) }));
    const kind = choice(Object.entries(POINT_KINDS).map(([k, v]) => [k, v.name]), now.kind, (v) => {
      if (p) edit("Change a point", () => void (doc.pois = doc.pois.map((q, k) => (k === i ? { kind: v, at: q.at, name: q.name, ...newPoint[v], ...(held(q) && v !== "spot" && v !== "avoid" ? { look: q.look, team: q.team, crouch: q.crouch } : {}) } : q))));
      else { newPoint.kind = v; panel(); }
    });
    const what = { defend: "Bots go there and hold it: they fight from there and come back to it.", sniper: "A bot that carries a sniper rifle waits here.", spot: "Bots that walk around the map come by.", avoid: "Paths go around it when they can." }[now.kind];
    const out = [el("p", {}, el("b", { textContent: p ? "Point " + (i + 1) : "Next point" }), ". " + what), field("Kind", kind)];
    const name = el("input", { type: "text", value: now.name.replace(/_/g, " "), maxLength: 40, onchange: () => set("name", p ? name.value.trim().replace(/\s+/g, "_") : name.value) });
    out.push(field("Name", name));
    if (held(now)) {
      out.push(number("Bots", "bots", 1, 16, 1), field("Team", choice([["", "Either"], ["ct", "Counter-Terrorists"], ["t", "Terrorists"]], now.team, (v) => set("team", v))),
        number("How far they move", "radius", 32, 1024, 16),
        field("They look", choice([["", "All around"], ["set", now.look === null ? "Where the view looks" : Math.round(now.look) + "°"]], now.look === null ? "" : "set", (v) => set("look", v ? Math.round(view.cam.yaw) : null))));
      if (now.look !== null) out.push(el("div", { className: "row" }, button("Look where the view looks", () => set("look", Math.round(((view.cam.yaw + 180) % 360 + 360) % 360 - 180)))));
      out.push(tick("Crouched", now.crouch, (v) => set("crouch", v)));
    } else if (now.kind === "avoid") out.push(number("Radius", "radius", 32, 1024, 16));
    if (p) {
      const why = pointTrouble(p);
      if (why) out.push(el("p", { className: "bad", textContent: why + "." }));
      out.push(el("div", { className: "row" }, button("Go", () => goTo(p.at)), button("Done", () => { pickedPoint = -1; dirtyOverlay = true; panel(); }), button("Delete", () => removePoint(i), "danger")));
    } else if (held(now)) out.push(el("p", { textContent: "In Original and Team Deathmatch. In the zombie modes the humans hold the Defend points. At least one bot in three stays free." }));
    if (doc.pois.length)
      out.push(el("ul", { className: "list" }, doc.pois.map((o, k) => el("li", { className: k === i ? "on" : "" }, el("span", { className: "dot", style: "--c:" + css(POINT_KINDS[o.kind].c) }),
        el("span", {}, o.name.replace(/_/g, " ") || POINT_KINDS[o.kind].name, pointTrouble(o) ? el("small", { className: "bad", textContent: "bots can't get there" }) : held(o) ? el("small", { textContent: plural(o.bots, "bot") + (o.team ? ", " + o.team.toUpperCase() : "") }) : null),
        button("Edit", () => { pickedPoint = k; goTo(o.at); dirtyOverlay = true; panel(); })))));
    return out;
  }

  function selectionPanel() {
    const list = [...selected].map((id) => doc.areas.get(id));
    if (!list.length) return [];
    const out = [], all = (f) => list.every((a) => a.attr & f);
    const set = (f, name) => (v) => edit(name, () => { for (const a of list) { const t = doc.touch(a.id); t.attr = v ? t.attr | f : t.attr & ~f; } });
    if (list.length === 1) {
      const a = list[0], to = a.adj.reduce((n, s) => n + s.size, 0), from = [...doc.areas.values()].filter((b) => b.adj.some((s) => s.has(a.id))).length;
      const part = parts.of.get(a.id);
      out.push(el("dl", { className: "facts" }, el("dt", { textContent: "Area" }), el("dd", { textContent: a.id }), el("dt", { textContent: "Size" }), el("dd", { textContent: Math.round(a.x1 - a.x0) + " × " + Math.round(a.y1 - a.y0) }),
        el("dt", { textContent: "Ways out, ways in" }), el("dd", { textContent: to + ", " + from }), el("dt", { textContent: "Part of the mesh" }), el("dd", { textContent: part + 1 + " of " + parts.list.length })));
    } else out.push(el("p", {}, el("b", { textContent: plural(list.length, "area") }), " selected."));
    out.push(tick("Crouch", all(M.CROUCH), set(M.CROUCH, "Crouch"), "Bots go through it crouched"),
      tick("Jump", all(M.JUMP), set(M.JUMP, "Jump"), "Bots jump to get on it"),
      tick("Careful", all(M.PRECISE), set(M.PRECISE, "Careful"), "Bots keep to its middle, for narrow ledges"),
      tick("No jumping", all(M.NO_JUMP), set(M.NO_JUMP, "No jumping")));
    if (list.length === 1) {
      const a = list[0], h = el("div", { className: "heights" });
      for (const [k, name] of [["nw", "North-west"], ["ne", "North-east"], ["sw", "South-west"], ["se", "South-east"]])
        h.append(el("input", { type: "number", step: 1, value: Math.round(a[k] * 10) / 10, title: name + " corner's height", ariaLabel: name + " corner's height",
          onchange: (e) => edit("Height", () => void (doc.touch(a.id)[k] = +e.target.value || 0)) }));
      out.push(el("p", { textContent: "Height of each corner:" }), h);
    }
    out.push(el("div", { className: "row" },
      button("Fit to the floor", () => edit("Fit to the floor", () => { for (const a of list) { const t = doc.touch(a.id); doc.fitHeights(t, M.midOf(a)[2], (x, y, z) => phys.floor(x, y, z)); } })),
      button("Link to neighbours", () => {
        let n = 0;
        edit("Link to neighbours", () => { for (const a of list) n += doc.connectAround(a.id, phys); });
        toast(n ? plural(n, "way") + " added." : "Nothing new: it's linked to all it touches.");
      }),
      list.length === 2 ? button("Merge", () => { const id = edit("Merge", () => doc.merge(list[0].id, list[1].id)); if (id) { selected = new Set([id]); changed(); } }, "", !doc.canMerge(list[0], list[1])) : null,
      button("Delete", removeSelected, "danger")));
    return out;
  }
  function removeSelected() {
    if (selected.size) edit("Delete", () => doc.removeMany([...selected]));
  }

  function checkPanel() {
    const s = el("section", {}, el("h2", { textContent: "Check" })), c = check, main = parts.list[0];
    const centre = (g) => M.midOf(doc.areas.get(g.ids[g.ids.length >> 1]));
    const big = parts.list.map((g, n) => ({ ...g, n })).filter((g) => !c.scraps.some((k) => k.n === g.n));
    if (!main) return s.append(el("p", { textContent: "There's no mesh yet." })), s;
    if (big.length > 1) {
      s.append(el("p", {}, el("b", { textContent: plural(big.length, "separate part") + "." }), " Bots can't go from one to another unless a Jump, a ladder or a lift joins them."),
        el("ul", { className: "list" }, big.slice(0, 12).map((g) => el("li", {}, el("span", { className: "dot", style: "--c:" + css(partColour(g.n)) }), el("span", { textContent: "Part " + (g.n + 1) }, el("small", { textContent: plural(g.ids.length, "area") })),
          button("Go", () => { goTo(centre(g), 900); }), button("Select", () => { setTool("select"); selected = new Set(g.ids); changed(); })))));
    } else s.append(el("p", { className: "good", textContent: "All of the mesh is joined." }));
    if (c.scraps.length)
      s.append(el("p", { textContent: plural(c.scraps.length, "scrap") + " of floor nothing leads to, like roofs and the tops of crates." }),
        el("div", { className: "row" }, button("Delete the scraps", () => edit("Delete scraps", () => doc.removeMany(c.scraps.flatMap((g) => g.ids))))));
    if (c.steps.length)
      s.append(el("p", { className: "bad", textContent: "The escape route is broken here:" }), el("ul", { className: "list" }, c.steps.map(([a, b]) => el("li", {}, el("span", { textContent: a.label + " to " + b.label.toLowerCase() }),
        button("Go", () => goTo(a.at, 700)), button("Route", () => { setTool("route"); const x = areasOf(a)[0], y = areasOf(b)[0]; routeFrom = M.midOf(x); routeTo = M.midOf(y); findRoute(); panel(); })))));
    if (c.lost.length)
      s.append(el("p", { className: "bad", textContent: "Places with no mesh under them:" }), el("ul", { className: "list" }, c.lost.slice(0, 20).map((p) => el("li", {}, el("span", { textContent: p.label }), button("Go", () => goTo(p.at, 500))))));
    if (c.blocked.length)
      s.append(el("p", {}, el("b", { textContent: plural(c.blocked.length, "link") }), " through walls: bots walk against them. They're drawn in red."),
        el("div", { className: "row" }, button("Remove them", () => edit("Remove links through walls", () => { for (const [a, b] of c.blocked) doc.unlink(doc.areas.get(a), doc.areas.get(b)); }))));
    if (c.steep.length)
      s.append(el("p", {}, el("b", { textContent: plural(c.steep.length, "link") }), " up a wall, higher than anybody jumps, with no water, lift, ladder, push or teleport there: bots run against it. They're drawn in orange."),
        el("div", { className: "row" }, button("Go", () => goTo(M.midOf(doc.areas.get(c.steep[0][0])), 500)), button("Remove them", () => edit("Remove links up a wall", () => { for (const [a, b] of c.steep) { doc.unlink(doc.areas.get(a), doc.areas.get(b)); if (c.falls.some(([p, q]) => p === b && q === a)) doc.unlink(doc.areas.get(b), doc.areas.get(a)); } }))));
    const falls = c.falls.filter(([a, b]) => !c.steep.some(([p, q]) => p === b && q === a));
    if (falls.length)
      s.append(el("p", {}, el("b", { textContent: plural(falls.length, "link") }), " down a long fall, which hurts or kills. Keep only those bots should jump down."),
        el("div", { className: "row" }, button("Go", () => goTo(M.midOf(doc.areas.get(falls[0][0])), 700)), button("Remove them", () => edit("Remove links down a fall", () => { for (const [a, b] of falls) doc.unlink(doc.areas.get(a), doc.areas.get(b)); }))));
    const broken = ladderList.map((n, i) => ({ n, i })).filter(({ n }) => ladderTrouble(n));
    if (broken.length)
      s.append(el("p", {}, el("b", { textContent: broken.length + " of " + plural(ladderList.length, "ladder") }), " bots can't use or that lead nowhere."),
        el("div", { className: "row" }, button("See them", () => { setTool("ladder"); pickLadder(broken[0].i); })));
    if (c.trouble.length)
      s.append(el("p", {}, "Where bots got stuck the last time this map was played:"), el("ul", { className: "list" }, c.trouble.slice(0, 12).map((t) => el("li", {}, el("span", { className: "dot", style: "--c:#ff5a48" }),
        el("span", { textContent: plural(t.times, "time") }), button("Go", () => goTo([t.x, t.y, t.z], 350))))));
    return s;
  }

  // ---------------------------------------------------------------- drawing
  function areaColour(a) {
    if (selected.has(a.id)) return [1, 0.83, 0.2, 0.55];
    if (options.colour === "part") return [...partColour(parts.of.get(a.id)), 0.34];
    if (a.attr & M.JUMP) return [1, 0.62, 0.2, 0.34];
    if (a.attr & M.CROUCH) return [0.3, 0.6, 1, 0.34];
    if (a.attr & M.PRECISE) return [0.85, 0.4, 1, 0.34];
    return [0.3, 0.8, 0.45, 0.3];
  }
  const up = (p, z) => [p[0], p[1], p[2] + z];
  const cross = (lines, p, r, c, w) => {
    lines.push({ a: [p[0] - r, p[1], p[2]], b: [p[0] + r, p[1], p[2]], c, w }, { a: [p[0], p[1] - r, p[2]], b: [p[0], p[1] + r, p[2]], c, w });
  };
  const boxLines = (lines, lo, hi, c, w) => {
    const at = (i) => [i & 1 ? hi[0] : lo[0], i & 2 ? hi[1] : lo[1], i & 4 ? hi[2] : lo[2]];
    for (let i = 0; i < 8; i++) for (const b of [1, 2, 4]) if (!(i & b)) lines.push({ a: at(i), b: at(i | b), c, w });
  };
  const rectLines = (lines, r, c, w) => {
    const v = [[r.x0, r.y0, r.nw + 3], [r.x1, r.y0, r.ne + 3], [r.x1, r.y1, r.se + 3], [r.x0, r.y1, r.sw + 3]];
    v.forEach((p, i) => lines.push({ a: p, b: v[(i + 1) % 4], c, w }));
  };
  const wayLine = (lines, a, b, c, both) => {
    const p = up(M.midOf(a), 8), q = up(M.midOf(b), 8);
    lines.push({ a: p, b: q, c, w: 2 });
    if (!both) arrow(lines, p, q, c);
  };
  const arrow = (lines, p, q, c) => {
    const d = [q[0] - p[0], q[1] - p[1]], l = Math.hypot(...d) || 1, s = Math.min(14, l / 3), x = d[0] / l, y = d[1] / l;
    for (const k of [1, -1]) lines.push({ a: q, b: [q[0] - (x + y * 0.6 * k) * s, q[1] - (y - x * 0.6 * k) * s, q[2] + 2], c, w: 2 });
  };
  const handles = () => {
    if (tool.id !== "select" || selected.size !== 1) return [];
    const a = doc.areas.get([...selected][0]), mx = (a.x0 + a.x1) / 2, my = (a.y0 + a.y1) / 2;
    return [["y0", mx, a.y0], ["x1", a.x1, my], ["y1", mx, a.y1], ["x0", a.x0, my]].map(([edge, x, y]) => ({ edge, at: [x, y, NavGen.zAt(a, x, y) + 3] }));
  };

  let labelList = [];
  function overlay() {
    const L = [], T = [], labels = [], near = (p, d) => Math.hypot(p[0] - view.cam.x, p[1] - view.cam.y, p[2] - view.cam.z) < d;
    if (options.places) {
      for (const p of places) {
        const c = { spawn: [0.5, 0.8, 1, 0.9], zone: [1, 0.83, 0.2, 0.8], goal: [0.5, 1, 0.5, 0.9], button: [0.9, 0.5, 1, 0.9], door: [0.4, 0.9, 1, 0.8] }[p.kind];
        if (p.box) boxLines(L, p.box.lo, p.box.hi, [...c.slice(0, 3), 0.45], 1);
        else if (p.kind === "spawn") cross(L, up(p.at, -34), 10, c, 2);
        if (p.kind !== "spawn") labels.push({ at: p.box ? [p.at[0], p.at[1], p.box.hi[2]] : p.at, text: p.label, c: css(c), far: p.kind === "zone" || p.kind === "goal" ? 9000 : 1500 });
      }
    }
    if (options.places || tool.id === "ladder")
      ladderList.forEach((n, i) => {
        const l = n.ladder, c = LADDER_COLOURS[ladderLook(n)], on = tool.id === "ladder", picked = on && i === pickedLadder, end = (id) => (typeof id === "string" ? doc.points[+id.slice(1)] : id !== null && ladderEnd(doc.areas.get(id), l));
        boxLines(L, l.lo, l.hi, [...c, picked ? 1 : 0.75], picked ? 4 : on ? 2.5 : 1.5);
        for (let z = l.lo[2] + 24; on && z < l.hi[2]; z += 24) L.push({ a: [l.lo[0], l.lo[1], z], b: [l.hi[0], l.hi[1], z], c: [...c, 0.6], w: 1.5 });
        for (const id of picked ? [n.bottom, n.top] : []) if (id !== null) { const p = end(id); cross(L, up(p, 6), 12, [...c, 1], 4); L.push({ a: up(p, 6), b: [n.at[0], n.at[1], p[2] + 6], c: [...c, 1], w: 3 }); }
        if (on || ladderTrouble(n)) labels.push({ at: [n.at[0], n.at[1], l.hi[2] + 6], text: "Ladder " + (i + 1) + (ladderTrouble(n) ? ": " + ladderTrouble(n) : ""), c: css(c), far: picked ? 1e5 : 1800 });
      });
    doc.links.forEach((k, i) => {
      const a = up(doc.points[k.a], 6), b = up(doc.points[k.b], 6), c = LINK_COLOURS[k.kind], w = i === pickedLink ? 5 : 3;
      if (k.kind === "jump") {
        // an arch
        const top = Math.max(a[2], b[2]) + 30;
        let p = a;
        for (let s = 1; s <= 8; s++) {
          const t = s / 8, q = [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, (1 - t) * (1 - t) * a[2] + 2 * t * (1 - t) * top + t * t * b[2]];
          L.push({ a: p, b: q, c, w });
          p = q;
        }
      } else L.push({ a, b, c, w });
      if (k.oneway) arrow(L, a, b, c);
      cross(L, a, 6, c, w);
      cross(L, b, 6, c, w);
    });
    for (const r of doc.rides) {
      L.push({ a: up(r.on, 4), b: up(r.off, 4), c: [0.4, 0.9, 1, 0.9], w: 2 });
      arrow(L, up(r.on, 4), up(r.off, 4), [0.4, 0.9, 1, 0.9]);
    }
    const pointLines = (p, picked) => {
      const c = POINT_KINDS[p.kind].c, w = picked ? 5 : 3;
      L.push({ a: p.at, b: up(p.at, 64), c, w });
      if (p.radius)
        for (let i = 0; i < 24; i++) {
          const at = (k) => [p.at[0] + Math.cos(k / 24 * 2 * Math.PI) * p.radius, p.at[1] + Math.sin(k / 24 * 2 * Math.PI) * p.radius, p.at[2] + 4];
          L.push({ a: at(i), b: at(i + 1), c, w: picked ? 3 : 2 });
        }
      if (p.look !== null && p.look !== undefined) {
        const y = p.look / 180 * Math.PI, far = p.kind === "sniper" ? 260 : 130, e = up(p.at, 54);
        const q = [e[0] + Math.cos(y) * far, e[1] + Math.sin(y) * far, e[2]];
        L.push({ a: e, b: q, c, w });
        arrow(L, e, q, c);
      }
    };
    doc.pois.forEach((p, i) => {
      pointLines(p, tool.id === "point" && i === pickedPoint);
      const text = pointText(p);
      if (text) labels.push({ at: up(p.at, 66), text, c: css(POINT_KINDS[p.kind].c), far: 2500 });
    });
    if (drag && drag.kind === "aim") pointLines(aimed(), true);
    if (check) {
      let n = 0;
      for (const [a, b] of check.blocked) if (n < 3000 && doc.areas.has(a) && doc.areas.has(b) && near(M.midOf(doc.areas.get(a)), 2500)) { wayLine(L, doc.areas.get(a), doc.areas.get(b), [1, 0.25, 0.2, 0.9], true); n++; }
      for (const [a, b] of check.steep.concat(check.falls)) if (doc.areas.has(a) && doc.areas.has(b)) wayLine(L, doc.areas.get(a), doc.areas.get(b), [1, 0.6, 0.15, 1], false);
      for (const t of check.trouble) {
        cross(L, [t.x, t.y, t.z - 30], 12, [1, 0.35, 0.28, 1], 3);
        L.push({ a: [t.x, t.y, t.z - 30], b: [t.x, t.y, t.z + 40], c: [1, 0.35, 0.28, 1], w: 2 });
      }
    }
    // the ways of what's selected: white both ways, orange out only, blue in only
    if (selected.size && selected.size < 60)
      for (const id of selected) {
        const a = doc.areas.get(id);
        for (const s of a.adj) for (const i of s) { const b = doc.areas.get(i); if (b) wayLine(L, a, b, doc.isLinked(b, a) ? [1, 1, 1, 0.9] : [1, 0.6, 0.15, 1], doc.isLinked(b, a)); }
        for (const b of doc.near(a.x0 - 300, a.y0 - 300, a.x1 + 300, a.y1 + 300)) if (doc.isLinked(b, a) && !doc.isLinked(a, b)) wayLine(L, b, a, [0.4, 0.75, 1, 1], false);
      }
    for (const h of handles()) if (!drag || drag.kind !== "edge") for (const d of [0, 1]) L.push({ a: [h.at[0] - 4, h.at[1] + (d ? 4 : -4), h.at[2]], b: [h.at[0] + 4, h.at[1] + (d ? 4 : -4), h.at[2]], c: [1, 0.83, 0.2, 1], w: 8 });
    if (hover && hover.area && !drag) {
      rectLines(L, hover.area, [1, 1, 1, 0.9], 2);
      if (tool.id === "split") {
        const a = hover.area, [x, y] = hover.at, z = (u, v) => NavGen.zAt(a, u, v) + 4, sx = snapIn(x, a.x0, a.x1), sy = snapIn(y, a.y0, a.y1);
        L.push(cutVertical ? { a: [sx, a.y0, z(sx, a.y0)], b: [sx, a.y1, z(sx, a.y1)], c: [1, 0.83, 0.2, 1], w: 4 } : { a: [a.x0, sy, z(a.x0, sy)], b: [a.x1, sy, z(a.x1, sy)], c: [1, 0.83, 0.2, 1], w: 4 });
      }
    }
    if (hover && hover.at && ["draw", "fill", "link", "point"].includes(tool.id)) cross(L, up(hover.at, 3), 10, [1, 0.83, 0.2, 1], 2);
    if (first && tool.id === "connect") rectLines(L, doc.areas.get(first.id), [1, 0.83, 0.2, 1], 4);
    if (first && tool.id === "link") {
      cross(L, up(first.at, 6), 8, LINK_COLOURS[options.kind], 4);
      if (hover) L.push({ a: up(first.at, 6), b: up(hover.at, 6), c: LINK_COLOURS[options.kind], w: 2 });
    }
    if (drag && drag.rect) {
      rectLines(L, drag.rect, [1, 0.83, 0.2, 1], 3);
      const r = drag.rect, nw = [r.x0, r.y0, r.nw], ne = [r.x1, r.y0, r.ne], se = [r.x1, r.y1, r.se], sw = [r.x0, r.y1, r.sw];
      T.push({ v: [nw, ne, sw], c: [1, 0.83, 0.2, 0.3] }, { v: [ne, se, sw], c: [1, 0.83, 0.2, 0.3] });
    }
    if (tool.id === "route") {
      if (routeFrom) { cross(L, up(routeFrom, 6), 14, [0.35, 1, 0.5, 1], 5); labels.push({ at: up(routeFrom, 20), text: "Start", c: "#59ff80", far: 1e5 }); }
      if (routeTo) { cross(L, up(routeTo, 6), 14, [1, 0.45, 0.35, 1], 5); labels.push({ at: up(routeTo, 20), text: "End", c: "#ff735a", far: 1e5 }); }
      if (routeFound && routeFound.ids) {
        let p = up(routeFrom, 10);
        for (const id of routeFound.ids.slice(1)) {
          const q = up(typeof id === "string" ? doc.points[+id.slice(1)] : M.midOf(doc.areas.get(id)), 10);
          L.push({ a: p, b: q, c: [0.4, 1, 0.95, 1], w: 4 });
          p = q;
        }
        L.push({ a: p, b: up(routeTo, 10), c: [0.4, 1, 0.95, 1], w: 4 });
      }
    }
    if (live && live.map.toLowerCase() === doc.map.toLowerCase())
      for (const p of live.all) {
        const c = p.me ? [1, 1, 1, 1] : p.team === 1 ? [1, 0.5, 0.35, 1] : [0.45, 0.7, 1, 1];
        boxLines(L, [p.at[0] - 12, p.at[1] - 12, p.at[2] - 36], [p.at[0] + 12, p.at[1] + 12, p.at[2] + 34], c, p.me ? 3 : 2);
        if (p.me) labels.push({ at: up(p.at, 42), text: "You", c: "#fff", far: 1e5 });
      }
    view.setOverlay(L, T);
    labelList = labels;
    $("labels").replaceChildren(...labels.map((l) => { l.el = el("span", { textContent: l.text }); l.el.style.setProperty("--c", l.c); return l.el; }));
  }
  function placeLabels() {
    for (const l of labelList) {
      const p = view.project(l.at), shown = p && p[2] < l.far && l.at[2] <= view.cut + 64 && p[0] > -60 && p[1] > -20 && p[0] < view.canvas.clientWidth + 60 && p[1] < view.canvas.clientHeight + 20;
      l.el.style.display = shown ? "" : "none";
      if (shown) l.el.style.transform = `translate(${Math.round(p[0])}px,${Math.round(p[1])}px) translate(-50%,-100%)`;
    }
  }
  function status() {
    const h = hover, s = [];
    if (doc) {
      s.push(el("span", { textContent: tool.hint }));
      const w = el("span", { className: "where" });
      if (h) w.append(h.area ? el("b", { textContent: "Area " + h.area.id + "  " }) : "", h.at.map((v) => Math.round(v)).join(", "));
      s.push(w);
    }
    $("status").replaceChildren(...s);
  }

  // ---------------------------------------------------------------- the mouse and the keys
  const SNAP = 8, snap = (v) => Math.round(v / SNAP) * SNAP;
  const snapIn = (v, lo, hi) => Math.min(Math.max(snap(v), lo + SNAP), hi - SNAP);
  function under(x, y) {
    const ray = view.ray(x, y), m = view.hitMap(ray), a = view.hitArea(ray, doc.areas);
    const area = a && (!m || options.through || a.t < m.t + 24) ? a : null;
    if (!m && !area) return null;
    return { ray, at: area ? area.at : m.at, area: area && area.area, floor: m && m.n[2] > 0.6 ? m.at : area ? area.at : null };
  }
  const onPlane = (x, y, z) => {
    const r = view.ray(x, y), t = (z - r.o[2]) / r.d[2];
    return t > 0 && t < 20000 ? [r.o[0] + r.d[0] * t, r.o[1] + r.d[1] * t, z] : null;
  };
  const here = (e) => {
    const b = view.canvas.getBoundingClientRect();
    return [e.clientX - b.left, e.clientY - b.top];
  };
  const floorUnder = (h) => {
    const z = phys.floor(h[0], h[1], h[2] + 20);
    return [h[0], h[1], z !== null && Math.abs(z - h[2]) < 40 ? z : h[2]];
  };

  function down(e) {
    if (!doc) return;
    $("view").focus();
    $("view").setPointerCapture(e.pointerId);
    const [x, y] = here(e);
    if (e.button === 2 || e.button === 1) {
      drag = { kind: e.button === 2 ? "look" : "slide", x, y };
      return;
    }
    if (e.button !== 0) return;
    const h = under(x, y);
    if (tool.id === "select") {
      for (const k of handles()) {
        const p = view.project(k.at);
        if (p && Math.hypot(p[0] - x, p[1] - y) < 12) {
          const a = doc.areas.get([...selected][0]);
          drag = { kind: "edge", edge: k.edge, z: k.at[2], area: a, rect: { x0: a.x0, y0: a.y0, x1: a.x1, y1: a.y1, nw: a.nw, ne: a.ne, sw: a.sw, se: a.se } };
          return;
        }
      }
      drag = { kind: "pick", x, y, x1: x, y1: y, area: h && h.area, more: e.shiftKey || e.ctrlKey };
      return;
    }
    if (tool.id === "draw" && h && h.floor) {
      const at = floorUnder(h.floor);
      drag = { kind: "draw", from: [snap(at[0]), snap(at[1])], z: at[2], rect: null };
      return;
    }
    if (tool.id === "point") {
      // a point there already: that one; the floor: a new one, dragging says where they look
      const i = pointUnder(x, y);
      if (i >= 0) { pickedPoint = i; dirtyOverlay = true; panel(); return; }
      if (h && h.floor) drag = { kind: "aim", at: floorUnder(h.floor), x, y, look: null };
      dirtyOverlay = true;
      return;
    }
    if (tool.id === "ladder") {
      const i = ladderUnder(view.ray(x, y), h);
      if (i >= 0) pickLadder(i, true);
      return;
    }
    click(h);
  }
  function move(e) {
    if (!doc) return;
    const [x, y] = here(e);
    if (drag && drag.kind === "look") {
      view.cam.yaw -= (x - drag.x) * 0.22;
      view.cam.pitch = Math.min(Math.max(view.cam.pitch + (y - drag.y) * 0.22, -89), 89);
      [drag.x, drag.y] = [x, y];
      return;
    }
    if (drag && drag.kind === "slide") {
      const { r, u } = view.axes(), k = 1.6;
      ["x", "y", "z"].forEach((c, i) => (view.cam[c] += (-r[i] * (x - drag.x) + u[i] * (y - drag.y)) * k));
      [drag.x, drag.y] = [x, y];
      return;
    }
    if (drag && drag.kind === "pick") {
      [drag.x1, drag.y1] = [x, y];
      const b = $("box"), on = drag.more && Math.hypot(x - drag.x, y - drag.y) > 6;
      b.classList.toggle("hidden", !on);
      Object.assign(b.style, { left: Math.min(x, drag.x) + "px", top: Math.min(y, drag.y) + "px", width: Math.abs(x - drag.x) + "px", height: Math.abs(y - drag.y) + "px" });
      return;
    }
    if (drag && drag.kind === "aim") {
      const p = onPlane(x, y, drag.at[2]);
      drag.look = p && Math.hypot(x - drag.x, y - drag.y) > 10 ? Math.round(Math.atan2(p[1] - drag.at[1], p[0] - drag.at[0]) * 180 / Math.PI) : null;
      dirtyOverlay = true;
      return;
    }
    if (drag) {
      const p = onPlane(x, y, drag.z);
      if (!p) return;
      const fit = (r) => doc.fitHeights(r, drag.z, (a, b, c) => phys.floor(a, b, c));
      if (drag.kind === "draw") {
        const q = [snap(p[0]), snap(p[1])], f = drag.from;
        if (Math.abs(q[0] - f[0]) >= SNAP && Math.abs(q[1] - f[1]) >= SNAP)
          drag.rect = fit({ x0: Math.min(f[0], q[0]), y0: Math.min(f[1], q[1]), x1: Math.max(f[0], q[0]), y1: Math.max(f[1], q[1]) });
      } else {
        const a = drag.area, r = drag.rect, k = drag.edge, v = snap(k[0] === "x" ? p[0] : p[1]);
        r[k] = k === "x0" ? Math.min(v, a.x1 - SNAP) : k === "x1" ? Math.max(v, a.x0 + SNAP) : k === "y0" ? Math.min(v, a.y1 - SNAP) : Math.max(v, a.y0 + SNAP);
        const moved = fit({ ...r });
        for (const c of { x0: ["nw", "sw"], x1: ["ne", "se"], y0: ["nw", "ne"], y1: ["sw", "se"] }[k]) r[c] = moved[c];
        drag.moved = true;
      }
      dirtyOverlay = true;
      return;
    }
    hover = under(x, y);
    if (hover && ["fill", "link", "point"].includes(tool.id) && hover.floor) hover.at = hover.floor;
    dirtyOverlay = true;
    status();
  }
  function upButton() {
    const d = drag;
    drag = null;
    $("box").classList.add("hidden");
    dirtyOverlay = true;
    if (!d || !doc) return;
    if (d.kind === "pick") {
      if (!d.more) selected.clear();
      if (d.more && Math.hypot(d.x1 - d.x, d.y1 - d.y) > 6) {
        const [x0, x1] = [d.x, d.x1].sort((a, b) => a - b), [y0, y1] = [d.y, d.y1].sort((a, b) => a - b);
        for (const a of doc.areas.values()) {
          const m = up(M.midOf(a), 4), p = view.project(m);
          if (!p || p[0] < x0 || p[0] > x1 || p[1] < y0 || p[1] > y1 || m[2] > view.cut) continue;
          // only what's in sight
          const ray = { o: [view.cam.x, view.cam.y, view.cam.z] }, dist = Math.hypot(m[0] - ray.o[0], m[1] - ray.o[1], m[2] - ray.o[2]);
          ray.d = m.map((v, i) => (v - ray.o[i]) / dist);
          const wall = options.through ? null : view.hitMap(ray);
          if (!wall || wall.t > dist - 30) selected.add(a.id);
        }
      } else if (d.area) {
        if (d.more && selected.has(d.area.id)) selected.delete(d.area.id);
        else selected.add(d.area.id);
      }
      changed();
    }
    if (d.kind === "aim") {
      drag = d;
      const p = aimed();
      drag = null;
      pickedPoint = doc.pois.length;
      edit("Add a point", () => void (doc.pois = doc.pois.concat([p])));
      const why = pointTrouble(p);
      if (why) toast(why + ".", true);
    }
    if (d.kind === "edge" && d.moved) edit("Move an edge", () => doc.resize(d.area.id, d.rect, phys));
    if (d.kind === "draw" && d.rect) {
      const id = edit("Draw", () => {
        const a = doc.add(d.rect);
        if (phys.col.solid(NavBsp.HULL_STAND, ...up(M.midOf(a), 40))) a.attr |= M.CROUCH;
        doc.connectAround(a.id, phys);
        return a.id;
      });
      selected = new Set([id]);
      changed();
      if (doc.areas.get(id).adj.every((s) => !s.size)) toast("This area touches no other: bots can't get to it yet.");
    }
  }
  function click(h) {
    if (!h) return;
    const at = h.floor || h.at;
    if (tool.id === "fill") {
      if (h.area) return toast("There's already mesh there. Click floor without colour.");
      fill(floorUnder(at));
    }
    if (tool.id === "split" && h.area) {
      const a = h.area, v = cutVertical ? snapIn(h.at[0], a.x0, a.x1) : snapIn(h.at[1], a.y0, a.y1);
      if (edit("Split", () => doc.split(a.id, cutVertical, v)) === false) toast("It's too narrow to cut that way. R turns the cut.");
      hover = null;
    }
    if (tool.id === "connect" && h.area) {
      if (!first) first = { id: h.area.id };
      else if (first.id !== h.area.id) {
        const a = doc.areas.get(first.id), b = h.area, there = doc.isLinked(a, b), back = doc.isLinked(b, a), oneway = options.connectOneway;
        // what's wanted is there already: it's taken away. A link of another kind turns into the one wanted
        const linked = oneway ? there && !back : there && back;
        edit(linked ? "Unlink" : oneway ? "Connect one way" : "Connect", () => {
          if (linked) { doc.unlink(a, b); doc.unlink(doc.areas.get(b.id), doc.areas.get(a.id)); return; }
          doc.link(a, b);
          if (oneway) doc.unlink(doc.areas.get(b.id), doc.areas.get(a.id)); else doc.link(doc.areas.get(b.id), doc.areas.get(a.id));
        });
        const rise = linked ? 0 : Math.max(doc.rise(a, b), oneway ? 0 : doc.rise(b, a));
        if (rise > M.RISE_MAX) toast("Linked, but it's " + Math.round(rise) + " units up a wall: bots can't walk that. If there's a ladder they take it by themselves (see Ladders).", true);
        else toast(linked ? "Link taken away." : oneway ? "Linked one way, from the first area to the second." : "Linked both ways.");
        first = null;
      } else first = null;
      dirtyOverlay = true;
    }
    if (tool.id === "link") {
      const p = floorUnder(at).map((v) => Math.round(v * 10) / 10);
      if (!first) first = { at: p };
      else {
        if (edit("Add a " + options.kind, () => doc.addLink(first.at, p, options.kind, options.oneway)) === false) toast("The two ends are the same point.");
        first = null;
      }
      panel();
      dirtyOverlay = true;
    }
    if (tool.id === "route") {
      if (!routeFrom || routeTo) { routeFrom = at; routeTo = routeFound = null; } else { routeTo = at; findRoute(); }
      panel();
      dirtyOverlay = true;
    }
  }

  function setTool(id) {
    tool = TOOLS.find((t) => t.id === id);
    first = null;
    for (const b of $("tools").children) b.classList.toggle("active", b.dataset.tool === id);
    if (doc) { panel(); status(); dirtyOverlay = true; }
  }
  const typing = () => /^(INPUT|SELECT|TEXTAREA)$/.test((document.activeElement || {}).tagName || "") && !["checkbox", "range"].includes(document.activeElement.type);
  function undoRedo(back) {
    const name = doc && (back ? doc.undo() : doc.redo());
    if (name) {
      changed();
      toast((back ? "Undone: " : "Done again: ") + name.toLowerCase() + ".");
    }
  }
  addEventListener("keydown", (e) => {
    const k = e.key.toLowerCase();
    if ((e.ctrlKey || e.metaKey) && k === "s") { e.preventDefault(); save(); return; }
    if (k === "escape") {
      if (!$("help").classList.contains("hidden")) return $("help").classList.add("hidden");
      first = drag = null;
      pickedPoint = pickedLadder = -1;
      if (tool.id === "select") selected.clear();
      if (doc) changed();
      return;
    }
    if (typing() || !doc) return;
    if (e.ctrlKey || e.metaKey) {
      if (k === "z" || k === "y") { e.preventDefault(); undoRedo(k === "z" && !e.shiftKey); }
      return;
    }
    if (/^[1-9]$/.test(k)) return setTool(TOOLS[+k - 1].id);
    if (k === "delete" || k === "backspace") {
      e.preventDefault();
      if (tool.id === "point" && pickedPoint >= 0) removePoint(pickedPoint);
      else if (tool.id !== "point") removeSelected();
      return;
    }
    if (k === "r") { cutVertical = !cutVertical; dirtyOverlay = true; return; }
    if (k === "f" && selected.size) {
      const l = [...selected].map((id) => M.midOf(doc.areas.get(id)));
      return goTo([0, 1, 2].map((i) => l.reduce((s, p) => s + p[i], 0) / l.length));
    }
    keys.add(e.code);
  });
  addEventListener("keyup", (e) => keys.delete(e.code));
  addEventListener("blur", () => keys.clear());

  let last = 0;
  function frame(now) {
    const dt = Math.min((now - last) / 1000, 0.1);
    last = now;
    if (doc) {
      const speed = (keys.has("ShiftLeft") || keys.has("ShiftRight") ? 2200 : 700) * dt, { f, r } = view.axes();
      const go = (d, s) => ["x", "y", "z"].forEach((c, i) => (view.cam[c] += d[i] * s));
      if (keys.has("KeyW")) go(f, speed);
      if (keys.has("KeyS")) go(f, -speed);
      if (keys.has("KeyD")) go(r, speed);
      if (keys.has("KeyA")) go(r, -speed);
      if (keys.has("KeyE")) go([0, 0, 1], speed);
      if (keys.has("KeyQ")) go([0, 0, 1], -speed);
      if (dirtyAreas) { view.setAreas(doc.areas, areaColour); dirtyAreas = false; }
      if (dirtyOverlay) { overlay(); dirtyOverlay = false; }
      view.draw();
      placeLabels();
    }
    requestAnimationFrame(frame);
  }

  // ---------------------------------------------------------------- the running match
  async function pollLive() {
    try {
      const t = (await (await api("where")).json()).text.trim(), had = live && live.me;
      if (!t) live = null;
      else {
        const [head, ...rows] = t.split("\n"), all = rows.map((l) => l.split(" ")).filter((p) => p.length >= 5).map((p) => ({ me: p[0] === "me", team: +p[1], at: p.slice(2, 5).map(Number) }));
        live = { map: head.trim(), all, me: all.find((p) => p.me) };
      }
      $("live").textContent = !live ? "Live: no match" : doc && live.map.toLowerCase() === doc.map.toLowerCase() ? "Live: on" : "Live: " + live.map;
      dirtyOverlay = true;
      if (doc && !had !== !(live && live.me)) panel();
    } catch (e) {
      $("live").textContent = "Live: off";
      $("live").classList.remove("on");
      liveTimer = 0;
      return toast(e.message, true);
    }
    if (liveTimer) liveTimer = setTimeout(pollLive, 350);
  }
  // the game's map in blocks, as one more sample map when a Studio map is created
  $("tomap").onclick = guard(async () => {
    busy("Making the .map…");
    await new Promise((r) => setTimeout(r, 30)); // (so that it's seen)
    const mine = studioMaps.find((m) => m.name.toLowerCase() === doc.map.toLowerCase());
    const r = NavToMap.make(new NavVxl.World(studioData, blocks, true), blocks, (mine && mine.title) || doc.map);
    busy("");
    download(r.file + ".map", r.map);
    download(r.file + ".wad", r.wad);
    toast(plural(r.brushes, "brush", "brushes") + ", in " + r.file + ".map and .wad. Keep both together." + (r.notes.length ? " Mind: " + r.notes.join("; ") + "." : ""), r.notes.some((n) => /8192|too many/.test(n)));
  });
  $("sample").onclick = guard(async () => {
    const name = doc.map;
    busy("Making " + name + " in blocks…");
    try {
      await api("sample?map=" + encodeURIComponent(name), { method: "POST" });
    } finally {
      busy();
    }
    toast(name + " is now a Studio sample map. In the game: Studio, create a new map, sample maps.");
  });
  $("live").onclick = () => {
    if (liveTimer) {
      clearTimeout(liveTimer);
      liveTimer = 0;
      live = null;
      $("live").textContent = "Live: off";
      if (doc) panel();
      dirtyOverlay = true;
    } else {
      liveTimer = 1;
      pollLive();
    }
    $("live").classList.toggle("on", !!liveTimer);
  };

  // ---------------------------------------------------------------- start
  function start() {
    view = new NavView.View($("view"));
    $("tools").append(...TOOLS.map((t, i) => {
      const b = el("button", { type: "button", title: t.hint, onclick: () => setTool(t.id) });
      b.dataset.tool = t.id;
      b.innerHTML = `<svg viewBox="0 0 24 24" aria-hidden="true"><path d="${t.icon}"/></svg><span>${t.name}</span><i>${i + 1}</i>`;
      return b;
    }));
    setTool("select");
    const c = $("view");
    c.addEventListener("pointerdown", down);
    c.addEventListener("pointermove", move);
    c.addEventListener("pointerup", upButton);
    c.addEventListener("pointercancel", () => { drag = null; dirtyOverlay = true; });
    c.addEventListener("pointerleave", () => { if (!drag) { hover = null; dirtyOverlay = true; } });
    c.addEventListener("contextmenu", (e) => e.preventDefault());
    c.addEventListener("wheel", (e) => {
      e.preventDefault();
      if (!doc) return;
      const ray = view.ray(...here(e)), hit = view.hitMap(ray), step = Math.min(Math.max((hit ? hit.t : 600) * 0.18, 24), 600) * (e.deltaY > 0 ? -1 : 1);
      ["x", "y", "z"].forEach((k, i) => (view.cam[k] += ray.d[i] * step));
    }, { passive: false });
    $("open").onclick = () => openMap($("map").value);
    $("map").onkeydown = (e) => { if (e.key === "Enter") openMap($("map").value); };
    $("undo").onclick = () => undoRedo(true);
    $("redo").onclick = () => undoRedo(false);
    $("save").onclick = save;
    $("helpButton").onclick = () => $("help").classList.remove("hidden");
    $("helpClose").onclick = () => $("help").classList.add("hidden");
    $("file").onchange = (e) => { importFiles([...e.target.files]); e.target.value = ""; };
    addEventListener("dragover", (e) => e.preventDefault());
    addEventListener("drop", (e) => { e.preventDefault(); importFiles([...e.dataTransfer.files]); });
    addEventListener("beforeunload", (e) => { if (doc && doc.dirty) { e.preventDefault(); e.returnValue = ""; } });
    requestAnimationFrame(frame);
  }
  guard(async () => {
    start();
    const s = await (await api("state")).json();
    studioMaps = s.studio || [];
    const named = new Set(studioMaps.map((m) => m.name));
    $("maps").append(...s.maps.filter((m) => !named.has(m.name)).map((m) => el("option", { value: m.name, label: m.files.includes("nav") ? "your mesh" : "" })));
    $("maps").append(...studioMaps.map((m) => el("option", { value: m.name, label: "Studio: " + (m.title || "no name") })));
    $("studio").append(el("h3", {}, "Your Studio maps"));
    if (studioMaps.length)
      $("studio").append(...studioMaps.map((m) => el("button", { type: "button", className: "btn", onclick: () => openMap(m.name) },
        el("b", {}, m.title || "No name"), el("span", {}, m.changed ? "changed since its mesh" : m.shared ? "mesh from its author" : m.mesh ? "has a mesh" : "no mesh yet"))));
    else $("studio").append(el("p", {}, "None yet. The maps you save in Studio, and the ones you get from other players, show up here."));
    const q = new URLSearchParams(location.search).get("map");
    if (q) {
      $("map").value = q;
      openMap(q);
    } else $("map").focus();
  })();

  // for tests and the curious (F12)
  self.NavEditor = { get ladders() { return ladderList; }, pickLadder, fixLadder, get doc() { return doc; }, get view() { return view; }, get check() { return check; }, setTool, openMap, generate, fill, save };
})();
