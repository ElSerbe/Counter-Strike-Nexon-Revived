using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ mods: <game>\Mods\<mod>
    // Every folder in Mods is a mod with all it needs inside, laid out as the game's own files (like a Garry's Mod addon):
    //   mod.json            name, author, version, description; its weapons (botassist custom_weapons.inl); options of its maps
    //   maps\x.bsp          a map (+ x.nav the bots' mesh, x.txt the briefing, x.png or x.jpg its picture)
    //   models, sound, sprites, gfx, overviews; *.wad anywhere
    //   music\              MP3s in place of the game's (botassist custom_files.inl reads them from here as they are)
    // A folder whose name starts with "_" is a mod turned off. This file: the folder, installing and sharing (<mod>.csnzmod, a
    // zip of the mod's folder). ModPack.cs: what the game and the server get from them before each Play.
    public static partial class Mods
    {
        public const string Extension = ".csnzmod";
        // what a mod may hold: nothing Windows can run, no configuration of the game
        static readonly HashSet<string> Allowed = new HashSet<string>(StringComparer.OrdinalIgnoreCase)
        { ".json", ".md", ".txt", ".bsp", ".nav", ".wad", ".mdl", ".spr", ".wav", ".mp3", ".tga", ".bmp", ".png", ".jpg", ".jpeg", ".map", ".rmf", ".jmf" };
        // the folders of the game a mod may add to, and what each takes into the archive
        static readonly Dictionary<string, string[]> Roots = new Dictionary<string, string[]>(StringComparer.OrdinalIgnoreCase)
        {
            { "maps", new[] { ".bsp", ".nav", ".txt" } }, { "models", new[] { ".mdl" } }, { "sound", new[] { ".wav", ".mp3" } },
            { "sprites", new[] { ".spr", ".txt" } }, { "gfx", new[] { ".tga", ".bmp" } }, { "overviews", new[] { ".bmp", ".tga", ".txt" } },
        };

        public class Mod
        {
            public string Folder = "", Name = "", Author = "", ModVersion = "", Description = "";
            public bool On = true;
            public int Maps, Songs, Weapons, Files;
            public string Problem; // mod.json that can't be read
            public Dictionary<string, object> Json = new Dictionary<string, object>();
        }

        // the launcher updates mods while it's open (Catalog.cs): never while Pack reads them
        static readonly object Gate = new object();

        public static string Folder(string game) => Path.Combine(game, "Mods");

        // made the first time, with a mod of the player's own ready to drop files in
        public static void EnsureFolder(string game)
        {
            var dir = Folder(game);
            bool first = !Directory.Exists(dir);
            Directory.CreateDirectory(dir);
            if (first)
                Create(game, "My mod");
            File.WriteAllText(Path.Combine(dir, "README.txt"), Readme.Replace("\r\n", "\n").Replace("\n", "\r\n"));
        }

        public static string Create(string game, string name)
        {
            var dir = FreeFolder(game, name);
            foreach (var d in new[] { "maps", @"music\Lobby", "models", "sound", "sprites", @"gfx\env" })
                Directory.CreateDirectory(Path.Combine(dir, d));
            File.WriteAllText(Path.Combine(dir, "mod.json"), "{\r\n  \"name\": " + MiniJson.Serialize(name) +
                ",\r\n  \"author\": \"\",\r\n  \"version\": \"1.0\",\r\n  \"description\": \"\"\r\n}\r\n", new UTF8Encoding(false));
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
                var m = new Mod { Folder = dir, Name = name.TrimStart('_'), On = !name.StartsWith("_") };
                var json = Path.Combine(dir, "mod.json");
                try
                {
                    if (File.Exists(json))
                        m.Json = ReadInfo(json);
                }
                catch (Exception ex) { m.Problem = "mod.json: " + ex.Message; }
                if (Str(m.Json, "name", 60).Length > 0)
                    m.Name = Str(m.Json, "name", 60);
                m.Author = Str(m.Json, "author", 60);
                m.ModVersion = Str(m.Json, "version", 20);
                m.Description = Str(m.Json, "description");
                if (m.Json.TryGetValue("weapons", out var w) && w is System.Collections.IEnumerable l && !(w is string))
                    m.Weapons = l.Cast<object>().Count();
                foreach (var f in Files(dir))
                {
                    m.Files++;
                    if (f.EndsWith(".mp3", StringComparison.OrdinalIgnoreCase) && Rel(dir, f).StartsWith("music/", StringComparison.OrdinalIgnoreCase))
                        m.Songs++;
                    else if (f.EndsWith(".bsp", StringComparison.OrdinalIgnoreCase))
                        m.Maps++;
                }
                mods.Add(m);
            }
            return mods;
        }

        // the maps of the mods that are on: name -> its .bsp
        public static Dictionary<string, string> MapFiles(string game)
        {
            var maps = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (var m in All(game).Where(m => m.On))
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
                    if (Allowed.Contains(Path.GetExtension(f)))
                        zip.CreateEntryFromFile(f, Rel(m.Folder, f), CompressionLevel.Optimal);
                if (!File.Exists(Path.Combine(m.Folder, "mod.json")))
                    using (var w = new StreamWriter(zip.CreateEntry("mod.json").Open(), new UTF8Encoding(false)))
                        w.Write("{ \"name\": " + MiniJson.Serialize(m.Name) + " }");
            }
        }

        static bool IsRoot(string folder) => Roots.ContainsKey(folder) || folder.Equals("music", StringComparison.OrdinalIgnoreCase);

        // where the mod starts inside a zip: mod.json's folder, or the one the game's folders are in ("cstrike/maps/x.bsp"), or the top
        static string StartOf(List<string> names)
        {
            var json = names.Where(n => n.Split('/').Last().Equals("mod.json", StringComparison.OrdinalIgnoreCase)).OrderBy(n => n.Count(c => c == '/')).FirstOrDefault();
            if (json != null)
                return json.Substring(0, json.Length - "mod.json".Length);
            foreach (var n in names)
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
            if (name.StartsWith(at, StringComparison.OrdinalIgnoreCase))
                name = name.Substring(at.Length);
            else if (ext == ".wad") // ("cstrike/maps/x.bsp" next to "x.wad" at the top)
                name = last;
            else
                return null;
            if (!Allowed.Contains(ext) || name.IndexOfAny(new[] { ':', '*', '?', '"', '<', '>', '|' }) >= 0 ||
                name.Split('/').Any(b => b.Trim().Length == 0 || b.StartsWith(".") || b.EndsWith(".") || b.EndsWith(" ")))
                return null;
            // a map pack with everything at the top
            return name.IndexOf('/') < 0 && (ext == ".bsp" || ext == ".nav") ? "maps/" + name : name;
        }

        // a .csnzmod, or any .zip with a mod, a map pack or a "cstrike" folder in it. It's someone else's file: programs and scripts
        // stay in the zip, and what comes out has a limit
        // "old": the mod it's a new version of (Catalog.cs): it takes its place, and stays on or off
        public static Mod Install(string game, string file, Logger log, Mod old = null)
        {
            EnsureFolder(game);
            const long MaxBytes = 2L * 1024 * 1024 * 1024;
            var part = Path.Combine(Folder(game), "_installing-" + Guid.NewGuid().ToString("N").Substring(0, 8));
            int left = 0, count = 0;
            long total = 0;
            try
            {
                Directory.CreateDirectory(part);
                var root = Path.GetFullPath(part) + Path.DirectorySeparatorChar;
                using (var zip = ZipFile.OpenRead(file))
                {
                    var entries = zip.Entries.Where(e => e.Name.Length > 0 && !e.FullName.EndsWith("\\")).ToList();
                    if (entries.Count > 20000)
                        throw new Exception(Lang.T("The file holds too much for a mod."));
                    var names = entries.Select(e => e.FullName.Replace('\\', '/')).ToList();
                    var at = StartOf(names);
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
                        count++;
                    }
                }
                var found = Files(part).Select(f => Rel(part, f)).ToList();
                if (!found.Any(f => IsRoot(f.Split('/')[0]) || f == "mod.json" || f.EndsWith(".wad", StringComparison.OrdinalIgnoreCase)))
                    throw new Exception(Lang.T("There's no mod in that file: it has no maps, models, sound, sprites or music folder and no mod.json."));
                var title = "";
                try { title = Str(ReadInfo(Path.Combine(part, "mod.json")), "name", 60); } catch { }
                string dir;
                lock (Gate)
                {
                    dir = old != null ? old.Folder : FreeFolder(game, title.Length > 0 ? title : Path.GetFileNameWithoutExtension(file));
                    if (old == null)
                        Directory.Move(part, dir);
                    else
                    {
                        var before = part + "-old";
                        Directory.Move(dir, before); // (fails with a file of it open: nothing has changed then)
                        try { Directory.Move(part, dir); }
                        catch { Directory.Move(before, dir); throw; }
                        try { Directory.Delete(before, true); } catch { }
                    }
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
Turn mods on and off, install one from a file or pack yours to share: launcher > More > Mods.
(A folder whose name starts with _ is a mod turned off.) Changes are taken the next time you press Play.

<your mod>\
  mod.json         its name, author and description; its weapons and map options too (below)
  maps\            x.bsp: a Counter-Strike 1.6 map. Next to it, if you like: x.nav (the bots' mesh),
                   x.txt (the text shown on joining), x.png or x.jpg (its picture in the room window)
  *.wad            the textures your maps use
  models\  sound\  sprites\  gfx\  overviews\
                   the files your maps and weapons use, in the same folders as in Counter-Strike 1.6.
                   They add to the game's: a file the game already has isn't replaced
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
  ""maps"": {
    ""de_mymap"": { ""name"": ""My Map"", ""description"": ""..."", ""players"": 20, ""modes"": [0, 1, 2, 3] }
  }
}
Without ""maps"" the launcher works the options out from the map. The modes' numbers:
  0 Original, 1 Deathmatch, 2 Team Deathmatch; 3, 4, 5 the same three with bots
  8 Zombie, 9 Zombie 2: Mutation, 14 Zombie 3: Hero, 45 Zombie Z, 54 Zombie Evolution, 58 Zombie 3 Classic
  22 Gun Deathmatch, 31 Fight Yard, 57 Super Soldier
Weapons: see mod\tools\botassist\mods\README.md in the launcher's folder.
";
    }
}
