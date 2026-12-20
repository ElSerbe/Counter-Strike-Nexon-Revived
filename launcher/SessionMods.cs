// The mods of a room's host, for a player who hasn't got them (the server's roommods.h has the whole of it). While the game is open
// the launcher looks for what the game's page asks (Data\SessionMods.json) and answers in Data\SessionModsState.json:
//   look  what the lists of mods say of each one: name, author, size, whether it's here already or can't be had
//   get   the ones missing come from the list (GameBanana, with its checks: Catalog.cs), by their id: never from the other player's
//         PC nor from a link of theirs. They go to the Mods folder turned off, and are on only until the game closes; then the
//         game closes and starts again (MainForm.PlayAsync), as it reads the mods' files when it starts
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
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

        public static void Clear()
        {
            Again = false;
            Mods.Session.Clear();
            foreach (var f in new[] { AskFile, StateFile })
                try { File.Delete(f); } catch { }
        }

        static void Say(string state, Dictionary<string, object> more = null)
        {
            var d = more ?? new Dictionary<string, object>();
            d["state"] = state;
            for (int i = 0; i < 5; i++)
                try
                {
                    File.WriteAllText(StateFile + ".new", MiniJson.Serialize(d), new UTF8Encoding(false));
                    if (File.Exists(StateFile))
                        File.Replace(StateFile + ".new", StateFile, null);
                    else
                        File.Move(StateFile + ".new", StateFile);
                    return;
                }
                catch { Thread.Sleep(50); } // (the server is reading it)
        }

        // what's asked for, once; null when nothing is
        static Dictionary<string, object> Asked()
        {
            if (!File.Exists(AskFile))
                return null;
            try
            {
                var d = MiniJson.Parse(File.ReadAllText(AskFile, Encoding.UTF8)) as Dictionary<string, object>;
                File.Delete(AskFile);
                return d;
            }
            catch { return null; } // (still being written)
        }

        // every second while the game is open
        public static void Look(string game, Logger log)
        {
            if (Again || !(Asked() is Dictionary<string, object> ask))
                return;
            var what = Catalog.Str(ask, "ask", 10);
            var ids = ask.TryGetValue("mods", out var m) && m is System.Collections.IEnumerable l && !(m is string)
                ? l.OfType<string>().Where(i => Regex.IsMatch(i, @"\A[a-z0-9][a-z0-9-]{1,39}\z")).Distinct().Take(20).ToList() : new List<string>();
            try
            {
                if (what == "look")
                    Tell(game, ids);
                else if (what == "get")
                    Get(game, ids, Catalog.Str(ask, "host", 60), log);
            }
            catch (Exception ex)
            {
                var why = ex.GetBaseException().Message;
                log("The room's mods: " + why);
                Say("error", new Dictionary<string, object> { { "text", why } });
            }
        }

        static void Tell(string game, List<string> ids)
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
            Say("ready", new Dictionary<string, object> { { "mods", list } });
        }

        static bool Stopped()
        {
            try { return File.Exists(AskFile) && File.ReadAllText(AskFile).Contains("\"stop\""); }
            catch { return false; }
        }

        static void Get(string game, List<string> ids, string host, Logger log)
        {
            var on = new List<string>();
            var failed = new List<string>();
            int n = 0;
            foreach (var id in ids)
            {
                n++;
                if (!Catalog.Load(game).TryGetValue(id, out var got))
                    try
                    {
                        var e = Catalog.One(id).GetAwaiter().GetResult() ?? throw new Exception("it isn't in the list of mods anymore");
                        if (e.Cant != null)
                            throw new Exception(e.Cant);
                        int last = -5;
                        void Percent(int p)
                        {
                            if (Stopped())
                                throw new OperationCanceledException();
                            if (p < last + 5)
                                return;
                            last = p;
                            Say("getting", new Dictionary<string, object> { { "name", e.Name }, { "number", n }, { "of", ids.Count }, { "percent", p } });
                        }
                        Percent(0);
                        Catalog.Get(game, e, log, Percent).GetAwaiter().GetResult();
                        got = Catalog.Load(game)[id];
                        // installed, but off for the player's other games
                        if (Catalog.Find(game, got) is Mods.Mod mod)
                            Mods.Turn(game, mod, false);
                        log("The room's mod " + e.Name + " is in the Mods folder, on for this session only.");
                    }
                    catch (OperationCanceledException) when (Stopped())
                    {
                        log("The room's mods: the player changed their mind.");
                        return;
                    }
                    catch (Exception ex)
                    {
                        failed.Add(id);
                        log("The room's mod " + id + " couldn't be had: " + ex.GetBaseException().Message);
                        continue;
                    }
                on.Add(got.Folder);
            }
            if (Stopped())
                return;
            if (on.Count == 0)
                throw new Exception("None of the mods could be downloaded. The launcher's log says why.");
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
    }
}
