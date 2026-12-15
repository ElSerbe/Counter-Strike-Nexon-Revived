// Local network (LAN) transport for CSNZ-SteamBridge: works completely offline (no Steam, no internet) and
// alongside Steam/CloudNet in hybrid mode (same peer ID, automatic LAN preference).
//  - Discovery: lightweight UDP broadcast beacon ("CZLN", port 30200) across every active IPv4 subnet's directed
//    broadcast address, plus optional manual direct-IP peers (--lan-peers) and private-IP Spacewar hints.
//  - Reliable channel 0 + metadata: one persistent TCP connection per peer (default port 30201, length-prefixed
//    frames) carrying HELLO, META (rooms + Studio catalog), MSG (Open/Data/Close/Mail/Studio/oversized UDP), and
//    KEEPALIVE. Keeps large room/Studio catalogs out of UDP broadcasts so nothing fragments.
//  - Unreliable channel 1: direct LAN UDP ("CZL", default port 30202) for low-latency match packets and PING/PONG.
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Text;
using System.Threading;
using System.Web.Script.Serialization;

namespace SteamBridge
{
    class LanHost
    {
        public ulong ID;
        public string Name = "", Version = "";
        public string Rooms = "", Studio = "", Families = "";
        public string RemoteKind = "local network";
        public DateTime LastSeen;
    }

    class LanNet
    {
        public const int DefaultDiscoveryPort = 30200;
        public const int DefaultTcpPort = 30201;
        public const int DefaultUdpPort = 30202;

        const byte Proto = 1;
        const byte FrameHello = 1, FrameMeta = 2, FrameMsg = 3, FrameKeepAlive = 4;
        const byte UdpData = 1, UdpProbe = 2, UdpProbeAck = 3;
        const int MaxFrameBytes = 8 * 1024 * 1024;
        const int MaxUdpDirect = 1200;

        public readonly ulong MyID;
        readonly string version;
        // this run's own mark, sent with the id: a beacon with this PC's id and another mark comes from another PC that
        // has the same CloudIdentity.json (a copied mod folder or a cloned disk: issue #216, LAN found nothing)
        public readonly string Inst = Guid.NewGuid().ToString("N").Substring(0, 12);
        // set when this PC has to take a new id (the other PC with the same id keeps it); the bridge restarts with one
        public volatile bool IdClash;
        bool idClashLogged;

        void SameId(IPAddress from, string inst)
        {
            if (string.IsNullOrEmpty(inst) || inst == Inst || IdClash)
                return;
            bool mine = string.CompareOrdinal(inst, Inst) < 0; // the larger mark takes a new id, so only one PC changes
            if (!idClashLogged || mine)
                log("Another PC on the local network (" + from + ") has this PC's id: the mod folder was copied from one PC to the other (" +
                    "or they come from the same disk image), so LAN play can't tell them apart. " +
                    (mine ? "This PC takes a new id now (CloudIdentity.json) and LAN play starts again." : "That PC takes a new id."));
            idClashLogged = true;
            if (mine)
                IdClash = true;
        }
        readonly int discoveryPort, requestedTcpPort, requestedUdpPort;
        readonly Action<string> log, detail;

        public readonly ConcurrentQueue<Tuple<ulong, byte[]>> Inbox = new ConcurrentQueue<Tuple<ulong, byte[]>>();
        public readonly AutoResetEvent Signal = new AutoResetEvent(false);
        public int Changed;
        public int TcpPort { get; private set; }
        public int UdpPort { get; private set; }
        public volatile bool Running;

        [ThreadStatic] static JavaScriptSerializer tlsJson;
        static JavaScriptSerializer Json => tlsJson ?? (tlsJson = new JavaScriptSerializer { MaxJsonLength = int.MaxValue });

        readonly object stateLock = new object();
        string myName = "", myRooms = "", myStudio = "", myFamilies = "";
        int publishRev;

        readonly object peerLock = new object();
        readonly Dictionary<ulong, PeerConn> peers = new Dictionary<ulong, PeerConn>();
        readonly Dictionary<ulong, LanHost> hosts = new Dictionary<ulong, LanHost>();
        readonly Dictionary<ulong, Discovered> discovered = new Dictionary<ulong, Discovered>();
        readonly Dictionary<ulong, DateTime> hintTried = new Dictionary<ulong, DateTime>();
        readonly List<ManualPeer> manualPeers = new List<ManualPeer>();

        Socket discoverySock, udpSock;
        TcpListener tcpListener;
        Func<bool> keepRunning;

        volatile List<IPAddress> broadcastTargets = new List<IPAddress> { IPAddress.Broadcast };
        volatile List<string> privateIpv4s = new List<string>();
        DateTime nextBeacon = DateTime.MinValue;

        long udpOut, udpIn, tcpOut, tcpIn, dropped;

        class Discovered
        {
            public ulong ID;
            public IPAddress Address;
            public int TcpPort, UdpPort;
            public DateTime FirstSeen, LastSeen, NextConnectAttempt;
        }

        class ManualPeer
        {
            public IPEndPoint EndPoint;
            public DateTime NextTry;
            public int BackoffSeconds = 2;
            public ulong ConnectedId;
        }

        class PeerConn
        {
            public ulong PeerId;
            public TcpClient Tcp;
            public IPAddress RemoteIP;
            public IPEndPoint UdpEndPoint;
            public bool Outbound;
            public volatile bool Closed;
            public DateTime LastRecv = DateTime.UtcNow;
            public DateTime LastSend = DateTime.UtcNow;
            public readonly BlockingCollection<byte[]> SendQueue = new BlockingCollection<byte[]>(4096);
        }

        public LanNet(ulong myID, string myName, string version, int discoveryPort, int tcpPort, int udpPort,
            IEnumerable<string> manualPeerList, Action<string> log, Action<string> detail)
        {
            MyID = myID;
            this.myName = myName ?? "";
            this.version = version ?? "";
            this.discoveryPort = discoveryPort > 0 ? discoveryPort : DefaultDiscoveryPort;
            requestedTcpPort = tcpPort > 0 ? tcpPort : DefaultTcpPort;
            requestedUdpPort = udpPort > 0 ? udpPort : DefaultUdpPort;
            this.log = log;
            this.detail = detail;
            if (manualPeerList != null)
            {
                foreach (var raw in manualPeerList)
                {
                    var ep = ParsePeerEndPoint(raw, DefaultTcpPort);
                    if (ep != null && !manualPeers.Any(m => m.EndPoint.Equals(ep)))
                        manualPeers.Add(new ManualPeer { EndPoint = ep, NextTry = DateTime.MinValue });
                }
            }
        }

        public static List<string> ParsePeerList(string text)
        {
            var list = new List<string>();
            if (string.IsNullOrWhiteSpace(text))
                return list;
            foreach (var part in text.Split(new[] { ',', ';', '\r', '\n', ' ' }, StringSplitOptions.RemoveEmptyEntries))
            {
                var trimmed = part.Trim();
                if (!string.IsNullOrEmpty(trimmed))
                    list.Add(trimmed);
            }
            return list;
        }

        static IPEndPoint ParsePeerEndPoint(string text, int defaultPort)
        {
            if (string.IsNullOrWhiteSpace(text))
                return null;
            text = text.Trim();
            int port = defaultPort;
            string host = text;
            int colon = text.LastIndexOf(':');
            if (colon > 0 && int.TryParse(text.Substring(colon + 1), out int parsed) && parsed > 0 && parsed <= 65535)
            {
                host = text.Substring(0, colon);
                port = parsed;
            }
            if (IPAddress.TryParse(host, out var ip) && ip.AddressFamily == AddressFamily.InterNetwork)
                return new IPEndPoint(ip, port);
            try
            {
                var resolved = Dns.GetHostAddresses(host).FirstOrDefault(a => a.AddressFamily == AddressFamily.InterNetwork);
                if (resolved != null)
                    return new IPEndPoint(resolved, port);
            }
            catch { }
            return null;
        }

        // ------------------------------------------------------------ lifecycle
        public void Start(Func<bool> keepRunning)
        {
            this.keepRunning = keepRunning;
            Running = true;

            OpenTcp();
            OpenUdp();
            OpenDiscovery();

            RefreshInterfaces();
            new Thread(AddressLoop) { IsBackground = true, Name = "lan-addr" }.Start();
            if (tcpListener != null)
                new Thread(TcpAcceptLoop) { IsBackground = true, Name = "lan-tcp-accept" }.Start();
            if (udpSock != null)
                new Thread(UdpReceiveLoop) { IsBackground = true, Name = "lan-udp" }.Start();
            if (discoverySock != null)
                new Thread(DiscoveryReceiveLoop) { IsBackground = true, Name = "lan-disc-rx" }.Start();
            new Thread(TickLoop) { IsBackground = true, Name = "lan-tick" }.Start();

            log("LAN play ready (TCP " + TcpPort + ", UDP " + UdpPort + ", discovery " + discoveryPort +
                (manualPeers.Count > 0 ? ", " + manualPeers.Count + " direct peer" + (manualPeers.Count == 1 ? "" : "s") : "") + ").");
        }

        public void Stop()
        {
            Running = false;
            try { tcpListener?.Stop(); } catch { }
            try { udpSock?.Close(); } catch { }
            try { discoverySock?.Close(); } catch { }
            List<PeerConn> list;
            lock (peerLock)
            {
                list = peers.Values.ToList();
                peers.Clear();
                hosts.Clear();
            }
            foreach (var pc in list)
                ClosePeerSocket(pc);
            try { Signal.Set(); } catch { }
        }

        void OpenTcp()
        {
            try
            {
                tcpListener = new TcpListener(IPAddress.Any, requestedTcpPort);
                tcpListener.Start();
                TcpPort = ((IPEndPoint)tcpListener.LocalEndpoint).Port;
            }
            catch
            {
                try
                {
                    tcpListener = new TcpListener(IPAddress.Any, 0);
                    tcpListener.Start();
                    TcpPort = ((IPEndPoint)tcpListener.LocalEndpoint).Port;
                    log("LAN TCP port " + requestedTcpPort + " was busy; listening on port " + TcpPort + " instead.");
                }
                catch (Exception ex)
                {
                    tcpListener = null;
                    log("LAN TCP listener couldn't start: " + ex.Message);
                }
            }
        }

        void OpenUdp()
        {
            udpSock = BindUdp(requestedUdpPort, false);
            if (udpSock == null)
            {
                udpSock = BindUdp(0, false);
                if (udpSock != null)
                    log("LAN UDP port " + requestedUdpPort + " was busy; using port " + ((IPEndPoint)udpSock.LocalEndPoint).Port + " instead.");
            }
            if (udpSock != null)
                UdpPort = ((IPEndPoint)udpSock.LocalEndPoint).Port;
        }

        void OpenDiscovery()
        {
            discoverySock = BindUdp(discoveryPort, true);
            if (discoverySock == null)
                log("LAN UDP discovery port " + discoveryPort + " couldn't be opened; manual direct-IP peers still work.");
        }

        Socket BindUdp(int port, bool broadcast)
        {
            Socket s = null;
            try
            {
                s = new Socket(AddressFamily.InterNetwork, SocketType.Dgram, ProtocolType.Udp);
                if (broadcast)
                {
                    s.SetSocketOption(SocketOptionLevel.Socket, SocketOptionName.ReuseAddress, true);
                    s.SetSocketOption(SocketOptionLevel.Socket, SocketOptionName.Broadcast, true);
                }
                try { s.IOControl(-1744830452, new byte[] { 0 }, null); } catch { } // SIO_UDP_CONNRESET off
                s.Bind(new IPEndPoint(IPAddress.Any, port));
                return s;
            }
            catch
            {
                try { s?.Close(); } catch { }
                return null;
            }
        }

        // ------------------------------------------------------------ publishing & host list
        public void Publish(string name, string roomsJson, string studioJson, string familiesJson = "")
        {
            bool changed;
            byte[] metaFrame;
            lock (stateLock)
            {
                name = name ?? "";
                roomsJson = roomsJson ?? "";
                studioJson = studioJson ?? "";
                familiesJson = familiesJson ?? "";
                changed = name != myName || roomsJson != myRooms || studioJson != myStudio || familiesJson != myFamilies;
                if (!changed)
                    return;
                myName = name;
                myRooms = roomsJson;
                myStudio = studioJson;
                myFamilies = familiesJson;
                publishRev++;
                metaFrame = BuildMetaFrameLocked();
            }
            BroadcastToPeers(metaFrame);
            nextBeacon = DateTime.MinValue; // announce the new revision promptly
        }

        byte[] BuildMetaFrameLocked()
        {
            var payload = Encoding.UTF8.GetBytes(Json.Serialize(new Dictionary<string, object> {
                { "name", myName }, { "ver", version }, { "rooms", myRooms }, { "studio", myStudio }, { "family", myFamilies } }));
            return MakeFrame(FrameMeta, payload);
        }

        byte[] BuildHelloFrame()
        {
            string name;
            lock (stateLock)
                name = myName;
            var payload = Encoding.UTF8.GetBytes(Json.Serialize(new Dictionary<string, object> {
                { "proto", (int)Proto }, { "id", MyID.ToString() }, { "name", name }, { "ver", version },
                { "tcp", TcpPort }, { "udp", UdpPort }, { "inst", Inst } }));
            return MakeFrame(FrameHello, payload);
        }

        void BroadcastToPeers(byte[] frame)
        {
            List<PeerConn> list;
            lock (peerLock)
                list = peers.Values.Where(p => !p.Closed).ToList();
            foreach (var pc in list)
                TryEnqueueFrame(pc, frame, true);
        }

        public bool HasPeer(ulong peer)
        {
            lock (peerLock)
                return peers.TryGetValue(peer, out var pc) && !pc.Closed;
        }

        public List<LanHost> Hosts()
        {
            lock (peerLock)
            {
                return hosts.Values.Select(h => new LanHost {
                    ID = h.ID, Name = h.Name, Version = h.Version,
                    Rooms = h.Rooms, Studio = h.Studio, Families = h.Families, RemoteKind = h.RemoteKind, LastSeen = h.LastSeen
                }).ToList();
            }
        }

        public string Route(ulong peer) => HasPeer(peer) ? "lan" : "";

        public string State(ulong peer, string name)
        {
            lock (peerLock)
            {
                if (peers.TryGetValue(peer, out var pc) && !pc.Closed)
                    return "LAN connection to " + name + ": direct (" + Kind(pc.RemoteIP) + "), " + pc.SendQueue.Count + " frames queued";
            }
            return "LAN connection to " + name + ": not connected";
        }

        public string Totals() => "LAN: " + udpOut + " UDP sent, " + udpIn + " UDP received; " +
            tcpOut + " TCP messages sent, " + tcpIn + " received" + (dropped > 0 ? ", " + dropped + " dropped" : "");

        // ------------------------------------------------------------ Spacewar private-IP LAN hints
        // Strictly private/VPN IPv4 addresses only (never public WAN IPs in public Spacewar lobbies).
        public string LocalHints()
        {
            if (TcpPort <= 0)
                return "";
            var addrs = privateIpv4s;
            if (addrs == null || addrs.Count == 0)
                return "";
            return string.Join(";", addrs.Take(6).Select(ip => ip + ":" + TcpPort + ":" + UdpPort));
        }

        public void TryHint(ulong expectedPeerId, string hintValue)
        {
            if (!Running || expectedPeerId == 0 || expectedPeerId == MyID || string.IsNullOrWhiteSpace(hintValue))
                return;
            var now = DateTime.UtcNow;
            lock (peerLock)
            {
                if (peers.TryGetValue(expectedPeerId, out var existing) && !existing.Closed)
                    return;
                if (hintTried.TryGetValue(expectedPeerId, out var last) && (now - last).TotalSeconds < 30)
                    return;
                hintTried[expectedPeerId] = now;
            }
            var endpoints = new List<IPEndPoint>();
            foreach (var entry in hintValue.Split(new[] { ';' }, StringSplitOptions.RemoveEmptyEntries))
            {
                var parts = entry.Split(':');
                if (parts.Length < 2)
                    continue;
                if (!IPAddress.TryParse(parts[0], out var ip) || !IsPrivateOrVpn(ip))
                    continue;
                if (!int.TryParse(parts[1], out int port) || port <= 0 || port > 65535)
                    continue;
                endpoints.Add(new IPEndPoint(ip, port));
                if (endpoints.Count >= 6)
                    break;
            }
            if (endpoints.Count == 0)
                return;
            new Thread(() =>
            {
                foreach (var ep in endpoints)
                {
                    if (!Running || HasPeer(expectedPeerId))
                        return;
                    if (TryConnectBlocking(ep, expectedPeerId, 1500))
                        return;
                }
            }) { IsBackground = true, Name = "lan-hint" }.Start();
        }

        // ------------------------------------------------------------ sending
        public bool Send(ulong peer, byte[] msg, bool reliable)
        {
            PeerConn pc;
            IPEndPoint udpTarget;
            lock (peerLock)
            {
                if (!peers.TryGetValue(peer, out pc) || pc.Closed)
                    return false;
                udpTarget = pc.UdpEndPoint;
            }
            if (!reliable && msg.Length <= MaxUdpDirect && udpSock != null && udpTarget != null)
            {
                try
                {
                    var pkt = new byte[12 + msg.Length];
                    pkt[0] = (byte)'C'; pkt[1] = (byte)'Z'; pkt[2] = (byte)'L'; pkt[3] = UdpData;
                    BitConverter.GetBytes(MyID).CopyTo(pkt, 4);
                    Buffer.BlockCopy(msg, 0, pkt, 12, msg.Length);
                    udpSock.SendTo(pkt, pkt.Length, SocketFlags.None, udpTarget);
                    Interlocked.Increment(ref udpOut);
                    return true;
                }
                catch { }
            }
            var frame = MakeFrame(FrameMsg, msg);
            if (!TryEnqueueFrame(pc, frame, reliable))
            {
                Interlocked.Increment(ref dropped);
                return false;
            }
            Interlocked.Increment(ref tcpOut);
            return true;
        }

        static bool TryEnqueueFrame(PeerConn pc, byte[] frame, bool reliable)
        {
            if (pc.Closed)
                return false;
            if (!reliable && pc.SendQueue.Count > 1500)
                return false;
            try { return pc.SendQueue.TryAdd(frame); }
            catch { return false; }
        }

        // ------------------------------------------------------------ interfaces & discovery
        static bool IsPrivateOrVpn(IPAddress a)
        {
            if (a == null || a.AddressFamily != AddressFamily.InterNetwork)
                return false;
            var b = a.GetAddressBytes();
            if (b[0] == 10) return true;
            if (b[0] == 172 && (b[1] & 0xF0) == 16) return true;
            if (b[0] == 192 && b[1] == 168) return true;
            if (b[0] == 100 && (b[1] & 0xC0) == 64) return true; // CGNAT / Tailscale
            if (b[0] == 25 || b[0] == 26) return true;            // Hamachi / Radmin VPN
            return false;
        }

        static string Kind(IPAddress a)
        {
            if (a == null)
                return "?";
            if (IPAddress.IsLoopback(a))
                return "this PC";
            if (a.AddressFamily != AddressFamily.InterNetwork)
                return "local network";
            var b = a.GetAddressBytes();
            bool local = b[0] == 10 || (b[0] == 172 && (b[1] & 0xF0) == 16) || (b[0] == 192 && b[1] == 168) || (b[0] == 169 && b[1] == 254);
            bool vpn = (b[0] == 100 && (b[1] & 0xC0) == 64) || b[0] == 26 || b[0] == 25;
            return local ? "local network" : vpn ? "VPN network" : "direct IP";
        }

        void AddressLoop()
        {
            while (Running && keepRunning())
            {
                for (int i = 0; i < 600 && Running && keepRunning(); i++)
                    Thread.Sleep(100);
                if (Running && keepRunning())
                    RefreshInterfaces();
            }
        }

        void RefreshInterfaces()
        {
            var bcasts = new List<IPAddress>();
            var privs = new List<string>();
            try
            {
                foreach (var ni in NetworkInterface.GetAllNetworkInterfaces())
                {
                    if (ni.OperationalStatus != OperationalStatus.Up || ni.NetworkInterfaceType == NetworkInterfaceType.Loopback)
                        continue;
                    foreach (var ua in ni.GetIPProperties().UnicastAddresses)
                    {
                        var ip = ua.Address;
                        if (ip.AddressFamily != AddressFamily.InterNetwork)
                            continue;
                        var b = ip.GetAddressBytes();
                        if (b[0] == 169 && b[1] == 254)
                            continue;
                        if (IsPrivateOrVpn(ip))
                        {
                            var s = ip.ToString();
                            if (!privs.Contains(s))
                                privs.Add(s);
                        }
                        if (ua.IPv4Mask != null)
                        {
                            var m = ua.IPv4Mask.GetAddressBytes();
                            if (m.Length == 4)
                            {
                                var bc = new IPAddress(new[] {
                                    (byte)(b[0] | ~m[0]), (byte)(b[1] | ~m[1]),
                                    (byte)(b[2] | ~m[2]), (byte)(b[3] | ~m[3]) });
                                if (!bcasts.Any(x => x.Equals(bc)))
                                    bcasts.Add(bc);
                            }
                        }
                    }
                }
            }
            catch { }
            if (!bcasts.Any(x => x.Equals(IPAddress.Broadcast)))
                bcasts.Add(IPAddress.Broadcast);
            broadcastTargets = bcasts;
            privateIpv4s = privs;
        }

        void SendBeacon()
        {
            if (discoverySock == null || TcpPort <= 0)
                return;
            string name;
            int rev;
            lock (stateLock)
            {
                name = myName;
                rev = publishRev;
            }
            var body = Encoding.UTF8.GetBytes(Json.Serialize(new Dictionary<string, object> {
                { "id", MyID.ToString() }, { "name", name }, { "ver", version },
                { "tcp", TcpPort }, { "udp", UdpPort }, { "rev", rev }, { "inst", Inst } }));
            var pkt = new byte[5 + body.Length];
            pkt[0] = (byte)'C'; pkt[1] = (byte)'Z'; pkt[2] = (byte)'L'; pkt[3] = (byte)'N'; pkt[4] = Proto;
            Buffer.BlockCopy(body, 0, pkt, 5, body.Length);
            foreach (var target in broadcastTargets)
            {
                try { discoverySock.SendTo(pkt, pkt.Length, SocketFlags.None, new IPEndPoint(target, discoveryPort)); }
                catch { }
            }
        }

        void DiscoveryReceiveLoop()
        {
            var buf = new byte[4096];
            while (Running)
            {
                EndPoint from = new IPEndPoint(IPAddress.Any, 0);
                int n;
                try { n = discoverySock.ReceiveFrom(buf, ref from); }
                catch (ObjectDisposedException) { return; }
                catch (SocketException) { if (!Running) return; continue; }
                if (n <= 5 || buf[0] != 'C' || buf[1] != 'Z' || buf[2] != 'L' || buf[3] != 'N' || buf[4] != Proto)
                    continue;
                try
                {
                    var d = Json.Deserialize<Dictionary<string, object>>(Encoding.UTF8.GetString(buf, 5, n - 5));
                    if (!ulong.TryParse(d.TryGetValue("id", out var iv) ? iv?.ToString() : "", out ulong id) || id == 0)
                        continue;
                    if (id == MyID)
                    {
                        SameId(((IPEndPoint)from).Address, d.TryGetValue("inst", out var mv) ? mv?.ToString() : null);
                        continue;
                    }
                    int tcp = d.TryGetValue("tcp", out var tv) ? Convert.ToInt32(tv) : 0;
                    int udp = d.TryGetValue("udp", out var uv) ? Convert.ToInt32(uv) : 0;
                    if (tcp <= 0 || tcp > 65535)
                        continue;
                    var srcIp = ((IPEndPoint)from).Address;
                    var now = DateTime.UtcNow;
                    bool shouldConnect = false;
                    lock (peerLock)
                    {
                        if (!discovered.TryGetValue(id, out var disc))
                            discovered[id] = disc = new Discovered { ID = id, FirstSeen = now };
                        disc.Address = srcIp;
                        disc.TcpPort = tcp;
                        disc.UdpPort = udp;
                        disc.LastSeen = now;
                        bool connected = peers.TryGetValue(id, out var pc) && !pc.Closed;
                        if (!connected && now >= disc.NextConnectAttempt)
                        {
                            // Smaller ID initiates immediately; larger ID falls back after 6 s (asymmetric firewall)
                            bool preferredInitiator = MyID < id;
                            if (preferredInitiator || (now - disc.FirstSeen).TotalSeconds >= 6)
                            {
                                disc.NextConnectAttempt = now.AddSeconds(3);
                                shouldConnect = true;
                            }
                        }
                    }
                    if (shouldConnect)
                        StartOutboundConnect(new IPEndPoint(srcIp, tcp), id, null);
                }
                catch { }
            }
        }

        // ------------------------------------------------------------ periodic tick (beacons, keepalives, manual peers)
        void TickLoop()
        {
            while (Running && keepRunning())
            {
                try
                {
                    var now = DateTime.UtcNow;
                    if (now >= nextBeacon)
                    {
                        nextBeacon = now.AddSeconds(2);
                        SendBeacon();
                    }

                    // Keepalives + dead-peer sweep
                    var keepAlive = MakeFrame(FrameKeepAlive, null);
                    List<PeerConn> active;
                    lock (peerLock)
                    {
                        active = peers.Values.ToList();
                        foreach (var old in discovered.Where(kv => (now - kv.Value.LastSeen).TotalSeconds > 30).Select(kv => kv.Key).ToList())
                            discovered.Remove(old);
                    }
                    foreach (var pc in active)
                    {
                        if (pc.Closed)
                            continue;
                        if ((now - pc.LastRecv).TotalSeconds > 25)
                        {
                            detail("LAN peer " + pc.PeerId + " timed out (no keepalive for 25 s)");
                            ClosePeerSocket(pc);
                        }
                        else if ((now - pc.LastSend).TotalSeconds >= 10)
                        {
                            pc.LastSend = now;
                            TryEnqueueFrame(pc, keepAlive, true);
                        }
                    }

                    // Manual direct-IP peers
                    foreach (var mp in manualPeers)
                    {
                        bool connected;
                        lock (peerLock)
                            connected = mp.ConnectedId != 0 && peers.TryGetValue(mp.ConnectedId, out var pc) && !pc.Closed;
                        if (connected || now < mp.NextTry)
                            continue;
                        mp.NextTry = now.AddSeconds(mp.BackoffSeconds);
                        mp.BackoffSeconds = Math.Min(15, mp.BackoffSeconds * 2);
                        StartOutboundConnect(mp.EndPoint, 0, mp);
                    }
                }
                catch (Exception ex) { detail("LAN tick: " + ex.Message); }
                Thread.Sleep(250);
            }
        }

        // ------------------------------------------------------------ TCP connections
        void TcpAcceptLoop()
        {
            while (Running)
            {
                TcpClient tcp;
                try { tcp = tcpListener.AcceptTcpClient(); }
                catch { return; }
                new Thread(() => HandleTcpConnection(tcp, false, 0, null)) { IsBackground = true, Name = "lan-tcp-in" }.Start();
            }
        }

        void StartOutboundConnect(IPEndPoint ep, ulong expectedId, ManualPeer manual)
        {
            new Thread(() => TryConnectBlocking(ep, expectedId, 2500, manual)) { IsBackground = true, Name = "lan-tcp-out" }.Start();
        }

        bool TryConnectBlocking(IPEndPoint ep, ulong expectedId, int timeoutMs, ManualPeer manual = null)
        {
            var tcp = new TcpClient();
            try
            {
                var ar = tcp.BeginConnect(ep.Address, ep.Port, null, null);
                if (!ar.AsyncWaitHandle.WaitOne(timeoutMs) || !tcp.Connected)
                {
                    try { tcp.Close(); } catch { }
                    return false;
                }
                tcp.EndConnect(ar);
            }
            catch
            {
                try { tcp.Close(); } catch { }
                return false;
            }
            HandleTcpConnection(tcp, true, expectedId, manual);
            return true;
        }

        void HandleTcpConnection(TcpClient tcp, bool outbound, ulong expectedId, ManualPeer manual)
        {
            PeerConn pc = null;
            ulong peerId = 0;
            string peerName = "";
            try
            {
                tcp.NoDelay = true;
                tcp.ReceiveTimeout = 5000;
                var stream = tcp.GetStream();
                var remoteIp = ((IPEndPoint)tcp.Client.RemoteEndPoint).Address;

                // Exchange HELLO frames
                var helloOut = BuildHelloFrame();
                stream.Write(helloOut, 0, helloOut.Length);

                if (!ReadFrame(stream, out byte kind, out byte[] payload) || kind != FrameHello)
                    return;
                var h = Json.Deserialize<Dictionary<string, object>>(Encoding.UTF8.GetString(payload));
                int proto = h.TryGetValue("proto", out var pv) ? Convert.ToInt32(pv) : 0;
                if (proto != Proto || !ulong.TryParse(h.TryGetValue("id", out var iv) ? iv?.ToString() : "", out peerId) || peerId == 0)
                    return;
                if (peerId == MyID)
                {
                    SameId(remoteIp, h.TryGetValue("inst", out var mv) ? mv?.ToString() : null);
                    return;
                }
                if (expectedId != 0 && peerId != expectedId)
                    return;

                peerName = h.TryGetValue("name", out var nv) ? nv?.ToString() ?? "" : "";
                string peerVer = h.TryGetValue("ver", out var vv) ? vv?.ToString() ?? "" : "";
                int peerUdp = h.TryGetValue("udp", out var uv) ? Convert.ToInt32(uv) : 0;

                pc = new PeerConn
                {
                    PeerId = peerId,
                    Tcp = tcp,
                    RemoteIP = remoteIp,
                    UdpEndPoint = peerUdp > 0 && peerUdp <= 65535 ? new IPEndPoint(remoteIp, peerUdp) : null,
                    Outbound = outbound,
                };

                PeerConn displaced = null;
                bool accepted = true;
                byte[] initialMeta;
                lock (stateLock)
                    initialMeta = BuildMetaFrameLocked();
                lock (peerLock)
                {
                    if (peers.TryGetValue(peerId, out var existing) && !existing.Closed)
                    {
                        if (existing.Outbound == outbound)
                        {
                            // Same initiator reconnecting after drop/restart: keep the newer connection.
                            displaced = existing;
                        }
                        else
                        {
                            // Crossing simultaneous connects: deterministically keep the one initiated by min(MyID, peerId).
                            bool thisPreferred = MyID < peerId ? outbound : !outbound;
                            if (thisPreferred)
                                displaced = existing;
                            else
                                accepted = false;
                        }
                    }
                    if (accepted)
                    {
                        peers[peerId] = pc;
                        if (!hosts.TryGetValue(peerId, out var lh))
                            hosts[peerId] = lh = new LanHost { ID = peerId };
                        if (!string.IsNullOrEmpty(peerName))
                            lh.Name = peerName;
                        lh.Version = peerVer;
                        lh.RemoteKind = Kind(remoteIp);
                        lh.LastSeen = DateTime.UtcNow;
                        Changed++;
                        if (manual != null)
                        {
                            manual.ConnectedId = peerId;
                            manual.BackoffSeconds = 2;
                        }
                    }
                }
                if (displaced != null)
                    ClosePeerSocket(displaced);
                if (!accepted)
                {
                    detail("LAN duplicate connect with " + (string.IsNullOrEmpty(peerName) ? peerId.ToString() : peerName) + " resolved cleanly");
                    return;
                }

                log("LAN link open with " + (string.IsNullOrEmpty(peerName) ? peerId.ToString() : peerName) + " (" + Kind(remoteIp) + ").");
                Signal.Set();

                // Queue initial metadata & start dedicated writer thread
                TryEnqueueFrame(pc, initialMeta, true);
                new Thread(() => PeerSendLoop(pc, stream)) { IsBackground = true, Name = "lan-tcp-tx" }.Start();

                // Prime UDP path
                if (pc.UdpEndPoint != null)
                    SendUdpControl(UdpProbe, pc.UdpEndPoint);

                tcp.ReceiveTimeout = 30000;
                while (Running && !pc.Closed)
                {
                    if (!ReadFrame(stream, out byte fk, out byte[] fp))
                        break;
                    pc.LastRecv = DateTime.UtcNow;
                    switch (fk)
                    {
                        case FrameMeta:
                            ApplyMeta(peerId, fp);
                            break;
                        case FrameMsg:
                            Interlocked.Increment(ref tcpIn);
                            Inbox.Enqueue(Tuple.Create(peerId, fp));
                            Signal.Set();
                            break;
                        case FrameKeepAlive:
                            break;
                    }
                }
            }
            catch (Exception ex)
            {
                if (Running && pc != null && !pc.Closed)
                    detail("LAN TCP with " + peerId + ": " + ex.Message);
            }
            finally
            {
                if (pc != null)
                {
                    bool removed = false;
                    lock (peerLock)
                    {
                        if (peers.TryGetValue(peerId, out var cur) && ReferenceEquals(cur, pc))
                        {
                            peers.Remove(peerId);
                            hosts.Remove(peerId);
                            Changed++;
                            removed = true;
                        }
                    }
                    ClosePeerSocket(pc);
                    if (removed)
                    {
                        if (Running)
                            log("LAN link closed with " + (string.IsNullOrEmpty(peerName) ? peerId.ToString() : peerName) + ".");
                        Signal.Set();
                    }
                }
                else
                {
                    try { tcp.Close(); } catch { }
                }
            }
        }

        void ApplyMeta(ulong peerId, byte[] payload)
        {
            try
            {
                var d = Json.Deserialize<Dictionary<string, object>>(Encoding.UTF8.GetString(payload));
                lock (peerLock)
                {
                    if (!hosts.TryGetValue(peerId, out var lh))
                        return;
                    if (d.TryGetValue("name", out var n) && !string.IsNullOrEmpty(n?.ToString()))
                        lh.Name = n.ToString();
                    if (d.TryGetValue("ver", out var v))
                        lh.Version = v?.ToString() ?? "";
                    if (d.TryGetValue("rooms", out var r))
                        lh.Rooms = r?.ToString() ?? "";
                    if (d.TryGetValue("studio", out var s))
                        lh.Studio = s?.ToString() ?? "";
                    lh.Families = d.TryGetValue("family", out var fam) ? fam?.ToString() ?? "" : "";
                    lh.LastSeen = DateTime.UtcNow;
                    Changed++;
                }
                Signal.Set();
            }
            catch (Exception ex) { detail("LAN bad metadata from " + peerId + ": " + ex.Message); }
        }

        void PeerSendLoop(PeerConn pc, NetworkStream stream)
        {
            try
            {
                foreach (var frame in pc.SendQueue.GetConsumingEnumerable())
                {
                    if (pc.Closed || !Running)
                        break;
                    stream.Write(frame, 0, frame.Length);
                    pc.LastSend = DateTime.UtcNow;
                }
            }
            catch { }
            finally
            {
                ClosePeerSocket(pc);
            }
        }

        static void ClosePeerSocket(PeerConn pc)
        {
            if (pc == null)
                return;
            pc.Closed = true;
            try { pc.SendQueue.CompleteAdding(); } catch { }
            try { pc.Tcp.Close(); } catch { }
        }

        static byte[] MakeFrame(byte kind, byte[] payload)
        {
            int plen = payload?.Length ?? 0;
            int bodyLen = 1 + plen;
            var buf = new byte[4 + bodyLen];
            BitConverter.GetBytes(bodyLen).CopyTo(buf, 0);
            buf[4] = kind;
            if (plen > 0)
                Buffer.BlockCopy(payload, 0, buf, 5, plen);
            return buf;
        }

        static bool ReadExact(Stream s, byte[] buf, int count)
        {
            int got = 0;
            while (got < count)
            {
                int n = s.Read(buf, got, count - got);
                if (n <= 0)
                    return false;
                got += n;
            }
            return true;
        }

        static bool ReadFrame(Stream s, out byte kind, out byte[] payload)
        {
            kind = 0;
            payload = null;
            var hdr = new byte[4];
            if (!ReadExact(s, hdr, 4))
                return false;
            int bodyLen = BitConverter.ToInt32(hdr, 0);
            if (bodyLen < 1 || bodyLen > MaxFrameBytes)
                return false;
            var body = new byte[bodyLen];
            if (!ReadExact(s, body, bodyLen))
                return false;
            kind = body[0];
            payload = new byte[bodyLen - 1];
            if (payload.Length > 0)
                Buffer.BlockCopy(body, 1, payload, 0, payload.Length);
            return true;
        }

        // ------------------------------------------------------------ direct LAN UDP
        void SendUdpControl(byte kind, IPEndPoint to)
        {
            if (udpSock == null || to == null)
                return;
            try
            {
                var pkt = new byte[12];
                pkt[0] = (byte)'C'; pkt[1] = (byte)'Z'; pkt[2] = (byte)'L'; pkt[3] = kind;
                BitConverter.GetBytes(MyID).CopyTo(pkt, 4);
                udpSock.SendTo(pkt, pkt.Length, SocketFlags.None, to);
            }
            catch { }
        }

        void UdpReceiveLoop()
        {
            var buf = new byte[65536];
            while (Running)
            {
                EndPoint from = new IPEndPoint(IPAddress.Any, 0);
                int n;
                try { n = udpSock.ReceiveFrom(buf, ref from); }
                catch (ObjectDisposedException) { return; }
                catch (SocketException) { if (!Running) return; continue; }
                if (n < 12 || buf[0] != 'C' || buf[1] != 'Z' || buf[2] != 'L')
                    continue;
                byte kind = buf[3];
                ulong senderId = BitConverter.ToUInt64(buf, 4);
                if (senderId == 0 || senderId == MyID)
                    continue;
                var src = (IPEndPoint)from;
                lock (peerLock)
                {
                    if (!peers.TryGetValue(senderId, out var pc) || pc.Closed || !pc.RemoteIP.Equals(src.Address))
                        continue;
                    pc.UdpEndPoint = src;
                    pc.LastRecv = DateTime.UtcNow;
                }
                if (kind == UdpProbe)
                {
                    SendUdpControl(UdpProbeAck, src);
                }
                else if (kind == UdpData && n > 12)
                {
                    var payload = new byte[n - 12];
                    Buffer.BlockCopy(buf, 12, payload, 0, payload.Length);
                    Interlocked.Increment(ref udpIn);
                    Inbox.Enqueue(Tuple.Create(senderId, payload));
                    Signal.Set();
                }
            }
        }
    }
}
