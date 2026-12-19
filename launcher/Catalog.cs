// More > Mods > Get more mods: the mods other players share. The list (index.json) is in a GitHub repository of its own, which
// holds no mods: each entry is a link to a file in its author's releases, with the SHA-256 of the file that was looked at, so a
// file changed afterwards isn't installed. Getting a mod subscribes to it: the launcher puts in its new versions when it starts
// (UpdateAll). What was got is in <game>\Mods\subscriptions.json.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Net.Http;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Windows.Forms;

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
        public static string PublishUrl => NewIssue + "submit.yml";
        public static string ReportUrl(Entry e) => NewIssue + "report.yml&mod=" + e.Id;
        const long MaxFile = 500L * 1024 * 1024;

        static string LocalList()
        {
            var v = Environment.GetEnvironmentVariable("CSNZ_MODS_LIST") ?? "";
            return Regex.IsMatch(v, @"^http://127\.0\.0\.1:\d{1,5}/[A-Za-z0-9._/-]*$") ? v : null;
        }

        public class Entry
        {
            public string Id, Name, Author, ModVersion, Description, Url, Page, Sha256;
            public long Size;
            public int Maps, Weapons, Songs;
        }

        // a mod got from the list: the name of its folder (without the "_" of one turned off) and the file it came from
        public class Got
        {
            public string Folder = "", Sha256 = "";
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

        static Mods.Mod Find(string game, Got g)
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

        static string Str(Dictionary<string, object> d, string key, int max)
        {
            var s = d.TryGetValue(key, out var v) && v is string t ? Regex.Replace(t, @"[\p{C}\s]+", " ").Trim() : "";
            return s.Length > max ? s.Substring(0, max) : s;
        }

        static long Num(Dictionary<string, object> d, string key)
        {
            try { return d.TryGetValue(key, out var v) && v != null && !(v is string) ? Math.Max(0, Convert.ToInt64(v)) : 0; }
            catch { return 0; }
        }

        static HttpClient Client(TimeSpan time)
        {
            System.Net.ServicePointManager.SecurityProtocol |= System.Net.SecurityProtocolType.Tls12;
            var c = new HttpClient { Timeout = time };
            c.DefaultRequestHeaders.UserAgent.ParseAdd("CSNZ-Revived-Launcher/" + Paths.LauncherVersion);
            return c;
        }

        static bool Right(Entry e) =>
            Regex.IsMatch(e.Id, @"\A[a-z0-9][a-z0-9-]{1,39}\z") && e.Name.Length > 0 && Regex.IsMatch(e.Sha256, @"\A[0-9a-f]{64}\z") && e.Size > 0 && e.Size <= MaxFile &&
            Regex.IsMatch(e.Page, @"\Ahttps://github\.com/[A-Za-z0-9-]+/[A-Za-z0-9._-]+\z") &&
            (Regex.IsMatch(e.Url, @"\Ahttps://github\.com/[A-Za-z0-9-]+/[A-Za-z0-9._-]+/releases/download/[A-Za-z0-9._+-]+/[A-Za-z0-9._+-]+\z") ||
             Local != null && e.Url.StartsWith(Local.Substring(0, Local.IndexOf('/', 8) + 1), StringComparison.Ordinal));

        // the list, and the mods taken off it. An entry that isn't right is skipped, the others stay
        public static async Task<(List<Entry> Mods, HashSet<string> Removed)> Fetch()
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
                    if (d.TryGetValue("holds", out var h) && h is Dictionary<string, object> n)
                    {
                        e.Maps = (int)Math.Min(9999, Num(n, "maps"));
                        e.Weapons = (int)Math.Min(9999, Num(n, "weapons"));
                        e.Songs = (int)Math.Min(9999, Num(n, "songs"));
                    }
                    if (Right(e))
                        list.Add(e);
                }
            var removed = new HashSet<string>();
            if (top.TryGetValue("removed", out var gone) && gone is System.Collections.IEnumerable ids && !(gone is string))
                foreach (var i in ids)
                    if (i is string s)
                        removed.Add(s);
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
                    var old = all.TryGetValue(e.Id, out var g) ? Find(game, g) : null;
                    var mod = Mods.Install(game, temp, log, old);
                    all[e.Id] = new Got { Folder = Path.GetFileName(mod.Folder).TrimStart('_'), Sha256 = e.Sha256, Follow = true };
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
                using (var sha = SHA256.Create())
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
                    if (total != e.Size || BitConverter.ToString(sha.Hash).Replace("-", "").ToLowerInvariant() != e.Sha256)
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
                var (mods, removed) = await Fetch();
                foreach (var kv in got)
                {
                    var e = mods.FirstOrDefault(m => m.Id == kv.Key);
                    if (e == null && removed.Contains(kv.Key))
                    {
                        log("Mod " + kv.Value.Folder + " was taken off the list: it won't be updated any more. It's still in your Mods folder.");
                        await Follow(game, kv.Key, false);
                    }
                    else if (e != null && e.Sha256 != kv.Value.Sha256)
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

    class CatalogForm : Form
    {
        readonly string game;
        readonly Logger log;
        readonly TextBox find = new TextBox { Location = new Point(16, 66), Width = 688, BackColor = Theme.Field, ForeColor = Theme.Text, BorderStyle = BorderStyle.FixedSingle };
        readonly Panel list = new Panel { AutoScroll = true, Location = new Point(16, 100), Size = new Size(688, 364), BackColor = Theme.Field };
        List<Catalog.Entry> mods = new List<Catalog.Entry>();
        string state = "Loading...";
        bool busy;

        public CatalogForm(string game, Logger log)
        {
            this.game = game;
            this.log = log;
            Text = Lang.T("Get mods");
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = MinimizeBox = false;
            StartPosition = FormStartPosition.CenterParent;
            ClientSize = new Size(720, 520);
            Controls.Add(new Label
            {
                Text = "Mods shared by other players. The launcher keeps the ones you get up to date, which replaces any changes you made to them: unsubscribe first to keep yours.",
                Location = new Point(16, 14), Size = new Size(688, 44), ForeColor = Theme.Muted,
            });
            Controls.Add(find);
            Controls.Add(list);
            var publish = new FlatButton { Text = "Publish a mod...", Bounds = new Rectangle(16, 474, 220, 34) };
            publish.Click += (s, e) => Browse(Catalog.PublishUrl);
            Controls.Add(publish);
            find.TextChanged += (s, e) => Fill();
            find.HandleCreated += (s, e) => SendMessage(find.Handle, 0x1501, (IntPtr)1, Lang.T("Search")); // EM_SETCUEBANNER: grey, while it's empty
            FormClosing += (s, e) => e.Cancel = busy; // (a mod is on its way)
            Load += async (s, e) =>
            {
                Lang.Apply(this);
                Fill();
                try
                {
                    mods = (await Catalog.Fetch()).Mods;
                    state = "There are no mods here yet.";
                }
                catch (Exception ex)
                {
                    log("The list of mods: " + ex.Message);
                    state = "The list of mods can't be read right now. Try again later.";
                }
                if (!IsDisposed)
                    Fill();
            };
        }

        [System.Runtime.InteropServices.DllImport("user32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
        static extern IntPtr SendMessage(IntPtr window, int message, IntPtr w, string l);

        static void Browse(string url) { try { Process.Start(url); } catch { } }

        void Fill()
        {
            var got = Catalog.Load(game);
            var words = find.Text.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
            var show = mods.Where(m => words.All(w => (m.Name + " " + m.Author + " " + m.Description).IndexOf(w, StringComparison.CurrentCultureIgnoreCase) >= 0)).ToList();
            var at = list.AutoScrollPosition;
            list.SuspendLayout();
            while (list.Controls.Count > 0)
                list.Controls[0].Dispose();
            list.AutoScrollPosition = Point.Empty;
            if (show.Count == 0)
                list.Controls.Add(new Label { Text = Lang.T(mods.Count > 0 ? "No mod matches the search." : state), ForeColor = Theme.Muted, Bounds = new Rectangle(14, 14, 650, 40) });
            int y = 4;
            foreach (var m in show.Take(200))
            {
                list.Controls.Add(Row(m, got.TryGetValue(m.Id, out var g) ? g : null, y));
                y += 88;
            }
            list.ResumeLayout();
            list.AutoScrollPosition = new Point(0, -at.Y);
        }

        static Label Line(string text, int top, int height, Color color, int px, FontStyle style = FontStyle.Regular) => new Label
        {
            Text = text, ForeColor = color, AutoEllipsis = true, UseMnemonic = false, Bounds = new Rectangle(12, top, 440, height), Font = Theme.UiFont(px, style),
        };

        Panel Row(Catalog.Entry m, Catalog.Got g, int y)
        {
            var row = new Panel { BackColor = Theme.Panel, Bounds = new Rectangle(4, y, 660, 84) };
            var holds = new List<string> { m.Author, m.ModVersion };
            if (m.Maps > 0) holds.Add(Lang.F("maps: {0}", m.Maps));
            if (m.Weapons > 0) holds.Add(Lang.F("weapons: {0}", m.Weapons));
            if (m.Songs > 0) holds.Add(Lang.F("songs: {0}", m.Songs));
            holds.Add((m.Size / 1048576.0).ToString("0.0") + " MB");
            bool same = g != null && g.Sha256 == m.Sha256;
            var main = new FlatButton
            {
                Text = Lang.T(g == null ? "Get" : !g.Follow ? "Subscribe" : same ? "Unsubscribe" : "Update"),
                Primary = g == null || g.Follow && !same, Bounds = new Rectangle(462, 8, 188, 34),
            };
            main.Click += async (s, e) =>
            {
                if (busy)
                    return;
                busy = true;
                try
                {
                    if (same)
                        await Catalog.Follow(game, m.Id, !g.Follow);
                    else
                        await Catalog.Get(game, m, log, p => { if (!main.IsDisposed) main.Text = p + "%"; });
                }
                catch (Exception ex)
                {
                    log(m.Name + ": " + ex.Message);
                    DarkBox.Show(this, ex.Message, m.Name, MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
                busy = false;
                Fill();
            };
            var page = new FlatButton { Text = Lang.T("Page"), Bounds = new Rectangle(462, 46, 90, 30) };
            page.Click += (s, e) => Browse(m.Page);
            var report = new FlatButton { Text = Lang.T("Report"), Bounds = new Rectangle(560, 46, 90, 30) };
            report.Click += (s, e) => Browse(Catalog.ReportUrl(m));
            row.Controls.AddRange(new Control[]
            {
                Line(m.Name, 6, 22, Theme.Text, 15, FontStyle.Bold), Line(string.Join(" · ", holds), 28, 18, Theme.Muted, 12),
                Line(m.Description, 46, 34, Theme.Text, 12), main, page, report,
            });
            return row;
        }
    }
}
