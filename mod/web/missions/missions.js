// Missions: requests from the game's quest NPCs, the event of the week and the Black Market (CSNZ_Server
// /api/missions, CMissionManager), the Rift Exchange (/api/riftexchange, CZSRiftManager), plus the daily/weekly
// orders and the challenge book (/api/state, CWarbondManager).
(function () {
  "use strict";

  const $ = id => document.getElementById(id);
  const view = $("view");
  let data = null;   // /api/missions
  let state = null;  // /api/state (orders)
  let tab = "requests";
  let selected = null; // request id shown in the briefing
  let busy = false;
  let confirmBuy = null;
  let marketPick = null; // Black Market item shown in the preview
  let rift = null;       // /api/riftexchange (null: an older server without it)
  let riftPick = null;   // Rift Exchange item shown in the preview
  let riftConfirm = null; // "buy:<id>" / "hold:<id>" waiting for the second click

  const PREVIEW = location.port !== "30080";

  function esc(s) {
    return String(s).replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
  }
  const num = n => Number(n || 0).toLocaleString("en-US");
  const pct = (a, b) => (b ? Math.min(100, Math.round(a * 100 / b)) : 0);
  const medal = small => '<span class="medal-icon' + (small ? " small" : "") + '"></span>';
  const badge = small => '<span class="badge-icon' + (small ? " small" : "") + '"></span>';
  const ticket = small => '<span class="ticket-icon' + (small ? " small" : "") + '"></span>';
  const rewards = (b, m) => '<span class="rewards">' + (b ? `<span class="b">${badge(true)}${b}</span>` : "") + (m ? `<span class="m">${medal(true)}${m}</span>` : "") + "</span>";
  // the decoders a claimed request or a finished daily/weekly order can also give (/api/missions "decoders"), with odds
  const decoderBonus = chance => {
    const d = data && data.decoders;
    if (!d || !chance || !d.list || !d.list.length) return "";
    const odds = x => (x.odds < 1 ? x.odds.toFixed(1) : Math.round(x.odds)) + "%";
    return '<div class="decoder-bonus"><span class="lead">' + Math.round(chance) + "% chance of a bonus decoder</span><span class=\"icons\">" +
      d.list.map(x => '<img src="../shop/icons/' + x.itemID + '.png" alt="" title="' + esc(x.name) + " (" + odds(x) + ')" onerror="this.remove()">').join("") +
      "</span></div>";
  };
  // the Zombie Scenario add-ons a mission request can also give (/api/missions "addons")
  const addonBonus = chance => {
    const a = data && data.addons;
    if (!a || !chance || !a.list || !a.list.length) return "";
    const c = a.count || [], n = c[0] === c[1] ? c[0] : c[0] + "-" + c[1];
    return '<div class="decoder-bonus"><span class="lead">' + Math.round(chance) + "% chance of " + n +
      " Zombie Scenario add-ons</span><span class=\"icons\">" +
      a.list.map(x => '<img src="../shop/icons/' + x.itemID + '.png" alt="" title="' + esc(x.name) + '" onerror="this.remove()">').join("") +
      "</span></div>";
  };
  // the reward box an order can come with (/api/missions "orderBoxes"), with how likely each one is
  const boxBonus = chance => {
    const b = data && data.orderBoxes;
    if (!b || !chance || !b.list || !b.list.length) return "";
    return '<div class="decoder-bonus order-box"><span class="lead">' + Math.round(chance) + "% chance of a reward box</span><span class=\"icons\">" +
      b.list.map(x => '<span class="obox"><img src="../shop/icons/' + x.itemID + '.png" alt="" onerror="this.remove()"><span' + (x.oneOf ? ' title="' + esc(x.oneOf.join(", ")) + '"' : "") + ">" + esc(x.name) + "<b>" + Math.round(x.odds) + "%</b></span></span>").join("") +
      "</span></div>";
  };
  function timeLeft(seconds) {
    const d = Math.floor(seconds / 86400), h = Math.floor(seconds % 86400 / 3600), m = Math.floor(seconds % 3600 / 60);
    return d ? d + "d " + h + "h" : h ? h + "h " + m + "m" : m + "m";
  }
  // several requirements: the average of their parts
  const share = progress => (progress.length ? progress.reduce((a, p) => a + (p.need ? Math.min(1, p.have / p.need) : 1), 0) / progress.length : 0);
  const progressText = progress => progress.map(p => num(p.have) + " / " + num(p.need)).join(" · ");

  function toast(text, kind) {
    const t = $("toast");
    t.textContent = text;
    t.className = "toast " + (kind || "");
    clearTimeout(toast.timer);
    toast.timer = setTimeout(() => t.classList.add("hidden"), 2600);
  }

  async function api(path, body) {
    if (PREVIEW) return preview(path, body);
    const res = await fetch(path, body ? { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) } : {});
    const json = await res.json().catch(() => ({ error: "Unexpected server response." }));
    if (!res.ok || json.error) throw new Error(json.error || "Request failed.");
    return json;
  }

  async function load() {
    try {
      [data, state, rift] = await Promise.all([api("/api/missions"), api("/api/state"), api("/api/riftexchange").catch(() => null)]);
      render();
    } catch (e) {
      if (!data) view.innerHTML = `<div class="message">${esc(e.message)}<br>Log in with a character and open it again.</div>`;
    }
  }

  async function act(body, okText) {
    if (busy) return;
    busy = true;
    try {
      if (body.rift) rift = await api("/api/riftexchange", body);
      else if (body.orderBonus) {
        state = await api("/api/orderbonus", { period: body.orderBonus });
        if (state.got) toast("You got: " + state.got + ". They're in your inventory.", "ok");
      }
      else data = await api("/api/missions", body);
      if (okText) toast(okText, "ok");
      if (body.action === "claim" || body.action === "claimEvent" || body.action === "claimBonus") state = await api("/api/state");
      render();
      return true;
    } catch (e) {
      toast(e.message, "error");
    } finally {
      busy = false;
    }
  }

  // ---------------------------------------------------------------- requests
  function reqCard(r, kind) {
    const done = kind === "active" && r.done;
    const side = kind === "active"
      ? (r.done ? `<button type="button" class="btn" data-claim="${r.id}">Claim</button>` : `<button type="button" class="btn ghost" data-drop="${r.id}">Drop</button>`)
      : `<button type="button" class="btn" data-accept="${r.id}">Accept</button>`;
    return `<div class="req${done ? " done" : ""}${r.id === selected ? " selected" : ""}" data-req="${r.id}">
      <img src="npc/${esc(r.portrait)}.png" alt="" onerror="this.style.visibility='hidden'">
      <div class="body"><span class="npc">${esc(r.npc)}</span><span class="title">${esc(r.title)}</span><span class="goal">${esc(r.text)}</span>
        ${kind === "active" ? `<div class="progress"><span style="width:${r.done ? 100 : share(r.progress) * 100}%"></span></div>` : ""}</div>
      <div class="side">${rewards(r.badges, r.medals)}${side}
        ${kind === "active" ? `<span class="npc">${r.done ? "Ready" : esc(progressText(r.progress))}</span>` : ""}</div>
    </div>`;
  }

  function renderRequests() {
    const rq = data.requests;
    const all = rq.active.concat(rq.offers);
    if (!all.some(r => r.id === selected)) selected = all.length ? all[0].id : null;
    const slots = [];
    for (let i = rq.active.length; i < rq.slots; i++) slots.push('<div class="slot-empty">Free slot: accept a request</div>');
    const pick = all.find(r => r.id === selected);
    view.innerHTML = `<div class="requests">
      <div class="req-lists">
        <section><h2 class="section-title">Your requests<small>${rq.active.length} / ${rq.slots}</small></h2>
          <div class="event-list">${rq.active.map(r => reqCard(r, "active")).join("")}${slots.join("")}</div></section>
        <section><h2 class="section-title">Offered today<small>New offers in ${timeLeft(data.refreshIn)}</small></h2>
          <div class="event-list">${rq.offers.map(r => reqCard(r, "offer")).join("") || '<div class="slot-empty">No more offers today</div>'}</div></section>
      </div>
      <aside class="briefing">${pick ? `
        <img class="portrait" src="npc/${esc(pick.portrait)}.png" alt="" onerror="this.style.display='none'">
        <div><div class="from">From ${esc(pick.npc)}</div><h2>${esc(pick.title)}</h2></div>
        ${pick.story ? `<div class="story">${esc(pick.story)}</div>` : ""}
        <div class="goal">${esc(pick.text)}</div>
        <div>${rewards(pick.badges, pick.medals)}</div>
        ${decoderBonus(data.decoders && data.decoders.request)}
        ${addonBonus(data.addons && data.addons.request)}` : '<div class="empty">No requests today.</div>'}</aside>
    </div>`;
  }

  // ---------------------------------------------------------------- event
  function renderEvent() {
    const ev = data.event;
    if (!ev) {
      view.innerHTML = '<div class="message">No event this week.</div>';
      return;
    }
    const allClaimed = ev.missions.every(m => m.claimed);
    view.innerHTML = `<div class="event">
      <div class="event-head"><h2>${esc(ev.name)}</h2><span class="ends">Ends in ${timeLeft(ev.endsIn)}</span><p>${esc(ev.description)}</p></div>
      <div class="event-list">${ev.missions.map((m, i) => `
        <div class="emission${m.claimed ? " claimed" : m.done ? " ready" : ""}">
          <div><div class="text">${esc(m.text)}</div><div class="progress"><span style="width:${m.done ? 100 : share(m.progress) * 100}%"></span></div>
            <div class="sub">${m.claimed ? "Claimed" : m.done ? "Complete" : esc(progressText(m.progress))}</div></div>
          ${rewards(m.badges, m.medals)}
          ${m.claimed ? '<span class="sub">Done</span>' : `<button type="button" class="btn" data-event="${i}"${m.done ? "" : " disabled"}>Claim</button>`}
        </div>`).join("")}</div>
      <div class="bonus"><div class="t"><b>Event bonus</b><span>Claim every mission of the event for an extra reward.</span></div>
        ${rewards(ev.bonusBadges, ev.bonusMedals)}
        ${ev.bonusClaimed ? '<span class="sub">Claimed</span>' : `<button type="button" class="btn" data-bonus="1"${allClaimed ? "" : " disabled"}>Claim bonus</button>`}</div>
      ${extraMissions()}
    </div>`;
  }

  // the event's harder missions, open once the others are claimed (/api/missions "hard")
  function extraMissions() {
    const h = data.hard;
    if (!h || !h.eventCount) return "";
    const box = h.kinds[1];
    if (!h.event)
      return `<div class="extra locked"><h3>Bonus missions</h3><p>Claim the ${data.event.missions.length} missions above and ${h.eventCount} harder ones open: Rift Tickets, medals and an ${esc(box.name)} each.</p></div>`;
    return `<div class="extra"><h3>Bonus missions</h3><p>Harder ones, until the event ends. Each one gives an ${esc(box.name)}: open it in your inventory.</p>
      <div class="event-list">${h.event.map((m, i) => hardCard(m, i, "extra")).join("")}</div></div>`;
  }

  // ---------------------------------------------------------------- daily challenges and reward boxes
  function hardCard(m, i, kind) {
    return `<div class="emission${m.claimed ? " claimed" : m.done ? " ready" : ""}">
      <div><div class="text">${esc(m.text)}</div><div class="progress"><span style="width:${m.done ? 100 : share(m.progress) * 100}%"></span></div>
        <div class="sub">${m.claimed ? "Claimed" : m.done ? "Complete" : esc(progressText(m.progress))}</div></div>
      <span class="rewards">${boxArt(data.hard.kinds[kind === "extra" ? 1 : 0].item, data.hard.kinds[kind === "extra" ? 1 : 0].name)}
        ${m.tickets ? `<span class="m">${ticket(true)}${m.tickets}</span>` : ""}${m.medals ? `<span class="m">${medal(true)}${m.medals}</span>` : ""}</span>
      ${m.claimed ? '<span class="sub">Done</span>' : `<button type="button" class="btn" data-hard="${kind}:${i}"${m.done ? "" : " disabled"}>Claim</button>`}
    </div>`;
  }
  // the box's own picture (exported from the game); without it, the drawn one
  const boxArt = (item, name) => `<img class="box-art" src="../shop/icons/${item}.png" alt="${esc(name)}" title="${esc(name)}" onerror="this.outerHTML='<span class=&quot;box-icon&quot;></span>'">`;
  const oddsText = o => (o < 1 ? o.toFixed(1) : o < 10 ? +o.toFixed(1) : Math.round(o)) + "%";

  function renderBoxes() {
    const h = data.hard;
    if (!h) {
      view.innerHTML = '<div class="message">Restart the game from the launcher to see this.</div>';
      return;
    }
    if (!h.boxes.some(b => b.id === boxShown)) boxShown = h.boxes.length ? (h.boxes.find(b => b.id === h.kinds[0].item) || h.boxes[0]).id : 0;
    view.innerHTML = `<div class="boxes">
      <div>
        <section><h2 class="section-title">Daily Challenges<small>New ones in ${timeLeft(data.refreshIn)}</small></h2>
          <p class="lead-text">Harder than the orders. They count from the first time you open this page in the day, and each one gives a ${esc(h.kinds[0].name)}.</p>
          <div class="event-list">${h.daily.map((m, i) => hardCard(m, i, "daily")).join("")}</div></section>
        <section><h2 class="section-title">Reward boxes</h2>
          <p class="lead-text">They go to your inventory: press Use there to open one. Nearly everything inside is for some days or a supply.</p>
          <div class="box-list">${h.boxes.map(b => `<button type="button" class="box${b.id === boxShown ? " active" : ""}" data-box="${b.id}">${boxArt(b.id, b.name)}
            <span class="box-text"><b>${esc(b.name)}</b><span>${esc(b.from)}</span></span>${b.have ? `<span class="box-have">${num(b.have)} in your inventory</span>` : ""}</button>`).join("")}</div></section>
      </div>
      ${boxOdds(h)}
    </div>`;
  }
  let boxShown = 0;
  function boxOdds(h) {
    const b = h.boxes.find(x => x.id === boxShown);
    if (!b) return "";
    const how = b.open === "cards" ? `${b.cards} question mark cards. You turn one and keep what it hides.` :
      b.open === "choose" ? `${b.cards} prizes face up. You keep one.` : "One prize at random.";
    const second = h.kinds.filter(k => k.item === b.id && k.second).map(k => ` ${k.second}% chance of getting two boxes from a mission.`).join("");
    return `<aside class="odds"><h3>${esc(b.name)}</h3><p>${how}${second}</p>
      <table>${b.odds.map(o => `<tr${o.permanent ? ' class="permanent"' : ""}><td>${esc(o.label)}</td><td>${oddsText(o.odds)}</td></tr>`).join("")}</table>
      <p class="fine">${b.open === "spin" ? "" : "Chance of each card. "}${b.open === "spin" ? "" : "A box's cards stay the same if you close it without taking one. "}A weapon you have for good doesn't come again.</p></aside>`;
  }

  // ---------------------------------------------------------------- black market
  // 3D preview like the shop's battle passes (../shop/viewer.js, models from tools/export_shop_assets.py): costumes
  // worn by the player's character, zombie skins as the zombie, weapons in the character's hands
  let modelIndex = null;
  fetch("../shop/models/index.json").then(r => (r.ok ? r.json() : null)).then(j => { modelIndex = j; if (data && tab === "market") renderMarket(); }).catch(() => {});
  const stageCanvas = document.createElement("canvas");
  stageCanvas.className = "stage-canvas";
  let viewer = null, shownKey = "";

  function previewModel(it) {
    const entry = modelIndex && modelIndex.items[it.itemID];
    if (!entry) return null;
    const mine = state && modelIndex.items[state.characterItem];
    const character = (mine && mine.character && !mine.zombie && mine.character) || modelIndex.defaultCharacter;
    if (entry.costume) return { character, weapon: modelIndex.defaultWeapon, pose: "ref_aim_carbine", costume: entry.costume };
    if (entry.zombie) return { character: entry.character, weapon: null, pose: "ref_aim_knife" };
    if (entry.character) return { character: entry.character, weapon: modelIndex.defaultWeapon, pose: "ref_aim_carbine" };
    return { character, weapon: entry.weapon, pose: entry.pose || "ref_aim_carbine" };
  }

  function showStage(it) {
    const stage = $("stage");
    if (!stage) return;
    const m = previewModel(it);
    if (!m || !(viewer || (viewer = window.createViewer && createViewer(stageCanvas, "../shop/models/")))) {
      stage.classList.add("no-model");
      return;
    }
    stage.appendChild(stageCanvas);
    const key = [m.character, m.weapon, m.pose, m.costume].join("|");
    if (key === shownKey) return;
    shownKey = key;
    viewer.show(m.character, m.weapon, m.pose, m.costume).then(ok => { if (!ok) { shownKey = ""; stage.classList.add("no-model"); } });
  }

  // bought by holding the button BUY_HOLD_MS (the shop's hold; a Buy and a Confirm click until v1.1.50)
  const buyButton = it => it.owned ? '<span class="owned-tag">Owned</span>'
    : `<button type="button" class="btn buyhold" data-buy="${it.itemID}" title="Hold to buy"${data.badges < it.price ? " disabled" : ""}><span class="label">Buy</span></button>`;

  // a weapon no other shop, pass or box gives for good
  const onlyHere = it => (it.exclusive ? ' <span class="only" title="Only sold here: boxes can only lend it for a few days">Exclusive</span>' : "");

  function renderMarket() {
    if (!data.market.some(it => it.itemID === marketPick))
      marketPick = (data.market.find(it => it.kind === "Costume") || data.market[0] || {}).itemID;
    const pick = data.market.find(it => it.itemID === marketPick);
    const scroll = view.querySelector(".market-main") ? view.querySelector(".market-main").scrollTop : 0;
    view.innerHTML = `<div class="market"><div class="market-main">
      <div class="market-head"><div><h2>Black Market</h2><p>Rare weapons, characters and costumes paid with Black Badges. Missions are the only way to earn them.</p></div>
        <span class="refresh">New stock in ${timeLeft(data.marketRefreshIn)}</span></div>
      <div class="market-grid">${data.market.map(it => `
        <div class="mitem${it.kind === "Costume" ? " costume" : ""}${it.owned ? " owned" : ""}${it.itemID === marketPick ? " selected" : ""}" data-pick="${it.itemID}">
          <div class="art"><img src="../shop/icons/${it.itemID}.png" alt="" onerror="this.outerHTML='<span class=&quot;none&quot;>No picture</span>'"></div>
          <div class="info"><div><div class="nm" title="${esc(it.name)}">${esc(it.name)}</div><div class="kind">${esc(it.kind)}${onlyHere(it)}</div></div>
            <div class="buy"><span class="price">${badge(true)}${num(it.price)}</span>${buyButton(it)}</div></div>
        </div>`).join("")}</div></div>
      <aside class="preview">${pick ? `
        <div class="stage" id="stage"><div class="art"><img src="../shop/icons/${pick.itemID}.png" alt="" onerror="this.remove()"></div></div>
        <div class="category">${esc(pick.kind)}${previewModel(pick) && previewModel(pick).costume ? " &middot; worn by your character" : ""}</div>
        <h3>${esc(pick.name)}</h3>${pick.exclusive ? '<div class="only-note">Exclusive to the Black Market. Boxes can only lend it for a few days.</div>' : ""}
        <div class="buy-row"><div class="price">${badge()}${num(pick.price)}</div>${buyButton(pick)}</div>
        <div class="note">Drag the model to turn it.</div>` : '<div class="empty">Nothing in stock.</div>'}</aside>
    </div>`;
    view.querySelector(".market-main").scrollTop = scroll;
    if (pick) showStage(pick);
  }

  // ---------------------------------------------------------------- rift exchange
  // cosmetics paid with Rift Tickets (clearing Zombie Disaster Zone); a new stock every six hours, and an item can be
  // held for more days (one day per hold, up to rules.maxHoldDays) so there's time to earn its tickets
  function riftButtons(it) {
    if (it.owned) return '<span class="owned-tag">Owned</span>';
    const buy = "buy:" + it.itemID, hold = "hold:" + it.itemID;
    const holdsFull = !it.held && rift.held.length >= rift.rules.maxHolds;
    const canHold = (it.held ? it.canExtend : !holdsFull) && rift.tickets >= it.holdCost;
    const holdTitle = it.held && !it.canExtend ? `Held for the most days already (${rift.rules.maxHoldDays})`
      : holdsFull ? `You can hold ${rift.rules.maxHolds} items at most` : `Keep it one more day for ${it.holdCost} tickets`;
    return `<span class="actions">
      <button type="button" class="btn hold${riftConfirm === hold ? " confirm" : ""}" data-rhold="${it.itemID}" title="${esc(holdTitle)}"${canHold ? "" : " disabled"}>${riftConfirm === hold ? "Confirm" : it.held ? "+1 day" : "Hold"}</button>
      <button type="button" class="btn buyhold" data-rbuy="${it.itemID}" title="Hold to buy"${rift.tickets < it.price ? " disabled" : ""}><span class="label">Buy</span></button></span>`;
  }

  const heldText = it => (it.daysLeft > 0 ? `Held · ${it.daysLeft} more day${it.daysLeft === 1 ? "" : "s"}` : "Held · last day");

  function riftCard(it) {
    return `<div class="mitem rift-item${it.held ? " held" : ""}${it.owned ? " owned" : ""}${it.itemID === riftPick ? " selected" : ""}" data-rpick="${it.itemID}">
      <div class="art"><img src="../shop/icons/${it.itemID}.png" alt="" onerror="this.outerHTML='<span class=&quot;none&quot;>No picture</span>'"></div>
      <div class="info"><div><div class="nm" title="${esc(it.name)}">${esc(it.name)}</div>
        <div class="kind">${esc(it.kind)}${onlyHere(it)}</div>${it.held ? `<div class="held-tag">${heldText(it)}</div>` : ""}</div>
        <div class="buy"><span class="price">${ticket(true)}${num(it.price)}</span>${riftButtons(it)}</div></div>
    </div>`;
  }

  function renderRift() {
    if (!rift) {
      view.innerHTML = '<div class="message">The Rift Exchange needs the updated CSNZ_Server.</div>';
      return;
    }
    const held = rift.held.map(it => Object.assign({ held: true }, it));
    const all = held.concat(rift.stock);
    if (!all.some(it => it.itemID === riftPick)) riftPick = (all.find(it => !it.owned) || all[0] || {}).itemID;
    const pick = all.find(it => it.itemID === riftPick);
    const r = rift.rules;
    const every = r.levelsPerTicket || 1;
    const atMax = r.maxTickets || r.clearTickets + r.ticketsPerLevel * Math.floor((r.maxDifficulty - 1) / every);
    const scroll = view.querySelector(".market-main") ? view.querySelector(".market-main").scrollTop : 0;
    const scen = (r.scenarios || []).map(s => `${esc(s.name)} ${s.clear}${s.play ? ` (${s.play} if not cleared)` : ""}`).join(", ");
    view.innerHTML = `<div class="market rift"><div class="market-main">
      <div class="market-head"><div><h2>Rift Exchange</h2>
        <p>Clear Zombie Disaster Zone for Rift Tickets: ${r.clearTickets} at level 1, +${r.ticketsPerLevel} ${every > 1 ? `every ${every} levels` : "per level"} (${atMax} at level ${r.maxDifficulty}).${r.unlocked ? ` Unlocked: level ${r.unlocked}.` : ""}${rift.bestClear ? ` Best clear: ${rift.bestClear}.` : ""}${scen ? ` Finished matches of other modes give them too: ${scen}.` : ""}</p></div>
        <span class="refresh">New stock in ${timeLeft(rift.refreshIn)}</span></div>
      <section class="rift-section"><h2 class="section-title">Held for you<small>${held.length} / ${r.maxHolds} · up to ${r.maxHoldDays} days each</small></h2>
        ${held.length ? `<div class="market-grid">${held.map(riftCard).join("")}</div>` : `<div class="rift-empty">Hold an item of this stock to keep it until tomorrow</div>`}</section>
      <section class="rift-section"><h2 class="section-title">Today's stock<small>${rift.stock.length} items</small></h2>
        ${rift.stock.length ? `<div class="market-grid">${rift.stock.map(riftCard).join("")}</div>` : '<div class="rift-empty">Nothing left to sell you</div>'}</section>
      </div>
      <aside class="preview">${pick ? `
        <div class="stage" id="stage"><div class="art"><img src="../shop/icons/${pick.itemID}.png" alt="" onerror="this.remove()"></div></div>
        <div class="category">${esc(pick.kind)}${previewModel(pick) && previewModel(pick).costume ? " &middot; worn by your character" : ""}</div>
        <h3>${esc(pick.name)}</h3>
        <div class="buy-row"><div class="price">${ticket()}${num(pick.price)}</div>${riftButtons(pick)}</div>
        <div class="hold-row"><span>${pick.held ? heldText(pick) : "Leaves with this stock unless held"}</span><span>Hold: ${ticket(true)} ${num(pick.holdCost)} / day</span></div>
        <div class="note">Holding keeps an item in your exchange for <b>one more day</b> per hold, up to ${r.maxHoldDays} days. Drag the model to turn it.</div>` : '<div class="empty">Nothing in stock.</div>'}</aside>
    </div>`;
    view.querySelector(".market-main").scrollTop = scroll;
    if (pick) showStage(pick);
  }

  // ---------------------------------------------------------------- orders and challenges (from the shop)
  const tickets = o => (o.tickets ? '<span class="ticket-reward" title="Bingo Ticket"><img src="../shop/icons/2179.png" alt="">+' + o.tickets + "</span>" : "");

  // every 5 daily orders (or challenges) done: random decoders to claim (/api/state "orderBonus")
  function orderBonus(kind) {
    const b = state.orderBonus && state.orderBonus[kind];
    if (!b || !b.decoders) return "";
    const daily = kind === "daily", what = daily ? "daily orders" : "challenges";
    const left = b.every - b.done % b.every, all = b.claimed >= b.total;
    const text = b.ready ? (b.ready > 1 ? b.ready + " bonuses ready to claim" : "Ready to claim")
      : all ? "All claimed" + (daily ? " today" : "") : left + " more to go";
    return `<div class="bonus order-bonus"><div class="t"><b>${b.decoders} random decoders</b><span>For every ${b.every} ${what} you complete${daily ? ", each day" : ""}. ${text}.</span>
        <div class="progress"><span style="width:${b.ready || all ? 100 : pct(b.done % b.every, b.every)}%"></span></div></div>
      <span class="count">${b.claimed} / ${b.total}</span>
      <button type="button" class="btn" data-obonus="${daily ? "Daily" : "Challenge"}"${b.ready ? "" : " disabled"}>Claim</button></div>`;
  }

  function renderOrders() {
    const column = (period, label) => {
      const list = state.orders.filter(o => o.period === period);
      if (!list.length) return "";
      const chance = data && data.decoders ? (period === "Daily" ? data.decoders.daily : data.decoders.weekly) : 0;
      const boxChance = data && data.orderBoxes ? (period === "Daily" ? data.orderBoxes.daily : data.orderBoxes.weekly) : 0;
      return "<div><h2>" + label + "<small>Resets in " + timeLeft(list[0].resetsIn) + "</small></h2>" + decoderBonus(chance) +
        boxBonus(boxChance) + (period === "Daily" ? orderBonus("daily") : "") +
        list.map(o => '<div class="order' + (o.completed ? " done" : "") + '">' +
          '<div class="row"><span class="text">' + esc(o.text) + '</span><span class="reward">' + medal(true) + "+" + o.reward + tickets(o) + "</span></div>" +
          '<div class="progress"><span style="width:' + pct(o.progress, o.target) + '%"></span></div>' +
          '<div class="sub">' + (o.completed ? "Completed" : o.progress + " / " + o.target) + "</div></div>").join("") + "</div>";
    };
    view.innerHTML = '<div class="orders"><p class="lead-text orders-note">In the scenario modes 10 monsters count as one kill.</p>' + column("Daily", "Daily orders") + column("Weekly", "Weekly orders") + "</div>";
  }

  function challengeRewards() {
    const r = state.challengeRewards || {}, n = r.decoders;
    return (n ? " and also gives " + (n > 1 ? n + " random decoders" : "a random decoder") + (r.eventBox ? " and an event box" : "") : "") +
      (r.allBox ? ". Complete them all for a " + esc(r.allBox) : "");
  }

  function renderChallenges() {
    const list = state.orders.filter(o => o.period === "Challenge");
    const done = list.filter(o => o.completed);
    const earned = done.reduce((sum, o) => sum + o.reward, 0);
    const total = list.reduce((sum, o) => sum + o.reward, 0);
    const groups = [];
    list.forEach(o => { let g = groups.find(x => x.name === o.group); if (!g) groups.push(g = { name: o.group || "General", items: [] }); g.items.push(o); });
    const card = o => '<div class="challenge' + (o.completed ? " done" : "") + '">' +
      '<div class="row"><span class="text">' + esc(o.text) + '</span><span class="reward">' + medal(true) + o.reward + tickets(o) + "</span></div>" +
      '<div class="progress"><span style="width:' + pct(o.progress, o.target) + '%"></span></div>' +
      '<div class="sub">' + (o.completed ? "Completed" : num(o.progress) + " / " + num(o.target)) + "</div></div>";
    view.innerHTML = '<div class="challenges">' +
      '<div class="book-head"><div><h2>Challenge book</h2><p>Permanent goals. Each one pays out once' + challengeRewards() + '. In the scenario modes 10 monsters count as one kill.</p></div>' +
      '<div class="book-stats"><div><span class="label">Completed</span><span class="value">' + done.length + " / " + list.length + "</span></div>" +
      '<div><span class="label">Medals earned</span><span class="value">' + medal() + earned + " / " + total + "</span></div></div>" +
      '<div class="progress book-progress"><span style="width:' + pct(done.length, list.length) + '%"></span></div></div>' + orderBonus("challenge") +
      groups.map(g => '<section class="book-group"><h3>' + esc(g.name) + "<small>" + g.items.filter(o => o.completed).length + " / " + g.items.length + "</small></h3>" +
        '<div class="book-grid">' + g.items.map(card).join("") + "</div></section>").join("") + "</div>";
  }

  function render() {
    $("badges").textContent = num(data.badges);
    $("medals").textContent = num(data.medals);
    $("tickets").textContent = rift ? num(rift.tickets) : "--";
    document.querySelectorAll("#tabs button").forEach(b => b.classList.toggle("active", b.dataset.tab === tab));
    const boxes = data.hard ? data.hard.boxes.reduce((n, b) => n + b.have, 0) : 0;
    $("boxcount").textContent = boxes;
    $("boxcount").classList.toggle("hidden", !boxes);
    if (tab === "event") renderEvent();
    else if (tab === "boxes") renderBoxes();
    else if (tab === "market") renderMarket();
    else if (tab === "rift") renderRift();
    else if (tab === "orders") renderOrders();
    else if (tab === "challenges") renderChallenges();
    else renderRequests();
  }

  // ---------------------------------------------------------------- events
  function close() {
    location.href = "http://127.0.0.1:1/"; // the game closes its browser window on a failed load
  }
  $("close").addEventListener("click", close);
  document.addEventListener("keydown", e => { if (e.key === "Escape") { close(); } });
  $("tabs").addEventListener("click", e => {
    const b = e.target.closest("[data-tab]");
    if (b && data) { tab = b.dataset.tab; confirmBuy = riftConfirm = null; render(); b.scrollIntoView({ block: "nearest", inline: "nearest" }); }
  });
  // Black Market and Rift Exchange: hold Buy for BUY_HOLD_MS (the bar fills), let go earlier and nothing happens
  const BUY_HOLD_MS = 260;
  let buyHold = null; // { button, frame }
  function cancelBuyHold() {
    if (!buyHold) return;
    cancelAnimationFrame(buyHold.frame);
    buyHold.button.classList.remove("charging");
    buyHold.button.style.removeProperty("--hold");
    buyHold = null;
  }
  function startBuyHold(button) {
    if (buyHold || button.disabled) return;
    const start = performance.now();
    buyHold = { button };
    button.classList.add("charging");
    button.addEventListener("mouseleave", cancelBuyHold, { once: true });
    const step = now => {
      if (!buyHold || buyHold.button !== button) return;
      const t = Math.min(1, (now - start) / BUY_HOLD_MS);
      button.style.setProperty("--hold", t.toFixed(3));
      if (t < 1) { buyHold.frame = requestAnimationFrame(step); return; }
      cancelBuyHold();
      if (button.dataset.buy) act({ action: "buy", itemID: +button.dataset.buy }, "Bought. It's in your inventory.");
      else act({ rift: true, action: "buy", itemID: +button.dataset.rbuy }, "Bought. It's in your inventory.");
    };
    buyHold.frame = requestAnimationFrame(step);
  }
  view.addEventListener("mousedown", e => {
    const b = e.button === 0 && e.target.closest("[data-buy], [data-rbuy]");
    if (b) { e.preventDefault(); startBuyHold(b); }
  });
  document.addEventListener("mouseup", cancelBuyHold);
  view.addEventListener("keydown", e => {
    const b = (e.key === " " || e.key === "Enter") && !e.repeat && e.target.closest("[data-buy], [data-rbuy]");
    if (b) { e.preventDefault(); startBuyHold(b); }
  });
  view.addEventListener("keyup", e => { if (e.key === " " || e.key === "Enter") cancelBuyHold(); });

  view.addEventListener("click", e => {
    const t = e.target;
    const accept = t.closest("[data-accept]"), drop = t.closest("[data-drop]"), claim = t.closest("[data-claim]");
    const evClaim = t.closest("[data-event]"), bonus = t.closest("[data-bonus]"), buy = t.closest("[data-buy]");
    if (accept) return act({ action: "accept", id: +accept.dataset.accept }, "Request accepted.");
    if (drop) return act({ action: "abandon", id: +drop.dataset.drop }, "Request dropped.");
    if (claim) return act({ action: "claim", id: +claim.dataset.claim }, "Reward claimed.");
    if (evClaim) return act({ action: "claimEvent", index: +evClaim.dataset.event }, "Reward claimed.");
    const obonus = t.closest("[data-obonus]");
    if (obonus) return act({ orderBonus: obonus.dataset.obonus });
    const hard = t.closest("[data-hard]"), box = t.closest("[data-box]");
    if (hard) {
      const [kind, index] = hard.dataset.hard.split(":");
      return act({ action: kind === "extra" ? "claimExtra" : "claimDaily", index: +index }).then(ok => {
        if (ok) toast(data.gotBoxes > 1 ? "Lucky! You got two boxes." : "Claimed. The box is in your inventory.", "ok");
      });
    }
    if (box) { boxShown = +box.dataset.box; return render(); }
    if (bonus) return act({ action: "claimBonus" }, "Event bonus claimed.");
    if (buy || t.closest("[data-rbuy]"))
      return; // (bought by holding: see buyHold)
    const rhold = t.closest("[data-rhold]");
    if (rhold) {
      const id = +rhold.dataset.rhold, key = "hold:" + id;
      if (riftConfirm !== key) {
        riftConfirm = key;
        renderRift();
        clearTimeout(act.riftTimer);
        act.riftTimer = setTimeout(() => { riftConfirm = null; if (tab === "rift") renderRift(); }, 3000);
        return;
      }
      riftConfirm = null;
      return act({ rift: true, action: "hold", itemID: id }, "Held for one more day.");
    }
    const rpick = t.closest("[data-rpick]");
    if (rpick) {
      riftPick = +rpick.dataset.rpick;
      return renderRift();
    }
    const pickItem = t.closest("[data-pick]");
    if (pickItem) {
      marketPick = +pickItem.dataset.pick;
      return renderMarket();
    }
    const req = t.closest("[data-req]");
    if (req) {
      selected = +req.dataset.req;
      renderRequests();
    }
  });

  // ---------------------------------------------------------------- layout preview (not served by CSNZ_Server)
  let mock = null;
  function preview(path, body) {
    if (!mock) {
      mock = { badges: 45, medals: 1260, refreshIn: 30000, marketRefreshIn: 9000, characterItem: 51,
        requests: { slots: 3, active: [], offers: [] }, market: [], event: null,
        decoders: { request: 35, daily: 35, weekly: 35, list: [[165, "Decoder", 21.7], [533, "Code B Decoder", 17.4], [8310, "Rare Decoder", 13], [774, "Mileage Decoder", 10.4],
          [173, "Advanced Decoder", 8.7], [8308, "Unique Decoder", 7], [8311, "Class Decoder", 5.2], [9084, "Paint Decoder", 5.2], [8453, "Event Decoder", 5.2],
          [396, "Code A Decoder", 3.5], [806, "Supreme Decoder", 1.7], [8292, "Transcendence Decoder", 0.9]].map(([itemID, name, odds]) => ({ itemID, name, odds })) },
        orderBoxes: { daily: 15, weekly: 40, list: [[2773, "Bonus Box", 70], [2633, "Sonya's Secret Box", 25], [2685, "Mystery Box", 5]].map(([itemID, name, odds]) => ({ itemID, name, odds })) },
        addons: { request: 35, family: 50, count: [3, 3],
          list: Array.from({ length: 28 }, (_, i) => ({ itemID: 3619 + i, name: "Add-on " + (i + 1) })) } };
      const npcs = [["DoctorA", "Senior Researcher Soi"], ["Victor", "Victor"], ["Evelyn", "Evelyn"], ["Jacob", "Jacob"], ["Zim", "Zim"]];
      const titles = ["Glorious Victor!", "Necessity", "C4 Plan Support", "Zombie Sweep", "First Steps 3", "Virus Host"];
      const goals = ["Win 3 matches", "Score 5 headshots", "Plant or defuse 3 bombs in Original modes", "Kill 100 monsters in Zombie Scenario", "Play for 1 hours", "Infect 10 humans in Zombie (Original, Mutation, Hero)"];
      titles.forEach((t, i) => {
        const r = { id: i + 1, title: t, npc: npcs[i % 5][1], portrait: npcs[i % 5][0].toLowerCase(), story: "The world ultimately belongs to the victor.\nThat is the only thing I learned while working in various governments and organizations.", text: goals[i], badges: 3 + i, medals: 10 + i * 2 };
        if (i < 2) mock.requests.active.push(Object.assign({ progress: [{ have: i ? 5 : 1, need: i ? 5 : 3 }], done: i === 1 }, r));
        else mock.requests.offers.push(r);
      });
      mock.event = { id: 1, name: "Operation Headhunter", description: "Command wants marksmen. Every clean headshot this week counts toward the operation.", endsIn: 300000,
        bonusBadges: 25, bonusMedals: 100, bonusClaimed: false,
        missions: [{ text: "Score 50 headshots", badges: 10, medals: 30, progress: [{ have: 50, need: 50 }], done: true, claimed: true },
          { text: "Score 150 headshots", badges: 15, medals: 40, progress: [{ have: 72, need: 150 }], done: false, claimed: false },
          { text: "Score 200 rifle kills", badges: 10, medals: 30, progress: [{ have: 200, need: 200 }], done: true, claimed: false },
          { text: "Finish first 3 times", badges: 15, medals: 40, progress: [{ have: 1, need: 3 }], done: false, claimed: false }] };
      const odds = list => list.map(([label, odds, permanent]) => ({ label, odds, permanent: !!permanent }));
      mock.hard = { eventCount: 3, event: null,
        daily: [{ text: "Kill 1,500 monsters in Zombie Scenario", medals: 60, tickets: 0, progress: [{ have: 420, need: 1500 }], done: false, claimed: false },
          { text: "Score 30 melee kills and 30 pistol kills", medals: 80, tickets: 3, progress: [{ have: 30, need: 30 }, { have: 30, need: 30 }], done: true, claimed: false }],
        kinds: [{ item: 2633, name: "Sonya's Secret Box", second: 10 }, { item: 2685, name: "Mystery Box", second: 15 }],
        boxes: [{ id: 2526, name: "Hard Clear Box", from: "Zombie Scenario cleared at level 3 or 4: 1 in 2, up to 5 a day.", cards: 4, open: "spin", have: 0, odds: odds([["15-50 medals", 34], ["2-4 Zombie Scenario add-ons", 30], ["Permanent high-grade weapon", 0.2, 1]]) },
          { id: 2633, name: "Sonya's Secret Box", from: "Daily Challenges. Also 1 in 5 wins in the zombie modes, up to 3 a day.", cards: 5, open: "cards", have: 2, odds: odds([["40-120 medals", 24], ["2-4 decoders", 21], ["High-grade weapon for some days", 21], ["Permanent high-grade weapon", 0.6, 1]]) },
          { id: 2685, name: "Mystery Box", from: "The event's bonus missions.", cards: 3, open: "choose", have: 1, odds: odds([["100-300 medals", 20], ["Permanent high-grade weapon", 1.5, 1]]) }] };
      mock.market = [[9423, "Sflaser (S25-3)", 30, "Weapon"], [9426, "Ironfan (S25-3)", 30, "Weapon"], [9425, "Python (S25-3)", 30, "Weapon"],
        [9424, "M 249ex (S25-3)", 30, "Weapon"], [9108, "Balrog 7 (S24-3)", 30, "Weapon"], [9023, "Skull 2 (S24-2)", 30, "Weapon"],
        [9655, "Agenth (Pet)", 300, "Costume"], [9586, "Coralcrown (Head)", 300, "Costume"], [8928, "Beveragecan (Pelvis)", 300, "Costume"],
        [9413, "Orientalinkfan (Back)", 300, "Costume"], [8584, "Boomerskin (S21-4)", 30, "Costume"]].map(([itemID, name, price, kind], i) => ({ itemID, name, price, kind, owned: i === 4 }));
    }
    if (path === "/api/riftexchange") {
      if (!mock.rift) {
        const kinds = [[707, "Dinosaur Head", "Head", 45], [575, "Fierce Penguin", "Back", 50], [473, "Cat Tail", "Pelvis", 35],
          [8597, "S21-4 Pet Costume A", "Pet", 60], [8030, "Evolution Level 3 Jiang Shi", "Zombie Skin", 55], [949, "Paladin Crown", "Head", 45],
          [8626, "Tttiger 22", "Tattoo", 25], [8364, "Tin Man's Helmet", "Head", 45], [9124, "Turtle (Back)", "Back", 50]];
        const items = kinds.map(([itemID, name, kind, price]) => ({ itemID, name, kind, price, holdCost: 2, owned: false }));
        mock.rift = { tickets: 64, refreshIn: 30000, bestClear: 12, rules: { clearTickets: 3, ticketsPerLevel: 1, levelsPerTicket: 2, maxTickets: 12, maxDifficulty: 20, unlocked: 13, maxHolds: 3, maxHoldDays: 7,
            scenarios: [{ name: "Zombie Scenario", clear: 4, play: 1 }, { name: "Human Scenario", clear: 4, play: 1 }, { name: "Zombie Files", clear: 3, play: 1 }] },
          held: [Object.assign({ daysLeft: 3, heldDays: 3, canExtend: true }, items[8])], stock: items.slice(0, 8) };
      }
      const r = mock.rift;
      if (body && body.action === "buy") {
        const it = r.stock.concat(r.held).find(m => m.itemID === body.itemID);
        r.tickets -= it.price; it.owned = true;
      }
      if (body && body.action === "hold") {
        let it = r.held.find(m => m.itemID === body.itemID);
        if (!it) {
          it = Object.assign({ daysLeft: 0, heldDays: 0, canExtend: true }, r.stock.find(m => m.itemID === body.itemID));
          r.held.push(it);
          r.stock = r.stock.filter(m => m.itemID !== body.itemID);
        }
        it.daysLeft++; it.heldDays++; it.canExtend = it.heldDays < 7; r.tickets -= it.holdCost;
      }
      return JSON.parse(JSON.stringify(r));
    }
    if (path === "/api/state")
      return { medals: mock.medals, characterItem: mock.characterItem,
        challengeRewards: { decoders: 1, eventBox: true, allBox: "Mystery Box" },
        orderBonus: { daily: { every: 5, decoders: 5, done: 7, claimed: 0, total: 4, ready: 1 }, challenge: { every: 5, decoders: 5, done: 13, claimed: 2, total: 11, ready: 0 } }, orders: [
        { period: "Daily", text: "Play 3 matches", reward: 10, progress: 1, target: 3, completed: false, resetsIn: 30000 },
        { period: "Weekly", text: "Win 10 matches", reward: 40, progress: 10, target: 10, completed: true, resetsIn: 300000 },
        { period: "Challenge", group: "Combat", text: "Score 1,000 kills", reward: 50, progress: 420, target: 1000, completed: false }] };
    if (body && body.action === "accept") {
      const i = mock.requests.offers.findIndex(r => r.id === body.id);
      mock.requests.active.push(Object.assign({ progress: [{ have: 0, need: 3 }], done: false }, mock.requests.offers.splice(i, 1)[0]));
    }
    if (body && body.action === "claim") {
      const i = mock.requests.active.findIndex(r => r.id === body.id);
      const r = mock.requests.active.splice(i, 1)[0];
      mock.badges += r.badges; mock.medals += r.medals;
    }
    if (body && body.action === "claimDaily") { mock.hard.daily[body.index].claimed = true; mock.hard.boxes[1].have++; }
    if (body && body.action === "buy") {
      const it = mock.market.find(m => m.itemID === body.itemID);
      mock.badges -= it.price; it.owned = true;
    }
    return JSON.parse(JSON.stringify(mock));
  }

  load();
  setInterval(() => { if (!busy && !buyHold && confirmBuy === null && riftConfirm === null) load(); }, 20000); // progress changes after matches
})();
