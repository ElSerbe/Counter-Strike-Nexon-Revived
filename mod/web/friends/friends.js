// The friends page: friends, requests and blocked players. Data: CSNZ_Server's /api/friends (manager/friendnet.cpp).
// Opened by the lobby's Add/Accept Friend and My Ban List buttons (botassist's friend_buttons.inl, #156).
(function () {
  "use strict";

  const $ = id => document.getElementById(id);
  let data = null, busy = false, findTimer = 0, asked = 0;

  // not served by CSNZ_Server (layout preview): made-up players
  const PREVIEW = location.port !== "30080" && location.port !== "30580";
  const mock = {
    me: "Alice", network: true, settings: 3, blocked: ["Grumpy"],
    friends: [{ pc: "1", name: "Bobby", online: true, room: true }, { pc: "2", name: "Carol", online: true }, { pc: "3", name: "A_very_long_player_name_of_32_ch", online: false }],
    in: [{ pc: "4", name: "Dave", online: true }], out: [{ pc: "5", name: "Erin", online: false }],
    found: [{ pc: "6", name: "Frank", online: true, here: true }]
  };

  function toast(text, bad) {
    const t = $("toast");
    t.textContent = text;
    t.className = "toast" + (bad ? " bad" : "");
    clearTimeout(toast.timer);
    toast.timer = setTimeout(() => t.classList.add("hidden"), 3200);
  }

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
    const path = "/api/friends" + (body ? "" : "?find=" + encodeURIComponent($("find").value.trim()));
    const res = await fetch(path, body ? { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) } : {});
    const d = await res.json().catch(() => ({ error: "Unexpected server response." }));
    if (!res.ok || d.error) throw new Error(d.error || "Request failed.");
    return d;
  }

  async function act(body, done) {
    if (busy) return;
    busy = true;
    try {
      await api(body);
      if (done) toast(done);
      if (body.action === "join") { setTimeout(close, 300); return; }
      await load();
    } catch (e) {
      toast(e.message, true);
    } finally {
      busy = false;
    }
  }

  function where(p) {
    return p.here ? "On your server" : p.room ? "Online, with a room open" : p.online ? "Online" : "Offline";
  }

  function person(p, small, buttons) {
    const row = el("div", "person");
    row.appendChild(el("span", "dot" + (p.online ? " on" : "")));
    const name = el("div", "p-name", p.name);
    name.title = p.name;
    name.appendChild(el("small", "", small));
    row.appendChild(name);
    buttons.forEach(([text, cls, fn]) => {
      const b = el("button", "btn " + cls, text);
      b.type = "button";
      b.onclick = fn;
      row.appendChild(b);
    });
    return row;
  }

  function fill(id, rows, empty) {
    const box = $(id);
    box.textContent = "";
    rows.forEach(r => box.appendChild(r));
    if (!rows.length && empty) box.appendChild(el("div", "empty", empty));
  }

  // a second click on the same button does it
  function sure(text, fn) {
    return e => {
      const b = e.currentTarget;
      if (b.dataset.sure) return fn();
      b.dataset.sure = "1";
      const old = b.textContent;
      b.textContent = text;
      setTimeout(() => { delete b.dataset.sure; b.textContent = old; }, 2500);
    };
  }

  function render() {
    $("me").textContent = data.me;
    $("friendshelp").textContent = data.network
      ? "Requests arrive when both of you have the game open. You must both be playing through Steam, or both through the online lobby."
      : "Online play isn't running, so friends can't be reached: check the launcher's online play options.";
    fill("requests", data.in.map(p => {
      const r = person(p, "Wants to be your friend", [
        ["Accept", "yes", () => act({ action: "accept", pc: p.pc }, "You and " + p.name + " are friends now.")],
        ["Refuse", "no", () => act({ action: "refuse", pc: p.pc })]]);
      r.classList.add("ask");
      return r;
    }));
    const order = p => p.room ? 0 : p.online ? 1 : 2;
    fill("friends", data.friends.slice().sort((a, b) => order(a) - order(b) || a.name.localeCompare(b.name)).map(p => person(p, where(p), [
      ...(p.room ? [["Join", "yes", () => act({ action: "join", pc: p.pc }, "Joining " + p.name + "...")]] : []),
      ["Remove", "no", sure("Sure?", () => act({ action: "remove", pc: p.pc }, p.name + " isn't your friend anymore."))],
      ["Block", "no", sure("Sure?", () => act({ action: "block", pc: p.pc, name: p.name }, p.name + " is blocked."))]])),
      "No friends yet. Find someone by name, or add the players you played with.");
    const typed = $("find").value.trim();
    fill("found", data.found.map(p => person(p, where(p), [
      ["Add", "yes", () => act({ action: "request", pc: p.pc }, "Request sent to " + p.name + ".")],
      ["Block", "no", sure("Sure?", () => act({ action: "block", pc: p.pc, name: p.name }, p.name + " is blocked."))]])),
      typed.length === 1 ? "Type at least two letters." : typed ? "Nobody online has that in their name." : "You haven't played with anyone lately.");
    $("outhead").classList.toggle("hidden", !data.out.length);
    fill("out", data.out.map(p => person(p, p.online ? "Online" : "They'll get it when they're online", [["Cancel", "no", () => act({ action: "cancel", pc: p.pc })]])));
    fill("blocked", data.blocked.map(name => {
      const r = person({ name }, "Blocked", [["Unblock", "", () => act({ action: "unblock", name }, name + " isn't blocked anymore.")]]);
      r.firstChild.remove();
      return r;
    }), "Nobody is blocked.");
    document.querySelectorAll("[data-bit]").forEach(c => { c.checked = (data.settings & Number(c.dataset.bit)) !== 0; });
  }

  async function load() {
    const mine = ++asked;
    try {
      const d = await api();
      if (mine !== asked) return; // (a later search already asked)
      const same = JSON.stringify(d) === JSON.stringify(data);
      data = d;
      if (!same || mine === 1) render();
    } catch (e) {
      if (!data) {
        document.querySelector("main").textContent = "";
        document.querySelector("main").appendChild(el("div", "empty", e.message));
      }
    }
  }

  $("find").addEventListener("input", () => { clearTimeout(findTimer); findTimer = setTimeout(() => { data = null; load(); }, 250); });
  $("blockform").addEventListener("submit", e => {
    e.preventDefault();
    const name = $("blockname").value.trim();
    if (!name) return;
    $("blockname").value = "";
    act({ action: "block", name }, name + " is blocked.");
  });
  document.querySelectorAll("[data-bit]").forEach(c => c.addEventListener("change", () => {
    let bits = 0;
    document.querySelectorAll("[data-bit]").forEach(x => { if (x.checked) bits |= Number(x.dataset.bit); });
    act({ action: "settings", settings: bits });
  }));
  $("close").onclick = close;
  document.addEventListener("keydown", e => { if (e.key === "Escape") close(); });
  if (location.hash === "#blocked") $("blockcard").classList.add("mark");
  load();
  setInterval(() => { if (!busy && !document.querySelector("[data-sure]")) load(); }, 5000);
})();
