// The room's Extra Settings page: the game's options of the room's mode, the bots' options, the zombie modes' options
// and the host's defaults for new rooms. Data: CSNZ_Server's /api/roomsettings (manager/roomoptions.cpp); every change
// is sent at once. Opened by the room's Extra Settings button (botassist.asi).
(function () {
  "use strict";

  const SKILLS = ["Very easy", "Easy", "Normal", "Normal+", "Hard", "Hard+", "Very hard", "Expert"];
  const $ = id => document.getElementById(id);
  let room = null;

  function toast(text, bad) {
    const t = $("toast");
    t.textContent = text;
    t.className = "toast" + (bad ? " bad" : "");
    clearTimeout(toast.timer);
    toast.timer = setTimeout(() => t.classList.add("hidden"), 2600);
  }

  // not served by CSNZ_Server (layout preview): a fake room
  const PREVIEW = location.port !== "30080";
  const mock = {
    otherModes: [{ id: "other_vampire", name: "Vampire", help: "Half of the damage you do heals you.", mode: 2 }, { id: "other_scoutzknivez", name: "Scouts & Knives", help: "Only Scouts and knives, with low gravity.", mode: 2 }],
    host: true, waiting: true, mode: 14, coop: false, holdoutMode: true, watchBackMode: true, balanceMode: true, zombieHealthMode: true, buyZonesMode: true, weaponTacticsMode: true, teamPlayMode: true, flashlightsMode: true, darknessMode: true, nextMapMode: true, shelterMode: true, gunDeathMode: true, endlessMode: true, studioMode: true, editorMode: true, solo: false, zombieWeaponsMode: true, bossHealthMode: true, economyMode: true,
    gdmLists: [{ id: 1, name: "Golden guns", levels: [{ kills: 3, weapons: [148] }, { kills: 2, weapons: [197, 304] }, { kills: 1, weapons: [385] }] }],
    presets: [{ name: "Friday night", mode: 14, bots: 12 }, { name: "Classic weapons, hard bots and a long name", mode: 0, bots: 9 }],
    filters: [{ id: 1, name: "BALROG ONLY", primary: 9, secondary: 2, melee: 2 }, { id: 2, name: "Pistols and a very long filter name here", primary: -1, secondary: 12, melee: 0 }],
    weaponBalance: false, newBotSkill: -2, options: { allowFilter: 0, banFilter: 0, orderCount: 0, obey: 100, farChance: 0, groups: true, walkers: true, watchBack: true, voices: "radio", playerNames: false, advancedPvp: false, noTopWeapons: false, zombieHealth: 0, buyZones: false, weaponTactics: true, weaponSkills: true, flashlights: 1, endless: false, zombieWeapons: true, bossHealth: 0, recoil: 100, botZombieDamage: 100, zombieLast: 4, botCostumes: true, bigHeads: false, economy: 0, economyLimit: 16000, economyRewards: 100 },
    defaults: null,
    native: [
      { key: "winLimit", section: "match", label: "Win objective", help: "Rounds a team has to win to win the match.", toggle: false, value: 13, locked: "", choices: [5, 7, 9, 11, 13, 15].map(i => ({ value: i, label: String(i) })) },
      { key: "gameTime", section: "match", label: "Game time", help: "Minutes the whole match lasts.", toggle: false, value: 150, locked: "", choices: [10, 30, 50, 70, 90, 110, 130, 150].map(i => ({ value: i, label: i + " min" })) },
      { key: "roundTime", section: "match", label: "Round time", help: "Minutes a round lasts.", toggle: false, value: 3, locked: "", choices: [2, 3, 4].map(i => ({ value: i, label: i + " min" })) },
      { key: "freezeTime", section: "match", label: "Freeze time", help: "Seconds everyone waits at the start of a round.", toggle: false, value: 0, locked: "", choices: [0, 1, 2, 3, 4, 5].map(i => ({ value: i, label: i + " s" })) },
      { key: "buyTime", section: "match", label: "Buy time", help: "Seconds the buy menu stays open after a round starts.", toggle: false, value: 90, locked: "", choices: [60, 90, 120].map(i => ({ value: i, label: i + " s" })) },
      { key: "teamBalance", section: "match", label: "Team balance", help: "Moves players between teams when one has too many.", toggle: true, value: 1, locked: "This mode keeps its own team balance.", choices: [] },
      { key: "friendlyFire", section: "match", label: "Friendly fire", help: "Shots hurt your own team.", toggle: true, value: 0, locked: "", choices: [] },
      { key: "weaponLimit", section: "weapons", label: "Arms restriction", help: "Classic and New Classic keep only the classic weapons.", toggle: false, value: 0, locked: "", choices: [{ value: 0, label: "None" }, { value: 2, label: "Classic" }, { value: 9, label: "New Classic" }] },
      { key: "weaponBuyCoolTime", section: "weapons", label: "Weapon buy cooldown", help: "A weapon you bought can't be bought again for some rounds, by its grade.", toggle: true, value: 0, locked: "", choices: [] },
      { key: "displayNickname", section: "players", label: "Display nickname", help: "Whose names show over their heads.", toggle: false, value: 1, locked: "", choices: [{ value: 0, label: "Do not display" }, { value: 1, label: "Display allies only" }, { value: 2, label: "Display all nicknames" }] },
      { key: "flashlight", section: "players", label: "Allow flashlight", help: "Players can use the flashlight.", toggle: true, value: 1, locked: "", choices: [] },
      { key: "camEnemies", section: "camera", label: "Watch the enemies", help: "Dead players can watch everyone. Off: only their own team.", toggle: true, value: 1, locked: "", choices: [] },
      { key: "camDeath", section: "camera", label: "Death camera", help: "The camera that shows who killed you.", toggle: true, value: 1, locked: "", choices: [] },
      { key: "zbRespawn", section: "zombies", label: "Zombies respawn", help: "Zombies always come back: no permanent zombie death.", toggle: true, value: 1, locked: "", choices: [] },
      { key: "zbAutoHunting", section: "zombies", label: "Zombie auto play", help: "A zombie player who stays idle is played by the game.", toggle: true, value: 0, locked: "", choices: [] },
      { key: "zbLimitFlag", section: "zombies", label: "Zombie limit", help: "Which zombie classes can be used.", toggle: false, value: 3, locked: "", choices: [{ value: 0, label: "No restrictions" }, { value: 1, label: "Normal zombies only" }, { value: 3, label: "Ban some zombies" }] },
      { key: "zbBan0", section: "zombies", label: "Banned zombie 1", help: "", toggle: false, value: 0, locked: "", choices: [{ value: 0, label: "-" }, { value: 163, label: "Light Zombie" }] },
      { key: "botDifficulty", section: "bots", label: "Room AI difficulty", help: "The game's own difficulty for the AI players with no skill of their own.", toggle: false, value: 2, locked: "", choices: SKILLS.map((s, i) => ({ value: i, label: s })) }]
  };

  function previewCall(body) {
    if (!body) return JSON.parse(JSON.stringify(mock));
    if (body.action === "saveDefaults") {
      const n = {};
      mock.native.forEach(o => { n[o.key] = o.value; });
      mock.defaults = { native: n, options: Object.assign({}, mock.options), newBotSkill: mock.newBotSkill, weaponBalance: mock.weaponBalance };
      return Object.assign(JSON.parse(JSON.stringify(mock)), { saved: true });
    }
    if (body.action === "forgetDefaults") mock.defaults = null;
    if (body.action === "saveGdmList") {
      const l = JSON.parse(JSON.stringify(body.list));
      l.id = l.id || 1 + Math.max(0, ...mock.gdmLists.map(x => x.id));
      mock.gdmLists = mock.gdmLists.filter(x => x.id !== l.id).concat(l);
      return Object.assign(JSON.parse(JSON.stringify(mock)), { savedList: l.id });
    }
    if (body.action === "deleteGdmList") mock.gdmLists = mock.gdmLists.filter(x => x.id !== body.id);
    if (body.action === "savePreset" || body.action === "deletePreset") {
      mock.presets = mock.presets.filter(p => p.name !== body.name);
      if (body.action === "savePreset") mock.presets.push({ name: body.name, mode: 14, bots: 5 });
    }
    if (body.action === "loadPreset") return Object.assign(JSON.parse(JSON.stringify(mock)), { loaded: { bots: 9, left: 2 } });
    if (body.options) Object.assign(mock.options, body.options);
    if (body.newBotSkill !== undefined) mock.newBotSkill = body.newBotSkill;
    if (body.weaponBalance !== undefined) mock.weaponBalance = body.weaponBalance;
    if (body.native) mock.native.forEach(o => { if (body.native[o.key] !== undefined && !o.locked) o.value = body.native[o.key]; });
    return JSON.parse(JSON.stringify(mock));
  }

  async function api(body) {
    if (PREVIEW) return previewCall(body);
    const res = await fetch("/api/roomsettings", body ? { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) } : {});
    const json = await res.json().catch(() => ({}));
    if (!res.ok) throw new Error(json.error || "The server didn't answer.");
    return json;
  }

  function close() {
    location.href = "http://127.0.0.1:1/"; // the game closes its browser window on a failed load
  }

  function canEdit() { return room && room.host && room.waiting !== false; }

  const balancedEnemies = () => room.options.enemyHealth === 60 && room.options.enemyDamage === 60 && room.options.bossHealth === 50 && !!room.weaponBalance;
  function onOff(el, value, enabled) {
    el.querySelectorAll("button").forEach(b => {
      b.classList.toggle("on", +b.dataset.v === (value ? 1 : 0));
      b.disabled = !enabled;
    });
  }

  function esc(s) { return String(s).replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]); }

  // Gun Deathmatch's weapon sets (botassist's modes/gun_deathmatch_sets.inl)
  const GDM_SETS = {
    1: "The game's latest: 23 levels, from the M4A1 and the HK416 to the AT4-CS and the RPG-7. The Glock 18 comes after 67 kills.",
    2: "The first one: 17 levels of standard weapons, from the M4A1 and the AK-47 to the P228. The Glock 18 comes after 60 kills.",
    3: "17 levels of the weapons once sold for cash, from the M14 EBR to the Infinity Silver. The Glock 18 comes after 60 kills.",
    4: "17 levels of toys, gold editions and sci-fi weapons. The last one is the Wild Wing, after 61 kills.",
    5: "17 levels of high-grade weapons, from the AK-47 Paladin to the Divine Lock. The last one is the Triple Tactical Knife, after 60 kills.",
    6: "Any primary or secondary weapon at any level, never the same one twice for a player. 23 levels, and the Glock 18 after 67 kills.",
  };
  GDM_SETS[7] = "The weapons of each level are yours to choose.";
  GDM_SETS[8] = "Any weapon of one of your filters at any level. 23 levels, and the Glock 18 after 67 kills.";
  const SECTIONS = ["match", "weapons", "players", "camera", "zombies", "bots"];

  function nativeRow(o, edit) {
    const off = !edit || !!o.locked;
    const control = o.toggle
      ? `<span class="onoff" data-key="${o.key}"><button type="button" data-v="0"${off ? " disabled" : ""} class="${o.value ? "" : "on"}">Off</button><button type="button" data-v="1"${off ? " disabled" : ""} class="${o.value ? "on" : ""}">On</button></span>`
      : `<select class="select" data-key="${o.key}"${off ? " disabled" : ""}>${o.choices.some(c => c.value === o.value) ? "" : `<option value="${o.value}" selected>${o.value}</option>`}${o.choices.map(c => `<option value="${c.value}"${c.value === o.value ? " selected" : ""}>${esc(c.label)}</option>`).join("")}</select>`;
    return `<div class="row${o.locked ? " off" : ""}"><div class="row-text"><span class="row-name">${esc(o.label)}</span>` +
      `<span class="row-help">${esc(o.help)}${o.locked ? ` <span class="note">${esc(o.locked)}</span>` : ""}</span></div>${control}</div>`;
  }

  // the game's options, each in its card; a card with none in this mode isn't shown
  function renderNative() {
    const edit = canEdit();
    for (const s of SECTIONS) {
      const list = room.native.filter(o => (o.section || "players") === s);
      const html = list.map(o => nativeRow(o, edit)).join("");
      const box = $("native-" + s);
      if (box.dataset.html !== html) { // (left alone when nothing changed: an open list or the scroll would jump)
        box.innerHTML = html;
        box.dataset.html = html;
      }
      const card = $("card-" + s);
      if (card && s !== "weapons") card.classList.toggle("hidden", !list.length && !(s === "match" && (room.endlessMode || room.nextMapMode)));
    }
  }

  // a choice of the host's weapon filters, and what the chosen one has
  function filterRow(id, info, value, edit, ban) {
    const list = room.filters || [];
    const html = `<option value="0">No filter</option>` + list.map(f => `<option value="${f.id}">${esc(f.name || "Filter " + f.id)}</option>`).join("");
    const el = $(id);
    if (el.dataset.html !== html) {
      el.innerHTML = html;
      el.dataset.html = html;
    }
    el.value = String(value || 0);
    el.disabled = !edit || !list.length;
    const f = list.find(x => x.id === value);
    const part = (n, word) => n > 0 ? `${n} ${word}` : ban ? "" : n < 0 ? `no ${word}` : `any ${word}`;
    const text = f ? [part(f.primary, "primary"), part(f.secondary, "secondary"), part(f.melee, "melee"), part(f.equipment, "equipment")].filter(x => x).join(", ") : "";
    $(info).textContent = !list.length ? "You have no weapon filters yet: make one in the room's AI settings, Weapon filters."
      : f ? (ban ? `Banned: ${text || "nothing, the filter has no weapons"}` : `Allowed: ${text}`) : "";
  }

  // Gun Deathmatch: the filter its weapons come from, or the host's own list (gdmlists.js)
  function fillSelect(id, html, value, disabled) {
    const el = $(id);
    if (el.dataset.html !== html) { el.innerHTML = html; el.dataset.html = html; }
    el.value = String(value);
    el.disabled = disabled;
  }
  function renderGdm(edit) {
    const filters = (room.filters || []).filter(f => f.primary > 0 || f.secondary > 0), lists = room.gdmLists || [];
    const f = filters.find(x => x.id === room.options.gdmFilter), l = lists.find(x => x.id === room.options.gdmList);
    fillSelect("gdmfilter", `<option value="0">Choose one</option>` + filters.map(x => `<option value="${x.id}">${esc(x.name || "Filter " + x.id)}</option>`).join(""), f ? f.id : 0, !edit || !filters.length);
    $("gdmfilterinfo").textContent = !filters.length ? "You have no weapon filters with weapons yet: make one in the room's AI settings, Weapon filters."
      : f ? `${Math.max(0, f.primary) + Math.max(0, f.secondary)} weapons` : "None chosen: the match plays Random.";
    fillSelect("gdmlist", `<option value="0">Choose one</option>` + lists.map(x => `<option value="${x.id}">${esc(x.name)}</option>`).join(""), l ? l.id : 0, !edit || !lists.length);
    $("gdmlistinfo").textContent = l ? `${l.levels.length} levels, the last one after ${l.levels.slice(0, -1).reduce((n, x) => n + x.kills, 0)} kills` : "None chosen: the match plays Revived.";
    $("gdmedit").disabled = !room.host;
  }

  // the host's room templates: the list keeps the one chosen while the page refreshes
  function renderPresets() {
    const list = room.presets || [];
    const el = $("preset");
    const html = list.length ? list.map(p => `<option value="${esc(p.name)}">${esc(p.name)} (${p.bots} bots${p.mode === room.mode ? "" : ", another mode"})</option>`).join("")
      : `<option value="">None saved yet</option>`;
    if (el.dataset.html !== html) {
      const was = el.value;
      el.innerHTML = html;
      el.dataset.html = html;
      if (list.some(p => p.name === was)) el.value = was;
    }
    el.disabled = !list.length;
    $("preset-load").disabled = !list.length || !canEdit();
    $("preset-delete").disabled = !list.length;
  }

  // the plugins' modes that are played over the room's mode (CSNZ_Server's othermodes.h)
  function renderOther(edit) {
    const list = room.otherModes || [], now = room.options.plugin || "", el = $("othermode");
    $("othercard").classList.toggle("hidden", !list.length);
    el.innerHTML = `<option value="">The game's own mode</option>` + list.map(m => `<option value="${esc(m.id)}">${esc(m.name)}</option>`).join("");
    el.value = list.some(m => m.id === now) ? now : "";
    el.disabled = !edit;
    $("otherinfo").textContent = (list.find(m => m.id === now) || {}).help || "No plugin.";
  }

  function render() {
    const edit = canEdit();
    renderOther(edit);
    renderPresets();
    $("roominfo").textContent = !room.host ? "Only the host can change these" : room.waiting === false ? "The match is running" : "Changes apply at once";
    renderNative();

    if (!$("newskill").options.length)
      $("newskill").innerHTML = `<option value="-2">Random skill</option><option value="-1">Room AI difficulty</option>` +
        SKILLS.map((s, i) => `<option value="${i}">${s}</option>`).join("");
    $("newskill").value = String(room.newBotSkill);
    $("newskill").disabled = !edit;
    const oc = String(room.options.orderCount);
    if (![...$("ordercount").options].some(o => o.value === oc))
      $("ordercount").insertAdjacentHTML("beforeend", `<option value="${oc}">The ${oc} nearest</option>`);
    $("ordercount").value = oc;
    $("ordercount").disabled = !edit;
    const pick = (id, v, dflt, unit = "%") => {
      const s = String(v ?? dflt);
      if (![...$(id).options].some(o => o.value === s))
        $(id).insertAdjacentHTML("beforeend", `<option value="${s}">${s}${unit}</option>`);
      $(id).value = s;
      $(id).disabled = !edit;
    };
    pick("obey", room.options.obey, 100);
    pick("farchance", room.options.farChance, 0);
    $("farrow").classList.toggle("hidden", !room.options.orderCount);
    $("voices").value = room.options.voices || "radio";
    $("voices").disabled = !edit;
    $("flashlights").value = String(room.options.flashlights ?? 1);
    $("flashlights").disabled = !edit;
    $("flashrow").classList.toggle("hidden", !room.flashlightsMode);
    $("nextmap").value = String(room.options.nextMap || 0);
    $("nextmap").disabled = !edit;
    $("nextmaprow").classList.toggle("hidden", !room.nextMapMode);
    $("darkness").value = String(room.options.darkness || 0);
    $("darkness").disabled = !edit;
    $("darkrow").classList.toggle("hidden", !room.darknessMode);
    const set = room.options.gdmWeapons ?? 1;
    $("gdmweapons").value = String(set);
    $("gdmweapons").disabled = !edit;
    $("gdminfo").textContent = GDM_SETS[set] || "";
    $("gdmrow").classList.toggle("hidden", !room.gunDeathMode);
    $("gdmfilterrow").classList.toggle("hidden", !room.gunDeathMode || set !== 8);
    $("gdmlistrow").classList.toggle("hidden", !room.gunDeathMode || set !== 7);
    renderGdm(edit);
    $("sheltercraft").value = String(room.options.shelterCraft ?? 1);
    $("sheltercraft").disabled = !edit;
    $("craftrow").classList.toggle("hidden", !room.shelterMode);
    onOff($("botcostumes"), room.options.botCostumes !== false, edit);
    pick("bosshealth", room.options.bossHealth || 0, 0);
    pick("enemyhealth", room.options.enemyHealth || 0, 0);
    pick("enemydamage", room.options.enemyDamage || 0, 0);
    onOff($("enemybalanced"), balancedEnemies(), edit);
    onOff($("bigheads"), !!room.options.bigHeads, edit);
    window.RoomDice.render(room, pick, onOff, edit);
    pick("economy", room.options.economy || 0, 0);
    pick("economylimit", room.options.economyLimit || 16000, 16000);
    pick("economyrewards", room.options.economyRewards || 100, 100);
    pick("economybuys", room.options.economyBuys || 0, 0);
    $("econcard").classList.toggle("hidden", !room.economyMode);
    $("econlimitrow").classList.toggle("hidden", !room.options.economy);
    $("econrewardsrow").classList.toggle("hidden", !room.options.economy);
    $("econbuysrow").classList.toggle("hidden", !room.options.economy);
    $("bosscard").classList.toggle("hidden", !room.bossHealthMode);
    onOff($("playernames"), !!room.options.playerNames, edit);
    for (const [id, key, def, text] of [["minemost", "mineMost", 31, n => "Up to " + n], ["minechance", "mineChance", 100, n => n + " %"]]) {
      const v = String(room.options[key] === undefined ? def : room.options[key]);
      if (![...$(id).options].some(o => o.value === v)) $(id).insertAdjacentHTML("beforeend", `<option value="${v}">${text(v)}</option>`);
      $(id).value = v;
      $(id).disabled = !edit;
    }
    $("minechancerow").classList.toggle("hidden", room.options.mineMost === 0);
    onOff($("advancedpvp"), room.options.advancedPvp, edit);
    onOff($("weapontactics"), room.options.weaponTactics !== false, edit);
    onOff($("teamplay"), room.options.teamPlay !== false, edit);
    $("teamrow").classList.toggle("hidden", !room.teamPlayMode);
    onOff($("weaponskills"), room.options.weaponSkills !== false, edit);
    $("tacticsrow").classList.toggle("hidden", !room.weaponTacticsMode);
    onOff($("endless"), !!room.options.endless, edit);
    $("endlessrow").classList.toggle("hidden", !room.endlessMode);
    onOff($("zombieweapons"), room.options.zombieWeapons !== false, edit);
    $("zombieweaponsrow").classList.toggle("hidden", !room.zombieWeaponsMode);
    filterRow("allowfilter", "allowinfo", room.options.allowFilter, edit, false);
    filterRow("banfilter", "baninfo", room.options.banFilter, edit, true);
    onOff($("buyzones"), room.options.buyZones, edit);
    $("buyrow").classList.toggle("hidden", !room.buyZonesMode);

    pick("playerhealth", room.options.playerHealth || 0, 0);
    pick("playerarmor", room.options.playerArmor || 0, 0);
    pick("markersize", room.options.markerSize || 0, 0);
    $("markerrow").classList.toggle("hidden", !room.editorMode);
    onOff($("nofall"), !!room.options.noFallDamage, edit);
    onOff($("parachute"), !!room.options.parachute, edit);
    onOff($("autojump"), !!room.options.autoJump, edit);
    onOff($("passmates"), !!room.options.passMates, edit);
    onOff($("moreblood"), !!room.options.moreBlood, edit);
    pick("gibs", room.options.gibs || 0, 0);
    pick("bothops", room.options.botHops || 0, 0);
    pick("botchat", room.options.botChat || 0, 1);
    pick("bottastes", room.options.botTastes || 0, 10);
    $("studiocard").classList.toggle("hidden", !room.studioMode);
    onOff($("solo"), !!room.solo, edit);
    $("solorow").classList.toggle("hidden", !room.editorMode);
    pick("zombiehealth", room.options.zombieHealth, 0);
    $("zombiehealth").options[0].textContent = room.mode === 24 ? "By the room's AI difficulty"
      : room.mode === 46 || room.mode === 47 ? "The mode's own (40%)" : "The mode's own"; // (botassist: ZTD_ZOMBIE_HEALTH)
    $("healthrow").classList.toggle("hidden", !room.zombieHealthMode);
    pick("recoil", room.options.recoil ?? 100, 100);
    pick("notop", +room.options.noTopWeapons || 0, 0);
    pick("botdamage", room.options.botZombieDamage ?? 100, 100);
    $("botdamagerow").classList.toggle("hidden", !room.balanceMode);
    pick("zombielast", room.options.zombieLast ?? 4, 4);
    $("zombielastrow").classList.toggle("hidden", !room.zombieHealthMode);

    // only the options this mode has (the others keep their value for the modes that have them)
    onOff($("balance"), room.weaponBalance, edit && room.balanceMode);
    onOff($("groups"), room.options.groups, edit);
    onOff($("walkers"), room.options.walkers, edit);
    onOff($("watchback"), room.options.watchBack, edit);
    $("balancerow").classList.toggle("hidden", !room.balanceMode);
    $("groupsrow").classList.toggle("hidden", !room.holdoutMode);
    $("walkersrow").classList.toggle("hidden", !room.holdoutMode);
    $("watchrow").classList.toggle("hidden", !room.watchBackMode);
    const zombies = room.holdoutMode || room.watchBackMode || room.balanceMode || room.zombieHealthMode || room.native.some(o => o.section === "zombies");
    $("zombiecard").classList.toggle("hidden", !zombies);
    $("nozombies").classList.toggle("hidden", !!zombies);

    $("forget").disabled = !room.defaults;
    $("defstate").textContent = room.defaults ? "New rooms you create start with your saved defaults." : "No saved defaults: new rooms start with the game's.";
  }

  async function send(body) {
    try {
      const fresh = await api(Object.assign({ action: "set" }, body));
      room = fresh;
      if (fresh.refused && fresh.refused.length) toast("This mode doesn't allow that value.", true);
    } catch (e) {
      toast(e.message, true);
    }
    render();
  }

  async function load() {
    try {
      room = await api();
      render();
    } catch (e) {
      $("roominfo").textContent = e.message;
    }
  }

  // ---------------------------------------------------------------- events
  document.addEventListener("change", e => {
    const key = e.target.dataset.key;
    if (key) send({ native: { [key]: +e.target.value } });
  });
  document.addEventListener("click", e => {
    const b = e.target.closest(".onoff[data-key] button");
    if (!b || b.disabled) return;
    send({ native: { [b.parentElement.dataset.key]: +b.dataset.v } });
  });
  $("newskill").addEventListener("change", () => send({ newBotSkill: +$("newskill").value }));
  $("ordercount").addEventListener("change", () => send({ options: { orderCount: +$("ordercount").value } }));
  $("obey").addEventListener("change", () => send({ options: { obey: +$("obey").value } }));
  $("farchance").addEventListener("change", () => send({ options: { farChance: +$("farchance").value } }));
  $("zombiehealth").addEventListener("change", () => send({ options: { zombieHealth: +$("zombiehealth").value } }));
  $("economy").addEventListener("change", () => send({ options: { economy: +$("economy").value } }));
  $("economylimit").addEventListener("change", () => send({ options: { economyLimit: +$("economylimit").value } }));
  $("economyrewards").addEventListener("change", () => send({ options: { economyRewards: +$("economyrewards").value } }));
  $("economybuys").addEventListener("change", () => send({ options: { economyBuys: +$("economybuys").value } }));
  $("recoil").addEventListener("change", () => send({ options: { recoil: +$("recoil").value } }));
  $("notop").addEventListener("change", () => send({ options: { noTopWeapons: +$("notop").value } }));
  $("botdamage").addEventListener("change", () => send({ options: { botZombieDamage: +$("botdamage").value } }));
  $("zombielast").addEventListener("change", () => send({ options: { zombieLast: +$("zombielast").value } }));
  $("enemyhealth").addEventListener("change", () => send({ options: { enemyHealth: +$("enemyhealth").value } }));
  $("enemydamage").addEventListener("change", () => send({ options: { enemyDamage: +$("enemydamage").value } }));
  $("bosshealth").addEventListener("change", () => send({ options: { bossHealth: +$("bosshealth").value } }));
  $("playerhealth").addEventListener("change", () => send({ options: { playerHealth: +$("playerhealth").value } }));
  $("playerarmor").addEventListener("change", () => send({ options: { playerArmor: +$("playerarmor").value } }));
  $("gibs").addEventListener("change", () => send({ options: { gibs: +$("gibs").value } }));
  $("bottastes").addEventListener("change", () => send({ options: { botTastes: +$("bottastes").value } }));
  $("botchat").addEventListener("change", () => send({ options: { botChat: +$("botchat").value } }));
  $("bothops").addEventListener("change", () => send({ options: { botHops: +$("bothops").value } }));
  $("markersize").addEventListener("change", () => send({ options: { markerSize: +$("markersize").value } }));
  $("allowfilter").addEventListener("change", () => send({ options: { allowFilter: +$("allowfilter").value } }));
  $("banfilter").addEventListener("change", () => send({ options: { banFilter: +$("banfilter").value } }));
  $("voices").addEventListener("change", () => send({ options: { voices: $("voices").value } }));
  $("flashlights").addEventListener("change", () => send({ options: { flashlights: Number($("flashlights").value) } }));
  $("nextmap").addEventListener("change", () => send({ options: { nextMap: Number($("nextmap").value) } }));
  $("darkness").addEventListener("change", () => send({ options: { darkness: Number($("darkness").value) } }));
  $("othermode").addEventListener("change", () => send({ options: { plugin: $("othermode").value } }));
  $("gdmweapons").addEventListener("change", () => send({ options: { gdmWeapons: Number($("gdmweapons").value) } }));
  $("gdmfilter").addEventListener("change", () => send({ options: { gdmFilter: Number($("gdmfilter").value) } }));
  $("gdmlist").addEventListener("change", () => send({ options: { gdmList: Number($("gdmlist").value) } }));
  $("gdmedit").addEventListener("click", () => window.GdmLists.open(room.gdmLists, api, (fresh, saved) => {
    room = fresh;
    render();
    if (saved && canEdit() && !room.options.gdmList) send({ options: { gdmList: saved } }); // the first one is what they came for
  }, room.options.gdmList));
  $("sheltercraft").addEventListener("change", () => send({ options: { shelterCraft: Number($("sheltercraft").value) } }));
  const flag = (id, make) => $(id).addEventListener("click", e => {
    const b = e.target.closest("button");
    if (b && !b.disabled) send(make(b.dataset.v === "1"));
  });
  flag("balance", on => ({ weaponBalance: on }));
  flag("groups", on => ({ options: { groups: on } }));
  flag("walkers", on => ({ options: { walkers: on } }));
  flag("watchback", on => ({ options: { watchBack: on } }));
  flag("buyzones", on => ({ options: { buyZones: on } }));
  flag("weapontactics", on => ({ options: { weaponTactics: on } }));
  flag("teamplay", on => ({ options: { teamPlay: on } }));
  flag("weaponskills", on => ({ options: { weaponSkills: on } }));
  flag("endless", on => ({ options: { endless: on } }));
  flag("nofall", on => ({ options: { noFallDamage: on } }));
  flag("parachute", on => ({ options: { parachute: on } }));
  flag("autojump", on => ({ options: { autoJump: on } }));
  flag("passmates", on => ({ options: { passMates: on } }));
  flag("moreblood", on => ({ options: { moreBlood: on } }));
  flag("solo", on => ({ solo: on }));
  flag("zombieweapons", on => ({ options: { zombieWeapons: on } }));
  // three options and the weapon balance at once
  flag("enemybalanced", on => (on ? { weaponBalance: true, options: { enemyHealth: 60, enemyDamage: 60, bossHealth: 50 } } : { options: { enemyHealth: 0, enemyDamage: 0, bossHealth: 0 } }));
  flag("bigheads", on => ({ options: { bigHeads: on } }));
  flag("dicebots", on => ({ options: { diceBots: on } }));
  window.RoomDice.wire(send, () => room.options);
  flag("botcostumes", on => ({ options: { botCostumes: on } }));
  $("minemost").addEventListener("change", () => send({ options: { mineMost: +$("minemost").value } }));
  $("minechance").addEventListener("change", () => send({ options: { mineChance: +$("minechance").value } }));
  flag("playernames", on => ({ options: { playerNames: on } }));
  flag("advancedpvp", on => ({ options: { advancedPvp: on } }));

  $("save").addEventListener("click", async () => {
    try {
      room = await api({ action: "saveDefaults" });
      toast("Saved: new rooms you create start like this one.");
    } catch (e) {
      toast(e.message, true);
    }
    render();
  });
  $("forget").addEventListener("click", async () => {
    try {
      room = await api({ action: "forgetDefaults" });
      toast("Your defaults are gone: new rooms start with the game's.");
    } catch (e) {
      toast(e.message, true);
    }
    render();
  });
  // templates: a second click within 4 s confirms what can't be undone (there are no dialogs in the game's browser)
  const sure = (id, text) => {
    const b = $(id);
    if (b.dataset.sure) { clearTimeout(b.timer); b.textContent = b.dataset.sure; delete b.dataset.sure; return true; }
    b.dataset.sure = b.textContent;
    b.textContent = text;
    b.timer = setTimeout(() => { b.textContent = b.dataset.sure; delete b.dataset.sure; }, 4000);
    return false;
  };
  async function preset(action, name, done) {
    try {
      room = await api({ action, name });
      toast(done(room));
    } catch (e) {
      toast(e.message, true);
    }
    render();
  }
  $("preset-save").addEventListener("click", async () => {
    const name = $("preset-name").value.trim();
    if (!name) { toast("Write a name for the template first.", true); $("preset-name").focus(); return; }
    if ((room.presets || []).some(p => p.name === name) && !sure("preset-save", "Replace it?")) return;
    await preset("savePreset", name, () => "Saved: " + name);
    $("preset-name").value = "";
    if ((room.presets || []).some(p => p.name === name)) $("preset").value = name;
  });
  $("preset-load").addEventListener("click", () => {
    const name = $("preset").value;
    if (name && sure("preset-load", "Replace the bots?"))
      preset("loadPreset", name, r => "Loaded: " + name + (r.loaded && r.loaded.left ? ". " + r.loaded.left + " bots didn't fit in this room" : ""));
  });
  $("preset-delete").addEventListener("click", () => {
    const name = $("preset").value;
    if (name && sure("preset-delete", "Sure?")) preset("deletePreset", name, () => "Deleted: " + name);
  });
  $("close").addEventListener("click", close);
  document.addEventListener("keydown", e => { if (e.key === "Escape") window.GdmLists.shown() ? window.GdmLists.close() : close(); });

  load();
  setInterval(() => { if (document.visibilityState === "visible" && !document.activeElement.matches("select") && !window.GdmLists.shown()) load(); }, 4000);
})();
