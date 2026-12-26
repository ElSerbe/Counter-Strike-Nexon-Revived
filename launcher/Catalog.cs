// The mods other players share (the window is ModsForm.cs). They're on GameBanana, in the game's own space (GameBanana.cs), and a
// few examples in a GitHub repository whose index.json has links with the SHA-256 of each file. Only the file the list describes is
// installed: its size and its sum are checked. Getting a mod subscribes to it: the launcher puts in its new versions when it
// starts (UpdateAll). What was got is in <game>\Mods\subscriptions.json.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net.Http;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;

namespace CsnzLauncher
{
    static class Catalog
    {
        // the list's repository (with no owner the launcher shows nothing of this)
        static readonly string Owner = "ItsYuriil", Repo = "csnz-revived-mods";
        // for trying it without GitHub: a list on this PC (http://127.0.0.1:<port>/index.json)
        static readonly string Local = LocalList();
        public static bool Open => Owner.Length > 0 || Local != null;
        static string ListUrl => Local ?? $"https://raw.githubusercontent.com/{Owner}/{Repo}/main/index.json";
        static string NewIssue => $"https://github.com/{Owner}/{Repo}/issues/new?template=";
        public static string PublishUrl => GameBanana.PublishUrl;
        public static string ReportUrl(Entry e) => e.Id.StartsWith("gb-") ? e.Page : NewIssue + "report.yml&mod=" + e.Id; // (GameBanana's pages have their own Report)
        // the list's own mods that are on GameBanana now: their id here -> there ("gb-123"). Who had one keeps it, and follows the new one
        static volatile Dictionary<string, string> moved = new Dictionary<string, string>();
        public const long MaxFile = 500L * 1024 * 1024;

        static string LocalList()
        {
            var v = Environment.GetEnvironmentVariable("CSNZ_MODS_LIST") ?? "";
            return Regex.IsMatch(v, @"^http://127\.0\.0\.1:\d{1,5}/[A-Za-z0-9._/-]*$") ? v : null;
        }

        public class Entry
        {
            public string Id, Name, Author, ModVersion, Description, Url, Page, Sha256 = "", Md5 = ""; // (one of the two sums)
            public string Sum => Md5.Length > 0 ? Md5 : Sha256;
            public string Cant; // why the launcher can't install it: only its page is offered then
            public string Picture, BigPicture;
            public long Size, Downloads, Likes;
            public DateTime Added;
            public List<string> Tags = new List<string>(); // what it adds
            public DateTime Updated;
        }

        // a mod got from the list: the name of its folder (without the "_" of one turned off) and the file it came from
        public class Got
        {
            public string Folder = "", Sha256 = ""; // (or the MD5: the Sum of what was got)
            public bool Follow;
        }

        // one at a time: the window and the updates at the start
        static readonly System.Threading.SemaphoreSlim turn = new System.Threading.SemaphoreSlim(1, 1);
        static async Task InTurn(Func<Task> work)
        {
            await turn.WaitAsync();
            try { await work(); }
            finally { turn.Release(); }
        }

        static string GotFile(string game) => Path.Combine(Mods.Folder(game), "subscriptions.json");

        // what was got and is still there
        public static Dictionary<string, Got> Load(string game)
        {
            var all = new Dictionary<string, Got>();
            try
            {
                if (File.Exists(GotFile(game)) && MiniJson.Parse(File.ReadAllText(GotFile(game), Encoding.UTF8)) is Dictionary<string, object> d)
                    foreach (var kv in d)
                        if (kv.Value is Dictionary<string, object> g)
                        {
                            var got = new Got { Folder = Str(g, "folder", 100), Sha256 = Str(g, "sha256", 64), Follow = g.TryGetValue("follow", out var f) && f is bool b && b };
                            if (Find(game, got) != null)
                                all[kv.Key] = got;
                        }
            }
            catch { } // (a damaged file: the mods stay, as the player's own)
            foreach (var m in moved)
                if (all.TryGetValue(m.Key, out var g))
                {
                    if (!all.ContainsKey(m.Value))
                        all[m.Value] = g;
                    all.Remove(m.Key);
                }
            return all;
        }

        static void Save(string game, Dictionary<string, Got> all)
        {
            var d = all.ToDictionary(kv => kv.Key, kv => (object)new Dictionary<string, object> { { "folder", kv.Value.Folder }, { "sha256", kv.Value.Sha256 }, { "follow", kv.Value.Follow } });
            var f = GotFile(game);
            File.WriteAllText(f + ".new", MiniJson.Serialize(d), new UTF8Encoding(false));
            if (File.Exists(f))
                File.Delete(f);
            File.Move(f + ".new", f);
        }

        // one that came from GameBanana or the list, not made or put here by the player
        public static bool Downloaded(Mods.Mod m)
        {
            try
            {
                var f = Path.Combine(Path.GetDirectoryName(m.Folder), "subscriptions.json");
                return File.Exists(f) && MiniJson.Parse(File.ReadAllText(f, Encoding.UTF8)) is Dictionary<string, object> d &&
                    d.Values.OfType<Dictionary<string, object>>().Any(g => Str(g, "folder", 100).Equals(Path.GetFileName(m.Folder).TrimStart('_'), StringComparison.OrdinalIgnoreCase));
            }
            catch { return true; } // (it can't be read: as if it did)
        }

        public static Mods.Mod Find(string game, Got g)
        {
            if (g.Folder.Length == 0 || g.Folder != Path.GetFileName(g.Folder) || g.Folder.Trim('.', ' ').Length == 0)
                return null;
            foreach (var on in new[] { true, false })
            {
                var dir = Path.Combine(Mods.Folder(game), (on ? "" : "_") + g.Folder);
                if (Directory.Exists(dir))
                    return new Mods.Mod { Folder = dir, Name = g.Folder, On = on };
            }
            return null;
        }

        public static string Str(Dictionary<string, object> d, string key, int max)
        {
            var s = d.TryGetValue(key, out var v) && v is string t ? Regex.Replace(t, @"[\p{C}\s]+", " ").Trim() : "";
            return s.Length > max ? s.Substring(0, max) : s;
        }

        public static long Num(Dictionary<string, object> d, string key)
        {
            try { return d.TryGetValue(key, out var v) && v != null && !(v is string) ? Math.Max(0, Convert.ToInt64(v)) : 0; }
            catch { return 0; }
        }

        public static HttpClient Client(TimeSpan time)
        {
            System.Net.ServicePointManager.SecurityProtocol |= System.Net.SecurityProtocolType.Tls12;
            var c = new HttpClient { Timeout = time };
            c.DefaultRequestHeaders.UserAgent.ParseAdd("CSNZ-Revived-Launcher/" + Paths.LauncherVersion);
            return c;
        }

        // (what comes from GameBanana is looked at in GameBanana.cs)
        static bool Right(Entry e) =>
            Regex.IsMatch(e.Id, @"\A[a-z0-9][a-z0-9-]{1,39}\z") && e.Name.Length > 0 && Regex.IsMatch(e.Sha256, @"\A[0-9a-f]{64}\z") && e.Size > 0 && e.Size <= MaxFile &&
            Regex.IsMatch(e.Page, @"\Ahttps://github\.com/[A-Za-z0-9-]+/[A-Za-z0-9._-]+\z") &&
            (Regex.IsMatch(e.Url, @"\Ahttps://github\.com/[A-Za-z0-9-]+/[A-Za-z0-9._-]+/releases/download/[A-Za-z0-9._+-]+/[A-Za-z0-9._+-]+\z") ||
             Local != null && e.Url.StartsWith(Local.Substring(0, Local.IndexOf('/', 8) + 1), StringComparison.Ordinal));

        // both lists. With one of them out of reach the other is still shown
        public static async Task<(List<Entry> Mods, HashSet<string> Removed)> Fetch(Logger log = null)
        {
            var own = FetchOwn();
            var there = GameBanana.Open ? GameBanana.Fetch() : Task.FromResult(new List<Entry>());
            var all = new List<Entry>();
            var removed = new HashSet<string>();
            bool bad = !GameBanana.Open;
            try { all.AddRange(await there); }
            catch (Exception ex) { bad = true; log?.Invoke("The list of mods on GameBanana: " + ex.Message); }
            try
            {
                var (mods, gone) = await own;
                all.AddRange(mods.Where(e => !moved.ContainsKey(e.Id)));
                removed = gone;
            }
            catch (Exception ex)
            {
                if (bad)
                    throw;
                log?.Invoke("The list of examples: " + ex.Message);
            }
            return (all, removed);
        }

        // one mod by its id; null when the lists don't have it
        public static async Task<Entry> One(string id) =>
            id.StartsWith("gb-") ? await GameBanana.One(id) : (await FetchOwn()).Mods.FirstOrDefault(m => m.Id == id);

        // the repository's list, and the mods taken off it. An entry that isn't right is skipped, the others stay
        static async Task<(List<Entry> Mods, HashSet<string> Removed)> FetchOwn()
        {
            string text;
            using (var c = Client(TimeSpan.FromSeconds(20)))
                text = await c.GetStringAsync(ListUrl);
            if (!(MiniJson.Parse(text) is Dictionary<string, object> top) || !top.TryGetValue("mods", out var mods) || mods is string || !(mods is System.Collections.IEnumerable all))
                throw new Exception("index.json");
            var list = new List<Entry>();
            foreach (var o in all)
                if (o is Dictionary<string, object> d)
                {
                    var e = new Entry
                    {
                        Id = Str(d, "id", 60), Name = Str(d, "name", 60), Author = Str(d, "author", 40), ModVersion = Str(d, "version", 20),
                        Description = Str(d, "description", 400), Url = Str(d, "url", 600), Page = Str(d, "page", 300), Sha256 = Str(d, "sha256", 80),
                        Size = Num(d, "size"),
                    };
                    if (DateTime.TryParseExact(Str(d, "updated", 10), "yyyy-MM-dd", System.Globalization.CultureInfo.InvariantCulture, System.Globalization.DateTimeStyles.None, out var day))
                        e.Updated = e.Added = day;
                    if (d.TryGetValue("tags", out var tags) && tags is System.Collections.IEnumerable l && !(tags is string))
                        e.Tags = l.OfType<string>().Select(x => Regex.Replace(x, @"[\p{C}\s]+", " ").Trim()).Where(x => x.Length > 0 && x.Length <= 20).Take(12).ToList();
                    else if (d.TryGetValue("holds", out var h) && h is Dictionary<string, object> n)
                        foreach (var (key, tag) in new[] { ("maps", "Maps"), ("weapons", "Weapons"), ("songs", "Music") })
                            if (Num(n, key) > 0)
                                e.Tags.Add(tag);
                    if (Right(e))
                        list.Add(e);
                }
            var removed = new HashSet<string>();
            if (top.TryGetValue("removed", out var gone) && gone is System.Collections.IEnumerable ids && !(gone is string))
                foreach (var i in ids)
                    if (i is string s)
                        removed.Add(s);
            if (top.TryGetValue("moved", out var to) && to is Dictionary<string, object> t)
                moved = t.Where(kv => kv.Value != null && Regex.IsMatch(kv.Value.ToString(), @"\A[1-9][0-9]{0,9}\z")).ToDictionary(kv => kv.Key, kv => "gb-" + kv.Value);
            return (list, removed);
        }

        // the mod in, or its new version in the place of the one that's there
        public static Task Get(string game, Entry e, Logger log, Action<int> percent = null) => InTurn(async () =>
        {
            var temp = Path.Combine(Path.GetTempPath(), "csnz_mod_" + Guid.NewGuid().ToString("N") + Mods.Extension);
            try
            {
                await Download(e, temp, percent);
                await Task.Run(() =>
                {
                    Mods.EnsureFolder(game);
                    var all = Load(game);
                    var old = all.TryGetValue(e.Id, out var g) ? Find(game, g) : e.Id == "examples" || moved.TryGetValue("examples", out var there) && there == e.Id ? Mods.GivenExamples(game) : null; // (not twice)
                    var mod = Mods.Install(game, temp, log, old);
                    all[e.Id] = new Got { Folder = Path.GetFileName(mod.Folder).TrimStart('_'), Sha256 = e.Sum, Follow = true };
                    Save(game, all);
                });
            }
            finally { try { File.Delete(temp); } catch { } }
        });

        static async Task Download(Entry e, string to, Action<int> percent)
        {
            using (var c = Client(TimeSpan.FromMinutes(60)))
            using (var res = await c.GetAsync(e.Url, HttpCompletionOption.ResponseHeadersRead))
            {
                res.EnsureSuccessStatusCode();
                using (var sha = e.Md5.Length > 0 ? MD5.Create() : (HashAlgorithm)SHA256.Create()) // (GameBanana only gives the MD5)
                using (var from = await res.Content.ReadAsStreamAsync())
                using (var f = File.Create(to))
                {
                    var b = new byte[81920];
                    long total = 0;
                    for (int n, last = -1; (n = await from.ReadAsync(b, 0, b.Length)) > 0;)
                    {
                        if ((total += n) > e.Size)
                            break;
                        sha.TransformBlock(b, 0, n, null, 0);
                        await f.WriteAsync(b, 0, n);
                        int now = (int)(total * 100 / e.Size);
                        if (now != last)
                            percent?.Invoke(last = now);
                    }
                    sha.TransformFinalBlock(b, 0, 0);
                    if (total != e.Size || BitConverter.ToString(sha.Hash).Replace("-", "").ToLowerInvariant() != e.Sum)
                        throw new Exception(Lang.T("The file isn't the one that was checked for the list, so it wasn't installed."));
                }
            }
        }

        // whether its new versions come by themselves; the mod stays either way
        public static Task Follow(string game, string id, bool on) => InTurn(() =>
        {
            var all = Load(game);
            if (all.TryGetValue(id, out var g))
            {
                g.Follow = on;
                Save(game, all);
            }
            return Task.CompletedTask;
        });

        // at the launcher's start. Never throws: with no internet the mods stay as they are
        public static async Task UpdateAll(string game, Logger log)
        {
            try
            {
                var got = Load(game).Where(kv => kv.Value.Follow).ToList();
                if (got.Count == 0)
                    return;
                var (mods, removed) = (new List<Entry>(), new HashSet<string>());
                try { (mods, removed) = await FetchOwn(); }
                catch (Exception ex) { log("The list of examples: " + ex.Message); }
                foreach (var kv in Load(game).Where(kv => kv.Value.Follow).ToList()) // (again: some may have moved)
                {
                    Entry e;
                    if (kv.Key.StartsWith("gb-"))
                        try { e = await GameBanana.One(kv.Key); }
                        catch (Exception ex) { log("Mod " + kv.Value.Folder + " couldn't be checked for updates: " + ex.Message); continue; }
                    else
                        e = mods.FirstOrDefault(m => m.Id == kv.Key);
                    if (e == null && removed.Contains(kv.Key))
                    {
                        log("Mod " + kv.Value.Folder + " was taken off the list: it won't be updated any more. It's still in your Mods folder.");
                        await Follow(game, kv.Key, false);
                    }
                    else if (e != null && e.Cant == null && e.Sum != kv.Value.Sha256)
                        try
                        {
                            await Get(game, e, log);
                            log("Mod " + e.Name + " updated to " + e.ModVersion + ".");
                        }
                        catch (Exception ex) { log("Mod " + e.Name + " couldn't be updated: " + ex.Message); }
                }
            }
            catch (Exception ex) { log("The mods' updates couldn't be checked: " + ex.Message); }
        }
    }
}
