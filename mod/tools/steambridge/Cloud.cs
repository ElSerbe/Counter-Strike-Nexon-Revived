// Online play without Steam: the online lobby on Cloudflare (mod/tools/lobby-worker/worker.js) and direct UDP links.
//  - One WebSocket to the lobby: this PC's id is proved with a secret kept in Data/CloudIdentity.json; this PC's rooms are
//    published there, the other players' come pushed back; reliable messages (the game's TCP connections, profiles,
//    Studio maps) go through the lobby's relay.
//  - Direct links for the match traffic: one UDP socket (IPv4 + IPv6), its public address from STUN (Cloudflare's and
//    Google's public servers), addresses swapped through the lobby ("sig"), then both PCs send probes to each other's
//    addresses at once (UDP hole punching). When no probe gets through (both behind strict NATs), the match traffic
//    goes through the relay too, or through one near both players (Region.cs).
// Direct packets: ['C']['Z'][kind u8][link key u64 LE][payload]; kind 1 probe, 2 probe answer, 3 data, 4 keep-alive. The
// link key is both PCs' random link tokens XORed: only the two PCs know it (the tokens went through the lobby over TLS).
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Net.WebSockets;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Web.Script.Serialization;

namespace SteamBridge
{
    class CloudHost
    {
        public ulong ID;
        public string Name = "", Version = "", Region = "";
        public Dictionary<string, string> Data = new Dictionary<string, string>();
    }

    class CloudNet
    {
        // 2 (v1.1.53): no PING through the relay, two direct-link tries per listed host. The lobby refuses 1: those bridges
        // used up its free daily messages within hours.
        public const int Proto = 2;
        const int MaxDirect = 1200;

        readonly string url;
        public readonly ulong MyID;
        readonly string secret;
        readonly string version;
        readonly Action<string> log, detail;
        readonly JavaScriptSerializer json = new JavaScriptSerializer { MaxJsonLength = int.MaxValue };

        // messages from other PCs (relay and direct), for the bridge's loop
        public readonly ConcurrentQueue<Tuple<ulong, byte[]>> Inbox = new ConcurrentQueue<Tuple<ulong, byte[]>>();

        // the other players online who publish (the room list); Changed counts the changes
        readonly object hostLock = new object();
        readonly Dictionary<ulong, CloudHost> hosts = new Dictionary<ulong, CloudHost>();
        public int Changed;
        public volatile bool Connected;
        public string Denied; // why the lobby refused this PC, when it did

        public CloudNet(string url, ulong myID, string secret, string version, Action<string> log, Action<string> detail)
        {
            this.url = url;
            MyID = myID;
            this.secret = secret;
            this.version = version;
            this.log = log;
            this.detail = detail;
        }

        // ------------------------------------------------------------ this PC's id
        // Players without Steam get a random id with the top byte 0x02: never a Steam ID (individual Steam IDs start 0x0110)
        // a new id for this PC (another PC on the LAN had the same one): the old file is kept as CloudIdentity.old.json
        public static void NewIdentity(string dataDir, Action<string> log)
        {
            var path = Path.Combine(dataDir, "CloudIdentity.json");
            try
            {
                if (File.Exists(path))
                    File.Copy(path, Path.Combine(dataDir, "CloudIdentity.old.json"), true);
                File.Delete(path);
            }
            catch (Exception ex) { log("Couldn't replace the id: " + ex.Message); }
        }

        public static void LoadIdentity(string dataDir, ulong steamID, out ulong id, out string secret, Action<string> log)
        {
            var path = Path.Combine(dataDir, "CloudIdentity.json");
            var js = new JavaScriptSerializer();
            ulong saved = 0;
            secret = null;
            try
            {
                if (File.Exists(path))
                {
                    var d = js.Deserialize<Dictionary<string, object>>(File.ReadAllText(path));
                    ulong.TryParse(d.TryGetValue("id", out var i) ? i?.ToString() : "", out saved);
                    secret = d.TryGetValue("secret", out var s) ? s?.ToString() : null;
                }
            }
            catch { }
            if (saved == 0 || string.IsNullOrEmpty(secret) || secret.Length < 32)
            {
                if (saved == 0)
                    saved = (RandomU64() & 0x00FFFFFFFFFFFFFFUL) | 0x0200000000000000UL;
                if (string.IsNullOrEmpty(secret) || secret.Length < 32)
                    secret = RandomHex(32);
                try
                {
                    File.WriteAllText(path, js.Serialize(new Dictionary<string, object> {
                        { "id", saved.ToString() }, { "secret", secret },
                        { "note", "This PC's id in the online lobby (used when Steam isn't open) and the secret that proves it. Keep it private." } }));
                }
                catch (Exception ex) { log("Couldn't save the online id: " + ex.Message); }
            }
            // with Steam open the Steam ID is the id (this PC's server knows it by that), proved by the same secret
            id = steamID != 0 ? steamID : saved;
        }

        static string RandomHex(int bytes)
        {
            var b = new byte[bytes];
            using (var rng = RandomNumberGenerator.Create())
                rng.GetBytes(b);
            return BitConverter.ToString(b).Replace("-", "").ToLowerInvariant();
        }

        static ulong RandomU64()
        {
            var b = new byte[8];
            using (var rng = RandomNumberGenerator.Create())
                rng.GetBytes(b);
            return BitConverter.ToUInt64(b, 0) | 1;
        }

        // ------------------------------------------------------------ the lobby connection
        ClientWebSocket ws;
        readonly BlockingCollection<Tuple<byte[], bool>> sendQueue = new BlockingCollection<Tuple<byte[], bool>>(); // (bytes, text?)
        Func<bool> keepRunning;
        Dictionary<string, string> published; // what this PC publishes (re-sent after a reconnect or "repub")
        string publishedText;

        public void Start(Func<bool> keepRunning)
        {
            this.keepRunning = keepRunning;
            try
            {
                ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
                ServicePointManager.UseNagleAlgorithm = false; // (small match packets would wait for the answer to the one before)
            }
            catch { }
            if (!NoDirect)
                OpenUdp();
            new Thread(ConnectLoop) { IsBackground = true, Name = "cloud" }.Start();
            new Thread(SendLoop) { IsBackground = true, Name = "cloud-send" }.Start();
            new Thread(TickLoop) { IsBackground = true, Name = "cloud-tick" }.Start();
        }

        void ConnectLoop()
        {
            int wait = 5;
            bool everConnected = false;
            while (keepRunning())
            {
                var started = DateTime.UtcNow;
                try
                {
                    var c = new ClientWebSocket();
                    c.Options.KeepAliveInterval = TimeSpan.FromSeconds(20);
                    c.ConnectAsync(new Uri(url), CancellationToken.None).GetAwaiter().GetResult();
                    ws = c;
                    lobbyPing.Restart();
                    QueueText(json.Serialize(new Dictionary<string, object> {
                        { "t", "hello" }, { "id", MyID.ToString() }, { "secret", secret }, { "name", MyName ?? "" }, { "ver", version }, { "proto", Proto } }));
                    ReceiveLoop(c);
                }
                catch (Exception ex)
                {
                    if (!everConnected && wait == 5)
                        log("Online lobby: couldn't connect (" + (ex.InnerException ?? ex).Message + "). Trying again in the background.");
                    else
                        detail("Online lobby: " + (ex.InnerException ?? ex).Message);
                }
                bool was = Connected;
                Connected = false;
                ws = null;
                lock (hostLock)
                {
                    if (hosts.Count > 0)
                    {
                        hosts.Clear();
                        Changed++;
                    }
                }
                if (was)
                {
                    everConnected = true;
                    log("Online lobby: connection lost, connecting again.");
                }
                if (Denied != null)
                    wait = 300; // refused (another PC uses this id, an old protocol): try again rarely
                else if ((DateTime.UtcNow - started).TotalSeconds > 60)
                    wait = 5;
                else
                    wait = Math.Min(wait * 2, 60);
                for (int i = 0; i < wait * 10 && keepRunning(); i++)
                    Thread.Sleep(100);
            }
            try { ws?.CloseAsync(WebSocketCloseStatus.NormalClosure, "bye", CancellationToken.None).Wait(1000); } catch { }
        }

        void ReceiveLoop(ClientWebSocket c)
        {
            var buf = new byte[65536];
            var msg = new MemoryStream();
            while (keepRunning() && c.State == WebSocketState.Open)
            {
                var r = c.ReceiveAsync(new ArraySegment<byte>(buf), CancellationToken.None).GetAwaiter().GetResult();
                if (r.MessageType == WebSocketMessageType.Close)
                {
                    if (c.CloseStatus.HasValue && (int)c.CloseStatus.Value >= 4000)
                        detail("Online lobby closed the connection: " + c.CloseStatusDescription);
                    return;
                }
                msg.Write(buf, 0, r.Count);
                if (!r.EndOfMessage)
                    continue;
                var data = msg.ToArray();
                msg.SetLength(0);
                if (r.MessageType == WebSocketMessageType.Binary)
                {
                    if (data.Length > 8)
                    {
                        ulong from = BitConverter.ToUInt64(data, 0);
                        var m = new byte[data.Length - 8];
                        Buffer.BlockCopy(data, 8, m, 0, m.Length);
                        relayIn++;
                        Inbox.Enqueue(Tuple.Create(from, m));
                        Wake?.Set();
                    }
                    continue;
                }
                var text = Encoding.UTF8.GetString(data);
                if (text == "pong")
                {
                    lobbyPing.Answer();
                    continue;
                }
                try { HandleText(text); }
                catch (Exception ex) { log("Online lobby: bad message (" + ex.Message + ")"); }
            }
        }

        void HandleText(string text)
        {
            var m = json.Deserialize<Dictionary<string, object>>(text);
            string t = m.TryGetValue("t", out var tv) ? tv?.ToString() : "";
            switch (t)
            {
                case "welcome":
                    Connected = true;
                    Denied = null;
                    myRegion = m.TryGetValue("region", out var reg) ? reg?.ToString() ?? "" : "";
                    PublicIP = m.TryGetValue("ip", out var ip) ? ip?.ToString() ?? "" : "";
                    log("Online lobby: connected as " + MyID + ". Rooms of players without Steam show up too.");
                    if (published != null)
                        QueuePub(true);
                    break;
                case "denied":
                    Denied = m.TryGetValue("why", out var why) ? why?.ToString() : "refused";
                    log("Online lobby refused this PC: " + Denied);
                    break;
                case "list":
                    lock (hostLock)
                    {
                        hosts.Clear();
                        if (m["hosts"] is System.Collections.IEnumerable list)
                            foreach (Dictionary<string, object> h in list)
                                AddHost(h);
                        Changed++;
                    }
                    break;
                case "host":
                    lock (hostLock)
                    {
                        AddHost(m);
                        Changed++;
                    }
                    break;
                case "gone":
                    if (ulong.TryParse(m["id"]?.ToString(), out ulong gone))
                        lock (hostLock)
                        {
                            hosts.Remove(gone);
                            Changed++;
                        }
                    break;
                case "repub":
                    QueuePub(true);
                    break;
                case "sig":
                    if (ulong.TryParse(m["from"]?.ToString(), out ulong from) && m["body"] is Dictionary<string, object> body)
                        OnSignal(from, m.TryGetValue("ip", out var sip) ? sip?.ToString() : "", body);
                    break;
                case "nopeer":
                    detail("Online lobby: player " + m["id"] + " isn't connected");
                    break;
            }
        }

        void AddHost(Dictionary<string, object> h)
        {
            if (!ulong.TryParse(h["id"]?.ToString(), out ulong id) || id == MyID)
                return;
            var host = new CloudHost { ID = id, Name = h["name"]?.ToString() ?? "", Version = h["ver"]?.ToString() ?? "" };
            host.Region = h.TryGetValue("region", out var reg) ? reg?.ToString() ?? "" : "";
            if (h.TryGetValue("data", out var d) && d is Dictionary<string, object> data)
                foreach (var kv in data)
                    host.Data[kv.Key] = kv.Value?.ToString() ?? "";
            hosts[id] = host;
        }

        public List<CloudHost> Hosts()
        {
            lock (hostLock)
                return hosts.Values.ToList();
        }

        public string MyName;
        public bool NoDirect; // --no-direct: everything through the relay (tests)

        // what this PC publishes in the lobby (sent when it changes)
        public void Publish(Dictionary<string, string> data)
        {
            var text = json.Serialize(data);
            if (text == publishedText)
                return;
            published = new Dictionary<string, string>(data);
            publishedText = text;
            QueuePub(false);
        }

        void QueuePub(bool force)
        {
            if (!Connected || published == null)
                return;
            QueueText(json.Serialize(new Dictionary<string, object> { { "t", "pub" }, { "data", published } }));
        }

        void QueueText(string text) => sendQueue.Add(Tuple.Create(Encoding.UTF8.GetBytes(text), true));

        void SendLoop()
        {
            var nextPing = DateTime.UtcNow.AddSeconds(30);
            while (true)
            {
                if (!sendQueue.TryTake(out var item, 1000))
                {
                    if (DateTime.UtcNow >= nextPing && Connected)
                    {
                        nextPing = DateTime.UtcNow.AddSeconds(30);
                        QueueText("ping");
                    }
                    continue;
                }
                var c = ws;
                if (c == null || c.State != WebSocketState.Open)
                    continue; // dropped: the bridge's messages are re-sent by their own timeouts
                try
                {
                    if (item.Item2 && item.Item1.Length == 4)
                        lobbyPing.Sent(); // "ping"
                    c.SendAsync(new ArraySegment<byte>(item.Item1), item.Item2 ? WebSocketMessageType.Text : WebSocketMessageType.Binary, true, CancellationToken.None).GetAwaiter().GetResult();
                }
                catch (Exception ex) { detail("Online lobby: send failed (" + ex.Message + ")"); }
            }
        }

        // ------------------------------------------------------------ sending to another PC
        long relayOut, relayIn, directOut, directIn, relayDropped;

        // reliable: through the relay (ordered, never lost while connected). Otherwise straight to their PC when a direct
        // link is open, else through the relay too (dropped when the relay backs up: match packets are useless late)
        public bool Send(ulong peer, byte[] msg, bool reliable)
        {
            if (!reliable && msg.Length <= MaxDirect)
            {
                Link l;
                lock (links)
                    links.TryGetValue(peer, out l);
                if (l != null && l.Confirmed && l.Remote != null)
                {
                    SendDirect(l, 3, msg, msg.Length);
                    l.LastMatchOut = DateTime.UtcNow;
                    directOut++;
                    return true;
                }
                RegionRelay near;
                lock (relays)
                    nearRelay.TryGetValue(peer, out near);
                if (near != null && near.Send(peer, msg))
                {
                    nearOut++;
                    return true;
                }
                if (sendQueue.Count > 500)
                {
                    relayDropped++;
                    return false;
                }
            }
            if (!Connected)
                return false;
            var b = new byte[8 + msg.Length];
            BitConverter.GetBytes(peer).CopyTo(b, 0);
            Buffer.BlockCopy(msg, 0, b, 8, msg.Length);
            sendQueue.Add(Tuple.Create(b, false));
            relayOut++;
            return true;
        }

        public AutoResetEvent Wake; // a message came in: the bridge's loop looks at once

        // a match packet for somebody who's reached through Steam, straight to their PC. False: no direct link
        public bool SendDirectOnly(ulong peer, byte[] msg)
        {
            Link l;
            lock (links)
                links.TryGetValue(peer, out l);
            if (l == null || msg.Length > MaxDirect || !l.Confirmed || l.Remote == null)
                return false;
            SendDirect(l, 3, msg, msg.Length);
            l.LastMatchOut = DateTime.UtcNow;
            directOut++;
            return true;
        }

        // a match with this PC is being played, called again and again: a direct link is tried at once and then every minute while
        // there's none (what the room list's tries left could be minutes of waiting), and measured when there is
        public void Playing(ulong peer, bool relayed)
        {
            var now = DateTime.UtcNow;
            bool direct;
            lock (links)
            {
                if (!links.TryGetValue(peer, out var l))
                    links[peer] = l = new Link { Peer = peer };
                if (now > l.PlayingUntil)
                    l.PlayingSince = now;
                // (a direct link gets a few seconds to open first)
                direct = l.Confirmed || (now - l.PlayingSince).TotalSeconds < 5;
                if (now > l.PlayingUntil && now >= l.PunchUntil)
                    l.NextOffer = now;
                else if (l.NextOffer > now.AddSeconds(60))
                    l.NextOffer = now.AddSeconds(60);
                l.PlayingUntil = now.AddSeconds(15);
            }
            Want(peer);
            if (relayed && !direct)
                WantNear(peer);
        }

        // ------------------------------------------------------------ a relay near both players (Region.cs)
        readonly PingTimes lobbyPing = new PingTimes();
        volatile string myRegion = ""; // this PC's part of the world; "" = a lobby without relays
        readonly Dictionary<string, RegionRelay> relays = new Dictionary<string, RegionRelay>();
        readonly Dictionary<ulong, RegionRelay> nearRelay = new Dictionary<ulong, RegionRelay>();
        DateTime nextLobbyPing;
        long nearOut, nearIn;

        void WantNear(ulong peer)
        {
            string theirs;
            lock (hostLock)
                theirs = hosts.TryGetValue(peer, out var h) ? h.Region : "";
            if (!Connected || myRegion == "" || theirs == "" || !url.EndsWith("/ws"))
                return;
            var now = DateTime.UtcNow;
            if (lobbyPing.Count < 3 && now >= nextLobbyPing)
            {
                nextLobbyPing = now.AddMilliseconds(300);
                QueueText("ping");
            }
            string region = MyID < peer ? myRegion : theirs;
            RegionRelay r;
            lock (relays)
            {
                if (!relays.TryGetValue(region, out r))
                    relays[region] = r = new RegionRelay(url.Substring(0, url.Length - 3) + "/relay/" + region, region, MyID.ToString(), secret, lobbyPing,
                        (from, m) =>
                        {
                            nearIn++;
                            Inbox.Enqueue(Tuple.Create(from, m));
                            Wake?.Set();
                        }, id => NameOf(id), log, detail);
                nearRelay[peer] = r;
            }
            r.Want(peer);
        }

        // the direct link went quiet: match packets go through Steam as well, until it's known which way works (the game passes over
        // the second copy of a packet)
        public bool DirectQuiet(ulong peer)
        {
            lock (links)
                return !links.TryGetValue(peer, out var l) || l.Meter.Quiet;
        }

        // the direct link's round trip and losses (PathMeter.Score); -1 without one, or when their version doesn't answer
        public double DirectScore(ulong peer)
        {
            lock (links)
                return links.TryGetValue(peer, out var l) && l.Confirmed ? l.Meter.Score : -1;
        }

        public string Route(ulong peer)
        {
            Link l;
            lock (links)
                links.TryGetValue(peer, out l);
            if (l != null && l.Confirmed)
                return "direct";
            if (!Connected)
                return "";
            return l != null && DateTime.UtcNow < l.PunchUntil ? "connecting" : "relay";
        }

        public string State(ulong peer, string name)
        {
            Link l;
            lock (links)
                links.TryGetValue(peer, out l);
            string how = l != null && l.Confirmed ? "direct (" + Kind(l.Remote) + ")" :
                !Connected ? "the online lobby isn't connected" :
                l != null && DateTime.UtcNow < l.PunchUntil ? "through the online lobby's relay (a direct link is being tried)" :
                "through the online lobby's relay";
            RegionRelay near;
            lock (relays)
                nearRelay.TryGetValue(peer, out near);
            if (near != null && near.Uses(peer) && !(l != null && l.Confirmed))
                how += " (match packets: the relay near you, " + near.Region + ")";
            return "Online connection to " + name + ": " + how + ", " + sendQueue.Count + " messages waiting to be sent from this PC";
        }

        public string Totals() => "online: " + directOut + " direct packets sent, " + directIn + " received; " + relayOut + " relay messages sent, " +
            relayIn + " received; " + nearOut + " by a relay near you sent, " + nearIn + " received; " + relayDropped + " match packets dropped (relay backed up)";

        // ------------------------------------------------------------ direct links (UDP hole punching)
        class Link
        {
            public ulong Peer;
            public ulong MyTok = RandomU64(), TheirTok, Key;
            public List<IPEndPoint> Cands = new List<IPEndPoint>();
            public IPEndPoint Remote;
            public bool Confirmed;
            public DateTime PunchUntil, NextProbe, LastRecv, LastKeepAlive, NextOffer, WantedUntil;
            public DateTime LastMatchOut, LastMatchIn, NextPing; // match packets over this link, and the asking when it goes quiet
            public int Tries, Pings;
            public bool LostLogged, QuietLogged;
            public DateTime PlayingSince, PlayingUntil, NextEcho; // in a match with them: the link's round trip is measured (MatchPath.cs)
            public readonly PathMeter Meter = new PathMeter();
        }
        const double QuietAfter = 2; // seconds
        readonly Dictionary<ulong, Link> links = new Dictionary<ulong, Link>();
        readonly Dictionary<ulong, Link> byKey = new Dictionary<ulong, Link>();
        public Func<ulong, string> NameOf = id => id.ToString();

        Socket udp;
        int udpPort;
        DateTime udpOpened;
        public string PublicIP = "";
        IPEndPoint stunMapped;
        DateTime nextStun = DateTime.MinValue;
        readonly Dictionary<string, IPEndPoint> stunServers = new Dictionary<string, IPEndPoint>();
        byte[] stunTx;

        void OpenUdp()
        {
            try
            {
                try
                {
                    udp = new Socket(AddressFamily.InterNetworkV6, SocketType.Dgram, ProtocolType.Udp) { DualMode = true };
                    udp.Bind(new IPEndPoint(IPAddress.IPv6Any, 0));
                }
                catch
                {
                    udp = new Socket(AddressFamily.InterNetwork, SocketType.Dgram, ProtocolType.Udp);
                    udp.Bind(new IPEndPoint(IPAddress.Any, 0));
                }
                try { udp.IOControl(-1744830452, new byte[] { 0 }, null); } catch { } // SIO_UDP_CONNRESET off
                udpPort = ((IPEndPoint)udp.LocalEndPoint).Port;
                udpOpened = DateTime.UtcNow;
                new Thread(UdpReceiveLoop) { IsBackground = true, Name = "cloud-udp" }.Start();
                new Thread(AddressLoop) { IsBackground = true, Name = "cloud-addresses" }.Start();
                detail("Direct links: UDP port " + udpPort);
            }
            catch (Exception ex)
            {
                udp = null;
                log("Direct links are off this session (no UDP socket: " + ex.Message + "): match traffic goes through the online lobby's relay.");
            }
        }

        bool V6 => udp != null && udp.AddressFamily == AddressFamily.InterNetworkV6;

        static IPAddress Norm(IPAddress a) => a.IsIPv4MappedToIPv6 ? a.MapToIPv4() : a;
        // what kind of address, for the logs (players post their logs in public bug reports: no IP addresses there)
        static string Kind(IPEndPoint e)
        {
            if (e == null)
                return "?";
            var a = e.Address;
            if (IPAddress.IsLoopback(a))
                return "this PC";
            if (a.AddressFamily == AddressFamily.InterNetworkV6)
                return (a.GetAddressBytes()[0] & 0xFE) == 0xFC || a.IsIPv6LinkLocal ? "local network, IPv6" : "internet, IPv6";
            var b = a.GetAddressBytes();
            bool local = b[0] == 10 || (b[0] == 172 && (b[1] & 0xF0) == 16) || (b[0] == 192 && b[1] == 168) || (b[0] == 169 && b[1] == 254);
            bool vpn = (b[0] == 100 && (b[1] & 0xC0) == 64) || b[0] == 26 || b[0] == 25; // CGNAT / Tailscale, Radmin, Hamachi
            return local ? "local network" : vpn ? "VPN or carrier network" : "internet";
        }
        static string Kinds(IEnumerable<IPEndPoint> list) => string.Join(", ", list.GroupBy(Kind).Select(g => g.Count() + " " + g.Key));

        static string Show(IPEndPoint e) => e == null ? "?" : (e.Address.AddressFamily == AddressFamily.InterNetworkV6 ? "[" + e.Address + "]" : e.Address.ToString()) + ":" + e.Port;

        void SendTo(byte[] b, int n, IPEndPoint to)
        {
            if (udp == null)
                return;
            try
            {
                var addr = to.Address;
                if (V6 && addr.AddressFamily == AddressFamily.InterNetwork)
                    addr = addr.MapToIPv6();
                else if (!V6 && addr.AddressFamily == AddressFamily.InterNetworkV6)
                {
                    if (!addr.IsIPv4MappedToIPv6)
                        return;
                    addr = addr.MapToIPv4();
                }
                udp.SendTo(b, n, SocketFlags.None, new IPEndPoint(addr, to.Port));
            }
            catch { }
        }

        void SendDirect(Link l, byte kind, byte[] payload, int n, IPEndPoint to = null)
        {
            var b = new byte[11 + n];
            b[0] = (byte)'C';
            b[1] = (byte)'Z';
            b[2] = kind;
            BitConverter.GetBytes(l.Key).CopyTo(b, 3);
            if (n > 0)
                Buffer.BlockCopy(payload, 0, b, 11, n);
            SendTo(b, b.Length, to ?? l.Remote);
        }

        void UdpReceiveLoop()
        {
            var buf = new byte[65536];
            while (true)
            {
                EndPoint from = V6 ? new IPEndPoint(IPAddress.IPv6Any, 0) : new IPEndPoint(IPAddress.Any, 0);
                int n;
                try { n = udp.ReceiveFrom(buf, ref from); }
                catch (ObjectDisposedException) { return; }
                catch (SocketException) { continue; }
                var src = (IPEndPoint)from;
                src = new IPEndPoint(Norm(src.Address), src.Port);
                try
                {
                    if (n >= 20 && buf[0] == 0x01 && buf[1] == 0x01 && buf[4] == 0x21 && buf[5] == 0x12 && buf[6] == 0xA4 && buf[7] == 0x42)
                        OnStun(buf, n);
                    else if (n >= 11 && buf[0] == 'C' && buf[1] == 'Z')
                        OnDirect(buf, n, src);
                }
                catch (Exception ex) { detail("Direct links: bad packet (" + Kind(src) + "): " + ex.Message); }
            }
        }

        void OnDirect(byte[] buf, int n, IPEndPoint src)
        {
            byte kind = buf[2];
            ulong key = BitConverter.ToUInt64(buf, 3);
            Link l;
            lock (links)
            {
                if (!byKey.TryGetValue(key, out l))
                    return;
                bool quiet = (DateTime.UtcNow - l.LastRecv).TotalSeconds > QuietAfter;
                l.LastRecv = DateTime.UtcNow;
                l.LostLogged = false;
                l.Pings = 0;
                if (kind == 3)
                {
                    l.LastMatchIn = l.LastRecv;
                    l.QuietLogged = false;
                }
                // (4, their "still here", is answered too: a PC that didn't want the link itself sent nothing back, and the other one
                // took it for dead every 30 seconds and opened it again, with two messages of the online lobby each time, #446)
                if (kind == 1 || kind == 4)
                    SendDirect(l, 2, null, 0, src);
                else if (kind == 5 && n == 19) // (versions before 2.0.4 don't answer these)
                {
                    var back = new byte[8];
                    Buffer.BlockCopy(buf, 11, back, 0, 8);
                    SendDirect(l, 6, back, 8, src);
                }
                else if (kind == 6 && n == 19)
                    l.Meter.Answer(BitConverter.ToInt64(buf, 11));
                else if (kind == 2 || kind == 3)
                {
                    bool was = l.Confirmed;
                    if (!l.Confirmed || (l.Remote != null && !l.Remote.Equals(src) && (kind == 3 || quiet)))
                        l.Remote = src;
                    l.Confirmed = true;
                    if (!was)
                        log("Direct link to " + NameOf(l.Peer) + " is open (" + Kind(src) + "): match traffic goes straight to their PC.");
                }
            }
            if (kind == 3 && n > 11)
            {
                var m = new byte[n - 11];
                Buffer.BlockCopy(buf, 11, m, 0, m.Length);
                directIn++;
                Inbox.Enqueue(Tuple.Create(l.Peer, m));
                Wake?.Set();
            }
        }

        // the bridge has business with this PC (a host listed, a player in this PC's room, profile mail): try a direct link.
        // A host that's only listed (listedOnly) gets two tries: every offer and answer is a message the online lobby pays
        // for, and a PC whose router changes the port never links, so the retries went on all session long with every host
        // (v1.1.52: the lobby ran out of its free daily messages). A connection or a player in the room keeps trying.
        public void Want(ulong peer, bool listedOnly = false)
        {
            if (udp == null || !Connected)
                return;
            var now = DateTime.UtcNow;
            if (stunMapped == null && (now - udpOpened).TotalSeconds < 4)
                return; // the public address first: an offer without it rarely gets through a NAT
            Link l;
            lock (links)
            {
                if (!links.TryGetValue(peer, out l))
                    links[peer] = l = new Link { Peer = peer };
                l.WantedUntil = now.AddSeconds(90);
                if (l.Confirmed || now < l.NextOffer || (listedOnly && l.Tries >= 2))
                    return;
                // tried and failed: again after 1, 2, 4.. minutes (up to 10)
                l.NextOffer = now.AddSeconds(Math.Min(600, 60 * (1 << Math.Min(l.Tries, 4))));
                l.Tries++;
            }
            Signal(l, "offer");
        }

        void Signal(Link l, string kind)
        {
            var cands = MyCandidates();
            QueueText(json.Serialize(new Dictionary<string, object> {
                { "t", "sig" }, { "to", l.Peer.ToString() },
                { "body", new Dictionary<string, object> { { "k", kind }, { "tok", l.MyTok.ToString() }, { "cand", cands } } } }));
            detail("Direct links: " + kind + " to " + NameOf(l.Peer) + " with " + cands.Count + " addresses");
        }

        void OnSignal(ulong from, string ip, Dictionary<string, object> body)
        {
            string kind = body.TryGetValue("k", out var k) ? k?.ToString() : "";
            if (!ulong.TryParse(body.TryGetValue("tok", out var tk) ? tk?.ToString() : "", out ulong tok) || tok == 0)
                return;
            var cands = new List<IPEndPoint>();
            var ports = new HashSet<int>();
            if (body.TryGetValue("cand", out var cl) && cl is System.Collections.IEnumerable list)
                foreach (var c in list)
                {
                    var e = ParseEndPoint(c?.ToString());
                    if (e != null && cands.Count < 16)
                    {
                        cands.Add(e);
                        ports.Add(e.Port);
                    }
                }
            // the address the lobby saw them connect from, with their ports (a NAT that keeps the port)
            if (IPAddress.TryParse(ip ?? "", out var seen))
                foreach (var p in ports)
                {
                    var e = new IPEndPoint(Norm(seen), p);
                    if (!cands.Any(x => x.Equals(e)))
                        cands.Add(e);
                }
            Link l;
            bool answer;
            lock (links)
            {
                if (!links.TryGetValue(from, out l))
                    links[from] = l = new Link { Peer = from };
                if (l.TheirTok != tok)
                {
                    if (l.Key != 0)
                        byKey.Remove(l.Key);
                    l.TheirTok = tok;
                    l.Key = l.MyTok ^ tok;
                    byKey[l.Key] = l;
                    l.Confirmed = false;
                    l.Remote = null;
                }
                l.Cands = cands;
                l.PunchUntil = DateTime.UtcNow.AddSeconds(15);
                l.NextProbe = DateTime.MinValue;
                answer = kind == "offer";
            }
            detail("Direct links: " + kind + " from " + NameOf(from) + ": " + Kinds(cands));
            if (answer)
                Signal(l, "answer");
        }

        static IPEndPoint ParseEndPoint(string s)
        {
            if (string.IsNullOrEmpty(s))
                return null;
            int colon = s.LastIndexOf(':');
            if (colon <= 0 || !int.TryParse(s.Substring(colon + 1), out int port) || port <= 0 || port > 65535)
                return null;
            var host = s.Substring(0, colon).Trim('[', ']');
            if (!IPAddress.TryParse(host, out var a))
                return null;
            return new IPEndPoint(Norm(a), port);
        }

        // this PC's addresses for a direct link: the public one (STUN) and the network cards' (cached: listing the network
        // cards took 1-2 s on a player's PC, and done for each of 40 hosts it froze the bridge for a minute in v1.1.49)
        volatile List<string> localAddresses = new List<string>();
        List<string> MyCandidates()
        {
            var list = new List<string>();
            if (udp == null)
                return list;
            if (stunMapped != null)
                list.Add(Show(stunMapped));
            foreach (var a in localAddresses)
                if (!list.Contains(a))
                    list.Add(a);
            return list.Take(12).ToList();
        }

        void AddressLoop()
        {
            while (keepRunning())
            {
                var watch = System.Diagnostics.Stopwatch.StartNew();
                localAddresses = LocalAddresses();
                if (watch.Elapsed.TotalSeconds >= 3)
                    detail("Direct links: listing this PC's network cards took " + watch.Elapsed.TotalSeconds.ToString("0.0") + " s");
                for (int i = 0; i < 600 && keepRunning(); i++)
                    Thread.Sleep(100);
            }
        }

        List<string> LocalAddresses()
        {
            var list = new List<string>();
            if (udp == null)
                return list;
            try
            {
                foreach (var ni in NetworkInterface.GetAllNetworkInterfaces())
                {
                    if (ni.OperationalStatus != OperationalStatus.Up || ni.NetworkInterfaceType == NetworkInterfaceType.Loopback)
                        continue;
                    foreach (var ua in ni.GetIPProperties().UnicastAddresses)
                    {
                        var a = ua.Address;
                        if (a.AddressFamily == AddressFamily.InterNetwork)
                        {
                            if (a.ToString().StartsWith("169.254."))
                                continue;
                        }
                        else if (a.AddressFamily == AddressFamily.InterNetworkV6)
                        {
                            // global IPv6 only (2000::/3): IPv6 usually needs no NAT at all
                            if (!V6 || a.IsIPv6LinkLocal || a.IsIPv6SiteLocal || (a.GetAddressBytes()[0] & 0xE0) != 0x20)
                                continue;
                        }
                        else
                            continue;
                        var s = Show(new IPEndPoint(a, udpPort));
                        if (!list.Contains(s))
                            list.Add(s);
                    }
                }
            }
            catch { }
            return list.Take(12).ToList();
        }

        // ------------------------------------------------------------ STUN (this PC's public address)
        void Stun()
        {
            if (udp == null)
                return;
            if (stunServers.Count == 0)
                foreach (var name in new[] { "stun.cloudflare.com:3478", "stun.l.google.com:19302" })
                {
                    try
                    {
                        var parts = name.Split(':');
                        var addr = Dns.GetHostAddresses(parts[0]).FirstOrDefault(a => a.AddressFamily == AddressFamily.InterNetwork);
                        if (addr != null)
                            stunServers[name] = new IPEndPoint(addr, int.Parse(parts[1]));
                    }
                    catch (Exception ex) { detail("STUN: " + name + ": " + ex.Message); }
                }
            stunTx = new byte[12];
            using (var rng = RandomNumberGenerator.Create())
                rng.GetBytes(stunTx);
            var req = new byte[20];
            req[1] = 0x01; // Binding Request, no attributes
            req[4] = 0x21; req[5] = 0x12; req[6] = 0xA4; req[7] = 0x42;
            Buffer.BlockCopy(stunTx, 0, req, 8, 12);
            foreach (var s in stunServers.Values)
                SendTo(req, req.Length, s);
        }

        void OnStun(byte[] b, int n)
        {
            if (stunTx == null)
                return;
            for (int i = 0; i < 12; i++)
                if (b[8 + i] != stunTx[i])
                    return;
            int len = (b[2] << 8) | b[3];
            int at = 20;
            IPEndPoint found = null;
            while (at + 4 <= Math.Min(n, 20 + len))
            {
                int type = (b[at] << 8) | b[at + 1], alen = (b[at + 2] << 8) | b[at + 3];
                int v = at + 4;
                if (v + alen > n)
                    break;
                if ((type == 0x0020 || type == 0x0001) && alen >= 8 && b[v + 1] == 0x01)
                {
                    int port = (b[v + 2] << 8) | b[v + 3];
                    var ipb = new byte[] { b[v + 4], b[v + 5], b[v + 6], b[v + 7] };
                    if (type == 0x0020)
                    {
                        port ^= 0x2112;
                        ipb[0] ^= 0x21; ipb[1] ^= 0x12; ipb[2] ^= 0xA4; ipb[3] ^= 0x42;
                    }
                    found = new IPEndPoint(new IPAddress(ipb), port);
                    if (type == 0x0020)
                        break;
                }
                at = v + ((alen + 3) & ~3);
            }
            if (found == null)
                return;
            if (stunMapped == null || !stunMapped.Equals(found))
                log("Direct links: this PC's public address for match traffic is ready" + (found.Port == udpPort ? "" : " (the router changes the port)") + ".");
            stunMapped = found;
        }

        // ------------------------------------------------------------ probes, keep-alives
        void TickLoop()
        {
            while (keepRunning())
            {
                try { Tick(); }
                catch (Exception ex) { detail("Direct links: " + ex.Message); }
                Thread.Sleep(50);
            }
        }

        void Tick()
        {
            var now = DateTime.UtcNow;
            if (udp != null && now >= nextStun)
            {
                nextStun = now.AddSeconds(stunMapped == null ? ((now - udpOpened).TotalSeconds < 15 ? 1.5 : 10) : 60);
                Stun();
            }
            List<Link> all;
            lock (links)
                all = links.Values.ToList();
            foreach (var l in all)
            {
                if (l.Key == 0)
                    continue;
                if (!l.Confirmed && now < l.PunchUntil && now >= l.NextProbe)
                {
                    l.NextProbe = now.AddMilliseconds(250);
                    foreach (var c in l.Cands)
                        SendDirect(l, 1, null, 0, c);
                }
                if (l.Confirmed && now < l.PlayingUntil && now >= l.NextEcho)
                {
                    l.NextEcho = now.AddMilliseconds(500);
                    SendDirect(l, 5, l.Meter.Next(), 8);
                }
                if (l.Confirmed)
                {
                    // in a match packets come all the time: a link that goes quiet is asked twice a second, and with no answer
                    // the relay takes over at once. (It kept a dead link for 30 seconds, longer than the game waits, #280)
                    bool playing = (now - l.LastMatchOut).TotalSeconds < 2;
                    double silent = (now - l.LastRecv).TotalSeconds;
                    if (playing && silent > QuietAfter && now >= l.NextPing)
                    {
                        l.NextPing = now.AddMilliseconds(500);
                        l.Pings++;
                        foreach (var c in l.Cands.Concat(new[] { l.Remote }).Where(c => c != null).Distinct().ToList())
                            SendDirect(l, 1, null, 0, c);
                    }
                    // (for the reports: the connection is fine and it's their game that stopped)
                    if (playing && !l.QuietLogged && silent < 3 && l.LastMatchIn != default && (now - l.LastMatchIn).TotalSeconds > 8)
                    {
                        l.QuietLogged = true;
                        log(NameOf(l.Peer) + "'s PC answers, but their game has sent nothing for 8 seconds (it's loading, busy or closed).");
                    }
                    if (silent > 30 || (playing && silent > QuietAfter + 5 && l.Pings >= 8))
                    {
                        lock (links)
                        {
                            l.Confirmed = false;
                            l.Remote = null;
                            l.NextOffer = now;
                        }
                        // (a link nobody needs anymore just ends)
                        if (!l.LostLogged && now < l.WantedUntil)
                        {
                            l.LostLogged = true;
                            log("Direct link to " + NameOf(l.Peer) + " stopped answering: match traffic goes through the relay until it opens again.");
                        }
                    }
                    else if ((now - l.LastKeepAlive).TotalSeconds >= 10 && now < l.WantedUntil.AddMinutes(5))
                    {
                        l.LastKeepAlive = now;
                        SendDirect(l, 4, null, 0);
                    }
                }
            }
        }
    }
}
