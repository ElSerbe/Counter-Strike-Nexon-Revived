// CSNZ Revived online lobby: online play without Steam (and alongside it), on Cloudflare Workers.
//
// Every player's bridge (mod/tools/steambridge, Cloud.cs) keeps one WebSocket to /ws. One Durable Object ("main") holds:
//  - who is online: an id (a Steam ID, or a random id for players without Steam) proved by a secret only that PC knows
//    (the first PC to use an id binds it; the binding lapses after 30 days unused);
//  - the room list: each bridge publishes its rooms, Studio catalog, name and version ("pub"), and every other bridge
//    gets the change pushed ("host"), the whole list when it connects ("list"), and "gone" when a player leaves;
//  - signalling ("sig"): two bridges swap their addresses through here to open a direct UDP link between their PCs;
//  - the relay: a binary message [to: u64 LE][payload] is passed to that player as [from: u64 LE][payload]. It carries
//    what can't go direct: the game's TCP connections (lobby, login), and the match traffic when no direct link opens.
// The room list is one for the whole world. Only match packets can take a nearer way: when two players get no direct link,
// their bridges meet in a relay object of their part of the world (class Relay, /relay/<region>) and use it if it's faster
// than this one. It costs the same: a packet is one message through either.
// Nothing is kept but the id bindings: the room list lives in memory and the bridges publish again after a restart
// ("repub"). Players' IP addresses only go to the player they're connecting to (in "sig"), never into the room list.
//
// Text messages are JSON. Client -> server:
//   {"t":"hello","id":"<u64>","secret":"<hex>","name":..,"ver":..,"proto":1}
//   {"t":"pub","data":{"rooms":"..","studio":"..",...}}            (strings; replaces what was published)
//   {"t":"sig","to":"<u64>","body":{...}}
// Server -> client:
//   {"t":"welcome","ip":"<the client's public IP>","region":"weur"} | {"t":"denied","why":".."}
//   {"t":"list","hosts":[{"id","name","ver","region","data"}...]} | {"t":"host",...one of them} | {"t":"gone","id"} | {"t":"repub"}
//   {"t":"sig","from":"<u64>","ip":"<the sender's public IP>","body":{...}} | {"t":"nopeer","id"}
// The text "ping" is answered "pong" without waking the object (the bridges' keep-alive every 30 s).

// 2 since v1.1.53. Bridges on 1 (v1.1.49-1.1.52) PINGed every host through the relay every 5 s, and every one of those
// messages counts against the Durable Objects free tier (100,000 requests a day, an incoming WebSocket message being
// 1/20 of one): with a few dozen players the lobby ran out in a couple of hours and answered 500 for the rest of the day
// (2026-11-27). They're refused with a message to update (their launcher updates by itself within the hour).
const PROTO = 2;
// the relay passes no PING (8) or PONG (9): the room list's ping only goes over direct links
const RELAY_PING = 8, RELAY_PONG = 9;
const BINDING_DAYS = 30;

// the parts of the world with a relay: Cloudflare's location hints (where the object is made, best effort; it stays there)
const REGIONS = ["wnam", "enam", "sam", "weur", "eeur", "apac", "apac-ne", "apac-se", "oc", "afr", "me"];
export function regionOf(cf) {
  if (!cf || !cf.continent)
    return "";
  const lon = parseFloat(cf.longitude);
  switch (cf.continent) {
    case "NA": return lon < -100 ? "wnam" : "enam";
    case "SA": return "sam";
    case "EU": return lon > 16 ? "eeur" : "weur";
    case "AF": return "afr";
    case "OC": return "oc";
    case "AS":
      if (["JP", "KR", "KP", "TW", "HK", "MO", "CN", "MN"].includes(cf.country))
        return "apac-ne";
      return lon < 60 ? "me" : lon < 90 ? "apac" : "apac-se";
  }
  return "";
}

export default {
  async fetch(req, env) {
    const url = new URL(req.url);
    if (url.pathname === "/ws") {
      if (req.headers.get("Upgrade") !== "websocket")
        return new Response("WebSocket expected", { status: 426 });
      return env.LOBBY.get(env.LOBBY.idFromName("main")).fetch(req);
    }
    if (url.pathname.startsWith("/relay/")) {
      const region = url.pathname.slice(7);
      if (!REGIONS.includes(region))
        return new Response("Not found\n", { status: 404 });
      if (req.headers.get("Upgrade") !== "websocket")
        return new Response("WebSocket expected", { status: 426 });
      return env.RELAY.get(env.RELAY.idFromName(region), { locationHint: region }).fetch(req);
    }
    if (url.pathname === "/status")
      return env.LOBBY.get(env.LOBBY.idFromName("main")).fetch(req);
    if (url.pathname === "/")
      return new Response("Counter-Strike Nexon: Revived online lobby. https://github.com/ElSerbe/Counter-Strike-Nexon-Revived\n",
        { headers: { "content-type": "text/plain; charset=utf-8" } });
    return new Response("Not found\n", { status: 404 });
  },
};

const U64 = /^[0-9]{1,20}$/;

async function sha256(text) {
  const d = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(text));
  return [...new Uint8Array(d)].map((b) => b.toString(16).padStart(2, "0")).join("");
}

export class Lobby {
  constructor(ctx, env) {
    this.ctx = ctx;
    this.env = env;
    this.peers = new Map(); // id -> { ws, id, name, ver, ip, data }
    // after the object slept (WebSocket hibernation) the sockets are still there, with who they are in their attachment;
    // what they published is gone, so they're asked to publish again with the first message
    for (const ws of ctx.getWebSockets()) {
      const a = ws.deserializeAttachment();
      if (a && a.id)
        this.peers.set(a.id, { ws, id: a.id, name: a.name, ver: a.ver, ip: a.ip, region: a.region || "", data: null });
    }
    this.repubPending = this.peers.size > 0;
    ctx.setWebSocketAutoResponse(new WebSocketRequestResponsePair("ping", "pong"));
  }

  async fetch(req) {
    const url = new URL(req.url);
    if (url.pathname === "/status") {
      let hosting = 0;
      for (const p of this.peers.values())
        if (p.data) hosting++;
      return new Response(JSON.stringify({ online: this.peers.size, hosting }), { headers: { "content-type": "application/json" } });
    }
    if (url.pathname === "/check") {
      // a relay asks (nobody outside reaches this path): is this id this PC's?
      const { id, hash } = await req.json();
      const bound = await this.ctx.storage.get("id:" + id);
      return new Response(null, { status: bound && bound.hash === hash ? 204 : 403 });
    }
    const pair = new WebSocketPair();
    const [client, server] = Object.values(pair);
    this.ctx.acceptWebSocket(server);
    server.serializeAttachment({ ip: req.headers.get("CF-Connecting-IP") || "", region: regionOf(req.cf) });
    return new Response(null, { status: 101, webSocket: client });
  }

  send(ws, obj) {
    try { ws.send(JSON.stringify(obj)); } catch (e) { }
  }

  broadcast(obj, except) {
    const text = JSON.stringify(obj);
    for (const p of this.peers.values())
      if (p.ws !== except)
        try { p.ws.send(text); } catch (e) { }
  }

  listing(p) {
    return { id: p.id, name: p.name, ver: p.ver, region: p.region, data: p.data };
  }

  async webSocketMessage(ws, msg) {
    if (this.repubPending) {
      this.repubPending = false;
      this.broadcast({ t: "repub" });
    }
    const a = ws.deserializeAttachment() || {};
    if (typeof msg !== "string") {
      // the relay
      if (!a.id)
        return;
      const buf = new Uint8Array(msg);
      if (buf.length < 9 || buf[8] === RELAY_PING || buf[8] === RELAY_PONG)
        return;
      const view = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
      const to = view.getBigUint64(0, true).toString();
      const p = this.peers.get(to);
      if (!p) {
        this.send(ws, { t: "nopeer", id: to });
        return;
      }
      view.setBigUint64(0, BigInt(a.id), true);
      try { p.ws.send(buf); } catch (e) { }
      return;
    }
    let m;
    try { m = JSON.parse(msg); } catch (e) { return; }
    if (!m || typeof m.t !== "string")
      return;

    if (m.t === "hello") {
      const id = String(m.id || "");
      const secret = String(m.secret || "");
      if (!U64.test(id) || id === "0" || BigInt(id) > 0xffffffffffffffffn || secret.length < 32 || secret.length > 128) {
        this.send(ws, { t: "denied", why: "bad hello" });
        ws.close(4000, "bad hello");
        return;
      }
      if ((m.proto | 0) !== PROTO) {
        this.send(ws, { t: "denied", why: "This version of the mod uses another online protocol: update the mod (the launcher's Update)." });
        ws.close(4001, "protocol");
        return;
      }
      // the id belongs to the first PC that used it (its secret's hash), until it goes unused for 30 days
      const key = "id:" + id;
      const hash = await sha256(secret);
      const now = Date.now();
      const bound = await this.ctx.storage.get(key);
      if (bound && bound.hash !== hash && now - bound.seen < BINDING_DAYS * 86400000) {
        this.send(ws, { t: "denied", why: "This player id is in use by another PC." });
        ws.close(4003, "id in use");
        return;
      }
      if (!bound || bound.hash !== hash || now - bound.seen > 86400000)
        await this.ctx.storage.put(key, { hash, seen: now });
      // the same player again (a reconnect): the old socket goes
      const old = this.peers.get(id);
      if (old && old.ws !== ws)
        try { old.ws.close(4004, "replaced"); } catch (e) { }
      const name = String(m.name || "").slice(0, 64);
      const ver = String(m.ver || "").slice(0, 32);
      const region = a.region || "";
      ws.serializeAttachment({ id, name, ver, ip: a.ip || "", region });
      this.peers.set(id, { ws, id, name, ver, ip: a.ip || "", region, data: null });
      const hosts = [];
      for (const p of this.peers.values())
        if (p.id !== id && p.data)
          hosts.push(this.listing(p));
      this.send(ws, { t: "welcome", ip: a.ip || "", region });
      this.send(ws, { t: "list", hosts });
      return;
    }

    if (!a.id)
      return;
    const me = this.peers.get(a.id);
    if (!me || me.ws !== ws)
      return;

    if (m.t === "pub") {
      const data = {};
      let size = 0;
      if (m.data && typeof m.data === "object")
        for (const [k, v] of Object.entries(m.data)) {
          const s = String(v);
          size += k.length + s.length;
          data[String(k).slice(0, 32)] = s;
        }
      if (size > 512 * 1024)
        return; // a room list and a Studio catalog are a few KB
      me.data = data;
      this.broadcast({ t: "host", ...this.listing(me) }, ws);
      return;
    }

    if (m.t === "sig") {
      const to = String(m.to || "");
      const p = this.peers.get(to);
      if (!p) {
        this.send(ws, { t: "nopeer", id: to });
        return;
      }
      const body = m.body && typeof m.body === "object" ? m.body : {};
      if (JSON.stringify(body).length > 4096)
        return;
      this.send(p.ws, { t: "sig", from: a.id, ip: me.ip, body });
      return;
    }
  }

  gone(ws) {
    const a = ws.deserializeAttachment() || {};
    if (!a.id)
      return;
    const p = this.peers.get(a.id);
    if (p && p.ws === ws) {
      this.peers.delete(a.id);
      this.broadcast({ t: "gone", id: a.id });
    }
  }

  async webSocketClose(ws, code, reason, wasClean) {
    this.gone(ws);
    try { ws.close(1000, "bye"); } catch (e) { }
  }

  async webSocketError(ws, error) {
    this.gone(ws);
  }
}

// The match packets of players near each other with no direct link between them (Region.cs in the bridge). It keeps nothing:
//   client: {"t":"hello","id","secret"} -> {"t":"welcome"} or closed
//   {"t":"with","to","relay":<ms>,"main":<ms>,"ack":bool}: passed on with "from" instead of "to" ({"t":"nopeer","id"} when they
//     aren't here): both tell how far this relay and the lobby are from them, and use the nearer one
//   binary [to: u64 LE][packet] -> [from: u64 LE][packet]; {"t":"gone","id"} when somebody leaves
export class Relay {
  constructor(ctx, env) {
    this.ctx = ctx;
    this.env = env;
    this.peers = new Map(); // id -> ws
    for (const ws of ctx.getWebSockets()) {
      const a = ws.deserializeAttachment();
      if (a && a.id)
        this.peers.set(a.id, ws);
    }
    ctx.setWebSocketAutoResponse(new WebSocketRequestResponsePair("ping", "pong"));
  }

  async fetch(req) {
    const [client, server] = Object.values(new WebSocketPair());
    this.ctx.acceptWebSocket(server);
    return new Response(null, { status: 101, webSocket: client });
  }

  send(ws, obj) {
    try { ws.send(JSON.stringify(obj)); } catch (e) { }
  }

  async webSocketMessage(ws, msg) {
    const a = ws.deserializeAttachment() || {};
    if (typeof msg !== "string") {
      const buf = new Uint8Array(msg);
      if (!a.id || buf.length < 9 || buf.length > 1300)
        return;
      const view = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
      const to = view.getBigUint64(0, true).toString();
      const p = this.peers.get(to);
      if (!p) {
        this.send(ws, { t: "nopeer", id: to });
        return;
      }
      view.setBigUint64(0, BigInt(a.id), true);
      try { p.send(buf); } catch (e) { }
      return;
    }
    let m;
    try { m = JSON.parse(msg); } catch (e) { return; }
    if (!m)
      return;
    if (m.t === "hello" && !a.id) {
      const id = String(m.id || ""), secret = String(m.secret || "");
      let ok = U64.test(id) && secret.length >= 32 && secret.length <= 128;
      if (ok) {
        const r = await this.env.LOBBY.get(this.env.LOBBY.idFromName("main"))
          .fetch("https://lobby/check", { method: "POST", body: JSON.stringify({ id, hash: await sha256(secret) }) });
        ok = r.status === 204;
      }
      if (!ok) {
        ws.close(4003, "not this PC's id");
        return;
      }
      const old = this.peers.get(id);
      ws.serializeAttachment({ id });
      this.peers.set(id, ws);
      if (old && old !== ws)
        try { old.close(4004, "replaced"); } catch (e) { }
      this.send(ws, { t: "welcome" });
      return;
    }
    if (m.t === "with" && a.id) {
      const to = String(m.to || "");
      const p = this.peers.get(to);
      if (p)
        this.send(p, { t: "with", from: a.id, relay: +m.relay || 0, main: +m.main || 0, ack: !!m.ack });
      else
        this.send(ws, { t: "nopeer", id: to });
    }
  }

  gone(ws) {
    const a = ws.deserializeAttachment() || {};
    if (!a.id || this.peers.get(a.id) !== ws)
      return;
    this.peers.delete(a.id);
    for (const p of this.peers.values())
      this.send(p, { t: "gone", id: a.id });
  }

  async webSocketClose(ws, code, reason, wasClean) {
    this.gone(ws);
    try { ws.close(1000, "bye"); } catch (e) { }
  }

  async webSocketError(ws, error) {
    this.gone(ws);
  }
}
