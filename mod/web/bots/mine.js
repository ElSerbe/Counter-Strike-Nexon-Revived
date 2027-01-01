// The player's own AI players: their abilities, looks and weapons for each side, way of playing. Data: CSNZ_Server /api/savedbots
// (savedbots.cpp), and /api/roombots for the room they can be put in; weapons and characters from catalog.json.
(function () {
  "use strict";

  const SKILLS = ["Very easy", "Easy", "Normal", "Normal+", "Hard", "Hard+", "Very hard", "Expert"];
  const STATS = [["reflexes", "Reflexes", "How soon it shoots at what it sees"], ["aim", "Aim", "How close its shots go"],
    ["recoil", "Recoil control", "How much of its gun's kick it holds"], ["thinking", "Thinking", "Fights by its gun, uses its right button, and doesn't do anything reckless"],
    ["communication", "Communication", "Works with the team and hears orders from further away"],
    ["toughness", "Toughness", "Comes in with some armor and, when it's high, up to 20 more health, where everybody starts with 100"]];
  const STYLES = ["What its name gives it: nobody else plays quite like it.", "Goes forward, falls back late, doesn't wait for anybody.",
    "Holds one place for long, falls back early.", "Goes on its own, by other ways, and waits for its moment.",
    "Stays with the others and covers them.", "A bit of everything."];
  const ZOMBIE_CLASSES = ["Any", "Normal Zombie", "Light Zombie", "Heavy Zombie", "Psycho Zombie", "Voodoo Zombie", "Deimos", "Ganymede", "Stamper", "Banshee", "Jiang Shi", "Venom Guard", "Venom Sting",
    "Metatron", "Lilith"]; // (in the game's order: ai_friends.inl)
  const MORE = 6;
  const $ = id => document.getElementById(id);
  const PREVIEW = location.port !== "30080";
  let mine = { bots: [], most: 31 }, room = null, selected = 0, team = 2, pickSlot = null, pickCat = "All", timer = null;
  let catalog = { primary: [], secondary: [], melee: [], character: [], equipment: [], wear: [] }, byId = {};

  const esc = s => String(s).replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
  function toast(text, bad) {
    const t = $("toast");
    t.textContent = text;
    t.className = "toast" + (bad ? " bad" : "");
    clearTimeout(toast.timer);
    toast.timer = setTimeout(() => t.classList.add("hidden"), 2800);
  }

  // ---------------------------------------------------------------- server
  async function call(path, body) {
    if (PREVIEW) return preview(path, body);
    const res = await fetch(path, body ? { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) } : {});
    const json = await res.json().catch(() => ({}));
    if (!res.ok) throw new Error(json.error || "The server didn't answer.");
    return json;
  }
  const mock = [];
  function preview(path, body) { // (the page without its server: how it looks)
    if (path === "/api/roombots") return { host: true, waiting: true, players: 3, maxPlayers: 10, bots: [] };
    if (!mock.length) ["Kannibal Jr", "Marta", "A very long name of 24!!"].forEach((name, i) => mock.push({ id: i + 1, name, level: 7 + i * 60, exp: 40, needs: 81, matches: 12, wins: 7, kills: 120, deaths: 88, auto: !i, side: "any",
      split: i === 1, ownSkill: true, skill: 3, plays: 3, overall: 47 + i * 9, style: i, changes: i, wear: [], t: { primary: 0, secondary: 0, melee: 0, character: 0, more: [] }, ct: { primary: 0, secondary: 0, melee: 0, character: 0, more: [] },
      stats: { reflexes: [52.3, 88], aim: [61, 79], recoil: [33, 95], thinking: [44, 50], communication: [70, 71], toughness: [20, 66] }, last: { kills: 11, deaths: 6, won: true, gained: { aim: 0.4, recoil: 1.2 } } }));
    const b = body && mock.find(x => x.id === body.id);
    if (body && body.action === "create") mock.push(Object.assign(JSON.parse(JSON.stringify(mock[0])), { id: 100 + mock.length, name: body.name, level: 1 }));
    if (b && body.action === "auto") b.auto = body.on;
    if (b && body.action === "delete") mock.splice(mock.indexOf(b), 1);
    if (b && body.action === "update") Object.keys(body).forEach(k => { if (k === "t" || k === "ct" || k === "z") b[k] = Object.assign(b[k] || {}, body[k]); else if (k !== "id" && k !== "action") b[k] = body[k]; });
    if (body && body.action === "share") preview.shared = body.on;
    return JSON.parse(JSON.stringify({ bots: mock, shared: !!preview.shared, most: 31, one: body && body.action === "create" ? mock[mock.length - 1].id : 0 }));
  }

  const one = () => mine.bots.find(b => b.id === selected);
  const ZOMBIES = 3; // (the third loadout: what it carries in the modes with zombies, on both sides)
  const sideOf = b => (team === ZOMBIES && b.z ? b.z : team === 1 ? b.t : b.ct);
  async function loadRoom() {
    try { room = await call("/api/roombots"); } catch (e) { room = null; } // (not in a room)
  }
  async function act(body, text) {
    try {
      const r = await call("/api/savedbots", body);
      mine = r;
      if (r.one && body && body.action !== "update" && body.action !== "auto") selected = r.one;
      if (body && (body.action === "join" || body.action === "delete")) await loadRoom();
      if (text) toast(text);
    } catch (e) {
      toast(e.message, true);
      try { mine = await call("/api/savedbots"); } catch (x) { /* (said already) */ }
    }
    render();
  }
  // a change shows at once and goes to the server a moment later (now: straight away)
  function change(fields, now) {
    const b = one();
    if (!b) return;
    Object.keys(fields).forEach(k => { if (k === "t" || k === "ct" || k === "z") Object.assign(b[k], fields[k]); else b[k] = fields[k]; });
    change.waiting = Object.assign(change.waiting && change.waiting.id === b.id ? change.waiting : { action: "update", id: b.id }, fields);
    clearTimeout(timer);
    timer = null;
    const send = () => { const w = change.waiting; timer = null; change.waiting = null; act(w); };
    if (now) send(); else timer = setTimeout(send, 450);
    render();
  }
  function flush() { if (timer) { clearTimeout(timer); timer = null; const w = change.waiting; change.waiting = null; return act(w); } }

  // ---------------------------------------------------------------- the list
  function renderList() {
    $("list").innerHTML = mine.bots.map(b => `
      <div class="slot mine-row${b.id === selected ? " selected" : ""}" data-id="${b.id}">
        <div class="level">${b.level}</div>
        <div class="who"><div class="nm">${esc(b.name)}</div><div class="sub">${b.matches || 0} ${b.matches === 1 ? "match" : "matches"} &middot; plays ${SKILLS[b.ownSkill === false && b.skill >= 0 ? b.skill : b.plays]}</div></div>
        <div class="over">${b.overall}</div>
        <input type="checkbox" data-auto title="It comes to every room you make, and first of all with Fill room" ${b.auto ? "checked" : ""}>
      </div>`).join("");
    $("info").textContent = `${mine.bots.length} of ${mine.most}`;
    $("shared").checked = !!mine.shared;
  }

  // ---------------------------------------------------------------- the sheet
  function itemHtml(id, none) {
    if (id < 0) return `<span class="none">&#10005;</span><span class="pn">${none}</span>`;
    if (!id) return `<span class="rnd">?</span><span class="pn">Random</span>`;
    const it = byId[id];
    return `${it && it.icon ? `<img src="${it.icon}" alt="">` : ""}<span class="pn">${esc(it ? it.name : "#" + id)}</span>`;
  }
  const worn = b => (b.wear || []).map(id => byId[id]).filter(i => i && i.category);

  function renderSheet() {
    const b = one();
    $("sheet").classList.toggle("hidden", !b);
    $("none").classList.toggle("hidden", !!b);
    if (!b) return;
    if (document.activeElement !== $("name")) $("name").value = b.name;
    $("level").textContent = b.level;
    $("expbar").style.width = Math.min(100, 100 * (b.exp || 0) / (b.needs || 1)) + "%";
    $("exptext").textContent = b.level >= (mine.top || 250) ? "Top level" : `${b.exp || 0} / ${b.needs} EXP`;
    const here = room && room.bots && room.bots.some(x => x.saved === b.id), full = room && room.players >= room.maxPlayers;
    $("join").disabled = !room || !room.host || room.waiting === false || here || full;
    $("join").textContent = here ? "In the room" : "+ Add to the room";
    $("join").title = !room ? "You aren't in a room" : !room.host ? "Only the room's host adds AI players" : full ? "The room is full" : "";
    const gained = b.last && b.last.gained || {};
    $("overall").textContent = "overall " + b.overall;
    $("stats").innerHTML = STATS.map(([k, name, help]) => {
      const s = b.stats[k] || [50, 70];
      return `<div class="stat" title="${esc(help)}. The striped part is as far as its talent goes."><span>${name}</span>
        <span class="bar"><i class="can" style="width:${s[1]}%"></i><i class="is" style="width:${s[0]}%"></i></span>
        <span class="num">${Math.floor(s[0])}${gained[k] >= 0.1 ? ` <span class="up">+${gained[k]}</span>` : ""} <small>/ ${Math.floor(s[1])}</small></span></div>`;
    }).join("");
    $("record").textContent = !b.matches ? "It hasn't played yet." :
      `${b.matches} ${b.matches === 1 ? "match" : "matches"}, ${b.wins || 0} won; ${b.kills || 0} kills and ${b.deaths || 0} deaths.` +
      (b.last ? ` The last one: ${b.last.kills} kills, ${b.last.deaths} deaths, ${b.last.won ? "won" : b.last.crushed ? "crushed" : "lost"}.` : "");
    $("style").value = String(b.style || 0);
    $("changes").value = String(b.changes || 0);
    $("likes").value = String(b.likes || 0);
    $("side").value = b.side || "any";
    $("zombie").innerHTML = ZOMBIE_CLASSES.map((n, i) => `<option value="${i}">${n}</option>`).join("");
    $("zombie").value = String(b.zombie || 0);
    $("skill").innerHTML = `<option value="-2">As good as it is (${SKILLS[b.plays]})</option><option value="-1">The room's difficulty</option>` + SKILLS.map((s, i) => `<option value="${i}">${s}</option>`).join("");
    $("skill").value = String(b.ownSkill === false ? b.skill : -2);
    $("stylenote").textContent = STYLES[b.style || 0];
    $("split").checked = !!b.split;
    $("against").checked = !!b.against;
    if (team === ZOMBIES && !b.against) team = 2;
    document.querySelector('#which [data-team="3"]').classList.toggle("hidden", !b.against);
    document.querySelectorAll("#which button").forEach(x => x.classList.toggle("on", +x.dataset.team === team));
    const s = sideOf(b), more = s.more || [];
    document.querySelectorAll(".slot-pick").forEach(btn => {
      const slot = btn.dataset.slot;
      btn.classList.toggle("hidden", team === ZOMBIES && slot === "character"); // (its look is its side's)
      btn.querySelector(".pick").innerHTML = slot === "more"
        ? (more.length ? `${itemHtml(more[0], "").replace(/<span class="pn">.*/, "")}<span class="pn">${more.length === 1 ? esc(byId[more[0]] ? byId[more[0]].name : "1 gun") : more.length + " guns"}</span>` : `<span class="rnd">?</span><span class="pn">Of the same kind</span>`)
        : slot === "equipment" && !s.equipment ? `<span class="rnd">?</span><span class="pn">The game's own</span>`
        : itemHtml(s[slot] || 0, slot === "melee" ? "Default knife" : "None");
    });
    const wear = worn(b);
    document.querySelector(".wear-pick .pick").innerHTML = wear.length ? wear.map(i => `<span>${i.icon ? `<img src="${i.icon}" alt="">` : ""}${esc(i.name)}</span>`).join("") : "Random";
    $("details").classList.toggle("hidden", !!pickSlot);
    renderPicker();
  }

  // ---------------------------------------------------------------- choosing
  const PICK_NAMES = { character: "character", primary: "primary weapon", secondary: "secondary weapon", melee: "melee weapon", equipment: "equipment", more: "other guns it likes", wear: "accessories" };
  function renderPicker() {
    const b = one();
    $("picker").classList.toggle("hidden", !pickSlot || !b);
    if (!pickSlot || !b) return;
    const s = sideOf(b), sideText = team === ZOMBIES && pickSlot !== "wear" ? " against zombies" : pickSlot === "wear" || (pickSlot !== "character" && !b.split) ? "" : team === 1 ? " as a Terrorist" : " as a Counter-Terrorist";
    const has = pickSlot === "wear" ? b.wear || [] : pickSlot === "more" ? s.more || [] : null;
    $("pickwho").textContent = `${b.name}: ${PICK_NAMES[pickSlot]}${sideText}` + (pickSlot === "more" ? ` (${has.length} of ${MORE})` : "");
    const guns = pickSlot === "primary" || pickSlot === "more";
    let items = (catalog[guns ? "primary" : pickSlot] || []).concat(guns ? catalog.equipment.filter(i => i.main) : []).filter(i => !i.people && (pickSlot !== "equipment" || i.thrown));
    if (pickSlot === "character") items = items.filter(c => !c.team || c.team === team);
    const cats = pickSlot === "character" ? ["All"] : ["All", ...new Set(items.map(i => i.category))];
    if (!cats.includes(pickCat)) pickCat = "All";
    $("cats").innerHTML = cats.length > 1 ? cats.map(c => `<button type="button" class="${c === pickCat ? "active" : ""}" data-cat="${esc(c)}">${esc(c)}</button>`).join("") : "";
    const q = $("search").value.trim().toLowerCase(), keep = $("grid").scrollTop, cur = has ? null : s[pickSlot] || 0;
    let html = `<button type="button" class="cell${(has ? !has.length : !cur) ? " on" : ""}" data-id="0"><span class="rnd">?</span><span class="cn">${pickSlot === "more" ? "Any of the same kind" : pickSlot === "equipment" ? "The game's own" : "Random"}</span></button>`;
    if (!has && pickSlot !== "character")
      html += `<button type="button" class="cell${cur < 0 ? " on" : ""}" data-id="-1"><span class="none">&#10005;</span><span class="cn">${pickSlot === "melee" ? "Default knife" : "None"}</span></button>`;
    $("grid").innerHTML = html + items.filter(i => (pickCat === "All" || i.category === pickCat) && (!q || i.name.toLowerCase().includes(q)))
      .map(i => `<button type="button" class="cell${(has ? has.includes(i.id) : i.id === cur) ? " on" : ""}" data-id="${i.id}" title="${esc(i.name)}">${i.icon ? `<img src="${i.icon}" alt="" loading="lazy">` : ""}<span class="cn">${esc(i.name)}</span></button>`).join("");
    const key = pickSlot + "|" + pickCat + "|" + q;
    if (renderPicker.lastKey === key) $("grid").scrollTop = keep;
    renderPicker.lastKey = key;
  }

  function pick(id) {
    const b = one(), it = byId[id], key = team === 1 ? "t" : "ct";
    if (!b) return;
    if (pickSlot === "wear") {
      const had = b.wear || [];
      return change({ wear: !it ? [] : had.includes(id) ? had.filter(x => x !== id) : had.filter(x => !byId[x] || byId[x].category !== it.category).concat([id]) }, true);
    }
    let v = id;
    if (pickSlot === "more") {
      const had = sideOf(b).more || [];
      if (it && !had.includes(id) && had.length >= MORE) return toast(`Up to ${MORE} guns: take one out first.`, true);
      v = !it ? [] : had.includes(id) ? had.filter(x => x !== id) : had.concat([id]);
    }
    if (team === ZOMBIES) return change({ z: { [pickSlot]: v } }, true);
    const fields = { [key]: { [pickSlot]: v } };
    if (!b.split && pickSlot !== "character") fields[key === "t" ? "ct" : "t"] = { [pickSlot]: v }; // (the same on both sides)
    change(fields, true);
  }

  function render() {
    if (!one()) selected = mine.bots.length ? mine.bots[0].id : 0;
    renderList();
    renderSheet();
  }

  // ---------------------------------------------------------------- events
  async function leave(to) { await flush(); location.href = to; }
  const close = () => leave("http://127.0.0.1:1/"); // the game closes its browser window on a failed load
  $("close").addEventListener("click", close);
  $("toroom").addEventListener("click", () => leave("/bots/"));
  document.addEventListener("keydown", e => {
    if (e.key !== "Escape") return;
    if (pickSlot) { pickSlot = null; render(); } else close();
  });
  $("list").addEventListener("click", async e => {
    const row = e.target.closest("[data-id]");
    if (!row) return;
    if (e.target.matches("[data-auto]")) return act({ action: "auto", id: +row.dataset.id, on: e.target.checked });
    await flush();
    selected = +row.dataset.id;
    pickSlot = null;
    $("delete").dataset.sure = "";
    $("delete").textContent = "Delete";
    render();
  });
  $("shared").addEventListener("change", async () => {
    const on = $("shared").checked;
    await flush();
    act({ action: "share", on }, on ? "Every account of this PC has them all now." : "Each account has its own again.");
  });
  const create = () => {
    const name = $("newname").value.trim();
    if (!name) { $("newname").focus(); return toast("Give it a name first.", true); }
    $("newname").value = "";
    pickSlot = null;
    act({ action: "create", name }, `${name} is yours now: choose how it looks and what it carries.`);
  };
  $("create").addEventListener("click", create);
  $("newname").addEventListener("keydown", e => { if (e.key === "Enter") create(); });
  $("name").addEventListener("input", () => { if ($("name").value.trim()) change({ name: $("name").value.trim() }); });
  $("name").addEventListener("blur", render);
  $("join").addEventListener("click", async () => { await flush(); act({ action: "join", id: selected }, `${one().name} is in the room.`); });
  $("delete").addEventListener("click", () => {
    const b = one(), d = $("delete");
    if (!d.dataset.sure) { d.dataset.sure = "1"; d.textContent = "Press again to delete"; return; }
    d.dataset.sure = "";
    d.textContent = "Delete";
    clearTimeout(timer); timer = null; change.waiting = null;
    act({ action: "delete", id: b.id }, `${b.name} is gone.`);
  });
  $("style").addEventListener("change", () => change({ style: +$("style").value }, true));
  $("changes").addEventListener("change", () => change({ changes: +$("changes").value }, true));
  $("likes").addEventListener("change", () => change({ likes: +$("likes").value }, true));
  $("zombie").addEventListener("change", () => change({ zombie: +$("zombie").value }, true));
  $("side").addEventListener("change", () => change({ side: $("side").value }, true));
  $("skill").addEventListener("change", () => { const v = +$("skill").value; change({ skill: v, ownSkill: v === -2 }, true); });
  $("split").addEventListener("change", () => change({ split: $("split").checked }, true));
  $("against").addEventListener("change", () => {
    const b = one(), on = $("against").checked;
    if (!b) return;
    if (on && !b.z) b.z = Object.assign(JSON.parse(JSON.stringify(b.ct)), { character: 0 }); // (it begins with what it carries now)
    team = on ? ZOMBIES : 2;
    change({ against: on }, true);
  });
  $("which").addEventListener("click", e => { const t = e.target.closest("[data-team]"); if (t) { team = +t.dataset.team; render(); } });
  document.querySelectorAll(".slot-pick, .wear-pick").forEach(btn => btn.addEventListener("click", () => { pickSlot = btn.dataset.slot; pickCat = "All"; $("search").value = ""; render(); }));
  $("pickback").addEventListener("click", () => { pickSlot = null; render(); });
  $("cats").addEventListener("click", e => { const c = e.target.closest("[data-cat]"); if (c) { pickCat = c.dataset.cat; renderPicker(); } });
  $("search").addEventListener("input", renderPicker);
  $("grid").addEventListener("click", e => {
    const c = e.target.closest("[data-id]");
    if (!c) return;
    pick(+c.dataset.id);
    if (pickSlot !== "more" && pickSlot !== "wear") { pickSlot = null; render(); }
  });

  fetch("catalog.json").then(r => (r.ok ? r.json() : null)).then(c => {
    if (!c) return;
    catalog = c;
    Object.values(c).forEach(list => list.forEach(i => { [i.id].concat(i.also || []).forEach(id => { byId[id] = i; }); }));
    render();
  }).catch(() => {});
  loadRoom().then(() => act());
})();
