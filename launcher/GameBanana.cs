// The game's space on GameBanana, read through its public API (no account): the mods, what they add (their category and tags), their
// pictures, and the file to install with its MD5 and what the site's own antivirus said of it. A file that isn't marked clean, or
// that isn't a .zip, isn't installed from here: its page is offered instead.
using System;
using System.Collections.Generic;
using System.Linq;
using System.Net.Http;
using System.Text.RegularExpressions;
using System.Threading.Tasks;

namespace CsnzLauncher
{
    static class GameBanana
    {
        static readonly string Game = Number("CSNZ_GAMEBANANA") ?? "26744"; // (another game's, for trying it: 0 = none)
        public static bool Open => Game != "0";
        const string Api = "https://gamebanana.com/apiv11/";
        const string Wanted = "_idRow,_sName,_sDescription,_sText,_sVersion,_tsDateUpdated,_nDownloadCount,_bIsTrashed,_bIsWithheld,_bIsPrivate,_aFiles,_aGame,_aSubmitter";
        const int PerPage = 50, Pages = 20;
        public static string Page => "https://gamebanana.com/games/" + Game;
        public static string PublishUrl => "https://gamebanana.com/mods/add?gameid=" + Game;
        // what only has sounds or music goes in a section of its own, with a preview to listen to and no pictures: in Mods, the site
        // takes it down
        public static string PublishSoundsUrl => "https://gamebanana.com/sounds/add?gameid=" + Game;

        static string Number(string name)
        {
            var v = Environment.GetEnvironmentVariable(name) ?? "";
            return Regex.IsMatch(v, @"\A[0-9]{1,8}\z") ? v : null;
        }

        static async Task<object> Ask(HttpClient c, string what)
        {
            using (var r = await c.GetAsync(Api + what))
            {
                r.EnsureSuccessStatusCode();
                return MiniJson.Parse(await r.Content.ReadAsStringAsync());
            }
        }

        static IEnumerable<Dictionary<string, object>> Rows(object o) =>
            o is System.Collections.IEnumerable l && !(o is string) && !(o is Dictionary<string, object>) ? l.OfType<Dictionary<string, object>>() : Enumerable.Empty<Dictionary<string, object>>();
        static object Value(Dictionary<string, object> d, string key) => d != null && d.TryGetValue(key, out var v) ? v : null;
        static Dictionary<string, object> Part(Dictionary<string, object> d, string key) => Value(d, key) as Dictionary<string, object>;
        static DateTime Time(Dictionary<string, object> d, string key)
        {
            long t = Catalog.Num(d, key);
            return t > 0 && t < 4102444800 ? new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc).AddSeconds(t).ToLocalTime() : default;
        }

        // the mods of the space, the last changed first (GameBanana's "LatestUpdated" leaves out the ones that never had an update: a new mod)
        public static async Task<List<Catalog.Entry>> Fetch()
        {
            var all = await Fetch("Mod");
            try { all.AddRange(await Fetch("Sound")); }
            catch (Exception) { } // (the mods are what matters)
            return all;
        }

        // the sounds have no version: asked for, the site answers with an error
        static string WantedOf(string kind) => kind == "Sound" ? Wanted.Replace("_sVersion,", "") : Wanted;

        // "Mod" or "Sound", the site's sections
        static async Task<List<Catalog.Entry>> Fetch(string kind)
        {
            var all = new List<Catalog.Entry>();
            using (var c = Catalog.Client(TimeSpan.FromSeconds(20)))
                for (int page = 1; page <= Pages; page++)
                {
                    var top = await Ask(c, kind + "/Index?_nPerpage=" + PerPage + "&_nPage=" + page + "&_sSort=Generic_NewAndUpdated&_aFilters%5BGeneric_Game%5D=" + Game) as Dictionary<string, object>;
                    if (top == null || !top.ContainsKey("_aRecords"))
                        throw new Exception("GameBanana: _aRecords");
                    var rows = Rows(top["_aRecords"]).Where(r => Catalog.Num(r, "_idRow") > 0).ToList();
                    if (rows.Count == 0)
                        break;
                    // (the list has no files or texts: a second question has them, for all of the page)
                    var more = new Dictionary<long, Dictionary<string, object>>();
                    foreach (var m in Rows(await Ask(c, kind + "/Multi?_csvRowIds=" + string.Join(",", rows.Select(r => Catalog.Num(r, "_idRow")).Distinct()) + "&_csvProperties=" + WantedOf(kind))))
                        more[Catalog.Num(m, "_idRow")] = m;
                    foreach (var r in rows)
                        if (more.TryGetValue(Catalog.Num(r, "_idRow"), out var m) && Read(m, kind) is Catalog.Entry e && all.All(x => x.Id != e.Id))
                        {
                            Show(e, r);
                            all.Add(e);
                        }
                    if (Value(Part(top, "_aMetadata"), "_bIsComplete") is bool b && b)
                        break;
                }
            return all;
        }

        // one the player has, for its new version; null when it can't be had any more
        public static async Task<Catalog.Entry> One(string id)
        {
            if (!Regex.IsMatch(id, @"\Agb-s?[1-9][0-9]{0,9}\z"))
                return null;
            var kind = id[3] == 's' ? "Sound" : "Mod";
            using (var c = Catalog.Client(TimeSpan.FromSeconds(20)))
                return await Ask(c, kind + "/" + id.Substring(kind == "Sound" ? 4 : 3) + "?_csvProperties=" + WantedOf(kind)) is Dictionary<string, object> d &&
                    Catalog.Num(Part(d, "_aGame") ?? new Dictionary<string, object>(), "_idRow").ToString() == Game ? Read(d, kind) : null; // (one of another game: no)
        }

        static Catalog.Entry Read(Dictionary<string, object> d, string kind)
        {
            if (new[] { "_bIsTrashed", "_bIsWithheld", "_bIsPrivate" }.Any(k => Value(d, k) is bool b && b) || Catalog.Num(d, "_idRow") <= 0)
                return null;
            var e = new Catalog.Entry
            {
                Id = (kind == "Sound" ? "gb-s" : "gb-") + Catalog.Num(d, "_idRow"), Name = Text(d, "_sName", 60), Author = Text(Part(d, "_aSubmitter") ?? new Dictionary<string, object>(), "_sName", 40), ModVersion = Catalog.Str(d, "_sVersion", 20), Description = Text(d, "_sDescription", 400),
                Page = "https://gamebanana.com/" + (kind == "Sound" ? "sounds/" : "mods/") + Catalog.Num(d, "_idRow"), Updated = Time(d, "_tsDateUpdated"), Downloads = Catalog.Num(d, "_nDownloadCount"), Url = "",
            };
            if (e.Name.Length == 0)
                return null;
            if (e.Description.Length == 0)
                e.Description = Text(d, "_sText", 400);
            var files = Rows(Value(d, "_aFiles")).Where(f => !(Value(f, "_bIsArchived") is bool old && old)).OrderByDescending(f => Catalog.Num(f, "_tsDateAdded")).ToList();
            var zip = files.FirstOrDefault(f => Regex.IsMatch(Catalog.Str(f, "_sFile", 300), @"\.(zip|csnzmod)\z", RegexOptions.IgnoreCase));
            if (zip == null)
            {
                e.Cant = "The launcher only installs .zip files, and this mod has none: download it from its page.";
                return e;
            }
            e.Size = Catalog.Num(zip, "_nFilesize");
            e.Md5 = Catalog.Str(zip, "_sMd5Checksum", 40);
            e.Url = Catalog.Str(zip, "_sDownloadUrl", 200);
            if (Catalog.Str(zip, "_sAvResult", 20) != "clean" || Catalog.Str(zip, "_sAnalysisResult", 20) != "ok")
                e.Cant = "GameBanana hasn't marked this mod's file as clean, so the launcher doesn't install it.";
            else if (!Regex.IsMatch(e.Url, @"\Ahttps://gamebanana\.com/dl/[0-9]{1,10}\z") || !Regex.IsMatch(e.Md5, @"\A[0-9a-f]{32}\z") || e.Size <= 0 || e.Size > Catalog.MaxFile)
                e.Cant = "The launcher can't install this mod's file: download it from its page.";
            return e;
        }

        // what only the list has: who made it, what it adds and its picture
        static void Show(Catalog.Entry e, Dictionary<string, object> r)
        {
            e.Author = Text(Part(r, "_aSubmitter") ?? new Dictionary<string, object>(), "_sName", 40);
            e.Likes = Catalog.Num(r, "_nLikeCount");
            e.Added = Time(r, "_tsDateAdded");
            var tags = new[] { "_aRootCategory", "_aSubCategory" }.Select(k => Part(r, k)).Where(c => c != null).Select(c => Text(c, "_sName", 40)).ToList();
            if (Catalog.Str(r, "_sModelName", 20) == "Sound")
                tags.Insert(0, "Sounds");
            if (Value(r, "_aTags") is System.Collections.IEnumerable own && !(own is string))
                tags.AddRange(own.OfType<string>().Select(Plain));
            e.Tags = tags.Where(t => t.Length > 0 && t.Length <= 24 && !t.Contains(":")).GroupBy(t => t.ToLowerInvariant()).Select(g => g.First()).Take(12).ToList();
            if (Catalog.Str(r, "_sInitialVisibility", 10) != "show") // (the site hides or warns of its pictures too)
                return;
            var i = Rows(Value(Part(r, "_aPreviewMedia"), "_aImages")).FirstOrDefault();
            if (i == null || !Regex.IsMatch(Catalog.Str(i, "_sBaseUrl", 200), @"\Ahttps://images\.gamebanana\.com/[A-Za-z0-9/_-]+\z"))
                return;
            string Url(params string[] keys) => keys.Select(k => Catalog.Str(i, k, 100)).Where(f => Regex.IsMatch(f, @"\A[A-Za-z0-9_-]+\.(jpg|jpeg|png|gif)\z"))
                .Select(f => Catalog.Str(i, "_sBaseUrl", 200) + "/" + f).FirstOrDefault();
            e.Picture = Url("_sFile220", "_sFile100", "_sFile530", "_sFile");
            e.BigPicture = Url("_sFile530", "_sFile");
        }

        static string Text(Dictionary<string, object> d, string key, int max)
        {
            var s = Plain(Catalog.Str(d, key, 20000));
            return s.Length > max ? s.Substring(0, max - 3) + "..." : s;
        }
        static string Plain(string s) =>
            Regex.Replace(System.Net.WebUtility.HtmlDecode(Regex.Replace(s, "<[^>]*>", " ")), @"[\p{C}\s]+", " ").Trim();

        static readonly System.Threading.SemaphoreSlim few = new System.Threading.SemaphoreSlim(4, 4);
        public static async Task<byte[]> Image(string url)
        {
            await few.WaitAsync();
            try
            {
                using (var c = Catalog.Client(TimeSpan.FromSeconds(20)))
                {
                    c.MaxResponseContentBufferSize = 4 << 20;
                    return await c.GetByteArrayAsync(url);
                }
            }
            finally { few.Release(); }
        }
    }
}
