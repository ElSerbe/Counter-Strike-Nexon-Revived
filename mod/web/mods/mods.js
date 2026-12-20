// Before entering a room whose host has mods this player doesn't (CSNZ_Server's manager/roommods.cpp; the launcher does the rest,
// SessionMods.cs): get them for this session, enter without them, or stay.
(function () {
  "use strict";

  const $ = id => document.getElementById(id);
  const PREVIEW = location.port !== "30080" && location.port !== "30580";
  const asked = Date.now();
  const ticked = new Set(); // the host's own mods the player wants from their PC
  let data = null, known = [], started = false, timer = 0, drawn = "";

  // not served by CSNZ_Server (layout preview): a made-up room
  const mock = {
    host: "Bobby",
    mods: [{ id: "gb-101", name: "Example Weapon Pack" }, { id: "prison-of-the-dead", name: "Prison of the Dead" }, { id: "gb-103", name: "Old one" }, { id: "", name: "Bobby's own map", sum: "0123456789abcdef0123456789abcdef", size: 12400000 }, { id: "", name: "Bobby's other mod" }],
    launcher: { state: "ready", mods: [{ id: "gb-101", name: "Example Weapon Pack (Laser, Rocket Launcher, Flamethrower)", author: "Alice", size: 2614 }, { id: "prison-of-the-dead", here: true }, { id: "gb-103", cant: "It isn't in the list of mods anymore." }, { sum: "0123456789abcdef0123456789abcdef", size: 12400000 }] }
  };

  function close() {
    location.href = "http://127.0.0.1:1/"; // the game closes its browser window on a failed load
  }

  function el(tag, cls, text) {
    const e = document.createElement(tag);
    if (cls) e.className = cls;
    if (text !== undefined) e.textContent = text;
    return e;
  }

  async function api(body) {
    if (PREVIEW) return body ? { ok: true } : mock;
    const res = await fetch("/api/roommods", body ? { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) } : {});
    const d = await res.json().catch(() => ({ error: "Unexpected server response." }));
    if (!res.ok || d.error) throw new Error(d.error || "Request failed.");
    return d;
  }

  const size = n => n >= 1e6 ? (n / 1e6).toFixed(1) + " MB" : Math.max(1, Math.round(n / 1e3)) + " KB";

  function say(text, bad) {
    $("status").textContent = text || "";
    $("status").className = "rm-status" + (bad ? " bad" : "");
  }

  function render() {
    const host = data.host || "The host", told = data.launcher || {};
    if (told.mods) known = told.mods;
    const now = JSON.stringify([data, known, started, [...ticked], Date.now() - asked > 12000]);
    if (now === drawn) return; // (a tick box keeps its focus)
    drawn = now;
    $("lead").textContent = host + (data.mods.length === 1 ? " plays with a mod you don't have on" : " plays with " + data.mods.length + " mods you don't have on");
    let can = 0, bytes = 0, theirs = false;
    const busy = started && told.state !== "error";
    const box = $("list");
    box.textContent = "";
    for (const m of data.mods) {
      const k = known.find(x => m.id ? x.id === m.id : m.sum && x.sum === m.sum) || {};
      const row = el("div", "rm-mod");
      const name = el("div", "rm-name", k.name || m.name);
      if (k.author) name.appendChild(el("small", "", "by " + k.author));
      row.appendChild(name);
      let text = "Checking...", cls = "";
      if (!m.id && !m.sum) { text = "Not in the list of mods: ask " + host + " for it"; cls = "bad"; }
      else if (k.cant) { text = k.cant; cls = "bad"; }
      else if (k.here) { text = "In your Mods folder"; cls = "ok"; can++; }
      else if (!m.id) {
        theirs = true;
        text = size(m.size) + " from " + host + "'s PC";
        const pick = el("input"), label = el("label", "rm-pick");
        pick.type = "checkbox";
        pick.checked = ticked.has(m.sum);
        pick.disabled = busy || !k.size;
        pick.onchange = () => { pick.checked ? ticked.add(m.sum) : ticked.delete(m.sum); render(); };
        label.append(pick, name);
        row.textContent = "";
        row.appendChild(label);
        if (pick.checked) { can++; bytes += m.size; }
      }
      else if (k.size) { text = size(k.size); can++; bytes += k.size; }
      row.appendChild(el("div", "rm-state " + cls, text));
      box.appendChild(row);
    }
    $("help").textContent = "Without them some maps, weapons or characters of this room won't show, and a map you don't have won't load. " +
      "If you accept, the launcher gets them from GameBanana (or the launcher's own list), puts them in your Mods folder and turns them on for this session only. " +
      "The game closes, opens again and takes you to the room.";
    $("warn").classList.toggle("hidden", !theirs);
    $("warn").textContent = "The ones with a box are " + host + "'s own and come straight from their PC. Nobody has checked them: tick one only if you trust " + host + ".";
    $("get").textContent = bytes ? "Download (" + size(bytes) + ") and enter" : "Turn on and enter";
    $("bar").classList.toggle("hidden", told.state !== "getting");
    const waiting = !told.state && data.mods.some(m => m.id || m.sum);
    $("get").disabled = busy || !can;
    $("get").classList.toggle("hidden", !waiting && !can && !theirs);
    $("join").disabled = busy;
    if (told.state === "getting") {
      $("bar").firstElementChild.style.width = told.percent + "%";
      say("Downloading " + told.name + " (" + told.number + " of " + told.of + "): " + told.percent + "%");
    } else if (told.state === "restart") {
      $("cancel").disabled = true;
      say("Ready. The game closes now and opens again...");
    } else if (told.state === "error") say(told.text, true);
    else if (waiting && Date.now() - asked > 12000)
      say("The launcher isn't answering: it has to stay open while you play, and the game has to be started from it.", true);
    else say(started ? "Asking the launcher..." : "");
  }

  async function load() {
    clearTimeout(timer);
    try {
      data = await api();
      render();
    } catch (e) {
      if (!data) {
        $("lead").textContent = e.message;
        $("get").disabled = $("join").disabled = true;
        return;
      }
    }
    if (!PREVIEW) timer = setTimeout(load, 700);
  }

  async function act(action) {
    if (action === "get") {
      started = true;
      render();
    }
    try {
      const here = known.filter(k => k.sum && k.here).map(k => k.sum);
      await api(action === "get" ? { action, own: [...ticked, ...here] } : { action });
      if (action !== "get") close();
    } catch (e) {
      started = false;
      say(e.message, true);
      if (action === "cancel") close();
    }
  }

  $("get").onclick = () => act("get");
  $("join").onclick = () => act("join");
  $("cancel").onclick = $("close").onclick = () => act("cancel");
  document.addEventListener("keydown", e => { if (e.key === "Escape") act("cancel"); });
  load();
})();
