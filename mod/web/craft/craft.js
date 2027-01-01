// Craft page: Combat Blueprint + Durable (+ Lucky Craftsman / Recycling recipes) -> a weapon; combine 3 materials into a better one.
// The game's own Crafting page is gone from this client, so the server's /api/craft does the work (manager/crafting.cpp). It opens
// from the Crafting tab of the game's craft menu (tools/botassist/craft_page.inl).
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
  // what a Durable gives with the blueprint picked: fee, days, chance of a permanent one
  const withIt = (b, d) => b && b.with[String(d.id)];
  function dur() { return data.durables.find(d => d.id === durable); }

  function renderBlueprints() {
    const g = $("blueprints");
    g.innerHTML = "";
    g.appendChild(el("div"));
    const ranks = data.blueprints.filter(b => b.grade === 1).reverse(); // E, the commonest, to S, the rarest
    ranks.forEach(r => { const h = el("div", "gh", "[" + r.rank.toUpperCase() + "]"); h.appendChild(el("small", "", r.success + "%")); g.appendChild(h); });
    for (let grade = 1; grade <= 6; grade++) {
      g.appendChild(el("div", "gh", "Grade " + grade));
      data.blueprints.filter(b => b.grade === grade).reverse().forEach(b => {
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
      t.appendChild(el("div", "s", withIt(bp(), d)
        ? days(withIt(bp(), d)) + (withIt(bp(), d).permanentPercent ? ", " + withIt(bp(), d).permanentPercent + "% permanent" : "") + " - " + fmt(withIt(bp(), d).fee) + " medals"
        : days(d) + (d.permanent ? " or permanent" : "") + " - the price goes by the blueprint"));
      c.appendChild(t);
      c.appendChild(el("span", "n", d.count ? "x" + d.count : "-"));
      c.onclick = () => { if (!d.count) return; durable = d.id; render(); };
      l.appendChild(c);
    });
  }

  function renderSummary() {
    const b = bp(), d = dur(), x = d && withIt(b, d);
    const s = $("summary");
    s.innerHTML = "";
    const line = (k, v, cls) => { const p = el("div", cls); p.appendChild(el("b", "", k + ": ")); p.appendChild(document.createTextNode(v)); s.appendChild(p); };
    const lucky = $("lucky").checked, recycle = $("recycle").checked;
    if (!b) line("Blueprint", "pick one you own");
    else line("Blueprint", b.name);
    if (!d) line("Durable", "pick one you own");
    else if (x) line("Lasts", days(x) + (x.permanentPercent ? " (" + x.permanentPercent + "% permanent)" : ""));
    else line("Durable", d.name);
    if (b) line("Success", Math.min(100, b.success + (lucky ? data.luckyBonus : 0)) + "%");
    if (x) line("Costs", fmt(x.fee) + " medals" + (data.points < x.fee ? " (you have " + fmt(data.points) + ")" : ""), data.points < x.fee ? "bad" : "");
    if (b && b.success < 100) line("On failure", recycle ? "the blueprint and the Durable come back, the medals don't" : "the blueprint, the Durable and the medals are gone");
    $("craft").disabled = busy || !x || data.points < x.fee;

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

  // ---- decoders: lots of 10 until there are none left (or Stop), then one list with everything
  let run = null; // { item, total, opened, prizes, stop, done, message }

  function renderDecoders() {
    const l = $("decoderlist"), list = data.decoders || [];
    l.innerHTML = "";
    if (!list.length) l.appendChild(el("div", "card-help", "You have no decoders. Missions, reward boxes and the Supply Depot have them."));
    list.forEach(x => {
      const c = el("div", "comb dec");
      c.appendChild(img(x.id));
      const t = el("div");
      t.appendChild(el("div", "t", x.name));
      t.appendChild(el("div", "s", "you have " + fmt(x.count)));
      c.appendChild(t);
      const go = (text, n) => {
        const b = el("button", "small", text);
        b.type = "button";
        b.disabled = busy;
        b.onclick = () => openDecoders(x, n);
        c.appendChild(b);
      };
      if (x.count > 10) go("Open 10", 10);
      go(x.count > 1 ? "Open all" : "Open", x.count);
      l.appendChild(c);
    });
  }

  async function openDecoders(x, total) {
    if (busy) return;
    busy = true;
    run = { item: x, total, opened: 0, prizes: [], stop: false, done: false, message: "" };
    renderHaul();
    render();
    try {
      while (!run.stop && run.opened < total) {
        const res = await fetch("/api/craft", { method: "POST", headers: { "Content-Type": "application/json" },
          body: JSON.stringify({ action: "openDecoders", item: x.id, count: Math.min(10, total - run.opened) }) });
        const j = await res.json().catch(() => ({}));
        if (!res.ok || j.error) { run.message = j.error || "Something went wrong."; break; }
        run.opened += j.prizes.length;
        run.prizes.push(...j.prizes);
        data.decoders = j.decoders;
        if (j.stopped) { run.message = j.stopped; break; }
        if (!j.prizes.length || !j.left) break;
        renderHaul();
        await new Promise(r => setTimeout(r, 250));
      }
    } catch (e) {
      run.message = "The server didn't answer.";
    }
    run.done = true;
    busy = false;
    renderHaul();
    render();
    load(); // (medals and materials may have changed)
  }

  function renderHaul() {
    const groups = new Map();
    run.prizes.forEach(p => {
      const key = p.id + ":" + p.days, g = groups.get(key);
      if (g) g.n++; else groups.set(key, Object.assign({ n: 1 }, p));
    });
    const best = p => p.gear && !p.days ? 1 : 0; // a weapon, character or accessory for good
    const list = [...groups.values()].sort((a, b) => best(b) - best(a) || (b.itemGrade || 0) - (a.itemGrade || 0) || b.days - a.days || a.name.localeCompare(b.name));
    const forGood = run.prizes.filter(best).length;
    $("haultitle").textContent = run.done ? "You got" : "Opening...";
    $("haulsub").textContent = run.item.name + ": " + run.opened + " of " + run.total + " opened" +
      (forGood ? ", " + forGood + " permanent" + (forGood === 1 ? "" : "s") : "") + (run.message ? ". " + run.message : "");
    const l = $("haullist");
    l.innerHTML = "";
    list.forEach(p => {
      const c = el("div", "prize" + (best(p) ? " forever" : ""));
      c.appendChild(img(p.id));
      c.appendChild(el("div", "t", p.name + (p.n > 1 ? " x" + p.n : "")));
      c.appendChild(el("div", "s", p.days ? p.days + " day" + (p.days === 1 ? "" : "s") + (p.n > 1 ? " each" : "") : p.gear ? "Permanent" : ""));
      l.appendChild(c);
    });
    $("haulok").textContent = run.done ? "OK" : run.stop ? "Stopping..." : "Stop";
    $("haul").classList.remove("hidden");
  }

  function haulButton() {
    if (!run || run.done) $("haul").classList.add("hidden");
    else { run.stop = true; renderHaul(); }
  }

  // ---- copies for some days of what's owned for good: taken apart together
  const skip = new Set(), take = new Set(); // slots unticked by hand; worked ones ticked by hand
  let sure = false;
  const ticked = x => x.worked ? take.has(x.slot) : !skip.has(x.slot);

  function renderTimed() {
    const l = $("timedlist"), list = data.timed || [], n = list.filter(ticked).length, go = $("timedgo"), all = $("timedall");
    l.innerHTML = "";
    if (!list.length) l.appendChild(el("div", "card-help", "You have no timed copies of things you own for good."));
    list.forEach(x => {
      const c = el("label", "comb dec timed"), box = el("input");
      box.type = "checkbox";
      box.checked = ticked(x);
      box.disabled = busy;
      box.onchange = () => {
        if (x.worked) { if (box.checked) take.add(x.slot); else take.delete(x.slot); }
        else if (box.checked) skip.delete(x.slot); else skip.add(x.slot);
        sure = false;
        renderTimed();
      };
      c.appendChild(box);
      c.appendChild(img(x.id));
      const t = el("div");
      t.appendChild(el("div", "t", x.name));
      t.appendChild(el("div", "s", x.days + " day" + (x.days === 1 ? "" : "s") + " left" + (x.worked ? ", with an enhancement, a part or a paint" : "")));
      c.appendChild(t);
      l.appendChild(c);
    });
    all.classList.toggle("hidden", !list.length);
    go.classList.toggle("hidden", !list.length);
    all.textContent = n ? "Untick all" : "Tick all";
    all.disabled = busy;
    go.disabled = busy || !n;
    go.textContent = sure && n ? "They're gone for good. Take " + n + " apart?" : "Take " + n + " apart";
  }

  function tickAll() {
    const any = (data.timed || []).some(ticked);
    (data.timed || []).forEach(x => { if (any) { take.delete(x.slot); if (!x.worked) skip.add(x.slot); } else skip.delete(x.slot); });
    sure = false;
    renderTimed();
  }

  function takeApart() {
    if (!sure) { sure = true; renderTimed(); return; }
    sure = false;
    post({ action: "takeapart", slots: data.timed.filter(ticked).map(x => x.slot) });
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
    renderDecoders();
    renderTimed();
  }

  function showApart(a) {
    $("resulttitle").classList.remove("bad");
    $("resulttitle").textContent = "Taken apart: " + a.count;
    const art = $("resultart");
    art.innerHTML = "";
    art.classList.add("many");
    a.got.slice(0, 8).forEach(x => art.appendChild(img(x.id)));
    $("resulttext").textContent = a.got.length ? "You got " + a.got.map(x => x.name + (x.count > 1 ? " x" + x.count : "")).join(", ") + "." : "Nothing came out of it.";
    $("result").classList.remove("hidden");
  }

  function showResult(r, combine) {
    const title = $("resulttitle"), art = $("resultart"), text = $("resulttext");
    art.innerHTML = "";
    art.classList.remove("many");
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
      if (j.apart) showApart(j.apart);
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
    showTab(b.dataset.tab);
  });
  function showTab(tab) {
    document.querySelectorAll("#tabs button").forEach(x => x.classList.toggle("on", x.dataset.tab === tab));
    ["craft", "combine", "decoders", "timed"].forEach(v => $(v + "view").classList.toggle("hidden", v !== tab));
  }
  if (location.hash === "#decoders") showTab("decoders");
  $("haulok").addEventListener("click", haulButton);
  $("timedall").addEventListener("click", tickAll);
  $("timedgo").addEventListener("click", takeApart);
  $("lucky").addEventListener("change", () => renderSummary());
  $("recycle").addEventListener("change", () => renderSummary());
  $("craft").addEventListener("click", () => post({ action: "craft", blueprint, durable, lucky: $("lucky").checked, recycle: $("recycle").checked }));
  $("resultok").addEventListener("click", () => $("result").classList.add("hidden"));
  $("close").addEventListener("click", close);
  document.addEventListener("keydown", e => {
    if (e.key !== "Escape") return;
    if (!$("haul").classList.contains("hidden")) haulButton();
    else if (!$("result").classList.contains("hidden")) $("result").classList.add("hidden");
    else close();
  });
  load();
})();
