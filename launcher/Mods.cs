using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ mods: <the Mods folder>\<mod> (ModsFolder.cs: where it is)
    // Every folder in Mods is a mod with all it needs inside, laid out as the game's own files (like a Garry's Mod addon):
    //   mod.json            name, author, version, description; its weapons (botassist custom_weapons.inl); options of its maps
    //   icon.png            its picture in the mods window
    //   maps\x.bsp          a map (+ x.nav the bots' mesh, x.txt the briefing, x.png or x.jpg its picture)
    //   models, sound, sprites, gfx, overviews; *.wad anywhere
    //   music\              MP3s in place of the game's (botassist custom_files.inl reads them from here as they are)
    //   studio\x.csnzmap    a map made in the game's Studio (StudioMaps.cs)
    //   plugins\x.sma       a plugin of AMX Mod X, as text (ModPlugins.cs)
    // A folder whose name starts with "_" is a mod turned off. This file: the folder, installing and sharing (<mod>.csnzmod, a
    // zip of the mod's folder). ModPack.cs: what the game and the server get from them before each Play.
    public static partial class Mods
    {
        public const string Extension = ".csnzmod";
        // what a mod may hold: nothing Windows can run, no configuration of the game
        static readonly HashSet<string> Allowed = new HashSet<string>(StringComparer.OrdinalIgnoreCase)
        { ".json", ".md", ".txt", ".bsp", ".nav", ".wad", ".mdl", ".seq", ".spr", ".wav", ".mp3", ".tga", ".bmp", ".png", ".jpg", ".jpeg", ".map", ".rmf", ".jmf", ".csv", StudioExt };
        // ...and only in its "plugins" folder, the texts plugins are made of (ModPlugins.cs)
        static readonly HashSet<string> PluginTexts = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { ".sma", ".inc" };
        static bool Fits(string rel) => Allowed.Contains(Path.GetExtension(rel)) || PluginTexts.Contains(Path.GetExtension(rel)) && rel.StartsWith("plugins/", StringComparison.OrdinalIgnoreCase);
        // the folders of the game a mod may add to, and what each takes into the archive
        static readonly Dictionary<string, string[]> Roots = new Dictionary<string, string[]>(StringComparer.OrdinalIgnoreCase)
        {
            { "maps", new[] { ".bsp", ".nav", ".txt", ".csv" } }, { "models", new[] { ".mdl", ".seq" } }, { "sound", new[] { ".wav", ".mp3" } },
            { "sprites", new[] { ".spr", ".txt" } }, { "gfx", new[] { ".tga", ".bmp" } }, { "overviews", new[] { ".bmp", ".tga", ".txt" } },
        };

        public class Mod
        {
            public string Folder = "", Name = "", Author = "", ModVersion = "", Description = "";
            public bool On = true;
            public bool Active => On || Session.Contains(Path.GetFileName(Folder).TrimStart('_')); // on, at least for this session
            public int Maps, Songs, Weapons, Files;
            public string Problem; // mod.json that can't be read
            public readonly Dictionary<string, byte[]> Bodies = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase); // models made for it (ModPlayers.cs)
            public bool Ours;      // part of the project itself (OurCharacters): everybody has it, always on
            public Dictionary<string, object> Json = new Dictionary<string, object>();
            // for the mods window
            public List<string> MapNames = new List<string>(), StudioNames = new List<string>(), SongNames = new List<string>(), WeaponNames = new List<string>(), CharacterNames = new List<string>(),
                AccessoryNames = new List<string>(), PetNames = new List<string>(), ZombieNames = new List<string>(), EnemyNames = new List<string>(), PaintNames = new List<string>(), HudNames = new List<string>(), KitNames = new List<string>(), PluginNames = new List<string>(), Tags = new List<string>();
            public long Bytes;
            public string Icon;            // a picture's file, or null
            public DateTime IconTime, Made, Installed, Updated; // Made: what mod.json says; Updated: its newest file
        }

        // the launcher updates mods while it's open (Catalog.cs): never while Pack reads them
        static readonly object Gate = new object();

        // the folders (without the "_") of the mods that are on only until the game closes: a room's (SessionMods.cs)
        public static readonly HashSet<string> Session = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

        public static bool ShareOwn = true; // Settings.ShareOwnMods, when Play is pressed

        // made the first time, with a mod of the player's own ready to drop files in
        public static void EnsureFolder(string game)
        {
            var dir = Folder(game);
            bool first = !Directory.Exists(dir);
            Directory.CreateDirectory(dir);
            if (first)
                Create(game, "My mod");
            File.WriteAllText(Path.Combine(dir, "README.txt"), Readme.Replace("\r\n", "\n").Replace("\n", "\r\n"));
            // the examples, once and turned off (the patcher leaves them in Bin; whoever deletes them doesn't get them again)
            string from = Path.Combine(game, "Bin", "botassist_mods", "_examples", "mod.json"), given = Path.Combine(dir, ".examples");
            try { GiveOthers(game, dir, given); }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { }
            if (File.Exists(from) && File.Exists(given))
                try
                {
                    // an earlier version's, that nobody has changed: the new one
                    var mine = GivenExamples(game);
                    if (mine != null && TextHash(Path.Combine(mine.Folder, "mod.json")) != TextHash(from))
                        File.Copy(from, Path.Combine(mine.Folder, "mod.json"), true);
                }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { }
            if (!File.Exists(from) || File.Exists(given) && !File.ReadAllText(given).StartsWith("*"))
                return;
            if (!Directory.Exists(Path.Combine(dir, "Examples")) && !Directory.Exists(Path.Combine(dir, "_Examples")))
            {
                Directory.CreateDirectory(Path.Combine(dir, "_Examples"));
                File.Copy(from, Path.Combine(dir, "_Examples", "mod.json"));
            }
            File.WriteAllText(given, File.Exists(given) ? File.ReadAllText(given).Substring(1) : "");
        }

        // the other whole mods that come as examples (Bin\botassist_mods\_<name>), the same way: once, turned off, and a newer one takes
        // its place while nobody has changed it. ".examples" remembers them, a line each: its name and the text it was given with.
        // A "*" at its start: "Examples" itself hasn't been given yet
        static void GiveOthers(string game, string dir, string given)
        {
            var shipped = Path.Combine(game, "Bin", "botassist_mods");
            if (!Directory.Exists(shipped))
                return;
            var was = File.Exists(given) ? File.ReadAllText(given) : "*";
            var lines = was.TrimStart('*').Split('\n').Select(l => l.Trim().Split('\t')).Where(l => l.Length == 2).ToDictionary(l => l[0], l => l[1], StringComparer.OrdinalIgnoreCase);
            foreach (var from in Directory.GetFiles(shipped, "mod.json", SearchOption.AllDirectories))
            {
                var name = Path.GetFileName(Path.GetDirectoryName(from));
                if (!name.StartsWith("_") || name == "_examples" || !string.Equals(Path.GetDirectoryName(Path.GetDirectoryName(from)), shipped, StringComparison.OrdinalIgnoreCase))
                    continue;
                string hash = TextHash(from), mine = new[] { name.Substring(1), name }.Select(n => Path.Combine(dir, n)).FirstOrDefault(Directory.Exists);
                if (lines.TryGetValue(name, out var old))
                {
                    var file = mine == null ? null : Path.Combine(mine, "mod.json");
                    if (old == hash || file == null || !File.Exists(file) || TextHash(file) != old)
                        continue; // the same one, deleted, or changed by the player
                    CopyAll(Path.GetDirectoryName(from), mine);
                }
                else if (mine == null)
                    CopyAll(Path.GetDirectoryName(from), Path.Combine(dir, name));
                lines[name] = hash;
            }
            var now = (was.StartsWith("*") ? "*" : "") + string.Concat(lines.Select(l => l.Key + "\t" + l.Value + "\n"));
            if (now != was)
                File.WriteAllText(given, now);
        }

        // mod.json at the end: if a copy fails halfway, the next time starts again
        static void CopyAll(string from, string to)
        {
            foreach (var f in Directory.GetFiles(from, "*", SearchOption.AllDirectories).OrderBy(f => Path.GetFileName(f) == "mod.json"))
            {
                var there = Path.Combine(to, f.Substring(from.Length + 1));
                Directory.CreateDirectory(Path.GetDirectoryName(there));
                File.Copy(f, there, true);
            }
        }

        // the mod.json of the examples the launcher has given until now (their text's SHA-256, with \n)
        static readonly string[] OldExamples =
        {
            "87fc61a9469b3754a70f458d96ceedd1a1a2deb18fe385a49818ea16733c6822", "9d59076caac6ad210b410e2d5a27a680a4b4ec70afe8b04ff796a9387f832fde",
            "9ed3018260b24bc75b66d1795be6f573b36e46ab7785f1f1cdf54b6c130b7d1d",
        };

        static string TextHash(string file)
        {
            var text = new UTF8Encoding(false).GetBytes(File.ReadAllText(file).Replace("\r\n", "\n"));
            using (var sha = System.Security.Cryptography.SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(text)).Replace("-", "").ToLowerInvariant();
        }

        // the examples the launcher gave, while they are as it gave them (null: changed or deleted)
        public static Mod GivenExamples(string game)
        {
            var from = Path.Combine(game, "Bin", "botassist_mods", "_examples", "mod.json");
            foreach (var on in new[] { true, false })
            {
                var dir = Path.Combine(Folder(game), on ? "Examples" : "_Examples");
                var json = Path.Combine(dir, "mod.json");
                if (!File.Exists(json) || Directory.GetFileSystemEntries(dir).Length != 1)
                    continue;
                var hash = TextHash(json);
                if (OldExamples.Contains(hash) || (File.Exists(from) && hash == TextHash(from)))
                    return new Mod { Folder = dir, Name = "Examples", On = on };
            }
            return null;
        }

        public static string Create(string game, string name)
        {
            var dir = FreeFolder(game, name);
            foreach (var d in new[] { "maps", @"music\Lobby", "models", "sound", "sprites", @"gfx\env" })
                Directory.CreateDirectory(Path.Combine(dir, d));
            WriteInfo(Path.Combine(dir, "mod.json"), name);
            return dir;
        }

        // only its mod.json: somebody else puts in what it has
        public static string CreateFor(string game, string name)
        {
            var dir = FreeFolder(game, name);
            Directory.CreateDirectory(dir);
            WriteInfo(Path.Combine(dir, "mod.json"), name);
            return dir;
        }

        static string FreeFolder(string game, string name)
        {
            var clean = Regex.Replace(Regex.Replace(name ?? "", @"[^A-Za-z0-9 _\-]", "").Trim(), " +", " ").TrimStart('_', ' ');
            if (clean.Length > 48)
                clean = clean.Substring(0, 48).Trim();
            if (clean.Length == 0 || Regex.IsMatch(clean, "^(con|prn|aux|nul|com\\d|lpt\\d)$", RegexOptions.IgnoreCase))
                clean = "mod " + clean;
            clean = clean.Trim();
            var at = clean;
            for (int i = 2; Directory.Exists(Path.Combine(Folder(game), at)) || Directory.Exists(Path.Combine(Folder(game), "_" + at)); i++)
                at = clean + " " + i;
            return Path.Combine(Folder(game), at);
        }

        static string Str(Dictionary<string, object> d, string key, int max = 400)
        {
            var s = d.TryGetValue(key, out var v) && v != null ? Convert.ToString(v, CultureInfo.InvariantCulture).Trim() : "";
            return s.Length > max ? s.Substring(0, max) : s;
        }

        static Dictionary<string, object> ReadInfo(string file) =>
            MiniJson.Parse(NoComments(File.ReadAllText(file, Encoding.UTF8))) as Dictionary<string, object> ?? new Dictionary<string, object>();
        // ("//" comments as botassist's reader takes them; not inside a text)
        static string NoComments(string json) => Regex.Replace(json, "(\"(?:[^\"\\\\]|\\\\.)*\")|//[^\r\n]*", "$1");

        static string[] Files(string dir) => Directory.GetFiles(dir, "*", SearchOption.AllDirectories);
        static string Rel(string dir, string file) => file.Substring(dir.Length).TrimStart('\\', '/').Replace('\\', '/');

        // the characters the project adds to the game's own (Bin\botassist_mods\revived_characters): the soldiers of Human Scenario and
        // Battle Rush, which were never for playing. Made of the game's own files on each PC, as if they were a mod's
        const string OurFolder = "revived_characters";
        static Mod OurCharacters(string game, Logger log)
        {
            var dir = Path.Combine(game, "Bin", "botassist_mods", OurFolder);
            if (!File.Exists(Path.Combine(dir, "mod.json")))
                return null;
            var m = new Mod { Folder = dir, Name = OurFolder, Ours = true, On = true };
            try { m.Json = ReadInfo(Path.Combine(dir, "mod.json")); OfficialPlaces.Over(m.Json, log); }
            catch (Exception ex) { log?.Invoke("The soldiers of Human Scenario, Battle Rush and Metal Arena can't be played with (" + ex.Message + ")."); return null; }
            Read(m);
            m.Tags.Insert(0, Official);
            return m;
        }
        public const string Official = "Official Expansion"; // (in green in the window: ModTags)

        // the project's own, for the window: first of all
        public static List<Mod> Officials(string game) => OurCharacters(game, null) is Mod m ? new List<Mod> { m } : new List<Mod>();

        public static List<Mod> All(string game)
        {
            var mods = new List<Mod>();
            if (!Directory.Exists(Folder(game)))
                return mods;
            foreach (var dir in Directory.GetDirectories(Folder(game)).OrderBy(d => Path.GetFileName(d).TrimStart('_'), StringComparer.OrdinalIgnoreCase))
            {
                var name = Path.GetFileName(dir);
                if (name.StartsWith(".") || name.StartsWith("_installing-"))
                    continue;
                var m = new Mod { Folder = Path.GetFullPath(dir), Name = name.TrimStart('_'), On = !name.StartsWith("_") };
                var json = Path.Combine(dir, "mod.json");
                try
                {
                    if (File.Exists(json))
                        m.Json = ReadInfo(json);
                }
                catch (Exception ex) { m.Problem = "mod.json: " + ex.Message; }
                Read(m);
                mods.Add(m);
            }
            return mods;
        }

        // what its mod.json and its files say of it
        static void Read(Mod m)
        {
            if (Str(m.Json, "name", 60).Length > 0)
                m.Name = Str(m.Json, "name", 60);
            m.Author = Str(m.Json, "author", 60);
            m.ModVersion = Str(m.Json, "version", 20);
            m.Description = Str(m.Json, "description");
            if (m.Json.TryGetValue("weapons", out var w) && w is System.Collections.IEnumerable l && !(w is string))
                m.WeaponNames = l.OfType<Dictionary<string, object>>().Select(x => Str(x, "name", 60).Length > 0 ? Str(x, "name", 60) : Str(x, "id", 60)).ToList();
            m.Weapons = m.WeaponNames.Count;
            foreach (var (key, names) in new[] { ("characters", m.CharacterNames), ("accessories", m.AccessoryNames), ("pets", m.PetNames), ("zombies", m.ZombieNames), ("enemies", m.EnemyNames), ("paints", m.PaintNames), ("musicKits", m.KitNames) })
                if (m.Json.TryGetValue(key, out var all) && all is System.Collections.IEnumerable some && !(all is string))
                    names.AddRange(some.OfType<Dictionary<string, object>>().Select(x => Str(x, "name", 60).Length > 0 ? Str(x, "name", 60) : Str(x, "id", 60)));
            Look(m);
            m.PluginNames.AddRange(ModPlugins.Of(m).Select(p => p.Name));
            if (m.PluginNames.Count > 0)
                m.Tags.Insert(0, "Plugins");
        }

        // what its files say of it
        static void Look(Mod m)
        {
            var kinds = new HashSet<string>();
            foreach (var f in new DirectoryInfo(m.Folder).GetFiles("*", SearchOption.AllDirectories))
            {
                var rel = Rel(m.Folder, f.FullName);
                var ext = f.Extension.ToLowerInvariant();
                m.Files++;
                m.Bytes += f.Length;
                if (f.LastWriteTime > m.Updated && f.LastWriteTime < DateTime.Now.AddDays(1))
                    m.Updated = f.LastWriteTime;
                if (ext == ".mp3" && rel.StartsWith("music/", StringComparison.OrdinalIgnoreCase))
                    m.SongNames.Add(Path.GetFileNameWithoutExtension(f.Name));
                else if (ext == ".bsp")
                    m.MapNames.Add(Path.GetFileNameWithoutExtension(f.Name));
                else if (ext == StudioExt)
                    m.StudioNames.Add(StudioInfo(f.FullName).Title);
                else if (ext == ".json" && rel.StartsWith("huds/", StringComparison.OrdinalIgnoreCase) && rel.Count(c => c == '/') == 1)
                    m.HudNames.Add(Path.GetFileNameWithoutExtension(f.Name));
                else if (ext == ".mdl") kinds.Add("Models");
                else if (ext == ".spr") kinds.Add("Sprites");
                else if (ext == ".wad") kinds.Add("Textures");
                else if ((ext == ".wav" || ext == ".mp3") && rel.StartsWith("sound/", StringComparison.OrdinalIgnoreCase)) kinds.Add("Sounds");
            }
            m.Maps = m.MapNames.Count;
            m.Songs = m.SongNames.Count;
            m.Installed = Directory.GetCreationTime(m.Folder);
            if (m.Updated.Year < 2000) // (a zip that keeps no dates)
                m.Updated = m.Installed;
            if (DateTime.TryParseExact(Str(m.Json, "created"), "yyyy-MM-dd", CultureInfo.InvariantCulture, DateTimeStyles.None, out var made))
                m.Made = made;
            // its labels: what it adds, then the ones its author gave it ("tags": ["zombie", ...])
            if (m.Maps > 0) m.Tags.Add("Maps");
            if (m.StudioNames.Count > 0) m.Tags.Add("Studio Maps");
            if (m.Weapons > 0) m.Tags.Add("Weapons");
            if (m.CharacterNames.Count > 0) m.Tags.Add("Characters");
            if (m.AccessoryNames.Count > 0) m.Tags.Add("Accessories");
            if (m.PetNames.Count > 0) m.Tags.Add("Pets");
            if (m.ZombieNames.Count > 0) m.Tags.Add("Zombies");
            if (m.EnemyNames.Count > 0) m.Tags.Add("Enemies");
            if (m.PaintNames.Count > 0) m.Tags.Add("Paints");
            if (m.HudNames.Count > 0) m.Tags.Add("HUDs");
            if (m.Json.TryGetValue("replace", out var r) && r is Dictionary<string, object> swaps && swaps.Count > 0) m.Tags.Add("Replacements");
            if (m.KitNames.Count > 0) m.Tags.Add("Music kits");
            if (m.Songs > 0) m.Tags.Add("Music");
            m.Tags.AddRange(new[] { "Models", "Sounds", "Sprites", "Textures" }.Where(kinds.Contains));
            if (m.Json.TryGetValue("tags", out var own) && own is System.Collections.IEnumerable o && !(own is string))
                m.Tags.AddRange(o.OfType<string>().Select(t => Regex.Replace(t, @"[\p{C}\s]+", " ").Trim()).Where(t => t.Length > 0 && t.Length <= 20)
                    .Where(t => !m.Tags.Contains(t, StringComparer.OrdinalIgnoreCase)).Distinct(StringComparer.OrdinalIgnoreCase).Take(6).ToList());
            // its icon, or else the picture of its first map
            m.Icon = new[] { "icon.png", "icon.jpg", "icon.jpeg" }.Select(i => Path.Combine(m.Folder, i)).FirstOrDefault(File.Exists) ??
                m.MapNames.SelectMany(n => new[] { ".png", ".jpg", ".jpeg" }.Select(e => Path.Combine(m.Folder, "maps", n + e))).FirstOrDefault(File.Exists);
            if (m.Icon != null)
                m.IconTime = File.GetLastWriteTimeUtc(m.Icon);
        }

        // a picture cut to a square of that size, null when it can't be. It may be a stranger's: not too big a file, nor too many pixels
        public static Bitmap Picture(string file, int size)
        {
            try
            {
                if (file == null || new FileInfo(file).Length > 8 << 20)
                    return null;
                return Picture(File.ReadAllBytes(file), size, size); // (the file isn't kept open: the mod can be moved or updated)
            }
            catch { return null; }
        }

        // a picture that fills that size, its edges cut
        public static Bitmap Picture(byte[] file, int width, int height)
        {
            try
            {
                using (var from = new MemoryStream(file))
                using (var src = Image.FromStream(from, false, false))
                {
                    if (src.Width > 4096 || src.Height > 4096)
                        return null;
                    var b = new Bitmap(width, height, PixelFormat.Format32bppArgb);
                    float k = Math.Max((float)width / src.Width, (float)height / src.Height);
                    using (var g = Graphics.FromImage(b))
                    {
                        g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                        g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                        g.DrawImage(src, (width - src.Width * k) / 2, (height - src.Height * k) / 2, src.Width * k, src.Height * k);
                    }
                    return b;
                }
            }
            catch { return null; }
        }

        public static void SetIcon(Mod m, string file)
        {
            using (var b = Picture(file, 256))
            {
                if (b == null)
                    throw new Exception(Lang.T("That picture can't be used: choose a PNG or JPG of up to 8 MB and 4096 pixels a side."));
                b.Save(Path.Combine(m.Folder, "icon.png"), ImageFormat.Png);
            }
            foreach (var other in new[] { "icon.jpg", "icon.jpeg" })
                File.Delete(Path.Combine(m.Folder, other));
        }

        // its mod.json, made when it has none
        public static string InfoFile(Mod m)
        {
            var f = Path.Combine(m.Folder, "mod.json");
            if (!File.Exists(f))
                WriteInfo(f, m.Name);
            return f;
        }

        internal static void WriteInfo(string file, string name) =>
            File.WriteAllText(file, "{\r\n  \"name\": " + MiniJson.Serialize(name) + ",\r\n  \"author\": \"\",\r\n  \"version\": \"1.0\",\r\n  \"description\": \"\",\r\n  \"created\": \"" +
                DateTime.Now.ToString("yyyy-MM-dd", CultureInfo.InvariantCulture) + "\",\r\n  \"tags\": []\r\n}\r\n", new UTF8Encoding(false));

        public static void Delete(Mod m)
        {
            lock (Gate)
                Microsoft.VisualBasic.FileIO.FileSystem.DeleteDirectory(m.Folder, Microsoft.VisualBasic.FileIO.UIOption.OnlyErrorDialogs, Microsoft.VisualBasic.FileIO.RecycleOption.SendToRecycleBin);
        }

        // the maps of the mods that are on: name -> its .bsp
        public static Dictionary<string, string> MapFiles(string game)
        {
            var maps = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (var m in All(game).Where(m => m.Active))
            {
                var dir = Path.Combine(m.Folder, "maps");
                if (Directory.Exists(dir))
                    foreach (var f in Directory.GetFiles(dir, "*.bsp"))
                        if (!maps.ContainsKey(Path.GetFileNameWithoutExtension(f)))
                            maps[Path.GetFileNameWithoutExtension(f)] = f;
            }
            return maps;
        }

        // what botassist plays in the lobby (custom_files.inl): music\CSOnline.mp3 and music\CSOnline, or else music\Lobby
        public static List<string> LobbySongs(string game)
        {
            var theme = new List<string>();
            var lobby = new List<string>();
            try
            {
                if (Directory.Exists(Folder(game)))
                    foreach (var dir in Directory.GetDirectories(Folder(game)).Where(d => !"_.".Contains(Path.GetFileName(d)[0])))
                    {
                        var music = Path.Combine(dir, "music");
                        if (File.Exists(Path.Combine(music, "CSOnline.mp3")))
                            theme.Add(Path.Combine(music, "CSOnline.mp3"));
                        if (Directory.Exists(Path.Combine(music, "CSOnline")))
                            theme.AddRange(Directory.GetFiles(Path.Combine(music, "CSOnline"), "*.mp3"));
                        if (Directory.Exists(Path.Combine(music, "Lobby")))
                            lobby.AddRange(Directory.GetFiles(Path.Combine(music, "Lobby"), "*.mp3"));
                    }
            }
            catch { }
            return theme.Count > 0 ? theme : lobby;
        }

        public static void Turn(string game, Mod m, bool on)
        {
            if (m.On == on)
                return;
            var to = Path.Combine(Folder(game), (on ? "" : "_") + Path.GetFileName(m.Folder).TrimStart('_'));
            Directory.Move(m.Folder, to);
            m.Folder = to;
            m.On = on;
        }

        // ---- sharing: one file per mod
        public static void Export(Mod m, string to)
        {
            if (File.Exists(to))
                File.Delete(to);
            using (var zip = ZipFile.Open(to, ZipArchiveMode.Create))
            {
                foreach (var f in Files(m.Folder))
                    if (Fits(Rel(m.Folder, f)))
                        zip.CreateEntryFromFile(f, Rel(m.Folder, f), CompressionLevel.Optimal);
                if (!File.Exists(Path.Combine(m.Folder, "mod.json")))
                    using (var w = new StreamWriter(zip.CreateEntry("mod.json").Open(), new UTF8Encoding(false)))
                        w.Write("{ \"name\": " + MiniJson.Serialize(m.Name) + " }");
            }
        }

        static bool IsRoot(string folder) => Roots.ContainsKey(folder) || folder.Equals("music", StringComparison.OrdinalIgnoreCase) || folder.Equals("plugins", StringComparison.OrdinalIgnoreCase) || folder.Equals("studio", StringComparison.OrdinalIgnoreCase);

        // where the mod starts inside a zip: mod.json's folder, or the one the game's folders are in ("cstrike/maps/x.bsp"), or the top
        static string StartOf(List<string> names)
        {
            var json = names.Where(n => n.Split('/').Last().Equals("mod.json", StringComparison.OrdinalIgnoreCase)).OrderBy(n => n.Count(c => c == '/')).FirstOrDefault();
            if (json != null)
                return json.Substring(0, json.Length - "mod.json".Length);
            foreach (var n in names.Where(n => ("/" + n).IndexOf("/addons/", StringComparison.OrdinalIgnoreCase) < 0)) // (a plugin's zip: its models are next to "addons")
            {
                var bits = n.Split('/');
                int i = Array.FindIndex(bits, IsRoot);
                if (i >= 0 && i < bits.Length - 1)
                    return string.Concat(bits.Take(i).Select(b => b + "/"));
            }
            return "";
        }

        // a file's place in the mod, null when it has none: only the kinds of file a mod holds, never out of its folder
        static string PlaceOf(string name, string at)
        {
            var last = name.Split('/').Last();
            var ext = Path.GetExtension(last).ToLowerInvariant();
            if (ext == StudioExt) // (wherever its author left it)
                name = "studio/" + last;
            else if (PluginTexts.Contains(ext)) // (wherever they were: "addons/amxmodx/scripting/x.sma", or "scripting/include/x.inc")
                name = "plugins/" + last;
            else if (ext == ".txt" && Regex.IsMatch(name, "(^|/)(data|plugins)/lang/[^/]+$", RegexOptions.IgnoreCase)) // (a plugin's texts in other languages)
                name = "plugins/lang/" + last;
            else if (name.StartsWith(at, StringComparison.OrdinalIgnoreCase))
                name = name.Substring(at.Length);
            else if (ext == ".wad") // ("cstrike/maps/x.bsp" next to "x.wad" at the top)
                name = last;
            else
                return null;
            if (!Fits(name) || name.StartsWith("addons/", StringComparison.OrdinalIgnoreCase) || name.IndexOfAny(new[] { ':', '*', '?', '"', '<', '>', '|' }) >= 0 ||
                name.Split('/').Any(b => b.Trim().Length == 0 || b.StartsWith(".") || b.EndsWith(".") || b.EndsWith(" ")))
                return null;
            // a map pack with everything at the top
            return name.IndexOf('/') < 0 && (ext == ".bsp" || ext == ".nav") ? "maps/" + name : name;
        }

        // a .csnzmod, or any .zip with a mod, a map pack or a "cstrike" folder in it. It's someone else's file: programs and scripts
        // stay in the zip, and what comes out has a limit
        class Entry
        {
            public string FullName;
            public DateTime Time;
            public Func<Stream> Open;
        }

        // archives Windows' own .zip code can't read
        public static bool IsOtherArchive(string file) =>
            !Directory.Exists(file) && new[] { ".rar", ".7z" }.Contains(Path.GetExtension(file).ToLowerInvariant());

        // "old": the mod it's a new version of (Catalog.cs): it takes its place, and stays on or off
        // "file" can be a folder too: an archive its owner took out by hand; or a Studio map by itself (.csnzmap)
        public static Mod Install(string game, string file, Logger log, Mod old = null)
        {
            if (IsOtherArchive(file))
                throw new Exception(Lang.T("The launcher can't open .rar or .7z files. Extract it first, and drop here the folder that comes out."));
            EnsureFolder(game);
            const long MaxBytes = 2L * 1024 * 1024 * 1024;
            var part = Path.Combine(Folder(game), "_installing-" + Guid.NewGuid().ToString("N").Substring(0, 8));
            int left = 0, count = 0;
            long total = 0;
            bool ready = false; // it brings plugins already compiled, without their text
            try
            {
                Directory.CreateDirectory(part);
                var root = Path.GetFullPath(part) + Path.DirectorySeparatorChar;
                var folder = Directory.Exists(file);
                var alone = !folder && file.EndsWith(StudioExt, StringComparison.OrdinalIgnoreCase);
                using (var zip = folder || alone ? null : ZipFile.OpenRead(file))
                {
                    var entries = alone ? new List<Entry> { new Entry { FullName = Path.GetFileName(file), Time = File.GetLastWriteTime(file), Open = () => File.OpenRead(file) } } : folder
                        ? new DirectoryInfo(file).EnumerateFiles("*", SearchOption.AllDirectories).Take(20001)
                            .Select(f => new Entry { FullName = Rel(file, f.FullName), Time = f.LastWriteTime, Open = () => f.OpenRead() }).ToList()
                        : zip.Entries.Where(e => e.Name.Length > 0 && !e.FullName.EndsWith("\\"))
                            .Select(e => new Entry { FullName = e.FullName, Time = e.LastWriteTime.LocalDateTime, Open = e.Open }).ToList();
                    if (entries.Count > 20000)
                        throw new Exception(Lang.T("The file holds too much for a mod."));
                    var names = entries.Select(e => e.FullName.Replace('\\', '/')).ToList();
                    var at = StartOf(names);
                    ready = names.Any(n => n.EndsWith(".amxx", StringComparison.OrdinalIgnoreCase)) && !names.Any(n => n.EndsWith(".sma", StringComparison.OrdinalIgnoreCase));
                    var buffer = new byte[81920];
                    for (int k = 0; k < entries.Count; k++)
                    {
                        var name = PlaceOf(names[k], at);
                        var to = name == null ? null : Path.GetFullPath(Path.Combine(part, name.Replace('/', Path.DirectorySeparatorChar)));
                        if (to == null || !to.StartsWith(root, StringComparison.OrdinalIgnoreCase))
                        {
                            left++;
                            continue;
                        }
                        Directory.CreateDirectory(Path.GetDirectoryName(to));
                        using (var from = entries[k].Open())
                        using (var o = File.Create(to))
                            for (int n; (n = from.Read(buffer, 0, buffer.Length)) > 0;)
                            {
                                if ((total += n) > MaxBytes) // (counted as it comes out: the sizes a zip declares can lie)
                                    throw new Exception(Lang.T("The file holds too much for a mod."));
                                o.Write(buffer, 0, n);
                            }
                        try { File.SetLastWriteTime(to, entries[k].Time); } catch { } // (the author's dates: "Last update")
                        count++;
                    }
                }
                var found = Files(part).Select(f => Rel(part, f)).ToList();
                const string NoText = "It has a plugin already compiled (.amxx), and this game can't use the ones made for Counter-Strike 1.6. Its text (.sma) is what's needed: ask its author for it.";
                if (ready && !found.Any(f => IsRoot(f.Split('/')[0])))
                    throw new Exception(Lang.T(NoText));
                if (ready)
                    log("Mod " + Path.GetFileName(file) + ": " + NoText);
                if (!found.Any(f => IsRoot(f.Split('/')[0]) || f == "mod.json" || f.EndsWith(".wad", StringComparison.OrdinalIgnoreCase)))
                    throw new Exception(Lang.T("There's no mod in that file: it has no maps, models, sound, sprites, music or plugins folder and no mod.json."));
                var title = "";
                bool off = false; // "startsOff": true: its author wants it turned off until the player turns it on (the examples)
                try
                {
                    var info = ReadInfo(Path.Combine(part, "mod.json"));
                    title = Str(info, "name", 60);
                    off = info.TryGetValue("startsOff", out var o) && o is bool b && b;
                }
                catch { }
                if (title.Length == 0 && alone)
                    title = Describe(part, found[0]);
                if (title.Length == 0)
                {
                    title = folder ? new DirectoryInfo(file).Name : Path.GetFileNameWithoutExtension(file);
                    var map = found.FirstOrDefault(f => f.EndsWith(".bsp", StringComparison.OrdinalIgnoreCase));
                    if (map != null && (title.Equals("cstrike", StringComparison.OrdinalIgnoreCase) || IsRoot(title))) // (the game's folder itself)
                        title = Path.GetFileNameWithoutExtension(map);
                }
                string dir;
                lock (Gate)
                {
                    dir = old != null ? old.Folder : FreeFolder(game, title);
                    if (old == null && off)
                        dir = Path.Combine(Path.GetDirectoryName(dir), "_" + Path.GetFileName(dir));
                    if (old == null)
                        Directory.Move(part, dir);
                    else
                    {
                        try { Directory.SetCreationTime(part, Directory.GetCreationTime(dir)); } catch { } // (since when it's here)
                        var before = part + "-old";
                        Directory.Move(dir, before); // (fails with a file of it open: nothing has changed then)
                        try { Directory.Move(part, dir); }
                        catch { Directory.Move(before, dir); throw; }
                        try { Directory.Delete(before, true); } catch { }
                    }
                    try { File.Delete(StampFile(game)); } catch { } // (Pack goes by the files' dates, and these are the author's)
                }
                log("Mod installed: " + Path.GetFileName(dir) + " (" + count + " files" + (left > 0 ? "; " + left + " left out, not a mod's kind of file" : "") + ").");
                return All(game).FirstOrDefault(m => m.Folder.Equals(dir, StringComparison.OrdinalIgnoreCase));
            }
            finally
            {
                try { if (Directory.Exists(part)) Directory.Delete(part, true); } catch { }
            }
        }

        const string Readme = @"Counter-Strike Nexon: Revived - your mods

Every folder here is a mod, with everything it needs inside. ""My mod"" is yours to start with.
Turn mods on and off, install one from a file or pack yours to share: launcher > Mods.
(A folder whose name starts with _ is a mod turned off.) Changes are taken the next time you press Play.

<your mod>\
  mod.json         its name, author and description; its weapons and map options too (below)
  icon.png         its picture in the launcher's mods window (a square one is best)
  maps\            x.bsp: a Counter-Strike 1.6 map. Next to it, if you like: x.nav (the bots' mesh),
                   x.txt (the text shown on joining), x.png or x.jpg (its picture in the room window).
                   Human Scenario (hs_x.bsp) and Zombie Scenario (zs_x.bsp): zbs_*.csv, the waves and the enemies
  *.wad            the textures your maps use
  models\  sound\  sprites\  gfx\  overviews\
                   the files your maps and weapons use, in the same folders as in Counter-Strike 1.6.
                   They add to the game's: a file the game already has isn't replaced
  studio\          x.csnzmap: a map made in the game's Studio (Shop > Studio maps > Pack for GameBanana makes the
                   whole mod). It's in the game's Studio browser while the mod is on
  plugins\         x.sma: a plugin of AMX Mod X, as text (never .amxx). The launcher compiles it, and asks before
                   using it. In mod.json it can be a mode of the ""Other"" section
  music\           MP3 files:
    <track>.mp3    plays instead of the game's. The tracks are the .mp3 files in the game's Bin folder:
                   CSOnline (the lobby), Zombi_Ambience, Scenario_Normal, Scenario_Rush, CSO_Result...
    <track>\       a folder with that name: one of its songs at random each time
    Lobby\         your lobby songs, one at random each time

Maps are in the room window under Original, Deathmatch and Team Deathmatch (with and without bots), the
Zombie modes, Gun Deathmatch and Super Soldier; maps with guns on the floor are in Fight Yard too.
Bots need a mesh to walk around a map: launcher > More > Navigation mesh editor, pick your map, Generate, Save.
Playing online or over LAN, everyone in the room needs the same mod.

mod.json:
{
  ""name"": ""My mod"",
  ""author"": """",
  ""version"": ""1.0"",
  ""description"": """",
  ""created"": ""2026-12-24"",
  ""tags"": [""zombie"", ""small""],
  ""maps"": {
    ""de_mymap"": { ""name"": ""My Map"", ""description"": ""..."", ""players"": 20, ""modes"": [0, 1, 2, 3] }
  }
}
Without ""maps"" the launcher works the options out from the map. The modes' numbers:
  0 Original, 1 Deathmatch, 2 Team Deathmatch; 3, 4, 5 the same three with bots
  8 Zombie, 9 Zombie 2: Mutation, 14 Zombie 3: Hero, 45 Zombie Z, 54 Zombie Evolution, 58 Zombie 3 Classic
  22 Gun Deathmatch, 31 Fight Yard, 57 Super Soldier
  15 Zombie Scenario, 17 Human Scenario, 12 Challenge, 16 Soccer, 20 Zombie Escape, 37 Hide and Seek: maps made for them
How to make maps, for every mode: launcher > Map Editor > Guide.

To change all of this in a window: launcher > Mods, choose the mod, Edit details.

Weapons of any kind (guns, rockets, lasers, flames, grenades, knives), characters, accessories and pets go in
mod.json too. They are items of the game: in your inventory, in the weapon sets and in the buy menu. The mod ""Examples""
here has one of each, with notes: turn it on and press Play. Everything is explained in mod\tools\botassist\mods\README.md, in the launcher's folder.
Weapons and player models made for Counter-Strike 1.6: drop their .zip or folder on launcher > Mods.
";
    }
}
