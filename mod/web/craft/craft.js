// Craft page: Combat Blueprint + Durable (+ Lucky Craftsman / Recycling recipes) -> a weapon; combine 3 materials into a better one.
// The game's own Crafting tab is gone from this client, so the server's /api/craft does the work (manager/crafting.cpp).
(() => {
  const $ = id => document.getElementById(id);
  let data = null, blueprint = 0, durable = 0, busy = false;
  const fmt = n => Number(n || 0).toLocaleString("en-US");
  const icon = id => "../shop/icons/" + id + ".png";

  function el(tag, cls, text) {
    const e = document.createElement(tag);
    if (cls) e.className = cls;
    if (text !== undefined) e.textContent = text;
    return e;
  }
  function img(id) {
    const i = el("img");
    i.src = icon(id);
    i.alt = "";
    i.onerror = () => { i.style.visibility = "hidden"; };
    return i;
  }
  function toast(text, bad) {
    const t = $("toast");
    t.textContent = text;
    t.classList.toggle("bad", !!bad);
    t.classList.remove("hidden");
    clearTimeout(toast.timer);
    toast.timer = setTimeout(() => t.classList.add("hidden"), 2800);
  }
  function close() {
    location.href = "http://127.0.0.1:1/"; // the game closes its browser window on a failed load
  }
  const days = d => d.minDays === d.maxDays ? d.minDays + " day" + (d.minDays === 1 ? "" : "s") : d.minDays + "-" + d.maxDays + " days";

  function bp() { return data.blueprints.find(b => b.id === blueprint); }
  function dur() { return data.durables.find(d => d.id === durable); }

  function renderBlueprints() {
    const g = $("blueprints");
    g.innerHTML = "";
    g.appendChild(el("div"));
    ["S", "A", "B", "C", "D", "E"].forEach(r => g.appendChild(el("div", "gh", "[" + r + "]")));
    for (let grade = 1; grade <= 6; grade++) {
      g.appendChild(el("div", "gh", "Grade " + grade));
      data.blueprints.filter(b => b.grade === grade).forEach(b => {
        const c = el("button", "bp" + (b.count ? "" : " none") + (b.id === blueprint ? " on" : ""));
        c.type = "button";
        c.title = b.name + " - " + b.success + "% success" + (b.count ? "" : " (you have none)");
        c.appendChild(img(b.id));
        if (b.count) c.appendChild(el("span", "n", "x" + b.count));
        c.onclick = () => { if (!b.count) return; blueprint = b.id; render(); };
        g.appendChild(c);
      });
    }
  }

  function renderDurables() {
    const l = $("durables");
    l.innerHTML = "";
    data.durables.forEach(d => {
      const c = el("button", "dur" + (d.count ? "" : " none") + (d.id === durable ? " on" : ""));
      c.type = "button";
      c.appendChild(img(d.id));
      const t = el("div");
      t.appendChild(el("div", "t", d.name));
      t.appendChild(el("div", "s", days(d) + (d.permanentPercent ? ", " + d.permanentPercent + "% permanent" : "") + " - fee " + fmt(d.fee) + " medals"));
      c.appendChild(t);
      c.appendChild(el("span", "n", d.count ? "x" + d.count : "-"));
      c.onclick = () => { if (!d.count) return; durable = d.id; render(); };
      l.appendChild(c);
    });
  }

  function renderSummary() {
    const b = bp(), d = dur();
    const s = $("summary");
    s.innerHTML = "";
    const line = (k, v, cls) => { const p = el("div", cls); p.appendChild(el("b", "", k + ": ")); p.appendChild(document.createTextNode(v)); s.appendChild(p); };
    const lucky = $("lucky").checked, recycle = $("recycle").checked;
    if (!b) line("Blueprint", "pick one you own");
    else line("Blueprint", b.name);
    if (!d) line("Durable", "pick one you own");
    else line("Lasts", days(d) + (d.permanentPercent ? " (" + d.permanentPercent + "% permanent)" : ""));
    if (b) line("Success", Math.min(100, b.success + (lucky ? data.luckyBonus : 0)) + "%");
    if (d) line("Fee", fmt(d.fee) + " medals", data.points < d.fee ? "bad" : "");
    if (b && b.success < 100) line("On failure", recycle ? "the blueprint and the Durable come back" : "the blueprint and the Durable are used up");
    $("craft").disabled = busy || !b || !d || data.points < d.fee;

    const w = $("weapons");
    w.innerHTML = "";
    const list = b ? (data.weapons[String(b.grade)] || []) : [];
    if (!list.length) w.appendChild(el("div", "card-help", b ? "No weapons for this grade." : "Pick a blueprint to see what it can make."));
    list.forEach(x => { const c = el("div", "wpn"); c.appendChild(img(x.id)); c.appendChild(document.createTextNode(x.name)); c.title = x.name; w.appendChild(c); });
  }

  function renderRecipes() {
    const l = data.lucky, r = data.recycle;
    $("luckylabel").textContent = l.name + " (+" + data.luckyBonus + "% success) - you have " + l.count;
    $("recyclelabel").textContent = r.name + " (materials back on failure) - you have " + r.count;
    $("lucky").disabled = !l.count;
    $("recycle").disabled = !r.count;
    if (!l.count) $("lucky").checked = false;
    if (!r.count) $("recycle").checked = false;
  }

  function renderCombine() {
    $("combinehelp").textContent = "Combine " + data.combineCount + " of the same blueprint into 1 of the next rank ([E] -> [D] -> ... -> [S]), or "
      + data.combineCount + " Durables into 1 of the next one" + (data.combineFee ? " (fee " + fmt(data.combineFee) + " medals)" : "") + ".";
    const l = $("combinelist");
    l.innerHTML = "";
    const items = data.blueprints.filter(b => b.rank.toUpperCase() !== "S").concat(data.durables.slice(0, -1)).filter(x => x.count);
    if (!items.length) l.appendChild(el("div", "card-help", "You have no blueprints or Durables to combine. Disassemble weapons in your inventory to get some."));
    items.forEach(x => {
      const c = el("div", "comb");
      c.appendChild(img(x.id));
      const t = el("div");
      t.appendChild(el("div", "t", x.name));
      t.appendChild(el("div", "s", "you have " + x.count));
      c.appendChild(t);
      const go = el("button", "small", "Combine " + data.combineCount);
      go.type = "button";
      go.disabled = busy || x.count < data.combineCount || data.points < data.combineFee;
      go.onclick = () => post({ action: "combine", item: x.id });
      c.appendChild(go);
      l.appendChild(c);
    });
  }

  function render() {
    $("points").textContent = fmt(data.points) + " medals";
    if (blueprint && !(bp() || {}).count) blueprint = 0;
    if (durable && !(dur() || {}).count) durable = 0;
    renderBlueprints();
    renderDurables();
    renderRecipes();
    renderSummary();
    renderCombine();
  }

  function showResult(r, combine) {
    const title = $("resulttitle"), art = $("resultart"), text = $("resulttext");
    art.innerHTML = "";
    title.classList.toggle("bad", !r.success);
    if (combine) {
      title.textContent = "Combined";
      art.appendChild(img(r.item.id));
      text.textContent = "You got " + r.item.name + ".";
    } else if (r.success) {
      title.textContent = "Crafting successful";
      art.appendChild(img(r.item.id));
      text.textContent = r.item.name + (r.days ? " for " + r.days + " day" + (r.days === 1 ? "" : "s") : " (permanent)") + ". It's in your inventory.";
    } else {
      title.textContent = "Crafting failed";
      text.textContent = "The " + r.chance + "% chance didn't hit. " + (r.returned ? "Recycling gave the blueprint and the Durable back." : "The blueprint and the Durable were used up.");
    }
    $("result").classList.remove("hidden");
  }

  async function post(body) {
    if (busy) return;
    busy = true;
    render();
    try {
      const res = await fetch("/api/craft", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) });
      const j = await res.json().catch(() => ({}));
      if (!res.ok || j.error) { toast(j.error || "Something went wrong.", true); return; }
      data = j;
      if (j.result) showResult(j.result, body.action === "combine");
    } catch (e) {
      toast("The server didn't answer.", true);
    } finally {
      busy = false;
      render();
    }
  }

  async function load() {
    try {
      const res = await fetch("/api/craft");
      const j = await res.json();
      if (!res.ok || j.error) throw new Error(j.error || res.status);
      data = j;
      render();
    } catch (e) {
      toast("Couldn't load your materials: " + e.message, true);
    }
  }

  $("tabs").addEventListener("click", e => {
    const b = e.target.closest("button[data-tab]");
    if (!b) return;
    document.querySelectorAll("#tabs button").forEach(x => x.classList.toggle("on", x === b));
    $("craftview").classList.toggle("hidden", b.dataset.tab !== "craft");
    $("combineview").classList.toggle("hidden", b.dataset.tab !== "combine");
  });
  $("lucky").addEventListener("change", () => renderSummary());
  $("recycle").addEventListener("change", () => renderSummary());
  $("craft").addEventListener("click", () => post({ action: "craft", blueprint, durable, lucky: $("lucky").checked, recycle: $("recycle").checked }));
  $("resultok").addEventListener("click", () => $("result").classList.add("hidden"));
  $("close").addEventListener("click", close);
  document.addEventListener("keydown", e => {
    if (e.key !== "Escape") return;
    if (!$("result").classList.contains("hidden")) $("result").classList.add("hidden");
    else close();
  });
  load();
})();
