// Gun Deathmatch's "Your lists" window: which weapons each level gives and how many kills it takes. The lists are saved on
// the account (/api/roomsettings saveGdmList, deleteGdmList). The weapons and their pictures are the AI settings' catalogue;
// gdm.json (gen_gdm_weapons.py) says which ones the mode can give. window.GdmLists.open(lists, api, after) opens it.
(function () {
  "use strict";
  const $ = id => document.getElementById(id);
  const esc = s => String(s).replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);
  const MAX_LEVELS = 23, MAX_WEAPONS = 3, MAX_LISTS = 10;
  const SLOTS = [["primary", "Primary"], ["secondary", "Secondary"]];
  let catalog = null, byId = {}, usable = null;
  let lists = [], cur = null, level = 0, slot = "primary", cat = "All", call = null, after = null, dirty = false, asked = null;

  async function load() {
    if (catalog) return;
    const [c, ids] = await Promise.all(["../bots/catalog.json", "gdm.json"].map(f => fetch(f).then(r => (r.ok ? r.json() : null)).catch(() => null)));
    catalog = c || {};
    usable = new Set(ids || []);
    Object.values(catalog).forEach(l => l.forEach(i => [i.id].concat(i.also || []).forEach(id => { byId[id] = i; })));
  }
  const weaponsOf = s => (catalog[s] || []).filter(i => usable.has(i.id));
  const copy = o => JSON.parse(JSON.stringify(o));
  const kills = () => cur.levels.slice(0, -1).reduce((n, l) => n + l.kills, 0);

  function say(text, bad) {
    $("gl-state").textContent = text || "";
    $("gl-state").className = bad ? "warn" : "fm-count";
  }

  function render() {
    $("gl-lists").innerHTML = lists.map(l => `<button type="button" class="fm-item${cur && cur.id === l.id ? " on" : ""}" data-id="${l.id}">${esc(l.name)}<small>${l.levels.length} levels</small></button>`).join("");
    $("gl-new").disabled = lists.length >= MAX_LISTS;
    $("gl-edit").classList.toggle("hidden", !cur);
    $("gl-empty").classList.toggle("hidden", !!cur);
    if (!cur) return;
    level = Math.max(0, Math.min(level, cur.levels.length - 1));
    if ($("gl-name") !== document.activeElement) $("gl-name").value = cur.name;
    const top = $("gl-levels").scrollTop;
    $("gl-levels").innerHTML = cur.levels.map((l, i) => {
      const end = i === cur.levels.length - 1;
      return `<div class="gl-level${i === level ? " on" : ""}" data-level="${i}"><span class="gl-n">${i + 1}</span>` +
        `<span class="gl-guns">${l.weapons.map(w => `<button type="button" class="gl-gun" data-take="${w}" title="${esc(byId[w] ? byId[w].name : "#" + w)}: click to take it out">${byId[w] && byId[w].icon ? `<img src="${byId[w].icon}" alt="">` : ""}<span>${esc(byId[w] ? byId[w].name : "#" + w)}</span></button>`).join("") || `<em>Choose a weapon</em>`}</span>` +
        `<span class="gl-kills">${end ? "last" : `<button type="button" data-kills="-1">&minus;</button><b>${l.kills}</b><button type="button" data-kills="1">+</button>`}</span>` +
        `<span class="gl-move"><button type="button" class="icon-btn" data-move="-1"${i ? "" : " disabled"} title="Up">&#9650;</button><button type="button" class="icon-btn" data-move="1"${end ? " disabled" : ""} title="Down">&#9660;</button><button type="button" class="icon-btn del" data-del="1"${cur.levels.length > 2 ? "" : " disabled"} title="Remove">&times;</button></span></div>`;
    }).join("");
    $("gl-levels").scrollTop = top;
    $("gl-add").disabled = cur.levels.length >= MAX_LEVELS;
    $("gl-sum").textContent = `${cur.levels.length} levels, the last one after ${kills()} kills. After it, a grenade kill wins.`;
    $("gl-save").textContent = dirty ? "Save *" : "Save";
    renderPicker();
  }

  function renderPicker() {
    $("gl-slots").innerHTML = SLOTS.map(([k, n]) => `<button type="button" data-slot="${k}" class="${k === slot ? "active" : ""}">${n}</button>`).join("");
    const items = weaponsOf(slot), cats = ["All", ...new Set(items.map(i => i.category))];
    if (!cats.includes(cat)) cat = "All";
    $("gl-cats").innerHTML = cats.length > 2 ? cats.map(c => `<button type="button" data-cat="${esc(c)}" class="${c === cat ? "active" : ""}">${esc(c)}</button>`).join("") : "";
    const q = $("gl-search").value.trim().toLowerCase(), has = cur.levels[level].weapons;
    const shown = items.filter(i => (cat === "All" || i.category === cat) && (!q || i.name.toLowerCase().includes(q)));
    const key = [slot, cat, q].join("|"), grid = $("gl-grid"), top = grid.scrollTop;
    grid.innerHTML = shown.map(i => `<button type="button" class="cell${has.includes(i.id) ? " allowed" : ""}" data-id="${i.id}" title="${esc(i.name)}">${i.icon ? `<img src="${i.icon}" alt="" loading="lazy">` : ""}<span class="cn">${esc(i.name)}</span></button>`).join("") || `<span class="fm-help">No weapon with that name.</span>`;
    grid.scrollTop = grid.dataset.key === key ? top : 0;
    grid.dataset.key = key;
  }

  function changed() { dirty = true; say(""); render(); }
  // a second click within 4 s confirms (there are no dialogs in the game's browser)
  function sure(id, text) {
    const b = $(id);
    if (asked === id) { asked = null; clearTimeout(b.timer); b.textContent = b.dataset.was; return true; }
    b.dataset.was = b.textContent;
    b.textContent = text;
    asked = id;
    b.timer = setTimeout(() => { if (asked === id) asked = null; b.textContent = b.dataset.was; }, 4000);
    return false;
  }
  function pick(l) { cur = l ? copy(l) : null; level = 0; dirty = false; say(""); render(); }

  const fresh = () => ({ id: 0, name: "", levels: Array.from({ length: 5 }, () => ({ kills: 3, weapons: [] })) });
  // a start to change by hand: different weapons drawn from what the picker shows, one a level
  function fill() {
    const q = $("gl-search").value.trim().toLowerCase();
    const from = weaponsOf(slot).filter(i => (cat === "All" || i.category === cat) && (!q || i.name.toLowerCase().includes(q))).map(i => i.id);
    const used = new Set(cur.levels.flatMap(l => l.weapons));
    const can = from.filter(id => !used.has(id));
    let n = 0;
    for (const l of cur.levels) {
      if (l.weapons.length || !can.length) continue;
      l.weapons.push(can.splice(Math.floor(Math.random() * can.length), 1)[0]);
      n++;
    }
    changed();
    say(n ? `${n} levels filled from the weapons shown.` : "Every level has a weapon already.", !n);
  }

  async function save() {
    cur.name = $("gl-name").value.trim();
    if (!cur.name) { say("Give the list a name first.", true); $("gl-name").focus(); return; }
    const empty = cur.levels.findIndex(l => !l.weapons.length);
    if (empty >= 0) { level = empty; render(); say(`Level ${empty + 1} has no weapon.`, true); return; }
    try {
      const r = await call({ action: "saveGdmList", list: cur });
      lists = r.gdmLists || [];
      pick(lists.find(l => l.id === r.savedList));
      say("Saved.");
      after(r, r.savedList);
    } catch (e) { say(e.message, true); }
  }
  async function remove() {
    if (cur.id && !sure("gl-delete", "Sure?")) return;
    if (!cur.id) return pick(lists[0]);
    try {
      const r = await call({ action: "deleteGdmList", id: cur.id });
      lists = r.gdmLists || [];
      pick(lists[0]);
      after(r, 0);
    } catch (e) { say(e.message, true); }
  }
  function close() {
    if (dirty && !sure("gl-close", "Leave without saving?")) return;
    $("gdmlists").classList.add("hidden");
  }

  $("gl-lists").addEventListener("click", e => {
    const b = e.target.closest("[data-id]");
    if (!b) return;
    if (dirty) { say("Save this list first, or remove it.", true); return; }
    pick(lists.find(l => l.id === +b.dataset.id));
  });
  $("gl-new").addEventListener("click", () => {
    if (dirty) { say("Save this list first, or remove it.", true); return; }
    pick(fresh());
    dirty = true;
    render();
    $("gl-name").focus();
  });
  $("gl-levels").addEventListener("click", e => {
    const row = e.target.closest("[data-level]");
    if (!row) return;
    level = +row.dataset.level;
    const b = e.target.closest("button"), l = cur.levels[level];
    if (!b) return render();
    if (b.dataset.take) l.weapons = l.weapons.filter(w => w !== +b.dataset.take);
    else if (b.dataset.kills) l.kills = Math.max(1, Math.min(20, l.kills + +b.dataset.kills));
    else if (b.dataset.move) {
      const to = level + +b.dataset.move;
      cur.levels.splice(to, 0, cur.levels.splice(level, 1)[0]);
      level = to;
    } else if (b.dataset.del) { cur.levels.splice(level, 1); }
    changed();
  });
  $("gl-add").addEventListener("click", () => {
    cur.levels.push({ kills: 3, weapons: [] });
    level = cur.levels.length - 1;
    changed();
    $("gl-levels").scrollTop = 1e6;
  });
  $("gl-grid").addEventListener("click", e => {
    const b = e.target.closest("[data-id]");
    if (!b) return;
    const id = +b.dataset.id, w = cur.levels[level].weapons, at = w.indexOf(id);
    if (at >= 0) w.splice(at, 1);
    else if (w.length >= MAX_WEAPONS) return say("A level has 3 weapons at most: each player gets one of them.", true);
    else w.push(id);
    changed();
  });
  $("gl-slots").addEventListener("click", e => { const b = e.target.closest("[data-slot]"); if (b && !b.disabled) { slot = b.dataset.slot; renderPicker(); } });
  $("gl-cats").addEventListener("click", e => { const b = e.target.closest("[data-cat]"); if (b) { cat = b.dataset.cat; renderPicker(); } });
  $("gl-search").addEventListener("input", renderPicker);
  $("gl-name").addEventListener("input", () => { cur.name = $("gl-name").value; dirty = true; $("gl-save").textContent = "Save *"; });
  $("gl-fill").addEventListener("click", fill);
  $("gl-save").addEventListener("click", save);
  $("gl-delete").addEventListener("click", remove);
  $("gl-close").addEventListener("click", close);

  window.GdmLists = {
    async open(all, api, done, id) {
      await load();
      lists = copy(all || []);
      call = api;
      after = done;
      $("gdmlists").classList.remove("hidden");
      pick(lists.find(l => l.id === id) || lists[0]);
    },
    shown: () => !$("gdmlists").classList.contains("hidden"),
    close,
  };
})();
