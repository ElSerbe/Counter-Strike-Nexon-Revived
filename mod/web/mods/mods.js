// Before entering a room whose host has mods this player doesn't (CSNZ_Server's manager/roommods.cpp; the launcher does the rest,
// SessionMods.cs): get them for this session, enter without them, or stay.
(function () {
  "use strict";

  const $ = id => document.getElementById(id);
  const PREVIEW = location.port !== "30080" && location.port !== "30580";
  const asked = Date.now();
  let data = null, known = [], started = false, timer = 0;

  // not served by CSNZ_Server (layout preview): a made-up room
  const mock = {
    host: "Bobby",
    mods: [{ id: "gb-101", name: "Example Weapon Pack" }, { id: "prison-of-the-dead", name: "Prison of the Dead" }, { id: "gb-103", name: "Old one" }, { id: "", name: "Bobby's own mod" }],
    launcher: { state: "ready", mods: [{ id: "gb-101", name: "Example Weapon Pack (Laser, Rocket Launcher, Flamethrower)", author: "Alice", size: 2614 }, { id: "prison-of-the-dead", here: true }, { id: "gb-103", cant: "It isn't in the list of mods anymore." }] }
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
    $("lead").textContent = host + (data.mods.length === 1 ? " plays with a mod you don't have on" : " plays with " + data.mods.length + " mods you don't have on");
    let can = 0, bytes = 0;
    const box = $("list");
    box.textContent = "";
    for (const m of data.mods) {
      const k = known.find(x => m.id && x.id === m.id) || {};
      const row = el("div", "rm-mod");
      const name = el("div", "rm-name", k.name || m.name);
      if (k.author) name.appendChild(el("small", "", "by " + k.author));
      row.appendChild(name);
      let text = "Checking...", cls = "";
      if (!m.id) { text = "Not in the list of mods: ask " + host + " for it"; cls = "bad"; }
      else if (k.cant) { text = k.cant; cls = "bad"; }
      else if (k.here) { text = "In your Mods folder"; cls = "ok"; can++; }
      else if (k.size) { text = size(k.size); can++; bytes += k.size; }
      row.appendChild(el("div", "rm-state " + cls, text));
      box.appendChild(row);
    }
    $("help").textContent = "Without them some maps, weapons or characters of this room won't show, and a map you don't have won't load. " +
      "If you accept, the launcher gets them from GameBanana (or the launcher's own list), leaves them in your Mods folder and turns them on for this session only. " +
      "The game closes, opens again and takes you to the room.";
    $("get").textContent = bytes ? "Download (" + size(bytes) + ") and enter" : "Turn on and enter";
    $("bar").classList.toggle("hidden", told.state !== "getting");
    const waiting = !told.state && data.mods.some(m => m.id);
    const busy = started && told.state !== "error";
    $("get").disabled = busy || !can;
    $("get").classList.toggle("hidden", !waiting && !can);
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
      await api({ action });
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
