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
    // ------------------------------------------------------------ a Counter-Strike 1.6 weapon skin as a mod
    // The skins people share for Counter-Strike 1.6 (GameBanana...) replace a weapon's files: models\v_ak47.mdl, sound\weapons\ak47-1.wav.
    // Here they become weapons of their own, next to the game's: each v_ model gets its id, its files get names nobody else has
    // (models\mods\<id>\, sound\weapons\mods\<id>\; the names of the sounds written inside the model too) and mod.json a weapon
    // carried by the classic gun it was made for (mod\tools\botassist\custom_guns.inl; the knife: custom_weapons.inl). mod.json is
    // written with notes, for its owner to go on from there. Or, when the player prefers it, the skin does what it was made for: its
    // files are shown in place of the game's (mod.json's "replace"), which stay as they are.
    public static partial class Mods
    {
        class Carrier
        {
            public string Name, Shots = "", Quiet = "";
            public Carrier(string name, string shots, string quiet = "") { Name = name; Shots = shots; Quiet = quiet; }
        }
        // by the v_ model's name: the carrier and the sounds of its shots (custom_guns.inl has the same)
        static readonly Dictionary<string, Carrier> Carriers = new Dictionary<string, Carrier>(StringComparer.OrdinalIgnoreCase)
        {
            { "glock18", new Carrier("glock18", "glock18-1 glock18-2") }, { "usp", new Carrier("usp", "usp_unsil-1", "usp1 usp2") },
            { "p228", new Carrier("p228", "p228-1") }, { "deagle", new Carrier("deagle", "deagle-1 deagle-2") },
            { "fiveseven", new Carrier("fiveseven", "fiveseven-1") }, { "elite", new Carrier("elite", "elite_fire") },
            { "m3", new Carrier("m3", "m3-1") }, { "xm1014", new Carrier("xm1014", "xm1014-1") },
            { "tmp", new Carrier("tmp", "tmp-1 tmp-2") }, { "mac10", new Carrier("mac10", "mac10-1") },
            { "p90", new Carrier("p90", "p90-1") }, { "mp5", new Carrier("mp5", "mp5-1 mp5-2") }, { "ump45", new Carrier("ump45", "ump45-1") },
            { "famas", new Carrier("famas", "famas-1 famas-2") }, { "galil", new Carrier("galil", "galil-1 galil-2") },
            { "ak47", new Carrier("ak47", "ak47-1 ak47-2") }, { "m4a1", new Carrier("m4a1", "m4a1_unsil-1 m4a1_unsil-2", "m4a1-1") },
            { "aug", new Carrier("aug", "aug-1") }, { "sg552", new Carrier("sg552", "sg552-1 sg552-2") },
            { "scout", new Carrier("scout", "scout_fire-1") }, { "awp", new Carrier("awp", "awp1") }, { "sg550", new Carrier("sg550", "sg550-1") },
            { "g3sg1", new Carrier("g3sg1", "g3sg1-1") }, { "m249", new Carrier("m249", "m249-1 m249-2") }, { "knife", new Carrier("knife", "") },
            { "hegrenade", new Carrier("hegrenade", "") },
        };

        class SkinFile
        {
            public string Path; // with "/"
            public long Size;
            public Func<byte[]> Read;
            public string Name => Path.Split('/').Last();
            public string Dir => Path.Length > Name.Length ? Path.Substring(0, Path.Length - Name.Length) : "";
        }

        static Carrier CarrierOf(string file)
        {
            var m = Regex.Match(file, @"^v_(\w+)\.mdl$", RegexOptions.IgnoreCase);
            return m.Success && Carriers.TryGetValue(m.Groups[1].Value, out var c) ? c : null;
        }

        // a player model: models/player/terror/terror.mdl, or just terror.mdl in a folder of that name
        static bool IsPlayer(SkinFile f)
        {
            var m = Regex.Match(f.Path, @"(?:^|/)([^/]+)/([^/]+)\.mdl$", RegexOptions.IgnoreCase);
            return m.Success && m.Groups[1].Value.Equals(m.Groups[2].Value, StringComparison.OrdinalIgnoreCase) &&
                Regex.IsMatch(f.Path, @"(^|/)player/", RegexOptions.IgnoreCase);
        }

        static T WithSkin<T>(string from, Func<List<SkinFile>, T> use)
        {
            if (from.EndsWith(".mdl", StringComparison.OrdinalIgnoreCase)) // one of its models: the folder of that weapon
            {
                var dir = new DirectoryInfo(Path.GetDirectoryName(Path.GetFullPath(from)));
                from = (dir.Name.Equals("models", StringComparison.OrdinalIgnoreCase) && dir.Parent != null ? dir.Parent : dir).FullName;
            }
            if (Directory.Exists(from))
                return use(new DirectoryInfo(from).EnumerateFiles("*", SearchOption.AllDirectories).Take(20001)
                    .Select(f => new SkinFile { Path = Rel(from, f.FullName), Size = f.Length, Read = () => File.ReadAllBytes(f.FullName) }).ToList());
            using (var zip = ZipFile.OpenRead(from))
                return use(zip.Entries.Where(e => e.Name.Length > 0 && !e.FullName.EndsWith("\\")).Take(20001).Select(e => new SkinFile
                {
                    Path = e.FullName.Replace('\\', '/'), Size = e.Length,
                    Read = () =>
                    {
                        var all = new MemoryStream();
                        var buffer = new byte[81920];
                        using (var s = e.Open())
                            for (int n; (n = s.Read(buffer, 0, buffer.Length)) > 0;)
                            {
                                if (all.Length + n > MaxSkinFile) // (counted as it comes out: the sizes a zip declares can lie)
                                    throw new Exception(Lang.T("The file holds too much for a mod."));
                                all.Write(buffer, 0, n);
                            }
                        return all.ToArray();
                    }
                }).ToList());
        }
        const long MaxSkinFile = 64L << 20;

        // a skin: models the game would only take in place of its own, not a mod already nor a map pack
        public static bool IsSkin(string from)
        {
            if (IsOtherArchive(from))
                return false;
            if (Directory.Exists(from)) // (one with a map is a map pack, whatever models it brings)
                return !File.Exists(Path.Combine(from, "mod.json")) && !Directory.EnumerateFiles(from, "*.bsp", SearchOption.AllDirectories).Any();
            if (from.EndsWith(".mdl", StringComparison.OrdinalIgnoreCase))
                return true;
            return WithSkin(from, files => files.Any(f => CarrierOf(f.Name) != null || IsPlayer(f)) &&
                !files.Any(f => f.Name.Equals("mod.json", StringComparison.OrdinalIgnoreCase) || f.Name.EndsWith(".bsp", StringComparison.OrdinalIgnoreCase)));
        }

        // "tactical_ak105_v1.zip" -> "Tactical Ak105"
        public static string SkinName(string from)
        {
            if (from.EndsWith(".mdl", StringComparison.OrdinalIgnoreCase))
            {
                var dir = new DirectoryInfo(Path.GetDirectoryName(Path.GetFullPath(from)));
                from = dir.Name.Equals("models", StringComparison.OrdinalIgnoreCase) && dir.Parent != null ? dir.Parent.FullName : dir.FullName;
            }
            var n = Directory.Exists(from) ? new DirectoryInfo(from).Name : Path.GetFileNameWithoutExtension(from);
            n = Regex.Replace(Regex.Replace(n, @"[_\s]+", " "), @"\s*\bv?\d+([.\-]\d+)*$", "", RegexOptions.IgnoreCase).Trim();
            return n.Length == 0 ? "My gun" : n == n.ToLowerInvariant() ? CultureInfo.InvariantCulture.TextInfo.ToTitleCase(n) : n;
        }

        static string Slug(string name, HashSet<string> taken)
        {
            var s = Regex.Replace(name.ToLowerInvariant(), "[^a-z0-9]+", "");
            s = s.Length == 0 ? "gun" : s.Length > 20 ? s.Substring(0, 20) : s;
            var at = s;
            for (int i = 2; !taken.Add(at); i++)
                at = s + "_" + i;
            return at;
        }

        // the sounds named by the events inside a model, changed by `rename` (null: left as it is)
        static void RenameSounds(byte[] mdl, Func<string, string> rename)
        {
            if (mdl.Length < 244 || Encoding.ASCII.GetString(mdl, 0, 4) != "IDST" || BitConverter.ToInt32(mdl, 4) != 10)
                throw new Exception(Lang.T("That model isn't one of Counter-Strike 1.6."));
            int count = BitConverter.ToInt32(mdl, 164), at = BitConverter.ToInt32(mdl, 168);
            for (int i = 0; i < count && i < 512; i++)
            {
                long s = at + 176L * i;
                if (s < 0 || s + 176 > mdl.Length)
                    return;
                int events = BitConverter.ToInt32(mdl, (int)s + 48), first = BitConverter.ToInt32(mdl, (int)s + 52);
                for (int k = 0; k < events && k < 256; k++)
                {
                    long e = first + 76L * k;
                    if (e < 0 || e + 76 > mdl.Length)
                        break;
                    if (BitConverter.ToInt32(mdl, (int)e + 4) != 5004) // "play this sound"
                        continue;
                    int text = (int)e + 12, n = 0;
                    while (n < 64 && mdl[text + n] != 0)
                        n++;
                    var to = rename(Latin.GetString(mdl, text, n));
                    if (to == null || to.Length > 63)
                        continue;
                    Array.Clear(mdl, text, 64);
                    Latin.GetBytes(to, 0, to.Length, mdl, text);
                }
            }
        }

        static string[] Words(string s) => s.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
        static string List(IEnumerable<string> names) => "[" + string.Join(", ", names.Select(n => MiniJson.Serialize(n))) + "]";

        public enum SkinAs { New, Paint, Replacement }

        // get: how the player gets its paints (ModPaintWays.cs)
        public static Mod ImportSkin(string game, string from, string name, Logger log, SkinAs what = SkinAs.New, string get = "inventory")
        {
            bool replace = what == SkinAs.Replacement, paint = what == SkinAs.Paint;
            EnsureFolder(game);
            var part = Path.Combine(Folder(game), "_installing-" + Guid.NewGuid().ToString("N").Substring(0, 8));
            try
            {
                Directory.CreateDirectory(part);
                var characters = new List<string>();
                var swaps = new List<string>();
                var weapons = replace ? new List<string>() : WithSkin(from, files => ImportFiles(files, part, name, game, log, characters, paint));
                if (replace)
                    swaps = WithSkin(from, files => ReplaceFiles(files, part, name, log));
                if (weapons.Count + characters.Count + swaps.Count == 0)
                    throw new Exception(Lang.T("There's no weapon or player model of Counter-Strike 1.6 in there (models\\v_ak47.mdl, models\\player\\terror\\terror.mdl...)."));
                File.WriteAllText(Path.Combine(part, "mod.json"), ("{\n  \"name\": " + MiniJson.Serialize(name) + ",\n" +
                    "  \"author\": \"\",          // who made the models and sounds: their work, ask them before you share it\n" +
                    "  \"version\": \"1.0\",\n  \"description\": \"\",\n  \"created\": \"" + DateTime.Now.ToString("yyyy-MM-dd", CultureInfo.InvariantCulture) +
                    "\",\n  \"tags\": [],\n\n" + (replace ?
                    "  // The game's files on the left are shown as the mod's on the right while the mod is on. The game's own aren't changed.\n" +
                    "  \"replace\": {\n" + string.Join(",\n", swaps) + "\n  }" :
                    paint ? "  // Paints for the game's weapons: put them on in the crafting window, Weapon Paint. They change the models, never the stats.\n" +
                    "  // \"get\", how the player gets it: inventory (from the first start), decoder (out of the Custom Paint Jobs decoder of the\n" +
                    "  // Supply Depot), weapon (already on its weapon, given with it) or replace (in place of the game's look, always).\n" +
                    string.Join(",\n", new[] { ("paints", weapons.Select(w => Regex.Replace(w, @"\n    }$", ",\n      \"get\": \"" + get + "\"\n    }")).ToList()), ("characters", characters) }.Where(x => x.Item2.Count > 0)
                        .Select(x => "  \"" + x.Item1 + "\": [\n" + string.Join(",\n", x.Item2) + "\n  ]")) :
                    "  // In a match: /mods in the chat, or /gun <id>. Every setting is explained in mod\\tools\\botassist\\mods\\README.md\n" +
                    "  // (the launcher's folder). This file is read again at each map; new models or sounds, when you press Play.\n" +
                    string.Join(",\n", new[] { ("weapons", weapons), ("characters", characters) }.Where(x => x.Item2.Count > 0)
                        .Select(x => "  \"" + x.Item1 + "\": [\n" + string.Join(",\n", x.Item2) + "\n  ]"))) + "\n}\n").Replace("\n", "\r\n"), new UTF8Encoding(false));
                string dir;
                lock (Gate)
                {
                    dir = FreeFolder(game, name);
                    Directory.Move(part, dir);
                    try { File.Delete(StampFile(game)); } catch { }
                }
                log("Mod made from a Counter-Strike 1.6 skin: " + Path.GetFileName(dir) + " (" + (replace ? swaps.Count + " files in place of the game's" : weapons.Count + (paint ? " paints, " : " weapons, ") + characters.Count + " characters") + ").");
                return All(game).FirstOrDefault(m => m.Folder.Equals(dir, StringComparison.OrdinalIgnoreCase));
            }
            finally
            {
                try { if (Directory.Exists(part)) Directory.Delete(part, true); } catch { }
            }
        }

        // the files of a skin under names of their own, each with the game's file it's shown in place of: lines of "replace"
        static List<string> ReplaceFiles(List<SkinFile> files, string to, string modName, Logger log)
        {
            if (files.Count > 20000 || files.Sum(f => f.Size) > 2L << 30)
                throw new Exception(Lang.T("The file holds too much for a mod."));
            var lines = new List<string>();
            var done = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            var twice = new List<string>();
            var slug = Slug(modName, new HashSet<string>());
            long total = 0;
            foreach (var f in files.Where(f => f.Size <= MaxSkinFile).OrderBy(f => f.Path, StringComparer.OrdinalIgnoreCase))
            {
                // where the game has it: from its "models", "sound"... on; a weapon's or a player's model alone, in models
                var at = Regex.Match(f.Path, @"(?:^|/)((?:models|sound|sprites|gfx)/.+)$", RegexOptions.IgnoreCase);
                var key = at.Success ? at.Groups[1].Value : IsPlayer(f) ? "models/player/" + string.Join("/", f.Path.Split('/').Reverse().Take(2).Reverse()) :
                    Regex.IsMatch(f.Name, @"^[vpw]_\w+\.mdl$", RegexOptions.IgnoreCase) ? "models/" + f.Name : null;
                if (key == null)
                    continue;
                key = key.ToLowerInvariant();
                var slash = key.IndexOf('/');
                var own = key.Substring(0, slash) + "/mods/" + slug + key.Substring(slash);
                if (!SwapFile(key, own))
                    continue;
                if (!done.Add(key))
                {
                    if (key.EndsWith(".mdl"))
                        twice.Add(f.Path);
                    continue;
                }
                var bytes = f.Read();
                if ((total += bytes.Length) > 2L << 30)
                    throw new Exception(Lang.T("The file holds too much for a mod."));
                if (key.EndsWith(".mdl") && (bytes.Length < 244 || Encoding.ASCII.GetString(bytes, 0, 2) != "ID" || BitConverter.ToInt32(bytes, 4) != 10))
                {
                    log(f.Path + " isn't a model of Counter-Strike 1.6.");
                    done.Remove(key);
                    continue;
                }
                var file = Path.Combine(to, own.Replace('/', Path.DirectorySeparatorChar));
                Directory.CreateDirectory(Path.GetDirectoryName(file));
                File.WriteAllBytes(file, bytes);
                lines.Add("    " + MiniJson.Serialize(key) + ": " + MiniJson.Serialize(own));
            }
            if (twice.Count > 0)
                log("Left out, another model here replaces the same one: " + string.Join(", ", twice));
            return lines;
        }

        static List<string> ImportFiles(List<SkinFile> files, string to, string modName, string game, Logger log, List<string> characters, bool paint)
        {
            if (files.Count > 20000 || files.Sum(f => f.Size) > 2L << 30)
                throw new Exception(Lang.T("The file holds too much for a mod."));
            files = files.Where(f => f.Size <= MaxSkinFile).ToList();
            var views = files.Where(f => CarrierOf(f.Name) != null).OrderBy(f => f.Path, StringComparer.OrdinalIgnoreCase).ToList();
            // the ids of the other mods' weapons are theirs
            var taken = new HashSet<string>(All(game).SelectMany(m => new[] { "weapons", "characters", "accessories", "pets", "zombies", "enemies", "paints" }.SelectMany(k =>
                m.Json.TryGetValue(k, out var w) && w is System.Collections.IEnumerable l && !(w is string)
                ? l.OfType<Dictionary<string, object>>().Select(x => BareId(Str(x, "id", 60))) : new string[0])), StringComparer.OrdinalIgnoreCase);
            var made = new List<string>();
            long total = 0;
            foreach (var v in views)
            {
                var carrier = CarrierOf(v.Name);
                var title = views.Count == 1 ? modName : TitleOf(v, views) ?? modName + " " + carrier.Name.ToUpperInvariant();
                var id = ModId(Slug(title, taken));
                // what is this weapon's: the files next to its model, and the sounds of the folder its "models" is in
                var root = Regex.Replace(v.Dir, @"(^|/)models/(.*/)?$", "$1", RegexOptions.IgnoreCase);
                var sounds = new Dictionary<string, SkinFile>(StringComparer.OrdinalIgnoreCase);
                foreach (var f in files.Where(f => f.Path.StartsWith(root, StringComparison.OrdinalIgnoreCase) && f.Name.EndsWith(".wav", StringComparison.OrdinalIgnoreCase)))
                {
                    var rel = f.Path.Substring(root.Length);
                    if (rel.StartsWith("sound/", StringComparison.OrdinalIgnoreCase))
                        sounds[rel.Substring(6)] = f;
                }
                var written = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                void Write(string path, byte[] bytes)
                {
                    if ((total += bytes.Length) > 2L << 30)
                        throw new Exception(Lang.T("The file holds too much for a mod."));
                    var file = Path.Combine(to, path.Replace('/', Path.DirectorySeparatorChar));
                    Directory.CreateDirectory(Path.GetDirectoryName(file));
                    File.WriteAllBytes(file, bytes);
                }
                // a sound of the skin under its new name (null: it isn't in the skin, the game's is used)
                string Sound(string old)
                {
                    old = old.Replace('\\', '/').TrimStart('/');
                    if (written.TryGetValue(old, out var done))
                        return done;
                    if (!sounds.TryGetValue(old, out var f))
                        return null;
                    var bytes = f.Read();
                    if (bytes.Length < 44 || Encoding.ASCII.GetString(bytes, 0, 4) != "RIFF")
                        return null;
                    var head = "weapons/mods/" + id + "/";
                    var stem = Regex.Replace(Path.GetFileNameWithoutExtension(f.Name).ToLowerInvariant(), "[^a-z0-9_-]+", "_");
                    var was = v.Name.Substring(2, v.Name.Length - 6).ToLowerInvariant(); // ("ak47-1" of the AK-105: "ak105-1")
                    if (carrier.Name != "knife" && carrier.Name != "hegrenade" && stem.StartsWith(was, StringComparison.Ordinal))
                        stem = id + stem.Substring(was.Length);
                    stem = stem.Substring(0, Math.Min(stem.Length, 56 - head.Length));
                    var at = head + stem + ".wav";
                    for (int i = 2; written.ContainsValue(at); i++)
                        at = head + stem + i + ".wav";
                    Write("sound/" + at, bytes);
                    return written[old] = at;
                }
                byte[] Model(SkinFile f)
                {
                    var b = f.Read();
                    RenameSounds(b, Sound);
                    return b;
                }
                try
                {
                    var view = "models/mods/" + id + "/v_" + id + ".mdl";
                    Write(view, Model(v));
                    string player = null, world = null;
                    foreach (var f in files.Where(f => f.Dir.Equals(v.Dir, StringComparison.OrdinalIgnoreCase)))
                    {
                        var m = Regex.Match(f.Name, @"^([vpw])_" + Regex.Escape(v.Name.Substring(2, v.Name.Length - 6)) + @"(t?)\.mdl$", RegexOptions.IgnoreCase);
                        if (!m.Success || f == v || (m.Groups[1].Value.ToLowerInvariant() == "w" && (carrier.Name == "knife" || carrier.Name == "hegrenade")))
                            continue;
                        bool textures = m.Groups[2].Length > 0; // ("v_ak47T.mdl": the model's textures apart)
                        var path = "models/mods/" + id + "/" + m.Groups[1].Value.ToLowerInvariant() + "_" + id + (textures ? "T" : "") + ".mdl";
                        Write(path, textures ? f.Read() : Model(f));
                        if (textures)
                            continue;
                        if (m.Groups[1].Value.ToLowerInvariant() == "w")
                            world = path;
                        else
                            player = path;
                    }
                    string Thrown() // a grenade's: what flies
                    {
                        var f = files.FirstOrDefault(x => x.Dir.Equals(v.Dir, StringComparison.OrdinalIgnoreCase) && x.Name.Equals("w_" + v.Name.Substring(2), StringComparison.OrdinalIgnoreCase));
                        if (f == null)
                            return "models/w_hegrenade.mdl";
                        var path = "models/mods/" + id + "/w_" + id + ".mdl";
                        Write(path, Model(f));
                        return path;
                    }
                    string[] Shots(string names) => Words(names).Select(n => Sound("weapons/" + n + ".wav")).Where(n => n != null).ToArray();
                    made.Add(paint ? PaintJson(id, title, carrier.Name, view, player, world) : carrier.Name == "knife" ? KnifeJson(id, title, view, player, Sound) :
                        carrier.Name == "hegrenade" ? GrenadeJson(id, title, view, player, Thrown()) :
                        GunJson(id, title, carrier.Name, view, player, world, Shots(carrier.Shots), Shots(carrier.Quiet)));
                }
                catch (Exception ex) when (!(ex is IOException) && views.Count > 1)
                {
                    log(title + ": " + ex.Message);
                }
            }
            var players = files.Where(IsPlayer).OrderBy(f => f.Path, StringComparer.OrdinalIgnoreCase).ToList();
            foreach (var f in players)
            {
                var was = f.Name.Substring(0, f.Name.Length - 4);
                var title = views.Count == 0 && players.Count == 1 ? modName : modName + " " + was.ToUpperInvariant();
                var bytes = f.Read();
                if (bytes.Length < 244 || Encoding.ASCII.GetString(bytes, 0, 4) != "IDST" || BitConverter.ToInt32(bytes, 4) != 10 || BitConverter.ToInt32(bytes, 164) < 100)
                {
                    log(title + ": " + f.Name + " isn't a player model of Counter-Strike 1.6.");
                    continue;
                }
                var id = ModId(Slug(title, taken));
                var dir = Path.Combine(to, "models", "player", id);
                Directory.CreateDirectory(dir);
                File.WriteAllBytes(Path.Combine(dir, id + ".mdl"), bytes);
                var textures = files.FirstOrDefault(t => t.Dir.Equals(f.Dir, StringComparison.OrdinalIgnoreCase) && t.Name.Equals(was + "T.mdl", StringComparison.OrdinalIgnoreCase));
                if (textures != null)
                    File.WriteAllBytes(Path.Combine(dir, id + "T.mdl"), textures.Read());
                total += bytes.Length;
                characters.Add("    { \"id\": \"" + id + "\", \"name\": " + MiniJson.Serialize(title) + ", \"model\": \"models/player/" + id + "/" + id + ".mdl\" }");
            }
            if (views.Count + players.Count > 0)
                foreach (var f in files.Where(f => f.Name.EndsWith(".txt", StringComparison.OrdinalIgnoreCase) && f.Size < 65536).Take(5)) // what its author says of it
                    File.WriteAllBytes(Path.Combine(to, Regex.Replace(Path.GetFileNameWithoutExtension(f.Name), @"[^A-Za-z0-9 _\-]", "").Trim() + " (skin).txt"), f.Read());
            var other = files.Where(f => Regex.IsMatch(f.Name, @"^v_\w+\.mdl$", RegexOptions.IgnoreCase) && CarrierOf(f.Name) == null &&
                !f.Name.EndsWith("T.mdl", StringComparison.Ordinal)).Select(f => f.Name).Distinct().ToList();
            if (other.Count > 0)
                log("Left out, no mod weapon can be one of these: " + string.Join(", ", other));
            return made;
        }

        // a pack with a folder for each weapon: "BTB Weapon 4.1 CT - FAMAS (M16A4)" -> "M16A4"
        static string TitleOf(SkinFile v, List<SkinFile> views)
        {
            var dirs = Regex.Replace(v.Dir, @"(^|/)models/(.*/)?$", "$1", RegexOptions.IgnoreCase).Split('/').Where(d => d.Length > 0 &&
                !Regex.IsMatch(d, @"^(cstrike(_\w+)?|valve|czero|addons?)$", RegexOptions.IgnoreCase)).ToList();
            if (dirs.Count == 0 || views.Count(o => o.Dir == v.Dir) > 1)
                return null;
            var n = dirs.Last();
            var inside = Regex.Match(n, @"\(([^()]{2,})\)\s*$");
            n = Regex.Replace(inside.Success ? inside.Groups[1].Value : n, @"[_\s]+", " ").Trim();
            return n.Length > 40 ? n.Substring(0, 40).Trim() : n;
        }

        static string PaintJson(string id, string name, string weapon, string view, string player, string world) =>
            "    {\n      \"id\": \"" + id + "\",\n      \"name\": " + MiniJson.Serialize(name) + ",\n" +
            "      \"weapon\": \"" + weapon + "\",        // the game's weapon it goes on. Its models need the same animations, in the same order\n" +
            "      \"viewModel\": \"" + view + "\"" + (player != null ? ",\n      \"playerModel\": \"" + player + "\"" : "") + (world != null ? ",\n      \"worldModel\": \"" + world + "\"" : "") + "\n    }";

        static string GunJson(string id, string name, string carrier, string view, string player, string world, string[] shots, string[] quiet)
        {
            var b = new StringBuilder("    {\n");
            b.Append("      \"id\": \"" + id + "\",\n      \"name\": " + MiniJson.Serialize(name) + ",\n");
            b.Append("      \"carrier\": \"" + carrier + "\",       // the game's gun it works like: its price, animations and ammunition. That one stays as it is\n");
            b.Append("      \"viewModel\": \"" + view + "\",\n");
            if (player != null)
                b.Append("      \"playerModel\": \"" + player + "\",\n");
            if (world != null)
                b.Append("      \"worldModel\": \"" + world + "\",\n");
            if (shots.Length > 0)
                b.Append("      \"fireSounds\": " + List(shots) + ",\n");
            if (quiet.Length > 0)
                b.Append("      \"silencedSounds\": " + List(quiet) + ",\n");
            b.Append("      \"gun\": {\n" +
                "        \"damage\": 1.0,          // times the " + carrier + "'s\n" +
                "        \"zombieDamage\": 1.0,    // and times this against zombies\n" +
                "        \"rate\": 1.0,            // 1.2: 20% more shots a second\n" +
                "        \"recoil\": 1.0,          // 0.5: half the kick\n" +
                "        \"magazine\": 0           // bullets (0: the " + carrier + "'s)\n" +
                "      },\n      \"script\": []            // what else it does: see \"Scripts\" in the README\n    }");
            return b.ToString();
        }

        // the numbers of the game's HE grenade, more or less
        static string GrenadeJson(string id, string name, string view, string player, string thrown) =>
            "    {\n      \"id\": \"" + id + "\",\n      \"name\": " + MiniJson.Serialize(name) + ",\n      \"carrier\": \"hegrenade\",\n      \"viewModel\": \"" + view + "\",\n" +
            (player != null ? "      \"playerModel\": \"" + player + "\",\n" : "") +
            "      \"shot\": {                 // what flies, and what it does: see \"Shots\" in the README (\"split\" makes a cluster grenade)\n" +
            "        \"type\": \"projectile\", \"model\": \"" + thrown + "\",\n" +
            "        \"damage\": 100, \"radius\": 200, \"gravity\": 0.8, \"bounce\": 0.45, \"fuse\": 1.5, \"spin\": 400,\n" +
            "        \"bounceSounds\": [\"weapons/he_bounce-1.wav\"]\n      }\n    }";

        // the classic knife's moves (its animations by number: 1-2 and 6-7 slashes, 4 stab, 5 a stab that misses, 3 draw) and numbers
        static string KnifeJson(string id, string name, string view, string player, Func<string, string> sound)
        {
            string S(string n) => sound("weapons/" + n) ?? "weapons/" + n;
            var hits = List(new[] { S("knife_hit1.wav"), S("knife_hit2.wav"), S("knife_hit3.wav"), S("knife_hit4.wav") });
            var rest = "\"swing\": [], \"miss\": " + List(new[] { S("knife_slash1.wav"), S("knife_slash2.wav") }) + ", \"hitWall\": " + List(new[] { S("knife_hitwall1.wav") });
            return "    {\n      \"id\": \"" + id + "\",\n      \"name\": " + MiniJson.Serialize(name) + ",\n      \"carrier\": \"knife\",\n      \"carrierItem\": 161,\n" +
                "      \"carrierView\": [\"models/v_knife.mdl\", \"models/v_knife_w.mdl\"],\n      \"viewModel\": \"" + view + "\",\n" +
                (player != null ? "      \"playerModel\": \"" + player + "\",\n" : "") +
                "      \"idle\": 0, \"draw\": 3, \"drawTime\": 0.75,\n      \"drawSounds\": " + List(new[] { S("knife_deploy1.wav") }) + ",\n" +
                "      \"primary\": { \"damage\": 20, \"range\": 60, \"spread\": 10, \"rate\": 0.4, \"animations\": [6, 7],\n" +
                "        \"sounds\": { " + rest + ", \"hit\": " + hits + " } },\n" +
                "      \"secondary\": { \"damage\": 65, \"range\": 45, \"spread\": 8, \"rate\": 1.1, \"animations\": [4],\n" +
                "        \"sounds\": { " + rest + ", \"hit\": " + List(new[] { S("knife_stab.wav") }) + " } }\n    }";
        }
    }
}
