// Recommended weapon sets: six at random, made of what the player has, for the kind of mode; one of them goes to a weapon set.
// Data: CSNZ_Server's /api/weaponsets (manager/weaponsets.cpp) and the AI players' catalogue (names, kinds, pictures).
// Opened by the inventory's "Recommend Weapon Set" (botassist's random_weapons.inl): the game's own window had no recommendations.
(function () {
  "use strict";

  const $ = id => document.getElementById(id);
  // a set's idea: the kinds its first weapon can be of. "main": the Equipment's own guns (Ripper, Bazooka...)
  const IDEAS = {
    people: [["Rifle", ["Rifle"]], ["Rifle again", ["Rifle"]], ["On the move", ["SMG"]], ["Close up", ["Shotgun"]], ["Never lets go", ["Machine gun"]], ["Anything goes", null]],
    zombies: [["Holds the line", ["Machine gun"]], ["Pushes them back", ["Shotgun"]], ["Steady", ["Rifle"]], ["On the run", ["SMG"]], ["Something special", ["main"]], ["Anything goes", null]],
    scenario: [["Against crowds", ["Machine gun"]], ["Against the big ones", ["Rifle"]], ["Something special", ["main"]], ["Close up", ["Shotgun"]], ["Light", ["SMG"]], ["Anything goes", null]]
  };
  const PEOPLE = [0, 1, 2, 3, 4, 5, 6, 7, 10, 12, 16, 18, 19, 22, 26, 31, 34], SCENARIO = [15, 17, 28, 33, 53, 59];
  const SLOTS = ["primary", "secondary", "melee", "grenade"];
  let data = null, byId = {}, kind = "people", cards = [], group = 0, set = 0, busy = false;

  function toast(text, bad) {
    const t = $("toast");
    t.textContent = text;
    t.className = "toast" + (bad ? " bad" : "");
    clearTimeout(toast.timer);
    toast.timer = setTimeout(() => t.classList.add("hidden"), 3200);
  }

  function close() { location.href = "http://127.0.0.1:1/"; } // the game closes its browser window on a failed load

  function esc(s) { return String(s).replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", "\"": "&quot;" }[c])); }

  async function api(body) {
    const res = await fetch("/api/weaponsets", body ? { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) } : {});
    const d = await res.json().catch(() => ({ error: "Unexpected server response." }));
    if (!res.ok || d.error) throw new Error(d.error || "Request failed.");
    return d;
  }

  function gradeOf(id) { return data.grades[id] || 0; }

  // against zombies and in the scenarios the better half of what there is; not one that another card has, if it can be
  function pick(list, not) {
    if (!list.length) return 0;
    let from = list;
    if (kind !== "people" && list.length > 7) {
      const sorted = list.slice().sort((a, b) => gradeOf(b) - gradeOf(a));
      const least = gradeOf(sorted[Math.floor(sorted.length / 2)]);
      from = list.filter(id => gradeOf(id) >= least);
    }
    const fresh = from.filter(id => !not.includes(id));
    const use = fresh.length ? fresh : from;
    return use[Math.floor(Math.random() * use.length)];
  }

  function firsts(kinds) {
    if (!kinds) return data.primary;
    const main = kinds[0] === "main"; // (the server has them among the primaries)
    return data.primary.filter(id => (main ? !byId[id] || byId[id].category === "Equipment" : byId[id] && kinds.includes(byId[id].category)));
  }

  function listOf(card, slot) {
    if (slot === 0) { const l = firsts(card.kinds); return l.length ? l : data.primary; }
    return data[SLOTS[slot]];
  }

  function make() {
    cards = [];
    IDEAS[kind].forEach(idea => {
      const has = firsts(idea[1]).length > 0;
      const card = { name: has ? idea[0] : "Anything goes", kinds: has ? idea[1] : null, items: [] };
      for (let slot = 0; slot < 4; slot++) card.items.push(pick(listOf(card, slot), cards.map(c => c.items[slot])));
      cards.push(card);
    });
    render();
  }

  function render() {
    document.querySelectorAll("#kinds button").forEach(b => b.classList.toggle("on", b.dataset.kind === kind));
    $("cards").innerHTML = cards.map((c, n) => `<div class="set${c.used ? " used" : ""}"><h3>${esc(c.name)}</h3><div class="guns">` +
      c.items.map((id, slot) => {
        const it = byId[id] || { name: data.names[id] || "None" };
        return `<button type="button" class="gun g${gradeOf(id)}${slot ? "" : " first"}" data-card="${n}" data-slot="${slot}" title="${esc(it.name)}: click for another one"><img src="${it.icon || "/shop/icons/" + id + ".png"}" alt="" onerror="this.style.display='none'"><span>${esc(it.name)}</span></button>`;
      }).join("") + `</div><button type="button" class="use" data-use="${n}">${c.used ? "In your set" : "Use it"}</button></div>`).join("");
    $("groups").innerHTML = data.groups.map((g, n) => `<button type="button" class="${n === group ? "on" : ""}" data-group="${n}">${n + 1}</button>`).join("");
    $("sets").innerHTML = data.groups[group].map((name, n) => `<button type="button" class="${n === set ? "on" : ""}" data-set="${n}">${esc(name)}</button>`).join("");
  }

  async function use(n) {
    if (busy) return;
    busy = true;
    try {
      await api({ group: group, set: set, items: cards[n].items });
      cards.forEach((c, k) => { c.used = k === n; });
      toast(`"${data.groups[group][set]}" of group ${group + 1} is this set now.`);
      render();
    } catch (e) { toast(e.message, true); }
    busy = false;
  }

  document.addEventListener("click", e => {
    const b = e.target.closest("button");
    if (!b || !data) return;
    if (b.dataset.kind) { kind = b.dataset.kind; make(); }
    else if (b.dataset.use) use(+b.dataset.use);
    else if (b.dataset.card) {
      const c = cards[+b.dataset.card], slot = +b.dataset.slot;
      c.items[slot] = pick(listOf(c, slot), [c.items[slot]]);
      c.used = false;
      render();
    }
    else if (b.dataset.group) { group = +b.dataset.group; cards.forEach(c => { c.used = false; }); render(); }
    else if (b.dataset.set) { set = +b.dataset.set; cards.forEach(c => { c.used = false; }); render(); }
  });
  $("again").addEventListener("click", make);
  $("close").addEventListener("click", close);
  document.addEventListener("keydown", e => { if (e.key === "Escape") close(); });

  (async () => {
    try {
      const all = await Promise.all([api(), fetch("../bots/catalog.json").then(r => r.json())]);
      data = all[0];
      ["primary", "secondary", "melee", "equipment"].forEach(k => all[1][k].forEach(i => {
        byId[i.id] = i;
        (i.also || []).forEach(id => { if (!byId[id]) byId[id] = Object.assign({}, i, { id: id }); });
      }));
      group = Math.min(data.group, data.groups.length - 1);
      set = Math.min(data.set, data.groups[group].length - 1);
      kind = data.mode < 0 || PEOPLE.includes(data.mode) ? "people" : SCENARIO.includes(data.mode) ? "scenario" : "zombies";
      make();
    } catch (e) { toast(e.message, true); }
  })();
})();
