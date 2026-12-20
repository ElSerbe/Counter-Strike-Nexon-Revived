// The mods of a room's host, for a player who hasn't got them (the server's roommods.h has the whole of it). While the game is open
// the launcher looks for what the game's page asks (Data\SessionMods.json) and answers in Data\SessionModsState.json:
//   look  what the lists of mods say of each one: name, author, size, whether it's here already or can't be had
//   get   the ones missing. Those in the list come from it (GameBanana, with its checks: Catalog.cs), by their id, never by a link
//         of the other player's. Those that are only the host's own come from their PC, through the bridge (ModShare.cs), and only
//         the ones the player ticked after being told nobody has checked them. Either way they go through Mods.Install, which
//         leaves out what isn't a mod's kind of file, and stay in the Mods folder turned off, on only until the game closes. Then
//         the game closes and starts again (MainForm.PlayAsync), as it reads the mods' files when it starts
// And the host's side: their own active mods packed in Data\ModShare for the bridge, unless they turned it off (Mods window).
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

namespace CsnzLauncher
{
    static class SessionMods
    {
        public static volatile bool Again; // the game closes to start again with them
        static string Data => Path.Combine(Paths.ServerBin, "Data");
        static string AskFile => Path.Combine(Data, "SessionMods.json");
        static string StateFile => Path.Combine(Data, "SessionModsState.json");
        public const long Most = 200L * 1024 * 1024; // of a mod sent from one PC to another (the bridge's ModMost)

        class Own // one of the host's own
        {
            public string Name = "", Sum = "";
            public long Size;
        }

        public static void Clear()
        {
            Again = false;
            Mods.Session.Clear();
            foreach (var f in new[] { AskFile, StateFile, Path.Combine(Data, "ModGet.json"), Path.Combine(Data, "ModGetState.json") })
                try { File.Delete(f); } catch { }
            try { Directory.Delete(Path.Combine(Data, "ModIn"), true); } catch { }
        }

        // whole or not at all: someone else reads it
        static void Write(string file, object what)
        {
            for (int i = 0; i < 5; i++)
                try
                {
                    File.WriteAllText(file + ".new", MiniJson.Serialize(what), new UTF8Encoding(false));
                    if (File.Exists(file))
                        File.Delete(file);
                    File.Move(file + ".new", file);
                    return;
                }
                catch { Thread.Sleep(50); } // (it's being read)
        }

        static void Say(string state, Dictionary<string, object> more = null)
        {
            var d = more ?? new Dictionary<string, object>();
            d["state"] = state;
            Write(StateFile, d);
        }

        static Dictionary<string, object> ReadFile(string file)
        {
            try { return File.Exists(file) ? MiniJson.Parse(File.ReadAllText(file, Encoding.UTF8)) as Dictionary<string, object> : null; }
            catch { return null; } // (still being written)
        }

        // what's asked for, once; null when nothing is
        static Dictionary<string, object> Asked()
        {
            var d = ReadFile(AskFile);
            if (d != null)
                try { File.Delete(AskFile); } catch { return null; }
            return d;
        }

        static IEnumerable<object> Part(Dictionary<string, object> d, string key) =>
            d.TryGetValue(key, out var v) && v is System.Collections.IEnumerable l && !(v is string) ? l.Cast<object>() : Enumerable.Empty<object>();

        // every second while the game is open
        public static void Look(string game, Logger log)
        {
            if (Again || !(Asked() is Dictionary<string, object> ask))
                return;
            var what = Catalog.Str(ask, "ask", 10);
            var ids = Part(ask, "mods").OfType<string>().Where(i => Regex.IsMatch(i, @"\A[a-z0-9][a-z0-9-]{1,39}\z")).Distinct().Take(20).ToList();
            var own = Part(ask, "own").OfType<Dictionary<string, object>>().Select(d => new Own { Name = Catalog.Str(d, "name", 60), Sum = Catalog.Str(d, "sum", 32), Size = Catalog.Num(d, "size") })
                .Where(o => Regex.IsMatch(o.Sum, @"\A[0-9a-f]{32}\z") && o.Size > 0).Take(20).ToList();
            try
            {
                if (what == "look")
                    Tell(game, ids, own);
                else if (what == "get")
                    Get(game, ids, own, Catalog.Str(ask, "host", 60), Catalog.Str(ask, "hostID", 20), log);
            }
            catch (Exception ex)
            {
                var why = ex.GetBaseException().Message;
                log("The room's mods: " + why);
                Say("error", new Dictionary<string, object> { { "text", why } });
            }
        }

        static void Tell(string game, List<string> ids, List<Own> own)
        {
            var have = Catalog.Load(game);
            var list = new List<object>();
            foreach (var id in ids)
            {
                var d = new Dictionary<string, object> { { "id", id } };
                if (have.ContainsKey(id))
                    d["here"] = true;
                else
                {
                    Catalog.Entry e = null;
                    string why = null;
                    try { e = Catalog.One(id).GetAwaiter().GetResult(); }
                    catch (Exception ex) { why = ex.GetBaseException().Message; }
                    if (e == null)
                        d["cant"] = why ?? "It isn't in the list of mods anymore.";
                    else
                    {
                        d["name"] = e.Name;
                        d["author"] = e.Author ?? "";
                        d["size"] = e.Size;
                        if (e.Cant != null)
                            d["cant"] = e.Cant;
                    }
                }
                list.Add(d);
            }
            var taken = Taken(game);
            foreach (var o in own)
            {
                var d = new Dictionary<string, object> { { "sum", o.Sum }, { "size", o.Size } };
                if (taken.ContainsKey(o.Sum))
                    d["here"] = true;
                else if (o.Size > Most)
                    d["cant"] = "It's too big to be sent from one PC to another.";
                list.Add(d);
            }
            Say("ready", new Dictionary<string, object> { { "mods", list } });
        }

        static bool Stopped() => ReadFile(AskFile) is Dictionary<string, object> d && Catalog.Str(d, "ask", 10) == "stop";

        static void Get(string game, List<string> ids, List<Own> own, string host, string hostID, Logger log)
        {
            var on = new List<string>();
            var failed = new List<string>();
            string lastWhy = "";
            int n = 0, of = ids.Count + own.Count, last = -5;
            string name = "";
            void Percent(int p)
            {
                if (Stopped())
                    throw new OperationCanceledException();
                if (p < last + 5)
                    return;
                last = p;
                Say("getting", new Dictionary<string, object> { { "name", name }, { "number", n }, { "of", of }, { "percent", p } });
            }
            // one mod: its folder, when it could be had
            bool One(string what, Func<string> get)
            {
                n++;
                last = -5;
                try
                {
                    on.Add(get());
                    return true;
                }
                catch (OperationCanceledException) when (Stopped())
                {
                    log("The room's mods: the player changed their mind.");
                    return false;
                }
                catch (Exception ex)
                {
                    failed.Add(what);
                    lastWhy = ex.GetBaseException().Message;
                    log("The room's mod " + what + " couldn't be had: " + lastWhy);
                    return true;
                }
            }
            foreach (var id in ids)
                if (!One(id, () =>
                {
                    if (Catalog.Load(game).TryGetValue(id, out var got))
                        return got.Folder;
                    var e = Catalog.One(id).GetAwaiter().GetResult() ?? throw new Exception("it isn't in the list of mods anymore");
                    if (e.Cant != null)
                        throw new Exception(e.Cant);
                    name = e.Name;
                    Percent(0);
                    Catalog.Get(game, e, log, Percent).GetAwaiter().GetResult();
                    got = Catalog.Load(game)[id];
                    // installed, but off for the player's other games
                    if (Catalog.Find(game, got) is Mods.Mod mod)
                        Mods.Turn(game, mod, false);
                    log("The room's mod " + e.Name + " is in the Mods folder, on for this session only.");
                    return got.Folder;
                }))
                    return;
            foreach (var o in own)
                if (!One(o.Name, () =>
                {
                    if (Taken(game).TryGetValue(o.Sum, out var folder))
                        return folder;
                    name = o.Name;
                    Percent(0);
                    return FromHost(game, o, hostID, Percent, log);
                }))
                    return;
            if (Stopped())
                return;
            if (on.Count == 0)
                throw new Exception("None of the mods could be had: " + lastWhy);
            Mods.Session.UnionWith(on);
            log("The game starts again with " + (host.Length > 0 ? host + "'s" : "the room's") + " mods" + (failed.Count > 0 ? " (but for: " + string.Join(", ", failed) + ")" : "") + ".");
            Say("restart");
            Again = true;
            Thread.Sleep(1500); // (the page says it)
            try { using (var quit = EventWaitHandle.OpenExisting("Local\\csnz_revived_quit")) quit.Set(); }
            catch (Exception ex)
            {
                Again = false;
                throw new Exception("The game couldn't be closed (" + ex.Message + "): close it and press Play again.");
            }
        }

        // ---- a mod of the host's own, from their PC
        static int asks = Environment.TickCount & 0xffff;

        static string FromHost(string game, Own o, string hostID, Action<int> percent, Logger log)
        {
            int id = ++asks;
            string ask = Path.Combine(Data, "ModGet.json"), state = Path.Combine(Data, "ModGetState.json"), file = Path.Combine(Data, "ModIn", o.Sum + Mods.Extension);
            Write(ask, new Dictionary<string, object> { { "id", id }, { "peer", hostID }, { "sum", o.Sum }, { "size", o.Size } });
            try
            {
                var heard = DateTime.UtcNow;
                for (long before = -1; ;)
                {
                    Thread.Sleep(200);
                    var s = ReadFile(state);
                    if (s != null && Catalog.Num(s, "id") == id)
                    {
                        var now = Catalog.Str(s, "state", 10);
                        if (now == "done")
                            break;
                        if (now == "error")
                            throw new Exception(Catalog.Str(s, "error", 200));
                        long got = Catalog.Num(s, "got");
                        if (got != before)
                            heard = DateTime.UtcNow;
                        before = got;
                        percent((int)(got * 100 / o.Size));
                    }
                    else
                        percent(0);
                    if ((DateTime.UtcNow - heard).TotalSeconds > 75)
                        throw new Exception("online play isn't answering");
                }
                var mod = Mods.Install(game, file, log);
                Mods.Turn(game, mod, false);
                var folder = Path.GetFileName(mod.Folder).TrimStart('_');
                var taken = Taken(game);
                taken[o.Sum] = folder;
                Write(TakenFile(game), taken.ToDictionary(kv => kv.Key, kv => (object)kv.Value));
                log("The room's mod " + o.Name + " came from its host's PC. It's in the Mods folder, on for this session only.");
                return folder;
            }
            catch
            {
                Write(ask, new Dictionary<string, object> { { "id", 0 } }); // (the bridge leaves it)
                throw;
            }
            finally { try { File.Delete(file); } catch { } }
        }

        // the mods that came from other players' PCs and are still there: sum, folder
        static string TakenFile(string game) => Path.Combine(Mods.Folder(game), "from-players.json");
        static Dictionary<string, string> Taken(string game) => (ReadFile(TakenFile(game)) ?? new Dictionary<string, object>())
            .Where(kv => Catalog.Find(game, new Catalog.Got { Folder = kv.Value as string ?? "" }) != null).ToDictionary(kv => kv.Key, kv => (string)kv.Value);

        // ---- the host's side. list: ActiveMods.json's entries with their mods. Packing takes a while for a big map: on its own
        // thread, and the rooms say which can be had from here once they're ready
        static readonly object sharing = new object();
        static int shares;

        public static void Share(string game, List<KeyValuePair<Dictionary<string, object>, Mods.Mod>> list, bool share, Logger log)
        {
            var file = Path.Combine(Data, "ActiveMods.json");
            Write(file, list.Select(e => (object)e.Key).ToList());
            int mine = Interlocked.Increment(ref shares);
            var dir = Path.Combine(Data, "ModShare");
            var theirs = new HashSet<string>(Taken(game).Values, StringComparer.OrdinalIgnoreCase); // (another player's: theirs to give)
            var own = share ? list.Where(e => (string)e.Key["id"] == "" && !theirs.Contains(Path.GetFileName(e.Value.Folder).TrimStart('_'))).ToList() : new List<KeyValuePair<Dictionary<string, object>, Mods.Mod>>();
            if (own.Count == 0 && !Directory.Exists(dir))
                return;
            void Work()
            {
                lock (sharing)
                    try
                    {
                        Directory.CreateDirectory(dir);
                        var index = Path.Combine(dir, "index.json");
                        var before = ReadFile(index) ?? new Dictionary<string, object>();
                        var now = new Dictionary<string, object>();
                        foreach (var e in own)
                        {
                            if (mine != shares)
                                return;
                            try
                            {
                                var m = e.Value;
                                if (m.Bytes > Most * 4)
                                    continue;
                                var stamp = string.Join("|", Directory.GetFiles(m.Folder, "*", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.Ordinal)
                                    .Select(f => f.Substring(m.Folder.Length) + new FileInfo(f).Length + File.GetLastWriteTimeUtc(f).Ticks)).GetHashCode() + "v1";
                                var key = Path.GetFileName(m.Folder).TrimStart('_');
                                var old = before.TryGetValue(key, out var b) ? b as Dictionary<string, object> : null;
                                if (old == null || Catalog.Str(old, "stamp", 40) != stamp || !File.Exists(Path.Combine(dir, Catalog.Str(old, "sum", 32) + Mods.Extension)))
                                {
                                    var part = Path.Combine(dir, "packing");
                                    Mods.Export(m, part);
                                    string sum;
                                    using (var sha = SHA256.Create())
                                    using (var f = File.OpenRead(part))
                                        sum = BitConverter.ToString(sha.ComputeHash(f)).Replace("-", "").ToLowerInvariant().Substring(0, 32);
                                    var to = Path.Combine(dir, sum + Mods.Extension);
                                    if (File.Exists(to))
                                        File.Delete(to);
                                    File.Move(part, to);
                                    old = new Dictionary<string, object> { { "stamp", stamp }, { "sum", sum }, { "size", new FileInfo(to).Length } };
                                }
                                now[key] = old;
                                if (Catalog.Num(old, "size") > Most)
                                    continue;
                                e.Key["sum"] = old["sum"];
                                e.Key["size"] = old["size"];
                            }
                            catch (Exception ex) { log("The mod " + e.Value.Name + " can't be given to the players of this PC's rooms: " + ex.Message); }
                        }
                        Write(index, now);
                        var keep = new HashSet<string>(now.Values.Select(v => Catalog.Str((Dictionary<string, object>)v, "sum", 32) + Mods.Extension), StringComparer.OrdinalIgnoreCase) { "index.json" };
                        foreach (var f in Directory.GetFiles(dir).Where(f => !keep.Contains(Path.GetFileName(f))))
                            try { File.Delete(f); } catch { }
                        if (mine == shares)
                            Write(file, list.Select(e => (object)e.Key).ToList());
                    }
                    catch (Exception ex) { log("This PC's own mods can't be given to other players: " + ex.Message); }
            }
            new Thread(Work) { IsBackground = true, Priority = ThreadPriority.BelowNormal, Name = "ModShare" }.Start();
        }
    }
}
