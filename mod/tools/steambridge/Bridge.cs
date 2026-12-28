// The bridge's work:
//  - hosting: a public Steam lobby (tag csnzor) with this PC's rooms (GET /api/rooms of the local server), refreshed
//    every few seconds; the players who join it get their game connections tunnelled to 127.0.0.1:30002.
//  - joining: the other lobbies' rooms go to Data/RemoteRooms.json with a local port per host (30003+); a connection
//    to that port is tunnelled to the host over Steam P2P (the client's server transfer opens it).
// P2P messages (reliable, channel 0): [type u8][connection u32][data]. OPEN asks the host to connect to its server,
// DATA carries the bytes, CLOSE ends the connection, HELLO keeps the P2P session open, PING [8][seq u32][ticks i64] is
// answered with PONG [9][the same 12 bytes] (the room list's ping, and a Steam connection made before anyone joins).
//  - matches: the room host's game is the match server and the players' games talk to it over UDP. The server gives each
//    game addresses on its own PC's bridge (ServerTransfer::NetworkFor): on a joining PC the host PC's game is
//    127.0.0.1:31000+k*2+portID (k = the tunnel), on the host PC a remote player is 127.0.0.1:33000+slot*2+portID.
//    portID 0 is a game's server port, 1 its client port; GET /api/udp gives this PC's game ports and the remote slots.
//    UDP goes over P2P channel 1: [5][direction: 0 player->host, 1 host->player][host portID][player portID][data].
//
// --loopback: one PC test. This PC's own lobby is listed as another player's, and its tunnel goes straight back to
// this PC's server (no P2P). Usage: CSNZ-SteamBridge.exe --steam-api <game Bin\steam_api.dll> --data <server Data>
//   [--api http://127.0.0.1:30080] [--log <file>] [--loopback] [--verbose]
//  - Studio maps: this PC's published maps go in its lobby too (GET /studio/net/catalog), the other lobbies' maps to
//    Data/StudioNet.json; maps the server asks for (GET /studio/net/outbox) are fetched over P2P from the PCs that have them
//    (STUDIO messages, see the Studio section) and handed to the server (POST /studio/net/result).
//
//  - the online lobby (Cloud.cs, mod/tools/lobby-worker): the same rooms, profiles, Studio maps and match traffic for
//    players without Steam open (and with it: everyone publishes there too, so both kinds of player see each other). A
//    host found in a Steam lobby goes through Steam when this PC has Steam; otherwise through the online lobby: the
//    messages above go through its relay, match packets straight to the other PC when a direct UDP link opens.
//    Without Steam, this PC's id is the random one in Data/CloudIdentity.json.
//
// --verbose (the launcher's "Detailed logs"): every tunnel message and match packet in the log ("detail:" lines, the
// first bytes of each packet), up to 20000 lines, and the UDP totals every 5 s.
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Http;
using System.Net.Sockets;
using System.Text;
using System.Threading;
using System.Web.Script.Serialization;

namespace SteamBridge
{
    partial class Bridge
    {
        const string Tag = "csnzor", Protocol = "1";
        const byte Open = 1, Data = 2, Close = 3, Hello = 4, Udp = 5, Mail = 6, Studio = 7, Ping = 8, Pong = 9;
        const int FirstVirtualRoom = 40000, UnreliableMax = 1200;
        // --port-shift N moves this PC's local ports (two bridges on one PC, for tests)
        public static int ServerPort = 30002, FirstTunnelPort = 30003, LastTunnelPort = 30199, JoinerUdpBase = 31000, HostUdpBase = 33000;
        public static void ShiftPorts(int n)
        {
            ServerPort += n; FirstTunnelPort += n; LastTunnelPort += n; JoinerUdpBase += n; HostUdpBase += n; HomeServerPort += n;
        }

        volatile Steam steam;  // null without Steam (the online lobby or LAN only, or after Steam exited)
        readonly CloudNet cloud; // null without the online lobby
        readonly LanNet lan;     // null without LAN play
        readonly ulong MyID;   // the Steam ID, or the persistent 0x02... id from CloudIdentity.json without Steam
        string MyName;
        enum Transport { Steam, Cloud, Lan }
        // how each other PC is reached (Lan > Steam > Cloud; updated from room listings and incoming traffic)
        readonly ConcurrentDictionary<ulong, Transport> via = new ConcurrentDictionary<ulong, Transport>();
        readonly string dataDir, apiUrl;
        readonly bool loopback;
        readonly Action<string> log;
        readonly JavaScriptSerializer json = new JavaScriptSerializer { MaxJsonLength = int.MaxValue };
        readonly HttpClient http = new HttpClient { Timeout = TimeSpan.FromSeconds(3) };

        ulong myLobby;
        ulong pendingCreate, pendingList;
        string publishedRooms = null;
        bool publishFailLogged;
        int publishedCount = -1; // the room count last logged
        readonly DateTime started = DateTime.Now;

        class Host
        {
            public ulong SteamID, Lobby;
            public string Name;
            public string Version; // their mod's version ("" before v1.1.44, which didn't say)
            public int Port;
            public TcpListener Listener;
            public bool Joined;
            public ulong PendingJoin;
            public DateTime Seen;
            public List<Dictionary<string, object>> Rooms = new List<Dictionary<string, object>>();
            public int LoggedRooms = -1; // the room count last logged (a change is logged)
            public List<object> Maps = new List<object>(); // the Studio maps this player publishes
            public List<object> Have = new List<object>(); // the share codes of the maps their PC fetched (it can pass them on)
            public string Families = ""; // the families made on their PC (JSON array, POST /api/family/presence); "" = none or an older bridge
            public UdpClient[] Udp; // the host PC's game, as this PC's game sees it (31000+k*2+portID)
            // the Steam connection to the host, made as soon as their lobby is listed (Prewarm)
            public DateTime NextPing, LastPong, FirstPing, LastPingSent;
            public bool SilentLogged;
            public double PingMs = -1; // smoothed round trip of PING/PONG, -1 before the first PONG
            public string Route = ""; // "lan", "direct", "relay", "connecting" or "" (LanNet, GetP2PSessionState, CloudNet.Route)
            public bool LinkLogged;
            public Transport Via;      // active transport for this host (Lan > Steam > Cloud)
            public DateTime LanSeen;   // when LAN last saw them
            public DateTime CloudSeen; // when the online lobby last listed them
            public DateTime SteamSeen; // when a Steam lobby last listed them
            public DateTime SteamPong; // the last PONG that came through Steam
            public bool SteamFailed;   // Steam never connected to their PC: the online lobby carries them (SteamOrCloud)
        }

        // a player from another PC on this PC's server: their game, as this PC's game sees it (33000+slot*2+portID)
        class Remote
        {
            public ulong SteamID;
            public int Slot;
            public UdpClient[] Udp;
        }
        readonly Dictionary<ulong, Remote> remotes = new Dictionary<ulong, Remote>();
        volatile int myPort0, myPort1; // this PC's game: server and client ports (its UDP holepunch, /api/udp)
        // where this PC's game really sent its match packets from (by portID): replies go there. A packet from a port the
        // holepunch didn't announce is no longer dropped: it counts as the client port's and the reply goes back to it
        volatile int seenPort0, seenPort1;
        long udpToPeer, udpFromPeer, udpDropped;
        long reportedTo = -1, reportedFrom = -1, reportedDropped = -1;
        DateTime nextUdpReport = DateTime.MinValue;
        int udpNotes;
        void UdpNote(string text)
        {
            if (System.Threading.Interlocked.Increment(ref udpNotes) <= 60)
                log("UDP: " + text);
            else
                Detail("UDP: " + text);
        }

        // --verbose
        public bool Verbose;
        int detailLines;
        void Detail(string text)
        {
            if (!Verbose)
                return;
            int n = System.Threading.Interlocked.Increment(ref detailLines);
            if (n <= 20000)
                log("detail: " + text);
            else if (n == 20001)
                log("detail: 20000 lines written, no more details this session (the UDP totals go on)");
        }
        // the first bytes of a packet: hex, and its first byte as a letter when it is one (the game's holepunch: W, X, Y, `)
        static string Peek(byte[] data, int offset, int n)
        {
            var sb = new StringBuilder();
            if (n > 0 && data[offset] >= 0x20 && data[offset] < 0x7f)
                sb.Append('\'').Append((char)data[offset]).Append("' ");
            for (int i = 0; i < Math.Min(n, 24); i++)
                sb.Append(data[offset + i].ToString("x2"));
            if (n > 24)
                sb.Append("..");
            return sb.ToString();
        }
        readonly HashSet<string> pingNoted = new HashSet<string>(); // whose PING and PONG are in the log already
        static string TypeName(byte type) => type == Open ? "OPEN" : type == Data ? "DATA" : type == Close ? "CLOSE" : type == Hello ? "HELLO" :
            type == Ping ? "PING" : type == Pong ? "PONG" : "type " + type;
        readonly Dictionary<ulong, Host> hosts = new Dictionary<ulong, Host>();

        // a tunnelled TCP connection: on the joining side it was accepted from the game, on the host side it goes to the server
        class Conn
        {
            public ulong Peer;
            public uint Id;
            public TcpClient Tcp;
            public bool Closed;
            // joining side: the game connecting to another player's server (CheckStalled)
            public string HostName;
            public long Received;
            public DateTime SentAt;
            public bool AwaitingReply;
            // host side: what came in while the connection to this PC's server was still being made (null once made)
            public List<byte[]> Pending;
            // joining side: the other server never answered, the game goes to this PC's own server (FallBackHome)
            public volatile bool FallingBack;
            public volatile TcpClient Local;
        }

        // The game connecting to another player's server (the first 32 KB, its login) waits for every answer: when that
        // server stops answering, the game spun in its TLS connect for good (a "frozen" game). After 60 s without an
        // answer the connection is closed and logged, and the game gets a disconnection instead. (25 s until v1.1.40: a
        // friend's Steam connection that delivered after 20-35 s was cut although their server had answered at once.)
        const int StallSeconds = 60;
        void CheckStalled()
        {
            var now = DateTime.UtcNow;
            foreach (var c in conns.Values.ToList())
            {
                if (c.HostName != null && c.AwaitingReply && c.Received == 0 && !c.Closed && (now - c.SentAt).TotalSeconds >= FallbackSeconds)
                {
                    FallBackHome(c);
                    continue;
                }
                if (c.HostName == null || !c.AwaitingReply || c.Received >= 32768 || (now - c.SentAt).TotalSeconds < StallSeconds)
                    continue;
                log(c.HostName + "'s server didn't answer for " + StallSeconds + " s while this PC's game was connecting to it (" +
                    c.Received + " bytes in so far): connection " + c.Id + " closed. " + LinkState(c.Peer) + ". Their PC or the Steam " +
                    "connection to it is stuck; their logs (Logs > Copy the last session's logs) say why.");
                c.Closed = true;
                Send(c.Peer, Close, c.Id, null, 0);
                CloseConn(c);
            }
        }
        // how Steam carries the traffic to another PC: straight or through Steam's relay, and what waits to be sent
        // (read from every thread: the hosts' names are kept apart from the host list, which only the main loop changes)
        readonly ConcurrentDictionary<ulong, string> names = new ConcurrentDictionary<ulong, string>();
        string PeerName(ulong peer) => names.TryGetValue(peer, out var n) && !string.IsNullOrEmpty(n) ? n : peer.ToString();
        string LinkState(ulong peer)
        {
            if (!loopback)
            {
                var t = TransportFor(peer);
                if (t == Transport.Lan && lan != null)
                    return lan.State(peer, PeerName(peer));
                if (t == Transport.Cloud && cloud != null)
                    return cloud.State(peer, PeerName(peer));
            }
            if (loopback || steam == null || !Native.SteamAPI_ISteamNetworking_GetP2PSessionState(steam.Networking, peer, out var s))
                return "Steam connection to " + PeerName(peer) + ": no state";
            string how = s.ConnectionActive != 0 ? (s.UsingRelay != 0 ? "through Steam's relay" : "direct") :
                s.Connecting != 0 ? "still connecting" : "not connected (error " + s.SessionError + ")";
            return "Steam connection to " + PeerName(peer) + ": " + how + ", " + (s.BytesQueuedForSend / 1024) + " KB (" +
                s.PacketsQueuedForSend + " packets) waiting to be sent from this PC";
        }

        // every 2 s: the PCs with open connections or profile mail. Logged when the route changes and when this PC's sending
        // backs up (a friend's PC whose traffic arrived 20-35 s late: was it their upload, the relay, the other side?)
        readonly Dictionary<ulong, string> linkRoute = new Dictionary<ulong, string>();
        readonly Dictionary<ulong, DateTime> linkBacklogLogged = new Dictionary<ulong, DateTime>();
        void WatchLinks()
        {
            if (loopback || steam == null)
                return;
            var peers = new HashSet<ulong>(conns.Values.Where(c => !c.Closed).Select(c => c.Peer));
            foreach (var m in outMail)
                if (m.Sent)
                    peers.Add(m.To);
            var now = DateTime.UtcNow;
            foreach (var peer in peers)
            {
                if (TransportFor(peer) != Transport.Steam)
                    continue;
                if (!Native.SteamAPI_ISteamNetworking_GetP2PSessionState(steam.Networking, peer, out var s) || s.ConnectionActive == 0)
                    continue;
                string route = s.UsingRelay != 0 ? "through Steam's relay" : "direct";
                if (!linkRoute.TryGetValue(peer, out var was) || was != route)
                {
                    linkRoute[peer] = route;
                    log("Steam connection to " + PeerName(peer) + ": " + route);
                }
                if (s.BytesQueuedForSend >= 8192 && (!linkBacklogLogged.TryGetValue(peer, out var at) || (now - at).TotalSeconds >= 20))
                {
                    linkBacklogLogged[peer] = now;
                    log(LinkState(peer) + ": Steam sends this PC's data to them slowly");
                }
            }
        }

        // Every P2P session another PC asks for is accepted at once (P2PSessionRequest_t), as Steam's docs say to. Until
        // v1.1.48 a host accepted only its lobby's members, every 2 s: in the reports a joining PC's profile mail sat 90 s
        // in "still connecting" (Gordon, KD4hri, Hialzys), while the same two PCs connected at once the other way round.
        // Accepting anyone opens nothing new: the lobby is public, anyone could join it to be accepted.
        readonly HashSet<ulong> acceptedLogged = new HashSet<ulong>();
        readonly Dictionary<ulong, DateTime> connectFailLogged = new Dictionary<ulong, DateTime>();
        void RegisterCallbacks()
        {
            if (loopback || steam == null)
                return;
            try
            {
                SteamCallback.Register(Steam.CbP2PSessionRequest, 8, p =>
                {
                    ulong remote = (ulong)System.Runtime.InteropServices.Marshal.ReadInt64(p);
                    Accept(remote);
                    if (acceptedLogged.Add(remote))
                        Detail("Steam: a P2P session from " + PeerName(remote) + " accepted");
                }, log);
                SteamCallback.Register(Steam.CbP2PSessionConnectFail, 16, p =>
                {
                    ulong remote = (ulong)System.Runtime.InteropServices.Marshal.ReadInt64(p);
                    int error = System.Runtime.InteropServices.Marshal.ReadByte(p, 8);
                    var now = DateTime.UtcNow;
                    if (connectFailLogged.TryGetValue(remote, out var at) && (now - at).TotalSeconds < 60)
                        return;
                    connectFailLogged[remote] = now;
                    // a PC this one has business with: a host that answers PING, an open connection, profile mail
                    var host = hosts.Values.FirstOrDefault(x => x.SteamID == remote);
                    bool matters = (host != null && AnswersPing(host)) || conns.Values.Any(c => c.Peer == remote && !c.Closed) ||
                                   outMail.Any(m => m.To == remote);
                    string why = error == 1 ? "their bridge isn't running" : error == 2 ? "no rights to the app" :
                        error == 3 ? "they aren't logged in to Steam" : error == 4 ? "timed out (no answer through either PC's network)" : "error " + error;
                    string line = "Steam couldn't connect to " + PeerName(remote) + ": " + why + ". It tries again with the next message.";
                    if (matters)
                        log(line);
                    else
                        Detail(line);
                }, log);
            }
            catch (Exception ex) { log("Steam callbacks couldn't be registered (" + ex.Message + "): P2P sessions are accepted the old way."); }
        }

        // Every host listed gets a PING every 5 s: Steam makes the connection to their PC before anyone joins (until
        // v1.1.48 it began with the join, and the profile mail had to wait for it), and the PONG gives the room list's
        // ping. While the connection isn't made yet, one PING waits at a time (reliable messages queue up). Hosts before
        // v1.1.48 are left alone: they take P2P only from their lobby's members, so a PING ends in a timeout on both sides.
        static readonly System.Diagnostics.Stopwatch clock = System.Diagnostics.Stopwatch.StartNew();
        void Prewarm()
        {
            var now = DateTime.UtcNow;
            foreach (var h in hosts.Values)
            {
                if (!loopback && !AnswersPing(h))
                    continue;
                if (!loopback && h.Via == Transport.Lan)
                {
                    h.Route = lan != null ? lan.Route(h.SteamID) : "";
                    if (h.Route != "lan")
                        continue;
                }
                else if (!loopback && h.Via == Transport.Cloud)
                {
                    cloud.Want(h.SteamID, true);
                    h.Route = cloud.Route(h.SteamID);
                    // through the online lobby, PING only goes over a direct link (free): through its relay every PING
                    // and PONG was a message the lobby pays for, every 5 s between every player and every host, and the
                    // lobby ran out of its free daily messages within hours (v1.1.52)
                    if (h.Route != "direct")
                        continue;
                }
                else if (!loopback && steam != null)
                {
                    Accept(h.SteamID);
                    if (Native.SteamAPI_ISteamNetworking_GetP2PSessionState(steam.Networking, h.SteamID, out var s))
                        h.Route = s.ConnectionActive != 0 ? (s.UsingRelay != 0 ? "relay" : "direct") : s.Connecting != 0 ? "connecting" : "";
                }
                // (the online lobby's relay delivers at once: a direct link only matters for the match traffic)
                if (!loopback && h.Via == Transport.Steam && SteamOrCloud(h, now))
                    continue;
                bool linked = loopback || h.Route == "lan" || h.Route == "direct" || h.Route == "relay" || (h.Via == Transport.Cloud && h.Route == "connecting");
                bool waiting = h.FirstPing != DateTime.MinValue && h.LastPong < h.LastPingSent;
                if (now < h.NextPing || (!linked && waiting && (now - h.LastPingSent).TotalSeconds < 30))
                    continue;
                h.NextPing = now.AddSeconds(5);
                h.LastPingSent = now;
                if (h.FirstPing == DateTime.MinValue)
                    h.FirstPing = now;
                var msg = new byte[13];
                msg[0] = Ping;
                BitConverter.GetBytes(clock.ElapsedTicks).CopyTo(msg, 5);
                if (loopback)
                    loop.Enqueue(Tuple.Create(MyID, msg));
                else
                    SendOn(h.SteamID, msg, h.Via);
                if (!h.SilentLogged && !loopback && h.LastPong == DateTime.MinValue && (now - h.FirstPing).TotalSeconds >= 60 && AnswersPing(h))
                {
                    h.SilentLogged = true;
                    log("No answer from " + h.Name + "'s PC in 60 s. " + LinkState(h.SteamID) + ".");
                }
            }
        }

        // A host listed both by Steam and by the online lobby goes through Steam, unless Steam doesn't get a PONG from their PC
        // in 20 s: then the online lobby carries them for the rest of the session. (v1.1.49: a player's Steam never reached
        // a host's PC, timed out both ways, and every join failed with the profile unanswered, while the same host was in
        // the online lobby.) True when it switched.
        bool SteamOrCloud(Host h, DateTime now)
        {
            if (cloud == null || h.SteamFailed || h.FirstPing == DateTime.MinValue || h.SteamPong != DateTime.MinValue ||
                (now - h.FirstPing).TotalSeconds < 20 || !cloud.Hosts().Any(c => c.ID == h.SteamID))
                return false;
            h.SteamFailed = true;
            h.Via = Transport.Cloud;
            h.Joined = true;
            via[h.SteamID] = Transport.Cloud;
            h.FirstPing = h.LastPong = h.LastPingSent = h.NextPing = DateTime.MinValue;
            h.PingMs = -1;
            h.LinkLogged = h.SilentLogged = false;
            h.Route = "";
            log("Steam got no answer from " + h.Name + "'s PC in 20 s: they're reached through the online lobby now.");
            return true;
        }

        void HandlePong(ulong hostID, byte[] msg)
        {
            if (msg.Length < 13 || !hosts.TryGetValue(hostID, out var h))
                return;
            double ms = (clock.ElapsedTicks - BitConverter.ToInt64(msg, 5)) * 1000.0 / System.Diagnostics.Stopwatch.Frequency;
            if (ms < 0)
                return;
            var now = DateTime.UtcNow;
            if (!h.LinkLogged)
            {
                h.LinkLogged = true;
                string kind = h.Via == Transport.Lan ? "LAN" : h.Via == Transport.Cloud ? "Online" : "Steam";
                log(kind + " connection to " + h.Name + " ready" + (h.Route != "" ? " (" + (h.Route == "relay" ? (h.Via == Transport.Cloud ? "through the online lobby's relay" : "through Steam's relay") : h.Route) + ")" : "") +
                    " after " + (now - h.FirstPing).TotalSeconds.ToString("0") + " s, ping " + ms.ToString("0") + " ms");
            }
            h.LastPong = now;
            if (h.Via == Transport.Steam)
                h.SteamPong = now;
            // the first PONG after a slow connection carries the connection's time, not the ping
            if (ms > 3000 && h.PingMs < 0)
                return;
            h.PingMs = h.PingMs < 0 ? ms : h.PingMs * 0.7 + ms * 0.3;
        }

        // hosts on v1.1.48 or later answer PING
        static bool AnswersPing(Host h)
        {
            if (h.Via == Transport.Lan || h.Via == Transport.Cloud)
                return true;
            var v = (h.Version ?? "").Split('.');
            if (v.Length < 3 || !int.TryParse(v[0], out int a) || !int.TryParse(v[1], out int b) || !int.TryParse(v[2], out int c))
                return false;
            return a > 1 || (a == 1 && (b > 1 || (b == 1 && c >= 48)));
        }

        // after the host's name in the room list: " (LAN, 1 ms)", " (85 ms)", or " (connecting...)" while Steam is still making
        // the connection to a host that answers PING; nothing for older hosts
        static string LinkTag(Host h)
        {
            if (h.Via == Transport.Lan)
            {
                if (h.PingMs >= 0 && (DateTime.UtcNow - h.LastPong).TotalSeconds < 30)
                    return " (LAN, " + Math.Round(h.PingMs) + " ms)";
                return " (LAN)";
            }
            if (h.PingMs >= 0 && (DateTime.UtcNow - h.LastPong).TotalSeconds < 30)
                return " (" + Math.Round(h.PingMs) + " ms" + (h.Route == "relay" ? ", relay)" : ")");
            if (h.Via == Transport.Cloud && h.Route == "relay")
                return " (relay)"; // no direct link: everything goes round by the online lobby
            if (AnswersPing(h) && h.FirstPing != DateTime.MinValue && (DateTime.UtcNow - h.FirstPing).TotalSeconds >= 3)
                return " (connecting...)";
            return "";
        }

        // The other player's server sent nothing at all for 40 s (not even its greeting): the game hasn't sent anything yet
        // either, so it can still be given this PC's own server instead. The server is told first (POST
        // /api/transfer/fallback): the game's login with the ticket meant for the other server then logs the player in at
        // home with their return ticket, and a message says what happened. Without this, the game sat in front of a dead
        // connection and had to be restarted.
        const int FallbackSeconds = 40;
        static int HomeServerPort = 30002;
        void FallBackHome(Conn c)
        {
            c.FallingBack = true;
            c.Closed = true;
            Send(c.Peer, Close, c.Id, null, 0);
            conns.TryRemove(Key(c.Peer, c.Id), out _);
            log(c.HostName + "'s server didn't answer for " + FallbackSeconds + " s while this PC's game was connecting to it (connection " +
                c.Id + "): the game goes back to this PC's own server. " + LinkState(c.Peer) + ".");
            new Thread(() =>
            {
                try
                {
                    var body = json.Serialize(new Dictionary<string, object> { { "host", c.HostName } });
                    http.PostAsync(apiUrl + "/api/transfer/fallback", new StringContent(body, Encoding.UTF8, "application/json")).GetAwaiter().GetResult();
                    var local = new TcpClient { NoDelay = true };
                    local.Connect("127.0.0.1", HomeServerPort);
                    c.Local = local;
                    // this PC's server -> the game
                    var buf = new byte[16384];
                    var from = local.GetStream();
                    var to = c.Tcp.GetStream();
                    int n;
                    while ((n = from.Read(buf, 0, buf.Length)) > 0)
                        to.Write(buf, 0, n);
                }
                catch (Exception ex) { log("The game couldn't be taken back to this PC's server: " + ex.Message); }
                try { c.Tcp.Close(); } catch { }
                try { c.Local?.Close(); } catch { }
            }) { IsBackground = true }.Start();
        }

        // this PC's mod version (mod\VERSION, three folders up from the bridge's out folder): published in the lobby ("ver"),
        // so a player joining a room on a different version is told before they try (the server's JoinRemoteRoom)
        static readonly string ModVersion = ReadModVersion();
        public static string ModVersionText => ModVersion;
        static string ReadModVersion()
        {
            try
            {
                var dir = AppDomain.CurrentDomain.BaseDirectory;
                var file = Path.GetFullPath(Path.Combine(dir, "..", "..", "..", "VERSION"));
                return File.Exists(file) ? File.ReadAllText(file).Trim() : "";
            }
            catch { return ""; }
        }

        readonly ConcurrentDictionary<string, Conn> conns = new ConcurrentDictionary<string, Conn>();
        static string Key(ulong peer, uint id) => peer + ":" + id;
        int nextConn = 1;

        // loopback: what would go over P2P, in both directions
        readonly ConcurrentQueue<Tuple<ulong, byte[]>> loop = new ConcurrentQueue<Tuple<ulong, byte[]>>();
        const ulong LoopHostSide = 1; // the host side's "peer" in loopback (the joining side's peer is MySteamID)

        public Bridge(Steam steam, CloudNet cloud, LanNet lan, ulong myID, string myName, string dataDir, string apiUrl, bool loopback, Action<string> log)
        {
            this.steam = steam;
            this.cloud = cloud;
            this.lan = lan;
            MyID = myID;
            MyName = myName;
            this.dataDir = dataDir;
            this.apiUrl = apiUrl.TrimEnd('/');
            this.loopback = loopback;
            this.log = log;
        }

        // Two loops: this one (Steam: callbacks, lobbies, P2P in and out) never waits for this PC's server; ServerLoop asks the
        // server over HTTP (rooms, match ports, profile mail, Studio) and applies the answers under Steam.Lock. Before
        // v1.1.40 one loop did both under the lock, so a server slow to answer stalled the P2P traffic too: a friend's
        // game got no answer for 10-100 s (profile mail lost, logins stuck).
        public void Run(Func<bool> keepRunning)
        {
            DateTime nextList = DateTime.MinValue, nextHello = DateTime.MinValue;
            int cloudSeen = -1, lanSeen = -1;
            if (steam != null && steam.IsAlive())
                lock (Steam.Lock)
                {
                    RegisterCallbacks();
                    pendingCreate = Native.SteamAPI_ISteamMatchmaking_CreateLobby(steam.Matchmaking, Steam.LobbyPublic, 250);
                }
            if (cloud != null)
            {
                cloud.MyName = MyName;
                cloud.NameOf = PeerName;
                cloud.Wake = wake;
                cloud.Start(keepRunning);
                PublishCloud(); // listed at once (with no rooms until this PC's server answers)
            }
            if (lan != null)
            {
                lan.Start(keepRunning);
                PublishLan();
            }
            new Thread(() => ServerLoop(keepRunning)) { IsBackground = true }.Start();
            while (keepRunning())
            {
                var now = DateTime.UtcNow;
                bool stopBridge = false;
                lock (Steam.Lock)
                {
                    if (steam != null && !steam.IsAlive())
                    {
                        log("STEAM SHUTDOWN: Steam exited or restarted while the bridge was running (SteamAPI_IsSteamRunning=" +
                            Native.SteamAPI_IsSteamRunning() + ", pipe=" + Native.SteamAPI_GetHSteamPipe() + ").");
                        steam = null;
                        myLobby = 0;
                        pendingCreate = 0;
                        pendingList = 0;
                        foreach (var id in hosts.Where(kv => kv.Value.Via == Transport.Steam).Select(kv => kv.Key).ToList())
                        {
                            try { hosts[id].Listener?.Stop(); } catch { }
                            CloseUdp(hosts[id].Udp);
                            hosts.Remove(id);
                        }
                        WriteRemoteRooms();
                        if (cloud == null && lan == null)
                        {
                            log("Steam is gone and no other transport is active: stopping the bridge.");
                            stopBridge = true;
                        }
                        else
                            log("Dropped Steam cleanly; continuing on " + (lan != null && cloud != null ? "LAN and the online lobby." : lan != null ? "LAN only." : "the online lobby only."));
                    }
                    if (steam != null)
                    {
                        Native.SteamAPI_RunCallbacks();
                        PollCalls();
                    }
                    if (steam != null && pendingList == 0 && now >= nextList)
                    {
                        Native.SteamAPI_ISteamMatchmaking_AddRequestLobbyListStringFilter(steam.Matchmaking, Steam.Utf8Z(Tag), Steam.Utf8Z(Protocol), Steam.ComparisonEqual);
                        Native.SteamAPI_ISteamMatchmaking_AddRequestLobbyListDistanceFilter(steam.Matchmaking, Steam.DistanceWorldwide);
                        Native.SteamAPI_ISteamMatchmaking_AddRequestLobbyListResultCountFilter(steam.Matchmaking, 250); // (at 50, Steam's own number, busy evenings left rooms out)
                        pendingList = Native.SteamAPI_ISteamMatchmaking_RequestLobbyList(steam.Matchmaking);
                        nextList = now.AddSeconds(5);
                    }
                    if (now >= nextHello)
                    {
                        if (myLobby != 0)
                        {
                            KeepSessions();
                            WatchLinks();
                        }
                        CheckStalled();
                        if (cloud != null)
                        {
                            // the online lobby's hosts: listed again (their Seen), the players this PC has business with
                            // get a direct link tried
                            cloudSeen = -1;
                            WantLinks();
                        }
                        if (lan != null)
                            lanSeen = -1;
                        ExpireHosts();
                        Prewarm();
                        nextHello = now.AddSeconds(2);
                    }
                    if (lan != null && lan.Changed != lanSeen)
                    {
                        lanSeen = lan.Changed;
                        ReadLanHosts();
                    }
                    if (cloud != null && cloud.Changed != cloudSeen)
                    {
                        cloudSeen = cloud.Changed;
                        ReadCloudHosts();
                    }
                    if (steam != null)
                        ReadP2P();
                    if (lan != null)
                        while (lan.Inbox.TryDequeue(out var m))
                        {
                            via[m.Item1] = Transport.Lan;
                            if (m.Item2.Length >= 4 && m.Item2[0] == Udp)
                                HandleUdp(m.Item1, m.Item2, m.Item2.Length);
                            else if (m.Item2.Length >= 5)
                                Handle(m.Item1, m.Item2, Transport.Lan);
                        }
                    if (cloud != null)
                        while (cloud.Inbox.TryDequeue(out var m))
                        {
                            // (a match packet over the direct link: the rest still goes the way it went, in its order)
                            bool matchOnly = m.Item2[0] == Udp && via.TryGetValue(m.Item1, out var was) && was == Transport.Steam;
                            if (!matchOnly && (lan == null || !lan.HasPeer(m.Item1)))
                                via[m.Item1] = Transport.Cloud;
                            if (m.Item2.Length >= 4 && m.Item2[0] == Udp)
                                HandleUdp(m.Item1, m.Item2, m.Item2.Length);
                            else if (m.Item2.Length >= 5)
                                Handle(m.Item1, m.Item2, Transport.Cloud);
                        }
                }
                if (stopBridge)
                    break;
                lock (Steam.Lock)
                    ModTick(); // a room host's own mods (ModShare.cs)
                ReadLoopback();
                bool playing = WatchPaths();
                FineTimer.Set(playing);
                int wait = playing ? 2 : cloud != null || lan != null ? 5 : 15;
                if (lan != null)
                    WaitHandle.WaitAny(new WaitHandle[] { lan.Signal, wake }, wait);
                else
                    wake.WaitOne(wait);
            }
            FineTimer.Set(false);
            Shutdown();
        }

        // the way of the match packets to each PC this one plays with (MatchPath.cs). True while a match is played
        readonly AutoResetEvent wake = new AutoResetEvent(false);
        readonly ConcurrentDictionary<ulong, MatchPath> paths = new ConcurrentDictionary<ulong, MatchPath>();
        const byte Echo = 20, EchoBack = 21; // Steam's channel 1, [type][3 unused][ticks i64]; older versions pass over them
        DateTime nextPaths;
        bool matchOn;
        bool WatchPaths()
        {
            var now = DateTime.UtcNow;
            if (now < nextPaths)
                return matchOn;
            nextPaths = now.AddMilliseconds(100);
            matchOn = false;
            foreach (var kv in paths)
            {
                var p = kv.Value;
                if ((now - p.LastPacket).TotalSeconds > 10)
                {
                    paths.TryRemove(kv.Key, out _);
                    continue;
                }
                matchOn = true;
                var t = TransportFor(kv.Key);
                if (loopback || cloud == null || t == Transport.Lan)
                    continue;
                if (now >= p.NextEcho)
                {
                    p.NextEcho = now.AddMilliseconds(500);
                    cloud.Playing(kv.Key, t == Transport.Cloud);
                    if (t == Transport.Steam)
                        SendEcho(kv.Key, Echo, p.Steam.Next(), 0);
                }
                if (t != Transport.Steam)
                    continue;
                double direct = cloud.DirectScore(kv.Key), steamScore = p.Steam.Score;
                if (p.Choose(direct, now))
                    log("Match packets to " + PeerName(kv.Key) + " go " + (p.Direct ? "over the direct link" : "through Steam") + " now (direct " +
                        Score(direct) + ", Steam " + Score(steamScore) + ").");
            }
            return matchOn;
        }
        static string Score(double s) => s < 0 ? "no answer" : Math.Round(s) + " ms";

        void SendEcho(ulong peer, byte type, byte[] ticks, int at)
        {
            var m = new byte[12];
            m[0] = type;
            Buffer.BlockCopy(ticks, at, m, 4, 8);
            lock (Steam.Lock)
                if (steam != null)
                    Native.SteamAPI_ISteamNetworking_SendP2PPacket(steam.Networking, peer, m, (uint)m.Length, 0, 1);
        }

        // this PC's server, over HTTP: each answer is fetched outside Steam.Lock and applied under it
        void ServerLoop(Func<bool> keepRunning)
        {
            DateTime nextStudio = DateTime.MinValue, nextStudioPublish = DateTime.MinValue, nextMail = DateTime.MinValue,
                     nextPublish = DateTime.MinValue, nextIdentity = DateTime.MinValue, nextUdp = DateTime.MinValue,
                     nextFamilies = DateTime.MinValue;
            while (keepRunning())
            {
                try
                {
                    var now = DateTime.UtcNow;
                    if (now >= nextIdentity)
                    {
                        if (steam == null)
                            ReadMyName(ApiGet("/api/me", out _));
                        WriteIdentity();
                        nextIdentity = now.AddSeconds(10);
                    }
                    if ((myLobby != 0 || cloud != null || lan != null) && now >= nextPublish)
                    {
                        var rooms = ApiGet("/api/rooms", out var error);
                        lock (Steam.Lock)
                            Publish(rooms, error);
                        nextPublish = DateTime.UtcNow.AddSeconds(3);
                    }
                    if (now >= nextUdp)
                    {
                        var udp = ApiGet("/api/udp", out _);
                        lock (Steam.Lock)
                            ReadUdpState(udp);
                        nextUdp = DateTime.UtcNow.AddSeconds(2);
                    }
                    if (now >= nextMail)
                    {
                        var outbox = ApiGet("/api/guest/outbox", out _);
                        lock (Steam.Lock)
                            PollMail(outbox);
                        // ("soon": a page of a player in another PC's room waits for its answer: remotepages.cpp)
                        nextMail = DateTime.UtcNow.AddMilliseconds(outbox != null && outbox.Contains("\"soon\":true") ? 40 : 300);
                    }
                    if ((myLobby != 0 || cloud != null || lan != null) && now >= nextStudioPublish)
                    {
                        var catalog = ApiGet("/studio/net/catalog", out _);
                        lock (Steam.Lock)
                            PublishStudio(catalog);
                        nextStudioPublish = DateTime.UtcNow.AddSeconds(10);
                    }
                    if (now >= nextFamilies)
                    {
                        var families = ApiPost("/api/family/presence", json.Serialize(new Dictionary<string, object> { { "me", MyID.ToString() }, { "name", MyName ?? "" } }));
                        lock (Steam.Lock)
                            PublishFamilies(families);
                        nextFamilies = DateTime.UtcNow.AddSeconds(10);
                    }
                    if (now >= nextStudio)
                    {
                        var requests = ApiGet("/studio/net/outbox", out _);
                        lock (Steam.Lock)
                            PollStudio(requests);
                        nextStudio = DateTime.UtcNow.AddMilliseconds(500);
                    }
                }
                catch (Exception ex) { log("Bridge (server loop): " + ex.Message); }
                Thread.Sleep(20);
            }
        }

        // POST on this PC's server: the answer, or null
        string ApiPost(string path, string body)
        {
            try
            {
                var resp = http.PostAsync(apiUrl + path, new StringContent(body, Encoding.UTF8, "application/json")).GetAwaiter().GetResult();
                return resp.IsSuccessStatusCode ? resp.Content.ReadAsStringAsync().GetAwaiter().GetResult() : null;
            }
            catch { return null; }
        }

        // GET on this PC's server: the text, or null (error says why). A slow answer is logged, once a minute at most:
        // everything online that goes through this PC's server waits for it.
        DateTime nextSlowLog = DateTime.MinValue;
        string ApiGet(string path, out Exception error)
        {
            error = null;
            var watch = System.Diagnostics.Stopwatch.StartNew();
            try { return http.GetStringAsync(apiUrl + path).GetAwaiter().GetResult(); }
            catch (Exception ex)
            {
                error = ex.InnerException ?? ex;
                return null;
            }
            finally
            {
                if (watch.Elapsed.TotalSeconds >= 1.5 && DateTime.UtcNow >= nextSlowLog && (DateTime.Now - started).TotalSeconds > 60)
                {
                    nextSlowLog = DateTime.UtcNow.AddMinutes(1);
                    log("This PC's server took " + watch.Elapsed.TotalSeconds.ToString("0.0") + " s to answer " + path + " (" +
                        (error != null ? error.Message : "it did answer") + "): it's slow, so other players wait for this PC's rooms and profiles. " +
                        "Something may be slowing this PC down (an antivirus scanning the server, a busy disk or CPU).");
                }
            }
        }

        // ------------------------------------------------------------ call results
        void PollCalls()
        {
            try
            {
                if (pendingCreate != 0)
                {
                    var r = steam.CallResult(pendingCreate, Steam.CbLobbyCreated, 16);
                    if (r != null)
                    {
                        pendingCreate = 0;
                        if (BitConverter.ToInt32(r, 0) != 1)
                            log("Couldn't create the Steam lobby (result " + BitConverter.ToInt32(r, 0) + ")");
                        else
                        {
                            myLobby = BitConverter.ToUInt64(r, 8);
                            steam.SetLobbyData(myLobby, Tag, Protocol);
                            steam.SetLobbyData(myLobby, "owner", MyID.ToString());
                            steam.SetLobbyData(myLobby, "name", MyName);
                            steam.SetLobbyData(myLobby, "ver", ModVersion);
                            if (!string.IsNullOrEmpty(publishedFamilies))
                                steam.SetLobbyData(myLobby, "family", publishedFamilies);
                            if (lan != null)
                            {
                                var hints = lan.LocalHints();
                                if (!string.IsNullOrEmpty(hints))
                                    steam.SetLobbyData(myLobby, "lan", hints);
                            }
                            log("Steam lobby " + myLobby + " is open: this PC's rooms are visible to other players.");
                        }
                    }
                }
                if (pendingList != 0)
                {
                    var r = steam.CallResult(pendingList, Steam.CbLobbyMatchList, 4);
                    if (r != null)
                    {
                        pendingList = 0;
                        ReadLobbyList(BitConverter.ToInt32(r, 0));
                    }
                }
                foreach (var h in hosts.Values.Where(h => h.PendingJoin != 0).ToList())
                {
                    var r = steam.CallResult(h.PendingJoin, Steam.CbLobbyEnter, 24);
                    if (r != null)
                    {
                        h.PendingJoin = 0;
                        h.Joined = BitConverter.ToInt32(r, 16) == 1;
                        log(h.Joined ? "Joined " + h.Name + "'s Steam lobby." : "Couldn't join " + h.Name + "'s Steam lobby (" + BitConverter.ToInt32(r, 16) + ")");
                    }
                }
            }
            catch (Exception ex)
            {
                log(ex.Message);
                pendingCreate = pendingList = 0;
            }
        }

        // ------------------------------------------------------------ hosting
        // rooms: GET /api/rooms's answer (ServerLoop), null when it failed (error)
        void Publish(string rooms, Exception error)
        {
            if (rooms == null)
            {
                // the server isn't up (yet); said once a minute in, when it should be: other players see no rooms
                if (!publishFailLogged && (DateTime.Now - started).TotalSeconds > 60)
                {
                    publishFailLogged = true;
                    log("This PC's rooms can't be published: the local server's " + apiUrl + "/api/rooms doesn't answer (" +
                        error?.Message + "). Other players see this PC's lobby without rooms.");
                }
                return;
            }
            if (publishFailLogged)
            {
                publishFailLogged = false;
                log("This PC's rooms are published again.");
            }
            int count = System.Text.RegularExpressions.Regex.Matches(rooms, "\"entry\"").Count;
            if (count != publishedCount)
            {
                publishedCount = count;
                log(count == 0 ? "This PC has no room open: other players see no rooms of yours." :
                                 "This PC's " + count + " room" + (count == 1 ? " is" : "s are") + " visible to other players.");
            }
            if (rooms == publishedRooms)
                return;
            publishedRooms = rooms;
            PublishCloud();
            PublishLan();
            if (myLobby == 0)
                return;
            // a lobby value holds up to 8 KB: the room list in pieces
            var parts = new List<string>();
            for (int i = 0; i < rooms.Length; i += 7000)
                parts.Add(rooms.Substring(i, Math.Min(7000, rooms.Length - i)));
            for (int i = 0; i < parts.Count; i++)
                steam.SetLobbyData(myLobby, "rooms" + i, parts[i]);
            steam.SetLobbyData(myLobby, "parts", parts.Count.ToString());
        }

        // the online lobby: this PC's rooms, Studio catalog and name in one piece (sent when something changed)
        void PublishCloud()
        {
            if (cloud == null)
                return;
            var data = new Dictionary<string, string> { { "name", MyName ?? "" }, { "ver", ModVersion } };
            if (publishedRooms != null)
                data["rooms"] = publishedRooms;
            if (publishedStudio != null)
                data["studio"] = publishedStudio;
            if (!string.IsNullOrEmpty(publishedFamilies))
                data["family"] = publishedFamilies;
            if (steam != null)
                data["steam"] = "1"; // also in a Steam lobby: PCs with Steam reach this one through Steam
            cloud.MyName = MyName;
            cloud.Publish(data);
        }

        void PublishLan()
        {
            if (lan == null)
                return;
            lan.Publish(MyName, publishedRooms ?? "", publishedStudio ?? "", publishedFamilies ?? "");
        }

        // without Steam, this PC's name is its player's character name (GET /api/me) once they're logged in
        void ReadMyName(string text)
        {
            if (text == null)
                return;
            try
            {
                var d = json.Deserialize<Dictionary<string, object>>(text);
                var name = d.TryGetValue("name", out var n) ? n?.ToString() : null;
                if (!string.IsNullOrWhiteSpace(name) && name != MyName)
                {
                    MyName = name;
                    log("Online name: " + name);
                    lock (Steam.Lock)
                    {
                        PublishCloud();
                        PublishLan();
                    }
                }
            }
            catch { }
        }

        // the players in this lobby: their P2P sessions are accepted, and a HELLO keeps them open
        void KeepSessions()
        {
            int n = Native.SteamAPI_ISteamMatchmaking_GetNumLobbyMembers(steam.Matchmaking, myLobby);
            for (int i = 0; i < n; i++)
            {
                ulong m = Native.SteamAPI_ISteamMatchmaking_GetLobbyMemberByIndex(steam.Matchmaking, myLobby, i);
                if (m == 0 || m == MyID || (lan != null && lan.HasPeer(m)))
                    continue;
                Accept(m);
                SendOn(m, new byte[] { Hello, 0, 0, 0, 0 }, Transport.Steam);
            }
            foreach (var h in hosts.Values.Where(h => h.Joined && h.Via == Transport.Steam))
            {
                Accept(h.SteamID);
                SendOn(h.SteamID, new byte[] { Hello, 0, 0, 0, 0 }, Transport.Steam);
            }
        }

        // ------------------------------------------------------------ the other players' rooms
        void ReadLobbyList(int count)
        {
            Detail("Steam lobby list: " + count + " lobbies (this PC's own included)");
            for (int i = 0; i < count; i++)
            {
                ulong lobby = Native.SteamAPI_ISteamMatchmaking_GetLobbyByIndex(steam.Matchmaking, i);
                if (!ulong.TryParse(steam.LobbyData(lobby, "owner"), out ulong owner) || owner == 0)
                    continue;
                if (owner == MyID && !loopback)
                    continue;
                if (lan != null)
                {
                    string lanHint = steam.LobbyData(lobby, "lan");
                    if (!string.IsNullOrEmpty(lanHint))
                        lan.TryHint(owner, lanHint);
                }
                if (hosts.TryGetValue(owner, out var onLan) && onLan.Via == Transport.Lan && lan != null && lan.HasPeer(owner))
                {
                    onLan.Lobby = lobby;
                    onLan.SteamSeen = DateTime.UtcNow;
                    continue; // LAN takes priority; keep lobby metadata for fallback
                }
                if (hosts.TryGetValue(owner, out var failed) && failed.SteamFailed && failed.Via == Transport.Cloud)
                {
                    failed.SteamSeen = DateTime.UtcNow;
                    continue; // (the online lobby lists them: SteamOrCloud)
                }
                int.TryParse(steam.LobbyData(lobby, "parts"), out int parts);
                var text = new StringBuilder();
                for (int p = 0; p < parts; p++)
                    text.Append(steam.LobbyData(lobby, "rooms" + p));
                int.TryParse(steam.LobbyData(lobby, "studioparts"), out int sparts);
                var studio = new StringBuilder();
                for (int p = 0; p < sparts; p++)
                    studio.Append(steam.LobbyData(lobby, "studio" + p));
                var h = SeenHost(owner, Transport.Steam, steam.LobbyData(lobby, "name"), steam.LobbyData(lobby, "ver") ?? "", text.ToString(), studio.ToString());
                if (h == null)
                    continue;
                h.Lobby = lobby;
                h.Families = steam.LobbyData(lobby, "family") ?? "";
                Accept(owner);
            }
            ExpireHosts();
            WriteRemoteRooms();
            WriteStudioNet();
            WriteRemoteFamilies();
        }

        // the online lobby's list (every 2 s, and when it changes). Hosts on LAN or Steam stay on their higher-priority transport.
        void ReadCloudHosts()
        {
            var now = DateTime.UtcNow;
            foreach (var c in cloud.Hosts())
            {
                if (c.ID == MyID)
                    continue;
                if (hosts.TryGetValue(c.ID, out var known))
                {
                    known.CloudSeen = now;
                    if (known.Via == Transport.Lan && lan != null && lan.HasPeer(c.ID))
                        continue;
                    if (steam != null && known.Via == Transport.Steam && !known.SteamFailed && (now - known.SteamSeen).TotalSeconds <= 30)
                        continue;
                }
                c.Data.TryGetValue("rooms", out var rooms);
                c.Data.TryGetValue("studio", out var studio);
                string name = c.Data.TryGetValue("name", out var n) && !string.IsNullOrEmpty(n) ? n : c.Name;
                string ver = c.Data.TryGetValue("ver", out var v) && !string.IsNullOrEmpty(v) ? v : c.Version;
                var ch = SeenHost(c.ID, Transport.Cloud, name, ver, rooms ?? "", studio ?? "");
                if (ch != null)
                    ch.Families = c.Data.TryGetValue("family", out var fam) ? fam ?? "" : "";
            }
            ExpireHosts();
            WriteRemoteRooms();
            WriteStudioNet();
            WriteRemoteFamilies();
        }

        // local network peers (LanNet): highest priority; upgrades Steam/Cloud peers seamlessly and falls back if LAN drops
        void ReadLanHosts()
        {
            var now = DateTime.UtcNow;
            var activeLan = new HashSet<ulong>();
            foreach (var lh in lan.Hosts())
            {
                if (lh.ID == MyID)
                    continue;
                activeLan.Add(lh.ID);
                string name = string.IsNullOrEmpty(lh.Name) ? ("LAN " + (lh.ID & 0xFFFF).ToString("X4")) : lh.Name;
                var lanHost = SeenHost(lh.ID, Transport.Lan, name, lh.Version, lh.Rooms ?? "", lh.Studio ?? "");
                if (lanHost != null)
                    lanHost.Families = lh.Families ?? "";
            }
            foreach (var h in hosts.Values.Where(x => x.Via == Transport.Lan && !activeLan.Contains(x.SteamID)).ToList())
            {
                if (steam != null && (now - h.SteamSeen).TotalSeconds <= 30)
                {
                    h.Via = Transport.Steam;
                    via[h.SteamID] = Transport.Steam;
                    h.Route = "";
                    h.PingMs = -1;
                    h.LinkLogged = false;
                    h.NextPing = DateTime.MinValue;
                    log(h.Name + " left the local network; falling back to Steam.");
                }
                else if (cloud != null && (now - h.CloudSeen).TotalSeconds <= 30)
                {
                    h.Via = Transport.Cloud;
                    via[h.SteamID] = Transport.Cloud;
                    h.Route = "";
                    h.PingMs = -1;
                    h.LinkLogged = false;
                    h.NextPing = DateTime.MinValue;
                    log(h.Name + " left the local network; falling back to the online lobby.");
                }
                else
                {
                    h.Seen = DateTime.MinValue;
                }
            }
            ExpireHosts();
            WriteRemoteRooms();
            WriteStudioNet();
            WriteRemoteFamilies();
        }

        static string TransportLabel(Transport t) => t == Transport.Lan ? "the local network (LAN)" : t == Transport.Cloud ? "the online lobby" : "Steam";

        // a host listed (by LAN, Steam lobby, or the online lobby): its local port, rooms and Studio maps
        Host SeenHost(ulong owner, Transport viaTransport, string name, string ver, string roomsText, string studioText)
        {
            var now = DateTime.UtcNow;
            if (!hosts.TryGetValue(owner, out var h))
            {
                int port = FreePort();
                if (port == 0 && roomsText.Contains("\"entry\""))
                    port = MakeRoom();
                if (port == 0)
                    return null;
                h = new Host { SteamID = owner, Port = port, Via = viaTransport };
                var host = h;
                try
                {
                    h.Listener = new TcpListener(IPAddress.Loopback, port);
                    h.Listener.Start();
                }
                catch (Exception ex)
                {
                    log("Port " + port + " is busy: " + ex.Message);
                    return null;
                }
                hosts[owner] = h;
                string where = viaTransport == Transport.Lan ? " on the local network (LAN)" : viaTransport == Transport.Cloud ? " in the online lobby" : "'s Steam lobby";
                log("Found " + name + where + (ver != "" ? " (v" + ver + ")" : " (before v1.1.44)") +
                    ": their rooms go through 127.0.0.1:" + port);
                int k = port - FirstTunnelPort;
                h.Udp = OpenUdp(JoinerUdpBase + k * 2, JoinerUdpBase + k * 2 + 1, (portID, from, data, n) =>
                {
                    // this PC's game -> the host PC's game
                    int mine = MyPortID(from.Port);
                    if (mine >= 0)
                        SendUdp(loopback ? LoopHostSide : host.SteamID, 0, portID, mine, data, n);
                    else
                        Dropped("a packet from 127.0.0.1:" + from.Port + " to " + (JoinerUdpBase + k * 2 + portID));
                });
                new Thread(() => AcceptLoop(host)) { IsBackground = true }.Start();
            }
            else if (h.Via != viaTransport)
            {
                log(h.Name + " is reached through " + TransportLabel(viaTransport) + " now.");
                h.PingMs = -1;
                h.Route = "";
                h.LinkLogged = false;
                h.NextPing = DateTime.MinValue;
            }
            h.Via = viaTransport;
            via[owner] = viaTransport;
            if (viaTransport == Transport.Lan)
            {
                h.Joined = true;
                h.LanSeen = now;
            }
            else if (viaTransport == Transport.Cloud)
            {
                h.Joined = true; // (no lobby to join: the online lobby passes everything on)
                h.CloudSeen = now;
            }
            else
                h.SteamSeen = now;
            h.Name = name;
            names[owner] = name;
            h.Version = ver ?? "";
            h.Seen = now;
            h.Rooms.Clear();
            try
            {
                if (roomsText.Length > 0 && json.Deserialize<Dictionary<string, object>>(roomsText)["rooms"] is System.Collections.IEnumerable list)
                    foreach (Dictionary<string, object> r in list)
                        h.Rooms.Add(r);
            }
            catch (Exception ex) { log("Bad room list from " + h.Name + ": " + ex.Message); }
            if (h.Rooms.Count != h.LoggedRooms)
            {
                h.LoggedRooms = h.Rooms.Count;
                log(h.Name + (h.Rooms.Count == 0 ? " has no room open (or their server doesn't publish them)" :
                              " has " + h.Rooms.Count + " room" + (h.Rooms.Count == 1 ? "" : "s") + " open"));
            }
            ReadStudioCatalog(h, studioText);
            return h;
        }

        // hosts gone for 30 s: their port closes
        void ExpireHosts()
        {
            var now = DateTime.UtcNow;
            foreach (var h in hosts.Values.Where(h => (now - h.Seen).TotalSeconds > 30).ToList())
            {
                try { h.Listener.Stop(); } catch { }
                CloseUdp(h.Udp);
                if (h.Joined && h.Via == Transport.Steam && !loopback && steam != null)
                    Native.SteamAPI_ISteamMatchmaking_LeaveLobby(steam.Matchmaking, h.Lobby);
                hosts.Remove(h.SteamID);
                log(h.Name + " isn't hosting anymore.");
            }
        }

        // every 2 s: a direct link is tried to the online lobby's PCs this one has business with (the hosts listed get
        // theirs from Prewarm)
        void WantLinks()
        {
            foreach (var r in remotes.Keys)
                if (TransportFor(r) == Transport.Cloud)
                    cloud.Want(r);
            foreach (var c in conns.Values)
                if (!c.Closed && TransportFor(c.Peer) == Transport.Cloud)
                    cloud.Want(c.Peer);
        }

        int FreePort()
        {
            for (int p = FirstTunnelPort; p <= LastTunnelPort; p++)
                if (!hosts.Values.Any(h => h.Port == p))
                    return p;
            return 0;
        }

        // every tunnel port is taken (197 players online): one whose PC has no room open gives theirs to one that has
        int MakeRoom()
        {
            var h = hosts.Values.FirstOrDefault(x => x.Rooms.Count == 0 && !remotes.ContainsKey(x.SteamID) && x.PendingJoin == 0 &&
                !conns.Values.Any(c => c.Peer == x.SteamID && !c.Closed));
            if (h == null)
                return 0;
            h.Seen = DateTime.MinValue;
            ExpireHosts();
            return FreePort();
        }

        void WriteRemoteRooms()
        {
            var rooms = new List<object>();
            foreach (var h in hosts.Values)
                foreach (var r in h.Rooms)
                {
                    int rid = Convert.ToInt32(r["id"]);
                    rooms.Add(new Dictionary<string, object> {
                        { "vid", FirstVirtualRoom + (h.Port - FirstTunnelPort) * 100 + rid % 100 },
                        { "rid", rid }, { "port", h.Port }, { "host", h.Name ?? "" }, { "hostID", h.SteamID.ToString() }, { "version", h.Version ?? "" }, { "entry", r["entry"] },
                        { "ping", h.PingMs < 0 ? -1 : (int)Math.Round(h.PingMs) }, { "route", h.Route }, { "tag", LinkTag(h) },
                        { "via", h.Via == Transport.Lan ? "lan" : h.Via == Transport.Cloud ? "online" : "steam" },
                        { "mods", r.TryGetValue("mods", out var mods) ? mods : null }, { "modeName", r.TryGetValue("modeName", out var mode) ? mode : null } }); // (the host's mods: the server's RoomMods)
                }
            WriteJson("RemoteRooms.json", new Dictionary<string, object> { { "rooms", rooms } });
        }

        void WriteIdentity()
        {
            WriteJson("SteamIdentity.json", new Dictionary<string, object> {
                { "steamID", MyID.ToString() }, { "name", MyName }, { "steam", steam != null }, { "online", cloud != null && cloud.Connected },
                { "lan", lan != null },
                { "updated", (long)(DateTime.UtcNow - new DateTime(1970, 1, 1)).TotalSeconds } });
        }

        void WriteJson(string name, object value)
        {
            var path = Path.Combine(dataDir, name);
            var tmp = path + ".tmp";
            try
            {
                File.WriteAllText(tmp, json.Serialize(value), new UTF8Encoding(false));
                if (File.Exists(path))
                    File.Delete(path);
                File.Move(tmp, path);
            }
            catch (Exception ex) { log("Couldn't write " + name + ": " + ex.Message); }
        }

        // ------------------------------------------------------------ tunnels
        // the game connects to a host's port: the connection goes to that host
        void AcceptLoop(Host h)
        {
            while (true)
            {
                TcpClient tcp;
                try { tcp = h.Listener.AcceptTcpClient(); }
                catch { return; }
                tcp.NoDelay = true;
                uint id = (uint)Interlocked.Increment(ref nextConn);
                ulong peer = loopback ? LoopHostSide : h.SteamID;
                var c = new Conn { Peer = peer, Id = id, Tcp = tcp, HostName = h.Name ?? "The other player" };
                conns[Key(peer, id)] = c;
                lock (Steam.Lock)
                {
                    if (!loopback && h.Via == Transport.Steam && !h.Joined && h.PendingJoin == 0 && steam != null)
                        h.PendingJoin = Native.SteamAPI_ISteamMatchmaking_JoinLobby(steam.Matchmaking, h.Lobby);
                }
                // the host accepts the P2P session of its lobby's members: wait for the lobby (up to 10 s)
                for (int i = 0; i < 200 && !loopback && h.Via == Transport.Steam && !h.Joined; i++)
                    Thread.Sleep(50);
                log("Game connection " + id + " to " + h.Name + "'s server" + (loopback ? " (loopback)" : h.Via == Transport.Lan ? " (LAN)" : h.Via == Transport.Cloud ? " (online lobby)" : ""));
                // the game waits for the server's first message: no answer at all counts as stuck too
                c.SentAt = DateTime.UtcNow;
                c.AwaitingReply = true;
                Send(peer, Open, id, null, 0);
                new Thread(() => Pump(c)) { IsBackground = true }.Start();
            }
        }

        // TCP -> P2P
        void Pump(Conn c)
        {
            var buf = new byte[16384];
            try
            {
                var s = c.Tcp.GetStream();
                int n;
                while ((n = s.Read(buf, 0, buf.Length)) > 0)
                {
                    if (c.FallingBack)
                    {
                        // the game talks to this PC's own server now (FallBackHome): once that connection is made
                        for (int i = 0; i < 200 && c.Local == null; i++)
                            Thread.Sleep(50);
                        if (c.Local == null)
                            break;
                        c.Local.GetStream().Write(buf, 0, n);
                        continue;
                    }
                    if (c.HostName != null && !c.AwaitingReply)
                    {
                        c.SentAt = DateTime.UtcNow;
                        c.AwaitingReply = true;
                    }
                    Send(c.Peer, Data, c.Id, buf, n);
                }
            }
            catch { }
            if (!c.Closed)
            {
                c.Closed = true;
                Send(c.Peer, Close, c.Id, null, 0);
            }
            conns.TryRemove(Key(c.Peer, c.Id), out _);
            try { c.Tcp.Close(); } catch { }
            try { c.Local?.Close(); } catch { }
        }

        void Send(ulong peer, byte type, uint id, byte[] data, int n)
        {
            Detail("tunnel out to " + peer + ": " + TypeName(type) + " connection " + id + (n > 0 ? ", " + n + " bytes" : ""));
            var msg = new byte[5 + n];
            msg[0] = type;
            BitConverter.GetBytes(id).CopyTo(msg, 1);
            if (n > 0)
                Buffer.BlockCopy(data, 0, msg, 5, n);
            if (loopback)
            {
                // the joining side talks to LoopHostSide; the host side answers the "peer" MySteamID
                loop.Enqueue(Tuple.Create(peer == LoopHostSide ? MyID : LoopHostSide, msg));
                return;
            }
            lock (Steam.Lock)
                SendRaw(peer, msg);
        }

        void SendRaw(ulong peer, byte[] msg) => SendOn(peer, msg, TransportFor(peer));

        void SendOn(ulong peer, byte[] msg, Transport t)
        {
            if (t == Transport.Lan && lan != null)
            {
                bool reliable = msg[0] != Ping && msg[0] != Pong;
                if (!lan.Send(peer, msg, reliable) && reliable)
                    Detail("LAN send to " + PeerName(peer) + " failed (peer not connected)");
                return;
            }
            if (t == Transport.Cloud && cloud != null)
            {
                // PING and PONG may go straight to the other PC (the room list's ping of the direct link); the rest is ordered
                bool reliable = msg[0] != Ping && msg[0] != Pong;
                if (!cloud.Send(peer, msg, reliable) && reliable)
                    Detail("online send to " + PeerName(peer) + " failed (the online lobby isn't connected)");
                return;
            }
            if (steam == null)
                return;
            if (!Native.SteamAPI_ISteamNetworking_SendP2PPacket(steam.Networking, peer, msg, (uint)msg.Length, Steam.SendReliable, 0))
                log("P2P send to " + peer + " failed");
        }

        // Active transport for a peer: Lan > Steam > Cloud.
        Transport TransportFor(ulong peer)
        {
            if (lan != null && lan.HasPeer(peer))
                return Transport.Lan;
            if (via.TryGetValue(peer, out var t))
            {
                if (t == Transport.Lan && lan != null) return Transport.Lan;
                if (t == Transport.Steam && steam != null) return Transport.Steam;
                if (t == Transport.Cloud && cloud != null) return Transport.Cloud;
            }
            if (steam != null) return Transport.Steam;
            if (cloud != null) return Transport.Cloud;
            return Transport.Lan;
        }

        // Steam: a P2P session with this PC is welcome (nothing to do for LAN or online lobby peers)
        void Accept(ulong peer)
        {
            if (steam != null && !loopback && TransportFor(peer) == Transport.Steam)
                Native.SteamAPI_ISteamNetworking_AcceptP2PSessionWithUser(steam.Networking, peer);
        }

        readonly byte[] p2pBuf = new byte[1 << 20];
        void ReadP2P()
        {
            while (Native.SteamAPI_ISteamNetworking_IsP2PPacketAvailable(steam.Networking, out uint usize, 1))
            {
                if (!Native.SteamAPI_ISteamNetworking_ReadP2PPacket(steam.Networking, p2pBuf, (uint)p2pBuf.Length, out usize, out ulong ufrom, 1) || usize < 4)
                    break;
                if (lan == null || !lan.HasPeer(ufrom))
                    via[ufrom] = Transport.Steam;
                if (usize == 12 && p2pBuf[0] == Echo)
                {
                    SendEcho(ufrom, EchoBack, p2pBuf, 4);
                    continue;
                }
                if (usize == 12 && p2pBuf[0] == EchoBack)
                {
                    if (paths.TryGetValue(ufrom, out var path))
                        path.Steam.Answer(BitConverter.ToInt64(p2pBuf, 4));
                    continue;
                }
                HandleUdp(ufrom, p2pBuf, (int)usize);
            }
            while (Native.SteamAPI_ISteamNetworking_IsP2PPacketAvailable(steam.Networking, out uint size, 0))
            {
                if (!Native.SteamAPI_ISteamNetworking_ReadP2PPacket(steam.Networking, p2pBuf, (uint)p2pBuf.Length, out size, out ulong from, 0) || size < 5)
                    break;
                var msg = new byte[size];
                Buffer.BlockCopy(p2pBuf, 0, msg, 0, (int)size);
                if (msg[0] != Hello && (lan == null || !lan.HasPeer(from)))
                    via[from] = Transport.Steam;
                Handle(from, msg, Transport.Steam);
            }
        }

        void ReadLoopback()
        {
            while (loop.TryDequeue(out var m))
                Handle(m.Item1, m.Item2, Transport.Steam);
            while (udpLoop.TryDequeue(out var u))
                HandleUdp(u.Item1, u.Item2, u.Item2.Length);
        }

        // a P2P message from peer
        void Handle(ulong peer, byte[] msg, Transport fromTransport)
        {
            byte type = msg[0];
            uint id = BitConverter.ToUInt32(msg, 1);
            string key = Key(peer, id);
            // the first PING and PONG of each PC only: one every 5 s per host filled the log, and a report keeps just its end (#297)
            if (type != Hello && ((type != Ping && type != Pong) || pingNoted.Add(peer + " " + type)))
                Detail("tunnel in from " + peer + ": " + TypeName(type) + " connection " + id + (msg.Length > 5 ? ", " + (msg.Length - 5) + " bytes" : ""));
            switch (type)
            {
                case Ping:
                    // answered at once on the same transport it arrived on; not through the online lobby's relay
                    if (!loopback && fromTransport == Transport.Cloud && cloud != null && cloud.Route(peer) != "direct")
                        break;
                    msg[0] = Pong;
                    if (loopback)
                        loop.Enqueue(Tuple.Create(peer == LoopHostSide ? MyID : LoopHostSide, msg));
                    else
                        SendOn(peer, msg, fromTransport);
                    break;
                case Pong:
                    HandlePong(loopback ? MyID : peer, msg);
                    break;
                case Mail:
                    HandleMail(peer, msg);
                    break;
                case Studio:
                    HandleStudio(peer, msg);
                    break;
                case ModFile:
                    HandleMod(peer, msg); // ModShare.cs
                    break;
                case Open:
                {
                    // a player's game connects to this PC's server: made on the connection's own thread (the P2P loop
                    // doesn't wait for this PC's server); what comes in meanwhile waits in Pending
                    var c = new Conn { Peer = peer, Id = id, Tcp = new TcpClient { NoDelay = true }, Pending = new List<byte[]>() };
                    conns[key] = c;
                    new Thread(() =>
                    {
                        var watch = System.Diagnostics.Stopwatch.StartNew();
                        try
                        {
                            c.Tcp.Connect(IPAddress.Loopback, ServerPort);
                            lock (c)
                            {
                                foreach (var p in c.Pending)
                                    c.Tcp.GetStream().Write(p, 0, p.Length);
                                c.Pending = null;
                            }
                        }
                        catch (Exception ex)
                        {
                            log("This PC's server didn't take a player's connection (" + watch.Elapsed.TotalSeconds.ToString("0.0") + " s): " + ex.Message);
                            c.Closed = true;
                            Send(peer, Close, id, null, 0);
                            CloseConn(c);
                            return;
                        }
                        log("A player (" + peer + ") connects to this PC's server, connection " + id +
                            (watch.Elapsed.TotalSeconds >= 1 ? " (the server took " + watch.Elapsed.TotalSeconds.ToString("0.0") + " s to take it)" : ""));
                        Pump(c);
                    }) { IsBackground = true }.Start();
                    break;
                }
                case Data:
                    if (conns.TryGetValue(key, out var d))
                    {
                        d.Received += msg.Length - 5;
                        d.AwaitingReply = false;
                        lock (d)
                        {
                            if (d.Pending != null)
                            {
                                var piece = new byte[msg.Length - 5];
                                Buffer.BlockCopy(msg, 5, piece, 0, piece.Length);
                                d.Pending.Add(piece);
                                break;
                            }
                        }
                        try { d.Tcp.GetStream().Write(msg, 5, msg.Length - 5); }
                        catch { CloseConn(d); }
                    }
                    break;
                case Close:
                    if (conns.TryGetValue(key, out var x))
                    {
                        x.Closed = true;
                        CloseConn(x);
                    }
                    break;
            }
        }

        // ------------------------------------------------------------ profiles ("mail" between the servers)
        // The servers carry a player's profile to the room host's server and back (the server's guestprofile.h). The bridge
        // takes the server's mail from GET /api/guest/outbox, sends it over P2P as [6][flags u32: 1 = gzip][JSON], hands mail
        // from other PCs to POST /api/guest/inbox with the sender's Steam ID (Steam vouches for it) and answers with an ack;
        // the sender's server learns the outcome from POST /api/guest/sent. A host's lobby is joined first (the host accepts
        // only its lobby members' P2P sessions); no ack within 20 s = failed.
        class OutMail
        {
            public int Id;
            public ulong To;
            public string Text;
            public DateTime Deadline, SentAt;
            public bool Sent;
        }
        // a profile (20-200 KB of text, gzipped) over a slow Steam connection took 25 s: 20 s was too short until v1.1.40
        const int MailSeconds = 90;
        readonly List<OutMail> outMail = new List<OutMail>();
        readonly HashSet<ulong> mailPeers = new HashSet<ulong>();
        readonly HttpClient mailHttp = new HttpClient { Timeout = TimeSpan.FromSeconds(15) };

        // text: GET /api/guest/outbox's answer (ServerLoop)
        void PollMail(string text)
        {
            if (text == null)
                return; // the server isn't up, or is older than this bridge
            Dictionary<string, object> box;
            try { box = json.Deserialize<Dictionary<string, object>>(text); }
            catch { return; }
            if (box.TryGetValue("peers", out var peers) && peers is System.Collections.IEnumerable pl)
                foreach (var p in pl)
                    if (ulong.TryParse(p?.ToString(), out ulong id) && id != 0)
                    {
                        // the PCs this server expects profiles from (its players' hosts, its guests): their P2P is welcome
                        if (mailPeers.Add(id))
                            Detail("P2P sessions from " + id + " are accepted (profiles)");
                        Accept(id);
                    }
            if (box.TryGetValue("mail", out var mail) && mail is System.Collections.IEnumerable ml)
                foreach (Dictionary<string, object> m in ml)
                {
                    if (!ulong.TryParse(m["to"]?.ToString(), out ulong to))
                        continue;
                    outMail.Add(new OutMail { Id = Convert.ToInt32(m["id"]), To = to, Text = m["text"]?.ToString() ?? "{}", Deadline = DateTime.UtcNow.AddSeconds(MailSeconds) });
                    Detail("mail " + m["id"] + " for " + to + ", " + ((string)m["text"]).Length + " characters");
                }
            foreach (var m in outMail.ToList())
            {
                if (m.Sent)
                {
                    if (DateTime.UtcNow > m.Deadline)
                    {
                        outMail.Remove(m);
                        log("Profile mail " + m.Id + " to " + PeerName(m.To) + ": no answer in " + MailSeconds + " s. " + LinkState(m.To));
                        MailSent(m.Id, false, "no answer from the other PC");
                    }
                    continue;
                }
                // a host's server takes P2P only from its lobby's members: join it first
                var h = hosts.Values.FirstOrDefault(x => x.SteamID == m.To);
                if (h != null && !h.Joined && h.Via == Transport.Steam && !loopback && steam != null)
                {
                    if (h.PendingJoin == 0)
                        h.PendingJoin = Native.SteamAPI_ISteamMatchmaking_JoinLobby(steam.Matchmaking, h.Lobby);
                    if (DateTime.UtcNow > m.Deadline)
                    {
                        outMail.Remove(m);
                        MailSent(m.Id, false, "couldn't join " + h.Name + "'s Steam lobby");
                    }
                    continue;
                }
                var payload = Gzip(Encoding.UTF8.GetBytes("{\"t\":\"mail\",\"id\":" + m.Id + ",\"body\":" + m.Text + "}"));
                var msg = new byte[5 + payload.Length];
                msg[0] = Mail;
                BitConverter.GetBytes(1u).CopyTo(msg, 1);
                payload.CopyTo(msg, 5);
                Accept(m.To);
                if (loopback)
                    loop.Enqueue(Tuple.Create(MyID, msg));
                else
                    SendRaw(m.To, msg);
                m.Sent = true;
                m.SentAt = DateTime.UtcNow;
                m.Deadline = m.SentAt.AddSeconds(MailSeconds);
                MailLog(m.Text, "Profile mail " + m.Id + " sent to " + (h?.Name ?? m.To.ToString()) + " (" + payload.Length / 1024 + " KB)");
            }
        }

        // a page's requests and answers are many and small: only in the detailed log
        void MailLog(string body, string line)
        {
            int at = body == null ? -1 : body.IndexOf("\"kind\":\"page", StringComparison.Ordinal);
            if (at >= 0 && body.Length < 400000)
                Detail(line);
            else
                log(line);
        }

        // (on its own thread: callers hold Steam.Lock)
        void MailSent(int id, bool ok, string error)
        {
            var body = json.Serialize(new Dictionary<string, object> { { "id", id }, { "ok", ok }, { "error", error ?? "" } });
            new Thread(() =>
            {
                try { mailHttp.PostAsync(apiUrl + "/api/guest/sent", new StringContent(body, Encoding.UTF8, "application/json")).GetAwaiter().GetResult(); }
                catch (Exception ex) { log("Couldn't tell this PC's server about profile mail " + id + ": " + ex.Message); }
            }) { IsBackground = true }.Start();
        }

        void HandleMail(ulong peer, byte[] msg)
        {
            string text;
            try
            {
                text = BitConverter.ToUInt32(msg, 1) == 1 ? Encoding.UTF8.GetString(Gunzip(msg, 5)) : Encoding.UTF8.GetString(msg, 5, msg.Length - 5);
            }
            catch (Exception ex)
            {
                log("Bad profile mail from " + peer + ": " + ex.Message);
                return;
            }
            // the "t" and "id" fields lead the text: read them without parsing the (big) body
            var head = text.Length > 200 ? text.Substring(0, 200) : text;
            var t = System.Text.RegularExpressions.Regex.Match(head, "^\\{\"t\":\"(\\w+)\",\"id\":(\\d+)");
            if (!t.Success)
                return;
            int id = int.Parse(t.Groups[2].Value);
            if (t.Groups[1].Value == "ack")
            {
                var m = outMail.FirstOrDefault(x => x.Id == id && (x.To == peer || loopback));
                if (m == null)
                    return;
                outMail.Remove(m);
                var ack = json.Deserialize<Dictionary<string, object>>(text);
                bool ok = ack.TryGetValue("ok", out var o) && o is bool b && b;
                string error = ack.TryGetValue("error", out var e) ? e?.ToString() : null;
                double took = (DateTime.UtcNow - m.SentAt).TotalSeconds;
                MailLog(m.Text, "Profile mail " + id + " " + (ok ? "taken by" : "refused by (" + error + ")") + " " + peer + (took >= 5 ? " after " + took.ToString("0") + " s" : ""));
                MailSent(id, ok, error);
                return;
            }
            if (t.Groups[1].Value != "mail")
                return;
            int bodyAt = text.IndexOf(",\"body\":", StringComparison.Ordinal);
            string bodyText = bodyAt < 0 ? "null" : text.Substring(bodyAt + 8, text.Length - bodyAt - 9);
            string post = "{\"from\":\"" + (loopback ? MyID : peer) + "\",\"body\":" + bodyText + "}";
            // to this PC's server on a thread of its own (the P2P loop doesn't wait for it), then the ack
            new Thread(() =>
            {
                bool taken = false;
                string why = "this PC's server didn't answer";
                try
                {
                    var resp = mailHttp.PostAsync(apiUrl + "/api/guest/inbox", new StringContent(post, Encoding.UTF8, "application/json")).GetAwaiter().GetResult();
                    var answer = json.Deserialize<Dictionary<string, object>>(resp.Content.ReadAsStringAsync().GetAwaiter().GetResult());
                    taken = answer.TryGetValue("ok", out var o) && o is bool b && b;
                    why = answer.TryGetValue("error", out var e) ? e?.ToString() : null;
                }
                catch (Exception ex) { why = "this PC's server: " + ex.Message; }
                MailLog(taken ? bodyText : null, "Profile mail from " + peer + (taken ? " handed to this PC's server" : " not taken: " + why));
                var reply = Encoding.UTF8.GetBytes(json.Serialize(new Dictionary<string, object> { { "t", "ack" }, { "id", id }, { "ok", taken }, { "error", why ?? "" } }));
                var r = new byte[5 + reply.Length];
                r[0] = Mail;
                reply.CopyTo(r, 5);
                if (loopback)
                    loop.Enqueue(Tuple.Create(LoopHostSide, r));
                else
                    lock (Steam.Lock)
                        SendRaw(peer, r);
            }) { IsBackground = true }.Start();
        }

        static byte[] Gzip(byte[] data)
        {
            using (var m = new MemoryStream())
            {
                using (var z = new System.IO.Compression.GZipStream(m, System.IO.Compression.CompressionLevel.Optimal, true))
                    z.Write(data, 0, data.Length);
                return m.ToArray();
            }
        }

        static byte[] Gunzip(byte[] data, int offset)
        {
            using (var z = new System.IO.Compression.GZipStream(new MemoryStream(data, offset, data.Length - offset), System.IO.Compression.CompressionMode.Decompress))
            using (var m = new MemoryStream())
            {
                z.CopyTo(m);
                return m.ToArray();
            }
        }

        // ------------------------------------------------------------ Studio maps
        // Lobby data "studio0".."studio<n-1>" (n = "studioparts"): {"maps": [...], "have": [code...]} from GET /studio/net/catalog.
        // P2P (reliable, channel 0): [7][message u32][part u16][parts u16][a piece of the gzipped JSON]; big maps come in parts.
        //   {"t":"get","q":N,"key":"<share code, slot id or resource id>"}  ->  {"t":"map","q":N,"ok":true,"slot":{...},"vxl":"<base64>"}
        //   (or "ok":false). The asking PC tries the players whose lobby lists the map, the hosts it joined and the players on
        //   its server first, then everyone else.
        string publishedStudio = null;
        int nextStudioMessage = 1;
        readonly HttpClient studioHttp = new HttpClient { Timeout = TimeSpan.FromSeconds(30) };

        class StudioRequest
        {
            public int Id;
            public string Key;
            public int Wave;
            public DateTime WaveEnds, Ends;
            public readonly HashSet<ulong> Asked = new HashSet<ulong>(), Answered = new HashSet<ulong>();
        }
        readonly Dictionary<int, StudioRequest> studioRequests = new Dictionary<int, StudioRequest>();

        class Partial
        {
            public byte[][] Parts;
            public int Got;
            public DateTime Started;
        }
        readonly Dictionary<string, Partial> partials = new Dictionary<string, Partial>();

        // catalog: GET /studio/net/catalog's answer (ServerLoop)
        void PublishStudio(string catalog)
        {
            if (catalog == null)
                return; // the server isn't up, or is older than this bridge
            if (catalog == publishedStudio)
                return;
            publishedStudio = catalog;
            PublishCloud();
            PublishLan();
            if (myLobby == 0)
                return;
            var parts = new List<string>();
            for (int i = 0; i < catalog.Length; i += 7000)
                parts.Add(catalog.Substring(i, Math.Min(7000, catalog.Length - i)));
            for (int i = 0; i < parts.Count; i++)
                steam.SetLobbyData(myLobby, "studio" + i, parts[i]);
            steam.SetLobbyData(myLobby, "studioparts", parts.Count.ToString());
            try
            {
                var maps = json.Deserialize<Dictionary<string, object>>(catalog)["maps"] as System.Collections.ICollection;
                log("Studio: " + (maps?.Count ?? 0) + " published maps of this PC are in the online list");
            }
            catch { }
        }

        void ReadStudioCatalog(Host h, string text)
        {
            h.Maps = new List<object>();
            h.Have = new List<object>();
            if (string.IsNullOrEmpty(text))
                return;
            try
            {
                var c = json.Deserialize<Dictionary<string, object>>(text);
                if (c.TryGetValue("maps", out var m) && m is System.Collections.IEnumerable ml)
                    foreach (var x in ml)
                        h.Maps.Add(x);
                if (c.TryGetValue("have", out var hv) && hv is System.Collections.IEnumerable hl)
                    foreach (var x in hl)
                        h.Have.Add(x);
            }
            catch (Exception ex) { Detail("Bad Studio list from " + h.Name + ": " + ex.Message); }
        }

        // ------------------------------------------------------------ families (the server's manager/familynet.h)
        // This PC's families: POST /api/family/presence {me, name} -> {"families": [...]}, published as lobby data "family"
        // (Steam), "family" in the online lobby's data and in the LAN meta. The other PCs' go to Data/RemoteFamilies.json
        // {"pcs": [{id, name}] (every PC listed: their server mail can go now), "families": [{..., "pc"}]}.
        string publishedFamilies = null;

        void PublishFamilies(string answer)
        {
            if (answer == null)
                return; // the server isn't up, or is older than this bridge
            string list;
            try
            {
                var d = json.Deserialize<Dictionary<string, object>>(answer);
                list = d.TryGetValue("families", out var f) && f is System.Collections.ICollection c && c.Count > 0 ? json.Serialize(f) : "";
            }
            catch { return; }
            if (list.Length > 7000)
                list = "";
            if (list == publishedFamilies)
                return;
            publishedFamilies = list;
            log(list == "" ? "No family of this PC is published." : "This PC's families are visible to other players.");
            PublishCloud();
            PublishLan();
            if (myLobby != 0)
                steam.SetLobbyData(myLobby, "family", list);
        }

        void WriteRemoteFamilies()
        {
            var pcs = new List<object>();
            var families = new List<object>();
            foreach (var h in hosts.Values)
            {
                if (h.SteamID == MyID)
                    continue;
                pcs.Add(new Dictionary<string, object> { { "id", h.SteamID.ToString() }, { "name", h.Name ?? "" } });
                if (string.IsNullOrEmpty(h.Families))
                    continue;
                try
                {
                    if (json.DeserializeObject(h.Families) is object[] list)
                        foreach (var o in list)
                            if (o is Dictionary<string, object> fam)
                            {
                                fam["pc"] = h.SteamID.ToString();
                                families.Add(fam);
                            }
                }
                catch { }
            }
            string text = json.Serialize(new Dictionary<string, object> { { "pcs", pcs }, { "families", families } });
            if (text == writtenFamilies)
                return; // the server reloads it when its time changes
            writtenFamilies = text;
            WriteJson("RemoteFamilies.json", new Dictionary<string, object> { { "pcs", pcs }, { "families", families } });
        }
        string writtenFamilies = null;

        void WriteStudioNet()
        {
            var list = new List<object>();
            foreach (var h in hosts.Values)
                list.Add(new Dictionary<string, object> { { "steamID", h.SteamID.ToString() }, { "name", h.Name ?? "" }, { "maps", h.Maps }, { "have", h.Have } });
            WriteJson("StudioNet.json", new Dictionary<string, object> {
                { "updated", (long)(DateTime.UtcNow - new DateTime(1970, 1, 1)).TotalSeconds }, { "hosts", list } });
        }

        static string Str(object o) => o?.ToString() ?? "";

        bool HostHasMap(Host h, string key)
        {
            string code = key.Replace("-", "").ToUpperInvariant();
            foreach (var o in h.Maps)
                if (o is Dictionary<string, object> m && (Str(m.TryGetValue("id", out var a) ? a : null) == key ||
                    Str(m.TryGetValue("resource_id", out var b) ? b : null) == key ||
                    Str(m.TryGetValue("code", out var c) ? c : null).Replace("-", "") == code))
                    return true;
            foreach (var o in h.Have)
                if (Str(o).Replace("-", "") == code)
                    return true;
            return false;
        }

        // text: GET /studio/net/outbox's answer (ServerLoop)
        void PollStudio(string text)
        {
            if (text == null)
                return;
            try
            {
                if (json.Deserialize<Dictionary<string, object>>(text)["requests"] is System.Collections.IEnumerable list)
                    foreach (Dictionary<string, object> r in list)
                    {
                        var req = new StudioRequest { Id = Convert.ToInt32(r["id"]), Key = Str(r["key"]), Ends = DateTime.UtcNow.AddSeconds(60) };
                        studioRequests[req.Id] = req;
                        log("Studio: looking for map " + req.Key + " on the other players' PCs");
                        AskWave(req);
                    }
            }
            catch (Exception ex) { log("Studio: bad request list: " + ex.Message); }
            var now = DateTime.UtcNow;
            foreach (var req in studioRequests.Values.ToList())
            {
                bool waveOver = now > req.WaveEnds || req.Asked.All(p => req.Answered.Contains(p));
                if (!waveOver)
                    continue;
                if (req.Wave == 1 && now < req.Ends)
                {
                    req.Wave = 2;
                    if (AskWave(req))
                        continue;
                }
                studioRequests.Remove(req.Id);
                log("Studio: nobody online has map " + req.Key);
                StudioResult("{\"id\":" + req.Id + ",\"ok\":false,\"error\":\"No player online has this map.\"}");
            }
            foreach (var k in partials.Where(x => (now - x.Value.Started).TotalSeconds > 120).Select(x => x.Key).ToList())
                partials.Remove(k);
        }

        // wave 1: the PCs likely to have it; wave 2: everyone else. False when nobody was left to ask.
        bool AskWave(StudioRequest req)
        {
            if (req.Wave == 0)
                req.Wave = 1;
            var who = new List<ulong>();
            if (loopback)
                who.Add(MyID);
            else if (req.Wave == 1)
            {
                who.AddRange(hosts.Values.Where(h => HostHasMap(h, req.Key) || h.Joined).Select(h => h.SteamID));
                who.AddRange(remotes.Keys);
            }
            else
                who.AddRange(hosts.Keys);
            who = who.Distinct().Where(p => !req.Asked.Contains(p)).ToList();
            if (who.Count == 0)
            {
                req.WaveEnds = DateTime.MinValue;
                return false;
            }
            var ask = "{\"t\":\"get\",\"q\":" + req.Id + ",\"key\":" + json.Serialize(req.Key) + "}";
            foreach (var p in who)
            {
                req.Asked.Add(p);
                SendStudio(p, ask);
            }
            req.WaveEnds = DateTime.UtcNow.AddSeconds(15);
            Detail("Studio: asked " + who.Count + " PC(s) for map " + req.Key + " (round " + req.Wave + ")");
            return true;
        }

        void SendStudio(ulong peer, string text)
        {
            var data = Gzip(Encoding.UTF8.GetBytes(text));
            const int Piece = 400000;
            int parts = Math.Max(1, (data.Length + Piece - 1) / Piece);
            uint id = (uint)Interlocked.Increment(ref nextStudioMessage);
            for (int i = 0; i < parts; i++)
            {
                int n = Math.Min(Piece, data.Length - i * Piece);
                var msg = new byte[9 + n];
                msg[0] = Studio;
                BitConverter.GetBytes(id).CopyTo(msg, 1);
                BitConverter.GetBytes((ushort)i).CopyTo(msg, 5);
                BitConverter.GetBytes((ushort)parts).CopyTo(msg, 7);
                Buffer.BlockCopy(data, i * Piece, msg, 9, n);
                if (loopback)
                    loop.Enqueue(Tuple.Create(MyID, msg));
                else
                    lock (Steam.Lock)
                    {
                        Accept(peer);
                        SendRaw(peer, msg);
                    }
            }
        }

        void HandleStudio(ulong peer, byte[] msg)
        {
            if (msg.Length < 9)
                return;
            uint id = BitConverter.ToUInt32(msg, 1);
            int part = BitConverter.ToUInt16(msg, 5), parts = BitConverter.ToUInt16(msg, 7);
            if (parts == 0 || part >= parts || parts > 200)
                return;
            string key = peer + ":" + id;
            if (!partials.TryGetValue(key, out var pm))
                partials[key] = pm = new Partial { Parts = new byte[parts][], Started = DateTime.UtcNow };
            if (pm.Parts.Length != parts || pm.Parts[part] != null)
                return;
            pm.Parts[part] = msg.Skip(9).ToArray();
            if (++pm.Got < parts)
                return;
            partials.Remove(key);
            string text;
            try
            {
                var all = pm.Parts.SelectMany(x => x).ToArray();
                text = Encoding.UTF8.GetString(Gunzip(all, 0));
            }
            catch (Exception ex)
            {
                log("Studio: bad message from " + peer + ": " + ex.Message);
                return;
            }
            var head = text.Length > 300 ? text.Substring(0, 300) : text;
            var t = System.Text.RegularExpressions.Regex.Match(head, "^\\{\"t\":\"(\\w+)\",\"q\":(\\d+)");
            if (!t.Success)
                return;
            int q = int.Parse(t.Groups[2].Value);
            string from = hosts.TryGetValue(peer, out var fh) ? fh.Name : peer.ToString();
            if (t.Groups[1].Value == "get")
            {
                // another PC wants a map: this PC's server gives it (or says it hasn't got it)
                string wanted;
                try { wanted = Str(json.Deserialize<Dictionary<string, object>>(text)["key"]); }
                catch { return; }
                new Thread(() =>
                {
                    string answer;
                    try { answer = studioHttp.GetStringAsync(apiUrl + "/studio/net/export?key=" + Uri.EscapeDataString(wanted)).GetAwaiter().GetResult(); }
                    catch (Exception ex) { answer = "{\"ok\":false,\"error\":" + json.Serialize("this PC's server: " + ex.Message) + "}"; }
                    if (!answer.StartsWith("{"))
                        answer = "{\"ok\":false}";
                    bool ok = answer.StartsWith("{\"ok\":true");
                    if (ok)
                        log("Studio: sending map " + wanted + " to " + from + " (" + answer.Length / 1024 + " KB)");
                    SendStudio(peer, "{\"t\":\"map\",\"q\":" + q + "," + answer.Substring(1));
                }) { IsBackground = true }.Start();
                return;
            }
            if (t.Groups[1].Value != "map" || !studioRequests.TryGetValue(q, out var req) || !req.Asked.Contains(peer))
                return;
            req.Answered.Add(peer);
            if (!head.Contains("\"ok\":true"))
                return;
            // the map: to this PC's server, with who sent it
            studioRequests.Remove(q);
            int okAt = text.IndexOf("\"ok\":true", StringComparison.Ordinal);
            log("Studio: got map " + req.Key + " from " + from + " (" + text.Length / 1024 + " KB)");
            StudioResult("{\"id\":" + q + ",\"from\":" + json.Serialize(from) + "," + text.Substring(okAt));
        }

        // (on its own thread: callers hold Steam.Lock)
        void StudioResult(string body)
        {
            new Thread(() =>
            {
                try { studioHttp.PostAsync(apiUrl + "/studio/net/result", new StringContent(body, Encoding.UTF8, "application/json")).GetAwaiter().GetResult(); }
                catch (Exception ex) { log("Studio: couldn't hand the result to this PC's server: " + ex.Message); }
            }) { IsBackground = true }.Start();
        }

        // ------------------------------------------------------------ match traffic (UDP)
        delegate void UdpReceived(int portID, IPEndPoint from, byte[] data, int n);

        // two UDP sockets on 127.0.0.1 (portID 0 and 1) with a receive thread each
        UdpClient[] OpenUdp(int port0, int port1, UdpReceived received)
        {
            var socks = new UdpClient[2];
            int[] ports = { port0, port1 };
            for (int i = 0; i < 2; i++)
            {
                try
                {
                    var u = new UdpClient(new IPEndPoint(IPAddress.Loopback, ports[i]));
                    u.Client.IOControl(-1744830452, new byte[] { 0 }, null); // SIO_UDP_CONNRESET off: an ICMP reply doesn't end the socket
                    socks[i] = u;
                    int portID = i;
                    new Thread(() =>
                    {
                        var from = new IPEndPoint(IPAddress.Any, 0);
                        while (true)
                        {
                            byte[] data;
                            try { data = u.Receive(ref from); }
                            catch (ObjectDisposedException) { return; }
                            catch (SocketException) { continue; }
                            received(portID, from, data, data.Length);
                        }
                    }) { IsBackground = true }.Start();
                }
                catch (Exception ex) { log("UDP port " + ports[i] + " is busy: " + ex.Message); }
            }
            return socks;
        }

        static void CloseUdp(UdpClient[] socks)
        {
            if (socks != null)
                foreach (var u in socks)
                    try { u?.Close(); } catch { }
        }

        int MyPortID(int port)
        {
            int id = port == myPort0 && port != 0 ? 0 : port == myPort1 && port != 0 ? 1 : -1;
            if (id < 0)
            {
                if (port == 0)
                    return -1;
                if (seenPort1 != port)
                    UdpNote("this PC's game sends from port " + port + ", not one of its holepunch ports (" + myPort0 + ", " + myPort1 + "): used as its client port");
                id = 1;
            }
            if (id == 0)
                seenPort0 = port;
            else
                seenPort1 = port;
            return id;
        }
        int ReplyPort(int portID) => portID == 0 ? (seenPort0 != 0 ? seenPort0 : myPort0) : (seenPort1 != 0 ? seenPort1 : myPort1);

        void SendUdp(ulong peer, byte direction, int hostPortID, int playerPortID, byte[] data, int n)
        {
            if (System.Threading.Interlocked.Increment(ref udpToPeer) == 1)
                UdpNote("first match packet from this PC's game to " + peer + " (" + (direction == 0 ? "to their room" : "to their game in this PC's room") + ", " + n + " bytes)");
            Detail("UDP out to " + peer + " (" + (direction == 0 ? "their room's host" : "their game in this PC's room") + "), host port " + hostPortID +
                ", player port " + playerPortID + ", " + n + " bytes: " + Peek(data, 0, n));
            var msg = new byte[4 + n];
            msg[0] = Udp;
            msg[1] = direction;
            msg[2] = (byte)hostPortID;
            msg[3] = (byte)playerPortID;
            Buffer.BlockCopy(data, 0, msg, 4, n);
            if (loopback)
            {
                udpLoop.Enqueue(Tuple.Create(peer == LoopHostSide ? MyID : LoopHostSide, msg));
                return;
            }
            var path = paths.GetOrAdd(peer, _ => new MatchPath());
            path.LastPacket = DateTime.UtcNow;
            var t = TransportFor(peer);
            if (t == Transport.Lan && lan != null)
            {
                lan.Send(peer, msg, msg.Length > UnreliableMax);
                return;
            }
            if (t == Transport.Cloud && cloud != null)
            {
                cloud.Send(peer, msg, msg.Length > UnreliableMax);
                return;
            }
            if (path.Direct && msg.Length <= UnreliableMax && cloud != null && cloud.SendDirectOnly(peer, msg) && !cloud.DirectQuiet(peer))
                return;
            lock (Steam.Lock)
            {
                if (steam == null)
                    return;
                Native.SteamAPI_ISteamNetworking_SendP2PPacket(steam.Networking, peer, msg, (uint)msg.Length,
                    msg.Length <= UnreliableMax ? 0 : Steam.SendReliable, 1);
            }
        }
        readonly ConcurrentQueue<Tuple<ulong, byte[]>> udpLoop = new ConcurrentQueue<Tuple<ulong, byte[]>>();

        // a UDP packet from the other PC: to this PC's game, from the socket that stands for the other game
        void HandleUdp(ulong peer, byte[] buf, int size)
        {
            if (buf[0] != Udp)
                return;
            int direction = buf[1], hostPortID = buf[2] & 1, playerPortID = buf[3] & 1;
            UdpClient from;
            int to;
            if (System.Threading.Interlocked.Increment(ref udpFromPeer) == 1)
                UdpNote("first match packet from " + peer + " (" + (direction == 1 ? "their game hosts the room this PC joined" : "their game joined this PC's room") + ", " + (size - 4) + " bytes)");
            if (direction == 1)
            {
                // the host PC's game -> this PC's game (this PC joined that host)
                var h = hosts.Values.FirstOrDefault(x => x.SteamID == (loopback ? MyID : peer));
                if (h?.Udp == null)
                {
                    Dropped("a packet from host " + peer + ", whose lobby this PC doesn't know (no 31000+ ports for it)");
                    return;
                }
                from = h.Udp[hostPortID];
                to = ReplyPort(playerPortID);
            }
            else
            {
                // a remote player's game -> this PC's game (the room host)
                if (!remotes.TryGetValue(loopback ? MyID : peer, out var r) || r.Udp == null)
                {
                    Dropped("a packet from player " + peer + ", who isn't on this PC's server (no 33000+ ports for them)");
                    return;
                }
                from = r.Udp[playerPortID];
                to = ReplyPort(hostPortID);
            }
            if (from == null || to == 0)
            {
                Dropped(from == null ? "a packet for a port this PC couldn't open" : "a packet: this PC's game ports are unknown (no holepunch to this PC's server yet)");
                return;
            }
            Detail("UDP in from " + peer + " (" + (direction == 1 ? "the host of the room this PC joined" : "a player in this PC's room") + "), host port " + hostPortID +
                ", player port " + playerPortID + ", " + (size - 4) + " bytes -> 127.0.0.1:" + to + " from :" + ((IPEndPoint)from.Client.LocalEndPoint).Port + ": " + Peek(buf, 4, size - 4));
            try { from.Send(buf.Skip(4).Take(size - 4).ToArray(), size - 4, new IPEndPoint(IPAddress.Loopback, to)); }
            catch (Exception ex) { Dropped("a packet to 127.0.0.1:" + to + ": " + ex.Message); }
        }

        void Dropped(string what)
        {
            System.Threading.Interlocked.Increment(ref udpDropped);
            UdpNote("dropped " + what);
        }

        // text: GET /api/udp's answer (ServerLoop): this PC's game ports and the remote players on this PC's server
        void ReadUdpState(string text)
        {
            var now = DateTime.UtcNow;
            if (now >= nextUdpReport && (udpToPeer != reportedTo || udpFromPeer != reportedFrom || udpDropped != reportedDropped))
            {
                nextUdpReport = now.AddSeconds(Verbose ? 5 : 15);
                reportedTo = udpToPeer;
                reportedFrom = udpFromPeer;
                reportedDropped = udpDropped;
                var extra = new List<string>();
                if (lan != null) extra.Add(lan.Totals());
                if (cloud != null) extra.Add(cloud.Totals());
                log("UDP: " + udpToPeer + " match packets sent to the other PC, " + udpFromPeer + " received, " + udpDropped + " dropped" +
                    (extra.Count > 0 ? " (" + string.Join("; ", extra) + ")" : ""));
            }
            if (text == null)
                return;
            Dictionary<string, object> state;
            try { state = json.Deserialize<Dictionary<string, object>>(text); }
            catch { return; }
            if (state["myPorts"] is System.Collections.IList ports && ports.Count == 2)
            {
                int p0 = Convert.ToInt32(ports[0]), p1 = Convert.ToInt32(ports[1]);
                if (p0 != myPort0 || p1 != myPort1)
                    log("This PC's game uses UDP ports " + p0 + " (server) and " + p1 + " (client)");
                myPort0 = p0;
                myPort1 = p1;
            }
            var seen = new HashSet<ulong>();
            if (state["remotes"] is System.Collections.IEnumerable list)
                foreach (Dictionary<string, object> r in list)
                {
                    if (!ulong.TryParse(r["steamID"].ToString(), out ulong id))
                        continue;
                    int slot = Convert.ToInt32(r["slot"]);
                    seen.Add(id);
                    if (remotes.TryGetValue(id, out var old) && old.Slot == slot)
                        continue;
                    if (old != null)
                        CloseUdp(old.Udp);
                    var remote = new Remote { SteamID = id, Slot = slot };
                    remote.Udp = OpenUdp(HostUdpBase + slot * 2, HostUdpBase + slot * 2 + 1, (portID, from, data, n) =>
                    {
                        // this PC's game (the room host) -> the remote player's game
                        int mine = MyPortID(from.Port);
                        if (mine >= 0)
                            SendUdp(loopback ? MyID : id, 1, mine, portID, data, n);
                        else
                            Dropped("a packet from 127.0.0.1:" + from.Port + " to " + (HostUdpBase + slot * 2 + portID));
                    });
                    remotes[id] = remote;
                    log("Player " + id + " plays on this PC's server: their match traffic goes through 127.0.0.1:" + (HostUdpBase + slot * 2) + "-" + (HostUdpBase + slot * 2 + 1));
                }
            foreach (var gone in remotes.Keys.Where(k => !seen.Contains(k)).ToList())
            {
                CloseUdp(remotes[gone].Udp);
                remotes.Remove(gone);
            }
        }

        void CloseConn(Conn c)
        {
            conns.TryRemove(Key(c.Peer, c.Id), out _);
            try { c.Tcp.Close(); } catch { }
        }

        void Shutdown()
        {
            lan?.Stop();
            foreach (var c in conns.Values.ToList())
                CloseConn(c);
            foreach (var h in hosts.Values)
            {
                try { h.Listener.Stop(); } catch { }
                CloseUdp(h.Udp);
            }
            foreach (var r in remotes.Values)
                CloseUdp(r.Udp);
            lock (Steam.Lock)
            {
                if (steam != null && steam.IsAlive())
                {
                    if (myLobby != 0)
                        Native.SteamAPI_ISteamMatchmaking_LeaveLobby(steam.Matchmaking, myLobby);
                    foreach (var h in hosts.Values.Where(h => h.Joined && h.Via == Transport.Steam))
                        Native.SteamAPI_ISteamMatchmaking_LeaveLobby(steam.Matchmaking, h.Lobby);
                }
            }
            foreach (var f in new[] { "RemoteRooms.json", "SteamIdentity.json", "StudioNet.json", "RemoteFamilies.json" })
                try { File.Delete(Path.Combine(dataDir, f)); } catch { }
        }
    }

    static class Program
    {
        // the online lobby (mod/tools/lobby-worker, on Cloudflare Workers)
        const string DefaultLobby = "wss://csnz-revived-lobby.elserbe.workers.dev/ws";

        static int Main(string[] args)
        {
            string Arg(string name, string def = null)
            {
                int i = Array.IndexOf(args, name);
                return i >= 0 && i + 1 < args.Length ? args[i + 1] : def;
            }
            if (uint.TryParse(Arg("--owns"), out uint app) && Arg("--steam-api") != null)
                return Steam.CanStart(Arg("--steam-api"), app);
            var exeDir = AppDomain.CurrentDomain.BaseDirectory;
            var logPath = Arg("--log", Path.Combine(exeDir, "steambridge.log"));
            var logLock = new object();
            void Log(string line)
            {
                var text = DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss") + " " + line;
                Console.WriteLine(text);
                lock (logLock)
                    try { File.AppendAllText(logPath, text + Environment.NewLine); } catch { }
            }

            var steamApi = Arg("--steam-api");
            var dataDir = Arg("--data");
            bool useSteam = steamApi != null && !args.Contains("--no-steam");
            string lobbyUrl = args.Contains("--no-online") ? null : Arg("--online", DefaultLobby);
            bool useLan = args.Contains("--lan") && !args.Contains("--no-lan");
            if (dataDir == null || (!useSteam && lobbyUrl == null && !useLan))
            {
                Console.WriteLine("CSNZ-SteamBridge.exe --data <server Data folder> [--steam-api <game Bin\\steam_api.dll>] [--no-steam] " +
                    "[--online wss://<online lobby>/ws] [--no-online] [--lan] [--lan-port N] [--lan-udp-port N] [--lan-discovery-port N] " +
                    "[--lan-peers ip[:port],...] [--api http://127.0.0.1:30080] [--log file] [--loopback] [--verbose] [--port-shift N]");
                return 2;
            }
            if (int.TryParse(Arg("--port-shift"), out int shift) && shift != 0)
                Bridge.ShiftPorts(shift);
            // Spacewar: Steam's free test app, so every player can use lobbies and P2P
            Directory.SetCurrentDirectory(exeDir);
            if (useSteam)
                File.WriteAllText(Path.Combine(exeDir, "steam_appid.txt"), "480");

            Log("Bridge starting" + (args.Contains("--loopback") ? " (loopback test)" : "") + (args.Contains("--verbose") ? " (detailed logs)" : "") +
                (useSteam ? "" : " (without Steam)") + (lobbyUrl == null ? " (without the online lobby)" : "") + (useLan ? " (LAN on)" : ""));
            Steam steam = useSteam ? Steam.Start(steamApi, Log) : null;
            if (steam != null)
                Log("Steam user " + steam.MyName + " (" + steam.MySteamID + ")");
            else if (lobbyUrl == null && !useLan)
            {
                Log("Online play is off for this session; offline play works as always.");
                return 1;
            }
            else if (lobbyUrl != null)
                Log(useSteam ? "Steam isn't there: online play goes through the online lobby" + (useLan ? " and LAN." : " only (players without Steam, and the ones with it).") :
                               "Steam is off: online play goes through the online lobby" + (useLan ? " and LAN." : " only."));
            else
                Log("Running in offline LAN mode (no Steam, no internet required).");
            if (args.Contains("--loopback") && steam == null)
            {
                Log("The loopback test needs Steam.");
                return 1;
            }

            bool running = true;
            Console.CancelKeyPress += (s, e) => { e.Cancel = true; running = false; };
            // stops by itself when the stop file appears (the launcher's way to end it cleanly)
            var stopFile = Path.Combine(dataDir, "SteamBridge.stop");
            try { File.Delete(stopFile); } catch { }
            // another PC on the LAN with this PC's id (a copied mod folder, issue #216): this PC takes a new id and starts again
            while (true)
            {
                CloudNet cloud = null;
                LanNet lan = null;
                ulong myID = steam?.MySteamID ?? 0;
                string myName = steam?.MyName;
                string secret = null;
                if (lobbyUrl != null || (useLan && myID == 0))
                {
                    CloudNet.LoadIdentity(dataDir, myID, out ulong loadedId, out secret, Log);
                    myID = loadedId;
                    if (myName == null)
                        myName = "Player " + (myID & 0xFFFF).ToString("X4");
                }
                if (lobbyUrl != null)
                {
                    cloud = new CloudNet(lobbyUrl, myID, secret, Bridge.ModVersionText, Log, line => { if (args.Contains("--verbose")) Log("detail: " + line); });
                    cloud.NoDirect = args.Contains("--no-direct");
                }
                if (useLan)
                {
                    int.TryParse(Arg("--lan-discovery-port"), out int lanDiscPort);
                    int.TryParse(Arg("--lan-port"), out int lanTcpPort);
                    int.TryParse(Arg("--lan-udp-port"), out int lanUdpPort);
                    var lanPeerList = LanNet.ParsePeerList(Arg("--lan-peers"));
                    lan = new LanNet(myID, myName, Bridge.ModVersionText, lanDiscPort, lanTcpPort, lanUdpPort, lanPeerList,
                        Log, line => { if (args.Contains("--verbose")) Log("detail: " + line); });
                }
                var bridge = new Bridge(steam, cloud, lan, myID, myName, dataDir, Arg("--api", "http://127.0.0.1:30080"), args.Contains("--loopback"), Log) { Verbose = args.Contains("--verbose") };
                try
                {
                    bridge.Run(() => running && !File.Exists(stopFile) && !(steam == null && lan != null && lan.IdClash));
                }
                catch (Exception ex)
                {
                    Log("Bridge error: " + ex);
                }
                if (steam == null && lan != null && lan.IdClash && running && !File.Exists(stopFile))
                {
                    CloudNet.NewIdentity(dataDir, Log);
                    Thread.Sleep(2000); // the old run's threads and sockets close
                    Log("LAN play starts again with a new id for this PC.");
                    continue;
                }
                break;
            }
            try { File.Delete(stopFile); } catch { }
            if (steam != null && steam.IsAlive())
                lock (Steam.Lock)
                    Native.SteamAPI_Shutdown();
            Log("Bridge stopped.");
            return 0;
        }
    }
}
