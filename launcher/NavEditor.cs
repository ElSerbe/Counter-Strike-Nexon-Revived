// More > Navigation mesh editor: the page mod\web\nav in the player's browser, where the bots' way around a map is drawn and
// fixed. This is its other half: a small web server (Windows' own, HttpListener), for this PC only (localhost) and only for the page
// this launcher opened (a key made each time goes in its address), that
//   - takes a map out of the game's archives (nartool, kept in %TEMP%\csnz_nav), or a Studio map out of this PC's server
//     (Data\Studio: slots.json and resources\<id>.vxl; its mesh is "studio_<the map's id>", what botassist looks for),
//   - reads and writes the map's files in <game>\Bin\botassist_nav: .nav (the mesh), .rides (lifts, trains, teleports),
//     .links (drawn links) and .poi (points of interest); the copy before each save stays as .bak,
//   - tells where the player and the bots are in a running match (botassist writes _where.txt while _editor is fresh) and
//     where the bots got stuck (botassist.log).
// The game's own files are never touched.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

namespace CsnzLauncher
{
    public static class NavEditor
    {
        const int FirstPort = 30090, Ports = 10, MaxBody = 64 * 1024 * 1024, PartSize = 512 * 1024;
        static readonly string[] Kinds = { "nav", "navtxt", "rides", "links", "poi" };
        static readonly object starting = new object(), extracting = new object(), saving = new object();
        static HttpListener listener;
        static int port;
        static string key, game;
        static Logger log = _ => { };

        static string WebRoot => Path.Combine(Paths.Mod, "web");
        static string NavDir => Path.Combine(game, "Bin", "botassist_nav");
        static string Cache => Path.Combine(Path.GetTempPath(), "csnz_nav");

        public static bool Available => File.Exists(Path.Combine(WebRoot, "nav", "index.html"));
        public static string Url => listener == null ? null : "http://localhost:" + port + "/nav/#" + key;

        // starts it once; the address to open
        public static string Start(string gamePath, Logger logger, string fixedKey = null)
        {
            lock (starting)
            {
                game = gamePath;
                log = logger ?? log;
                if (listener != null)
                    return Url;
                var bytes = new byte[16];
                using (var rng = RandomNumberGenerator.Create())
                    rng.GetBytes(bytes);
                key = fixedKey ?? BitConverter.ToString(bytes).Replace("-", "").ToLowerInvariant();
                Exception last = null;
                for (int i = 0; i < Ports; i++)
                {
                    var l = new HttpListener();
                    l.Prefixes.Add("http://localhost:" + (FirstPort + i) + "/"); // (no administrator rights needed for localhost)
                    try
                    {
                        l.Start();
                        listener = l;
                        port = FirstPort + i;
                        break;
                    }
                    catch (HttpListenerException ex) { last = ex; }
                }
                if (listener == null)
                    throw new Exception("The navigation mesh editor couldn't start: " + last?.Message);
                new Thread(Accept) { IsBackground = true, Name = "NavEditor" }.Start();
                return Url;
            }
        }

        static void Accept()
        {
            while (true)
            {
                HttpListenerContext c;
                try { c = listener.GetContext(); }
                catch { return; }
                ThreadPool.QueueUserWorkItem(_ =>
                {
                    try { Serve(c); }
                    catch { try { c.Response.Abort(); } catch { } } // the page went away
                });
            }
        }

        class Answer
        {
            public int Status = 200;
            public string Type = "application/json; charset=utf-8";
            public byte[] Body = new byte[0];
            public int Total = -1; // a part of something this long
            public static Answer Json(object o) => new Answer { Body = Encoding.UTF8.GetBytes(MiniJson.Serialize(o)) };
            public static Answer Bytes(byte[] b) => new Answer { Type = "application/octet-stream", Body = b };
            public static Answer Error(int status, string why) => new Answer { Status = status, Body = Encoding.UTF8.GetBytes(MiniJson.Serialize(new Dictionary<string, object> { { "error", why } })) };
        }

        static void Serve(HttpListenerContext c)
        {
            Answer a;
            try { a = Handle(c.Request); }
            catch (Exception ex) { a = Answer.Error(500, ex.Message); }
            var r = c.Response;
            r.StatusCode = a.Status;
            r.ContentType = a.Type;
            r.Headers["Cache-Control"] = "no-store";
            r.Headers["X-Content-Type-Options"] = "nosniff";
            r.Headers["X-Frame-Options"] = "DENY";
            if (a.Total >= 0)
                r.Headers["X-Total"] = a.Total.ToString();
            r.Close(a.Body, true);
        }

        static Answer Handle(HttpListenerRequest request)
        {
            // only by this PC, by its own name: another site's name pointed at 127.0.0.1 doesn't get in
            if (!request.IsLocal || request.UserHostName != "localhost:" + port)
                return Answer.Error(403, "Only on this PC.");
            string target = request.RawUrl, method = request.HttpMethod;
            int q = target.IndexOf('?');
            var path = Uri.UnescapeDataString(q < 0 ? target : target.Substring(0, q));
            var query = new Dictionary<string, string>();
            if (q >= 0)
                foreach (var p in target.Substring(q + 1).Split('&'))
                {
                    int e = p.IndexOf('=');
                    if (e > 0)
                        query[p.Substring(0, e)] = Uri.UnescapeDataString(p.Substring(e + 1));
                }
            if (!path.StartsWith("/api/"))
                return method == "GET" ? Static(path) : Answer.Error(400, "GET only.");
            if (request.Headers["X-Nav-Key"] != key)
                return Answer.Error(403, "This page is from an earlier launcher. Open the editor again from the launcher (More > Navigation mesh editor).");
            var body = new MemoryStream();
            if (request.HasEntityBody)
            {
                if (request.ContentLength64 > MaxBody)
                    return Answer.Error(413, "Too big.");
                request.InputStream.CopyTo(body);
            }
            var a = Api(method + " " + path, query, body.ToArray());
            // big files go in parts the page asks for one by one, and again if one is lost. (A server of our own on a socket had its answers
            // held or cut by Avast, 2026-12-17: from an unsigned program it looks at every connection. Windows' own has no such trouble.)
            if (a.Status == 200 && query.TryGetValue("from", out var from) && int.TryParse(from, out int at) && at >= 0 && at <= a.Body.Length)
            {
                a.Total = a.Body.Length;
                a.Body = a.Body.Skip(at).Take(PartSize).ToArray();
            }
            return a;
        }

        static Answer Api(string request, Dictionary<string, string> query, byte[] body)
        {
            query.TryGetValue("map", out var map);
            // a map's name goes into file names: letters, numbers, _ and - only
            if (map != null && !Regex.IsMatch(map, "^[A-Za-z0-9_\\-]{1,64}$"))
                return Answer.Error(400, "That isn't a map's name.");
            switch (request)
            {
                case "GET /api/nav/state": return State();
                case "GET /api/nav/where": return Where();
                case "GET /api/nav/blocks": return FromGame("resource/voxel/voxel_list.csv", "The game's list of Studio blocks is missing.", query);
            }
            if (map == null)
                return Answer.Error(404, "Unknown request.");
            switch (request)
            {
                case "GET /api/nav/vxl":
                    var vxl = StudioFile(map);
                    return vxl == null ? Answer.Error(404, "There's no Studio map like that on this PC.") : Answer.Bytes(File.ReadAllBytes(vxl));
                case "GET /api/nav/bsp": return FromGame("maps/" + map + ".bsp", "The game has no map called " + map + ".", query);
                case "GET /api/nav/gamenav": return FromGame("maps/" + map + ".nav", "The game has no mesh for " + map + ".", query);
                case "GET /api/nav/file":
                    query.TryGetValue("kind", out var kind);
                    var f = Path.Combine(NavDir, map + "." + kind);
                    return !Kinds.Contains(kind) ? Answer.Error(400, "Unknown kind.") : !File.Exists(f) ? Answer.Error(404, "No such file.") : Answer.Bytes(File.ReadAllBytes(f));
                case "GET /api/nav/trouble": return Trouble(map);
                case "POST /api/nav/save": return Save(map, body);
                case "POST /api/nav/restore": return Restore(map);
                case "POST /api/nav/sample": return Sample(map);
            }
            return Answer.Error(404, "Unknown request.");
        }

        // the editor's page and the style it shares with the mod's others
        static Answer Static(string path)
        {
            if (path == "/" || path == "/nav")
                path = "/nav/";
            if (path.EndsWith("/"))
                path += "index.html";
            if (!Regex.IsMatch(path, "^/(nav|shop)/[A-Za-z0-9_.\\-]+$") || path.Contains(".."))
                return Answer.Error(404, "Not found.");
            var f = Path.Combine(WebRoot, path.Substring(1).Replace('/', Path.DirectorySeparatorChar));
            if (!File.Exists(f))
                return Answer.Error(404, "Not found.");
            var types = new Dictionary<string, string> { { ".html", "text/html; charset=utf-8" }, { ".css", "text/css; charset=utf-8" }, { ".js", "application/javascript; charset=utf-8" }, { ".svg", "image/svg+xml" }, { ".png", "image/png" } };
            return new Answer { Type = types.TryGetValue(Path.GetExtension(f).ToLowerInvariant(), out var t) ? t : "application/octet-stream", Body = File.ReadAllBytes(f) };
        }

        // the game's map in blocks, among Studio's sample maps
        static Answer Sample(string map)
        {
            string last = null;
            int made = StudioSamples.Make(game, new List<string> { map.ToLowerInvariant() }, s => { last = s; log(s); });
            return made == 1 ? Answer.Json(new Dictionary<string, object> { { "made", made } }) : Answer.Error(500, last ?? "The map couldn't be turned into blocks.");
        }

        // the game's maps (the server's MapList.csv) and which of them have files of ours
        static Answer State()
        {
            var names = new SortedSet<string>(StringComparer.OrdinalIgnoreCase);
            var list = Path.Combine(Paths.ServerBin, "Data", "MapList.csv");
            if (File.Exists(list))
                foreach (var line in File.ReadLines(list).Skip(1))
                {
                    var f = line.Split(',');
                    if (f.Length > 2 && Regex.IsMatch(f[2].Trim(), "^[A-Za-z0-9_\\-]{2,64}$"))
                        names.Add(f[2].Trim());
                }
            foreach (var n in Mods.MapFiles(game).Keys)
                names.Add(n);
            foreach (var n in DownloadedMaps())
                names.Add(n);
            var files = new Dictionary<string, List<object>>(StringComparer.OrdinalIgnoreCase);
            if (Directory.Exists(NavDir))
                foreach (var f in Directory.GetFiles(NavDir))
                {
                    var ext = Path.GetExtension(f).TrimStart('.').ToLowerInvariant();
                    var map = Path.GetFileNameWithoutExtension(f);
                    if (!Kinds.Contains(ext) || !Regex.IsMatch(map, "^[A-Za-z0-9_\\-]{2,64}$"))
                        continue;
                    names.Add(map);
                    if (!files.TryGetValue(map, out var l))
                        files[map] = l = new List<object>();
                    l.Add(ext);
                }
            var maps = new List<object>();
            foreach (var n in names)
                maps.Add(new Dictionary<string, object> { { "name", n }, { "files", files.TryGetValue(n, out var l) ? l : new List<object>() } });
            return Answer.Json(new Dictionary<string, object> { { "maps", maps }, { "studio", StudioMaps() }, { "folder", NavDir } });
        }

        // ---- the maps in the archives the launcher downloads: Nexon's last ones and the lost ones. nartool doesn't open those
        static readonly string[] Downloads = { "newcso", "lostcso" };

        static List<string> DownloadedMaps()
        {
            var names = new List<string>();
            foreach (var a in Downloads)
                try
                {
                    var nar = Path.Combine(game, "Data", a + ".nar");
                    if (File.Exists(nar))
                        names.AddRange(Mods.NarNames(nar).Select(n => Regex.Match(n, "/maps/([A-Za-z0-9_\\-]{2,64})\\.bsp$", RegexOptions.IgnoreCase)).Where(m => m.Success).Select(m => m.Groups[1].Value));
                }
                catch (Exception ex) { log("The maps of " + a + ".nar can't be listed (" + ex.Message + ")."); }
            return names;
        }

        // ---- Studio maps: the ones this PC's server keeps (made here, or fetched from other players)
        const string StudioPrefix = "studio_";
        static string StudioDir => Path.Combine(Paths.ServerBin, "Data", "Studio");

        static List<Dictionary<string, object>> StudioSlots()
        {
            var slots = new List<Dictionary<string, object>>();
            var f = Path.Combine(StudioDir, "slots.json");
            if (!File.Exists(f))
                return slots;
            try
            {
                var root = MiniJson.Parse(File.ReadAllText(f, Encoding.UTF8)) as Dictionary<string, object>;
                if (root != null && root.TryGetValue("slots", out var list) && list is System.Collections.IEnumerable l && !(list is string))
                    foreach (var o in l)
                        if (o is Dictionary<string, object> s && s.TryGetValue("id", out var id) && id is string text && Regex.IsMatch(text, "^[A-Za-z0-9_\\-]{1,48}$"))
                            slots.Add(s);
            }
            catch { } // (the server is writing it: the next look finds it whole)
            return slots;
        }

        // the .vxl of "studio_<id>", null when this PC has no such map
        static string StudioFile(string map)
        {
            if (map == null || !map.StartsWith(StudioPrefix))
                return null;
            foreach (var s in StudioSlots())
                if ((string)s["id"] == map.Substring(StudioPrefix.Length) && s.TryGetValue("resource_id", out var r) && r is string res && Regex.IsMatch(res, "^[A-Za-z0-9_\\-]{1,64}$"))
                {
                    var f = Path.Combine(StudioDir, "resources", res + ".vxl");
                    return File.Exists(f) ? f : null;
                }
            return null;
        }

        static List<object> StudioMaps()
        {
            var maps = new List<object>();
            foreach (var s in StudioSlots())
            {
                var name = StudioPrefix + (string)s["id"];
                var file = StudioFile(name);
                if (file == null)
                    continue; // (a slot with nothing saved in it yet)
                var nav = Path.Combine(NavDir, name + ".nav");
                s.TryGetValue("title", out var title);
                maps.Add(new Dictionary<string, object>
                {
                    { "name", name }, { "title", (title as string ?? "").Trim() }, { "mesh", File.Exists(nav) },
                    // saved in the Studio after its mesh was made
                    { "changed", File.Exists(nav) && File.GetLastWriteTimeUtc(file) > File.GetLastWriteTimeUtc(nav) },
                    // came with the map from another player, not touched here yet
                    { "shared", File.Exists(nav) && File.Exists(Path.Combine(NavDir, name + ".shared")) },
                });
            }
            return maps;
        }

        static string lastName;
        static byte[] lastBytes;
        static Answer FromGame(string name, string missing, Dictionary<string, string> query)
        {
            byte[] bytes;
            lock (extracting)
            {
                // its first part takes it out of the archives, the others come from there
                bool more = query.TryGetValue("from", out var from) && from != "0";
                if (!more || lastName != name)
                {
                    lastBytes = Extract(name);
                    lastName = name;
                }
                bytes = lastBytes;
            }
            return bytes == null ? Answer.Error(404, missing) : Answer.Bytes(bytes);
        }

        // a file out of the game's archives; null when they don't have it
        static byte[] Extract(string name)
        {
            // a map of the player's mods comes from there
            var own = Regex.Match(name, "^maps/([A-Za-z0-9_\\-]+)\\.(bsp|nav)$", RegexOptions.IgnoreCase);
            if (own.Success && Mods.MapFiles(game).TryGetValue(own.Groups[1].Value, out var bsp))
            {
                var file = Path.ChangeExtension(bsp, own.Groups[2].Value);
                return File.Exists(file) ? File.ReadAllBytes(file) : null;
            }
            if (own.Success)
                foreach (var a in Downloads)
                    if (Mods.FromNar(Path.Combine(game, "Data", a + ".nar"), "/" + a + "/" + name) is byte[] there)
                        return there;
            lock (extracting)
            {
                var to = Path.Combine(Cache, name.Replace('/', Path.DirectorySeparatorChar));
                var tool = Path.Combine(Paths.Mod, "tools", "nartool", "nartool.exe");
                if (!File.Exists(tool))
                    throw new Exception("mod\\tools\\nartool\\nartool.exe is missing (an antivirus may have removed it): More > Verify the mod's files.");
                if (File.Exists(to))
                    File.Delete(to); // (a game update may bring another one)
                Directory.CreateDirectory(Cache);
                // twice: it once closed by itself right after starting, and worked when started again (export_shop_assets.py)
                for (int i = 0; i < 2; i++)
                {
                    var psi = new ProcessStartInfo(tool, "\"" + Path.Combine(game, "Bin") + "\" \"" + game + "\" \"" + Cache + "\" \"" + name + "\"")
                    { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true, WorkingDirectory = Path.Combine(game, "Bin") };
                    using (var p = Process.Start(psi))
                    {
                        p.ErrorDataReceived += (s, e) => { };
                        p.BeginErrorReadLine();
                        var text = p.StandardOutput.ReadToEnd();
                        p.WaitForExit();
                        if (text.Contains("[missing]"))
                            return null;
                    }
                    if (File.Exists(to))
                    {
                        var bytes = File.ReadAllBytes(to);
                        try { File.Delete(to); } catch { }
                        return bytes;
                    }
                }
                throw new Exception("The map couldn't be read from the game's files.");
            }
        }

        static void Put(string map, string kind, byte[] bytes)
        {
            var f = Path.Combine(NavDir, map + "." + kind);
            if (File.Exists(f))
                File.Copy(f, f + ".bak", true);
            if (bytes == null || bytes.Length == 0)
            {
                if (File.Exists(f))
                    File.Delete(f);
                return;
            }
            // whole or not at all: the game may be reading it
            File.WriteAllBytes(f + ".new", bytes);
            if (File.Exists(f))
                File.Replace(f + ".new", f, null);
            else
                File.Move(f + ".new", f);
        }

        static Answer Save(string map, byte[] body)
        {
            var d = MiniJson.Parse(Encoding.UTF8.GetString(body)) as Dictionary<string, object> ?? throw new Exception("Nothing to save.");
            string Text(string name) => d.TryGetValue(name, out var v) ? v as string : null;
            lock (saving)
            {
                Directory.CreateDirectory(NavDir);
                // the rides first: botassist reads them when it sees the new mesh
                if (Text("rides") != null)
                    Put(map, "rides", Encoding.UTF8.GetBytes(Text("rides")));
                if (Text("links") != null)
                    Put(map, "links", Encoding.UTF8.GetBytes(Text("links")));
                if (Text("poi") != null)
                    Put(map, "poi", Encoding.UTF8.GetBytes(Text("poi")));
                if (Text("nav") != null)
                {
                    var nav = Convert.FromBase64String(Text("nav"));
                    if (nav.Length < 16 || BitConverter.ToUInt32(nav, 0) != 0xFEEDFACE)
                        throw new Exception("That isn't a navigation mesh.");
                    Put(map, "nav", nav);
                    // a mesh that came with a shared Studio map is the player's own from here on (the server won't replace it)
                    try { File.Delete(Path.Combine(NavDir, map + ".shared")); } catch { }
                }
            }
            log("Navigation mesh of " + map + " saved (Bin\\botassist_nav).");
            return Answer.Json(new Dictionary<string, object> { { "ok", true }, { "folder", NavDir } });
        }

        // back to the mesh that comes with the mod or the game: ours stays as .old
        static Answer Restore(string map)
        {
            var moved = new List<object>();
            lock (saving)
                foreach (var kind in new[] { "nav", "rides" })
                {
                    var f = Path.Combine(NavDir, map + "." + kind);
                    if (!File.Exists(f))
                        continue;
                    if (File.Exists(f + ".old"))
                        File.Delete(f + ".old");
                    File.Move(f, f + ".old");
                    moved.Add(Path.GetFileName(f));
                }
            return Answer.Json(new Dictionary<string, object> { { "ok", true }, { "moved", moved } });
        }

        // the running match, when there's one: _editor tells botassist somebody is looking (nav_live.inl)
        static Answer Where()
        {
            try
            {
                Directory.CreateDirectory(NavDir);
                File.WriteAllText(Path.Combine(NavDir, "_editor"), "");
                var f = Path.Combine(NavDir, "_where.txt");
                if (File.Exists(f) && DateTime.UtcNow - File.GetLastWriteTimeUtc(f) < TimeSpan.FromSeconds(5))
                    using (var s = new FileStream(f, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                    using (var r = new StreamReader(s))
                        return Answer.Json(new Dictionary<string, object> { { "text", r.ReadToEnd() } });
            }
            catch (IOException) { }
            return Answer.Json(new Dictionary<string, object> { { "text", "" } });
        }

        // where the bots got stuck on this map, from botassist.log: "stuck: bot N at (x y z) ..." and
        // "blocked: link a->b at (x y z): ..." after the line that tells which mesh was loaded
        static readonly Regex Loaded = new Regex(@"maps[/\\]([A-Za-z0-9_\-]+)\.nav: \d+ navigation areas", RegexOptions.Compiled);
        static readonly Regex Spot = new Regex(@"\] (stuck|blocked): .*? at \((-?\d+) (-?\d+) (-?\d+)\)", RegexOptions.Compiled);
        static Answer Trouble(string map)
        {
            var found = new Dictionary<string, object[]>();
            var f = Path.Combine(game, "Bin", "botassist.log");
            if (File.Exists(f))
                using (var s = new FileStream(f, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                using (var r = new StreamReader(s))
                {
                    bool here = false;
                    string line;
                    while ((line = r.ReadLine()) != null)
                    {
                        var m = line.IndexOf("navigation areas", StringComparison.Ordinal) > 0 ? Loaded.Match(line) : null;
                        if (m != null && m.Success)
                        {
                            here = string.Equals(m.Groups[1].Value, map, StringComparison.OrdinalIgnoreCase);
                            if (here)
                                found.Clear(); // the last time it was loaded: an older mesh's trouble may be fixed
                            continue;
                        }
                        if (!here || !(m = Spot.Match(line)).Success)
                            continue;
                        int x = int.Parse(m.Groups[2].Value, CultureInfo.InvariantCulture), y = int.Parse(m.Groups[3].Value, CultureInfo.InvariantCulture), z = int.Parse(m.Groups[4].Value, CultureInfo.InvariantCulture);
                        var at = m.Groups[1].Value + " " + (x + 64000) / 64 + " " + (y + 64000) / 64 + " " + (z + 64000) / 64;
                        if (found.TryGetValue(at, out var o))
                            o[4] = (int)o[4] + 1;
                        else
                            found[at] = new object[] { m.Groups[1].Value, x, y, z, 1 };
                    }
                }
            var spots = found.Values.OrderByDescending(o => (int)o[4]).Take(300).Select(o => (object)new Dictionary<string, object>
                { { "kind", o[0] }, { "x", o[1] }, { "y", o[2] }, { "z", o[3] }, { "times", o[4] } }).ToList();
            return Answer.Json(new Dictionary<string, object> { { "spots", spots } });
        }
    }
}
