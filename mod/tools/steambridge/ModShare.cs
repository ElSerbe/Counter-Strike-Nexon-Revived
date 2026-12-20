// A room host's own mods (the ones that aren't in the list of mods), from their PC to a player who asked for them. The launchers do
// the rest (launcher/SessionMods.cs): the host's leaves each one packed in Data/ModShare/<sum>.csnzmod and names it in
// Data/ActiveMods.json; the player's, once they ticked it, asks for it in Data/ModGet.json {id, peer, sum, size}, and reads how it
// goes in Data/ModGetState.json {id, state: "getting" | "done" | "error", got, error}. A whole one is Data/ModIn/<sum>.csnzmod.
// P2P (reliable, channel 0): [10][kind u8][sum, 16 bytes][offset u32][data]
//   kind 0: the piece at that offset is asked for; 1: the piece; 2: it can't be had
// Only a file ActiveMods.json names is ever given, and only its sum names it: nothing a player sends is used as a path. What comes
// in is taken only from the PC it was asked of, at the size and with the sum its room said.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;

namespace SteamBridge
{
    partial class Bridge
    {
        const byte ModFile = 10;
        const int ModPiece = 200000, ModWindow = 4;      // what a message holds, and how many are asked for ahead
        const int ModUpload = 700000;                    // bytes a second, for everyone who asks: the host is playing
        const long ModMost = 200L * 1024 * 1024, ModMostRelay = 40L * 1024 * 1024; // the online lobby's relay is free and small

        static readonly Regex ModSum = new Regex(@"\A[0-9a-f]{32}\z");
        static byte[] ModHex(string s) => Enumerable.Range(0, 16).Select(i => Convert.ToByte(s.Substring(i * 2, 2), 16)).ToArray();

        static byte[] ModMessage(byte kind, byte[] sum, uint at, byte[] data = null, int n = 0)
        {
            var msg = new byte[22 + n];
            msg[0] = ModFile;
            msg[1] = kind;
            sum.CopyTo(msg, 2);
            BitConverter.GetBytes(at).CopyTo(msg, 18);
            if (n > 0)
                Buffer.BlockCopy(data, 0, msg, 22, n);
            return msg;
        }

        void SendMod(ulong peer, byte[] msg)
        {
            if (loopback)
                loop.Enqueue(Tuple.Create(MyID, msg));
            else
            {
                Accept(peer);
                SendRaw(peer, msg);
            }
        }

        // ---- the host's side
        class ModAsk { public ulong Peer; public string Sum; public uint At; }
        readonly LinkedList<ModAsk> modAsks = new LinkedList<ModAsk>();
        readonly HashSet<string> modOffered = new HashSet<string>(), modLogged = new HashSet<string>();
        DateTime modOfferedAt = DateTime.MinValue, modBudgetAt = DateTime.UtcNow;
        double modBudget;

        bool ModIsOffered(string sum)
        {
            var file = Path.Combine(dataDir, "ActiveMods.json");
            var at = File.GetLastWriteTimeUtc(file);
            if (at != modOfferedAt)
            {
                modOffered.Clear();
                try
                {
                    if (json.DeserializeObject(File.ReadAllText(file, Encoding.UTF8)) is object[] all)
                        foreach (var m in all.OfType<Dictionary<string, object>>())
                            if (m.TryGetValue("sum", out var s) && ModSum.IsMatch(Str(s)))
                                modOffered.Add(Str(s));
                    modOfferedAt = at;
                }
                catch { }
            }
            return modOffered.Contains(sum);
        }

        void ServeMods()
        {
            var now = DateTime.UtcNow;
            modBudget = Math.Min(ModUpload / 2.0 + ModPiece, modBudget + (now - modBudgetAt).TotalSeconds * ModUpload);
            modBudgetAt = now;
            while (modAsks.Count > 0 && modBudget >= ModPiece)
            {
                var a = modAsks.First.Value;
                modAsks.RemoveFirst();
                int n = 0;
                var b = new byte[ModPiece];
                try
                {
                    if (ModIsOffered(a.Sum))
                        using (var f = new FileStream(Path.Combine(dataDir, "ModShare", a.Sum + ".csnzmod"), FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                            if (a.At < f.Length)
                            {
                                f.Position = a.At;
                                for (int r; n < b.Length && (r = f.Read(b, n, b.Length - n)) > 0;)
                                    n += r;
                            }
                }
                catch (Exception ex) { Detail("mod " + a.Sum + ": " + ex.Message); n = 0; }
                if (n > 0 && modLogged.Add(a.Peer + a.Sum))
                    log("Giving one of this PC's mods to " + PeerName(a.Peer) + ", who accepted it to enter the room");
                modBudget -= n;
                SendMod(a.Peer, ModMessage((byte)(n > 0 ? 1 : 2), ModHex(a.Sum), a.At, b, n));
            }
        }

        // ---- the player's side
        class ModGet
        {
            public int Id;
            public ulong Peer;
            public string Sum;
            public long Size, Got;
            public FileStream File;
            public readonly Dictionary<uint, DateTime> Asked = new Dictionary<uint, DateTime>();
            public readonly HashSet<uint> Have = new HashSet<uint>();
            public DateTime Last = DateTime.UtcNow, Said = DateTime.MinValue;
        }
        ModGet modGet;
        DateTime nextModLook = DateTime.MinValue;
        string ModIn(string sum) => Path.Combine(dataDir, "ModIn", sum);

        void ModSay(int id, string state, long got, string error = "") => WriteJson("ModGetState.json",
            new Dictionary<string, object> { { "id", id }, { "state", state }, { "got", got }, { "error", error } });

        void ModEnd(string error)
        {
            var g = modGet;
            modGet = null;
            try { g.File?.Dispose(); } catch { }
            if (error != null)
            {
                try { File.Delete(ModIn(g.Sum) + ".part"); } catch { }
                if (error.Length > 0)
                    log("A mod from " + PeerName(g.Peer) + " couldn't be had: " + error);
                ModSay(g.Id, "error", g.Got, error);
                return;
            }
            log("Got a mod of " + PeerName(g.Peer) + " (" + g.Size / 1024 + " KB)");
            ModSay(g.Id, "done", g.Size);
        }

        // what this PC's launcher asks for
        void ModLook()
        {
            var file = Path.Combine(dataDir, "ModGet.json");
            if (!File.Exists(file))
                return;
            Dictionary<string, object> d;
            try
            {
                d = json.Deserialize<Dictionary<string, object>>(File.ReadAllText(file, Encoding.UTF8));
                File.Delete(file);
            }
            catch { return; } // (still being written)
            if (modGet != null)
                ModEnd(""); // (another one, or it was cancelled)
            int id = d.TryGetValue("id", out var i) && int.TryParse(Str(i), out int n) ? n : 0;
            if (id == 0)
                return;
            var g = new ModGet { Id = id, Sum = d.TryGetValue("sum", out var s) ? Str(s) : "" };
            ulong.TryParse(d.TryGetValue("peer", out var p) ? Str(p) : "", out g.Peer);
            long.TryParse(d.TryGetValue("size", out var z) ? Str(z) : "", out g.Size);
            string why = null;
            if (!ModSum.IsMatch(g.Sum) || g.Size < 1 || g.Size > ModMost)
                why = "it's too big to be sent from one PC to another";
            else if (!loopback && !hosts.ContainsKey(g.Peer))
                why = "their PC isn't online anymore";
            else if (!loopback && g.Size > ModMostRelay && TransportFor(g.Peer) == Transport.Cloud)
                why = "it's too big to be sent through the online lobby (" + ModMostRelay / 1024 / 1024 + " MB at most): ask them for the file";
            if (why == null)
                try
                {
                    Directory.CreateDirectory(Path.Combine(dataDir, "ModIn"));
                    g.File = new FileStream(ModIn(g.Sum) + ".part", FileMode.Create, FileAccess.ReadWrite);
                }
                catch (Exception ex) { why = ex.Message; }
            modGet = g;
            if (why != null)
                ModEnd(why);
            else
                log("Asking " + PeerName(g.Peer) + " for one of their mods (" + g.Size / 1024 + " KB)");
        }

        // on the bridge's loop (Steam.Lock held)
        void ModTick()
        {
            var now = DateTime.UtcNow;
            ServeMods();
            if (now >= nextModLook)
            {
                nextModLook = now.AddMilliseconds(400);
                ModLook();
            }
            var g = modGet;
            if (g == null)
                return;
            if ((now - g.Last).TotalSeconds > 60)
            {
                ModEnd("no answer from their PC");
                return;
            }
            if (!loopback)
            {
                if (!hosts.TryGetValue(g.Peer, out var h))
                {
                    ModEnd("their PC isn't online anymore");
                    return;
                }
                // a host takes P2P only from its Steam lobby's members (as the profiles: PollMail)
                if (!h.Joined && h.Via == Transport.Steam && steam != null)
                {
                    if (h.PendingJoin == 0)
                        h.PendingJoin = Native.SteamAPI_ISteamMatchmaking_JoinLobby(steam.Matchmaking, h.Lobby);
                    return;
                }
            }
            // a piece that never came is asked for again
            foreach (var at in g.Asked.Where(a => (now - a.Value).TotalSeconds > 20).Select(a => a.Key).ToList())
                g.Asked.Remove(at);
            for (long at = 0; at < g.Size && g.Asked.Count < ModWindow; at += ModPiece)
                if (!g.Have.Contains((uint)at) && !g.Asked.ContainsKey((uint)at))
                {
                    g.Asked[(uint)at] = now;
                    SendMod(g.Peer, ModMessage(0, ModHex(g.Sum), (uint)at));
                }
            if ((now - g.Said).TotalMilliseconds > 500)
            {
                g.Said = now;
                ModSay(g.Id, "getting", g.Got);
            }
        }

        void HandleMod(ulong peer, byte[] msg)
        {
            if (msg.Length < 22 || msg.Length > 22 + ModPiece)
                return;
            string sum = BitConverter.ToString(msg, 2, 16).Replace("-", "").ToLowerInvariant();
            uint at = BitConverter.ToUInt32(msg, 18);
            if (msg[1] == 0)
            {
                // (more than a right bridge ever asks for at once: not kept)
                if (modAsks.Count(a => a.Peer == peer) < ModWindow * 2 && modAsks.Count < 200 && at % ModPiece == 0)
                    modAsks.AddLast(new ModAsk { Peer = peer, Sum = sum, At = at });
                return;
            }
            var g = modGet;
            if (g == null || g.Sum != sum || !loopback && g.Peer != peer)
                return;
            if (msg[1] != 1)
            {
                ModEnd("their PC doesn't have it anymore");
                return;
            }
            int n = msg.Length - 22;
            if (!g.Asked.Remove(at) || g.Have.Contains(at) || n != Math.Min(ModPiece, g.Size - at))
                return;
            try
            {
                g.File.Position = at;
                g.File.Write(msg, 22, n);
                g.Have.Add(at);
                g.Got += n;
                g.Last = DateTime.UtcNow;
                if (g.Got < g.Size)
                    return;
                g.File.Position = 0;
                string got;
                using (var sha = SHA256.Create())
                    got = BitConverter.ToString(sha.ComputeHash(g.File)).Replace("-", "").ToLowerInvariant().Substring(0, 32);
                g.File.Dispose();
                if (got != g.Sum)
                {
                    ModEnd("the file isn't the one their room named");
                    return;
                }
                var to = ModIn(g.Sum) + ".csnzmod";
                if (File.Exists(to))
                    File.Delete(to);
                File.Move(ModIn(g.Sum) + ".part", to);
                ModEnd(null);
            }
            catch (Exception ex) { ModEnd(ex.Message); }
        }
    }
}
