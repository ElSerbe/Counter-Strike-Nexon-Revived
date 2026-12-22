// The match packets of two players who get no direct link (and don't have Steam) went round by the online lobby, which is in one
// place of the world: two neighbours far from it had a high ping. They can meet in a relay near them instead (lobby-worker's class
// Relay, /relay/<region>). The room list stays one for everybody, in the lobby. Which relay: the region of the player with the
// lower id, so that both pick the same one. Each tells the other how far that relay and the lobby are from them, and the relay is
// used when the whole way is shorter. An older version, or a lobby without relays, never shows up there: all goes on as before.
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net.WebSockets;
using System.Text;
using System.Threading;
using System.Web.Script.Serialization;

namespace SteamBridge
{
    // round trips of "ping" -> "pong" (the server answers those without waking up: free). The best of the last ones counts
    class PingTimes
    {
        readonly Queue<double> last = new Queue<double>();
        readonly Queue<long> sent = new Queue<long>();
        long answered = Stopwatch.GetTimestamp();
        static double Since(long t) => (Stopwatch.GetTimestamp() - t) * 1000.0 / Stopwatch.Frequency;

        public void Sent() { lock (this) sent.Enqueue(Stopwatch.GetTimestamp()); }
        public void Answer()
        {
            lock (this)
            {
                answered = Stopwatch.GetTimestamp();
                if (sent.Count == 0)
                    return;
                last.Enqueue(Since(sent.Dequeue()));
                while (last.Count > 8)
                    last.Dequeue();
            }
        }
        public void Restart() { lock (this) { sent.Clear(); last.Clear(); answered = Stopwatch.GetTimestamp(); } }
        public int Count { get { lock (this) return last.Count; } }
        public double Best { get { lock (this) return last.Count == 0 ? -1 : last.Min(); } }
        // an answer is overdue: the oldest question has waited this long, in ms
        public double Waiting { get { lock (this) return sent.Count == 0 ? 0 : Math.Min(Since(sent.Peek()), Since(answered)); } }
    }

    class RegionRelay
    {
        const double Better = 10; // ms: less than this isn't worth changing for
        const int IdleSeconds = 60, MaxPacket = 1200;

        readonly string url, hello;
        public readonly string Region;
        readonly PingTimes lobby;
        readonly Action<ulong, byte[]> received;
        readonly Action<string> log, detail;
        readonly Func<ulong, string> nameOf;
        readonly JavaScriptSerializer json = new JavaScriptSerializer();

        class Peer
        {
            public DateTime Wanted;
            public bool Told, Use;
        }
        readonly Dictionary<ulong, Peer> peers = new Dictionary<ulong, Peer>();
        readonly BlockingCollection<Tuple<byte[], bool>> queue = new BlockingCollection<Tuple<byte[], bool>>(); // (bytes, text?)
        readonly PingTimes ping = new PingTimes();
        volatile ClientWebSocket ws;
        volatile bool ready;
        DateTime retry = DateTime.MinValue;
        int fails;
        bool running;

        public RegionRelay(string url, string region, string id, string secret, PingTimes lobby, Action<ulong, byte[]> received,
            Func<ulong, string> nameOf, Action<string> log, Action<string> detail)
        {
            this.url = url;
            Region = region;
            this.lobby = lobby;
            this.received = received;
            this.nameOf = nameOf;
            this.log = log;
            this.detail = detail;
            hello = json.Serialize(new Dictionary<string, object> { { "t", "hello" }, { "id", id }, { "secret", secret } });
        }

        // a match with this PC has no direct link (called again and again while that's so)
        public void Want(ulong peer)
        {
            var now = DateTime.UtcNow;
            lock (peers)
            {
                if (!peers.TryGetValue(peer, out var p))
                    peers[peer] = p = new Peer();
                p.Wanted = now;
                if (!running && now >= retry)
                {
                    running = true;
                    new Thread(Session) { IsBackground = true, Name = "relay-" + Region }.Start();
                }
                else if (ready && !p.Told && Measured)
                    Tell(peer, p, false);
            }
        }

        bool Measured => ping.Count >= 3 && lobby.Best >= 0;

        void Tell(ulong peer, Peer p, bool ack)
        {
            p.Told = true;
            Text(json.Serialize(new Dictionary<string, object> { { "t", "with" }, { "to", peer.ToString() },
                { "relay", Math.Round(ping.Best) }, { "main", Math.Round(lobby.Best) }, { "ack", ack } }));
        }

        public bool Uses(ulong peer)
        {
            lock (peers)
                return ready && peers.TryGetValue(peer, out var p) && p.Use;
        }

        // false: it doesn't go through here (the lobby's relay takes it)
        public bool Send(ulong peer, byte[] msg)
        {
            if (msg.Length > MaxPacket || !Uses(peer) || queue.Count > 200)
                return false;
            var b = new byte[8 + msg.Length];
            BitConverter.GetBytes(peer).CopyTo(b, 0);
            Buffer.BlockCopy(msg, 0, b, 8, msg.Length);
            queue.Add(Tuple.Create(b, false));
            return true;
        }

        void Text(string s) => queue.Add(Tuple.Create(Encoding.UTF8.GetBytes(s), true));

        // one connection, from the first player who needs it until nobody has for a minute
        void Session()
        {
            var c = new ClientWebSocket();
            var started = DateTime.UtcNow;
            string why = null;
            try
            {
                using (var give = new CancellationTokenSource(10000))
                    c.ConnectAsync(new Uri(url), give.Token).GetAwaiter().GetResult();
                while (queue.TryTake(out _)) { }
                ping.Restart();
                ws = c;
                Text(hello);
                new Thread(() => SendLoop(c)) { IsBackground = true, Name = "relay-send" }.Start();
                ReceiveLoop(c);
                why = c.CloseStatusDescription;
            }
            catch (Exception ex) { why = (ex.InnerException ?? ex).Message; }
            ws = null;
            bool was = ready;
            ready = false;
            try { c.Abort(); } catch { }
            lock (peers)
            {
                var now = DateTime.UtcNow;
                bool idle = !peers.Values.Any(p => (now - p.Wanted).TotalSeconds < IdleSeconds);
                fails = idle || (now - started).TotalSeconds > 120 ? 0 : fails + 1;
                retry = now.AddSeconds(idle ? 0 : Math.Min(300, 5 << Math.Min(fails, 6)));
                if (was && !idle && peers.Values.Any(p => p.Use))
                    log("The relay near you (" + Region + ") stopped answering: match packets go round by the online lobby.");
                else
                    detail("Relay " + Region + " closed" + (idle ? " (not needed)" : ": " + why));
                foreach (var p in peers.Values)
                    p.Told = p.Use = false;
                foreach (var id in peers.Where(kv => (now - kv.Value.Wanted).TotalSeconds >= IdleSeconds).Select(kv => kv.Key).ToList())
                    peers.Remove(id);
                running = false;
            }
        }

        void SendLoop(ClientWebSocket c)
        {
            var nextPing = DateTime.MinValue;
            try
            {
                while (ws == c && c.State == WebSocketState.Open)
                {
                    var now = DateTime.UtcNow;
                    if (ready && now >= nextPing)
                    {
                        nextPing = now.AddSeconds(ping.Count < 3 ? 0.3 : 1);
                        ping.Sent();
                        Write(c, Encoding.UTF8.GetBytes("ping"), true);
                        bool idle;
                        lock (peers)
                            idle = !peers.Values.Any(p => (now - p.Wanted).TotalSeconds < IdleSeconds);
                        // (a connection that died says nothing: no answer in 2.5 s ends it)
                        if (idle || ping.Waiting > 2500)
                            break;
                    }
                    if (queue.TryTake(out var m, 100))
                        Write(c, m.Item1, m.Item2);
                }
            }
            catch (Exception ex) { detail("Relay " + Region + ": " + (ex.InnerException ?? ex).Message); }
            try { c.Abort(); } catch { }
        }

        static void Write(ClientWebSocket c, byte[] b, bool text) =>
            c.SendAsync(new ArraySegment<byte>(b), text ? WebSocketMessageType.Text : WebSocketMessageType.Binary, true, CancellationToken.None)
                .GetAwaiter().GetResult();

        void ReceiveLoop(ClientWebSocket c)
        {
            var buf = new byte[8192];
            var msg = new MemoryStream();
            while (c.State == WebSocketState.Open)
            {
                var r = c.ReceiveAsync(new ArraySegment<byte>(buf), CancellationToken.None).GetAwaiter().GetResult();
                if (r.MessageType == WebSocketMessageType.Close)
                    return;
                msg.Write(buf, 0, r.Count);
                if (!r.EndOfMessage)
                    continue;
                var data = msg.ToArray();
                msg.SetLength(0);
                if (r.MessageType == WebSocketMessageType.Binary)
                {
                    if (data.Length > 8)
                        received(BitConverter.ToUInt64(data, 0), data.Skip(8).ToArray());
                    continue;
                }
                var text = Encoding.UTF8.GetString(data);
                if (text == "pong")
                    ping.Answer();
                else
                    Handle(json.Deserialize<Dictionary<string, object>>(text));
            }
        }

        void Handle(Dictionary<string, object> m)
        {
            string t = m["t"]?.ToString();
            if (t == "welcome")
            {
                ready = true;
                return;
            }
            if (!ulong.TryParse(m[t == "with" ? "from" : "id"]?.ToString(), out ulong id))
                return;
            lock (peers)
            {
                peers.TryGetValue(id, out var p);
                if (t == "gone" || t == "nopeer")
                {
                    // (they tell this PC when they come)
                    if (p != null)
                        p.Use = false;
                    return;
                }
                if (t != "with" || p == null || !Measured)
                    return; // not in a match with them, or not measured yet: Want tells them then, and they answer
                double here = Convert.ToDouble(m["relay"]) + ping.Best, round = Convert.ToDouble(m["main"]) + lobby.Best;
                if (!(m["ack"] is bool ack && ack))
                    Tell(id, p, true);
                bool use = here + Better < round;
                if (use != p.Use)
                    log("Match packets to " + nameOf(id) + " go through " + (use ? "the relay near you (" + Region + ")" : "the online lobby") +
                        " now (" + Math.Round(here) + " ms by the relay, " + Math.Round(round) + " ms by the lobby).");
                p.Use = use;
            }
        }
    }
}
