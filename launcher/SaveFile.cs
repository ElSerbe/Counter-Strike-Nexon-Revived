// The player's save as one file (More > Save my profile to a file / Load a profile from a file): everything that is
// the player's and not the mod's, so it can go to another PC or survive deleting the mod's folder without carrying
// the whole folder along. A .csnzsave is a zip:
//   csnzsave.json                     {"csnzsave":1,"mod":"<version>","saved":"<UTC>"}
//   server/UserDatabase.db3[-wal...]  the accounts: inventory, medals, missions, families, settings
//   server/Data/*State.json, BotPresets.json, RoomDefaults.json, SavedBots.json, botnames.txt   bingo, rift, ascended weapons, bot presets, room defaults, bot names
//   server/Data/Studio/...            the Studio maps
//   game/botassist.ini, autoexec.cfg, mapstart.cfg, botassist_nav/studio_*   the game-side settings, the Studio maps' meshes
// Left out on purpose: the server's certificate and CloudIdentity.json (each PC has its own), logs, the database's
// daily backups, launcher.json (paths of this PC).
// Loading keeps what was there first in mod\backup\saves\<date>, and only writes the names listed above.
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;

namespace CsnzLauncher
{
    static class SaveFile
    {
        public const string Extension = ".csnzsave";
        static readonly string[] DataFiles = { "BotPresets.json", "RoomDefaults.json", "SavedBots.json", "botnames.txt" };
        static readonly string[] GameFiles = { "botassist.ini", "autoexec.cfg", "mapstart.cfg", "botassist_view.txt", "botassist_hud.json" };

        static bool IsDatabase(string name) =>
            name.StartsWith("UserDatabase.db3", StringComparison.OrdinalIgnoreCase) && name.IndexOfAny(new[] { '/', '\\' }) < 0;

        // the player's files as (name in the save, file on disk); bin: the game's Bin folder, or null
        static List<KeyValuePair<string, string>> Files(string bin)
        {
            var list = new List<KeyValuePair<string, string>>();
            Action<string, string> add = (name, path) => { if (File.Exists(path)) list.Add(new KeyValuePair<string, string>(name, path)); };
            var server = Paths.ServerBin;
            if (Directory.Exists(server))
                foreach (var f in Directory.GetFiles(server, "UserDatabase.db3*"))
                    add("server/" + Path.GetFileName(f), f);
            var data = Path.Combine(server, "Data");
            if (Directory.Exists(data))
            {
                foreach (var f in Directory.GetFiles(data, "*State.json"))
                    add("server/Data/" + Path.GetFileName(f), f);
                foreach (var n in DataFiles)
                    add("server/Data/" + n, Path.Combine(data, n));
                var studio = Path.Combine(data, "Studio");
                if (Directory.Exists(studio))
                    foreach (var f in Directory.GetFiles(studio, "*", SearchOption.AllDirectories))
                        if (!Path.GetFileName(f).StartsWith("tmpl_") && Path.GetFileName(f) != "templates_local.json" && Path.GetFileName(f) != "templates_nexon.json" && Path.GetFileName(f) != "realmaps.json") // (every PC has or makes the samples)
                            add("server/Data/Studio/" + f.Substring(studio.Length + 1).Replace('\\', '/'), f);
            }
            if (bin != null && Directory.Exists(bin))
            {
                foreach (var n in GameFiles)
                    add("game/" + n, Path.Combine(bin, n));
                var nav = Path.Combine(bin, "botassist_nav");
                if (Directory.Exists(nav))
                    foreach (var f in Directory.GetFiles(nav, "studio_*"))
                        add("game/botassist_nav/" + Path.GetFileName(f), f);
            }
            return list;
        }

        // a name from a save that this launcher writes; anything else in the file is ignored
        static bool Allowed(string name)
        {
            if (name.Contains("..") || name.Contains(":") || name.Contains("\\") || name.StartsWith("/") || name.EndsWith("/"))
                return false;
            if (name.StartsWith("server/Data/Studio/"))
                return true;
            if (name.StartsWith("server/Data/"))
            {
                var n = name.Substring("server/Data/".Length);
                return n.IndexOf('/') < 0 && (n.EndsWith("State.json") || DataFiles.Contains(n));
            }
            if (name.StartsWith("server/"))
                return IsDatabase(name.Substring("server/".Length));
            if (name.StartsWith("game/botassist_nav/"))
            {
                var n = name.Substring("game/botassist_nav/".Length);
                return n.IndexOf('/') < 0 && n.StartsWith("studio_");
            }
            return name.StartsWith("game/") && GameFiles.Contains(name.Substring("game/".Length));
        }

        static string Target(string name, string bin) =>
            name.StartsWith("server/") ? Path.Combine(Paths.ServerBin, name.Substring("server/".Length).Replace('/', '\\'))
            : bin == null ? null : Path.Combine(bin, name.Substring("game/".Length).Replace('/', '\\'));

        public static string DefaultName() => "CSNZ-Revived-profile-" + DateTime.Now.ToString("yyyy-MM-dd") + Extension;

        // writes the save; returns what went in ("12 files, 3.4 MB")
        public static string Export(string file, string bin)
        {
            var files = Files(bin);
            if (!files.Any(f => f.Key == "server/UserDatabase.db3"))
                throw new Exception(Lang.T("There is no profile yet: play once first (the accounts' database doesn't exist)."));
            var tmp = file + ".tmp";
            if (File.Exists(tmp))
                File.Delete(tmp);
            long bytes = 0;
            using (var zip = ZipFile.Open(tmp, ZipArchiveMode.Create))
            {
                var e = zip.CreateEntry("csnzsave.json");
                using (var w = new StreamWriter(e.Open()))
                    w.Write("{\"csnzsave\":1,\"mod\":\"" + (Paths.InstalledVersion()?.ToString() ?? "") + "\",\"saved\":\"" +
                            DateTime.UtcNow.ToString("yyyy-MM-ddTHH:mm:ssZ") + "\"}");
                foreach (var f in files)
                {
                    zip.CreateEntryFromFile(f.Value, f.Key, CompressionLevel.Optimal);
                    bytes += new FileInfo(f.Value).Length;
                }
            }
            if (File.Exists(file))
                File.Delete(file);
            File.Move(tmp, file);
            return files.Count + " files, " + LogCleaner.Size(bytes);
        }

        // what a save holds, for the question before loading it; throws when it isn't one
        public static string Describe(string file)
        {
            ZipArchive zip;
            try { zip = ZipFile.OpenRead(file); }
            catch (InvalidDataException) { throw new Exception(Lang.T("This isn't a profile saved by the launcher.")); }
            using (zip)
            {
                var info = zip.GetEntry("csnzsave.json");
                var db = zip.GetEntry("server/UserDatabase.db3");
                if (info == null || db == null)
                    throw new Exception(Lang.T("This isn't a profile saved by the launcher."));
                string text;
                using (var r = new StreamReader(info.Open()))
                    text = r.ReadToEnd();
                var head = new byte[16];
                using (var s = db.Open())
                    s.Read(head, 0, 16);
                if (System.Text.Encoding.ASCII.GetString(head) != "SQLite format 3\0")
                    throw new Exception(Lang.T("The accounts' database in this file is damaged."));
                Func<string, string> field = k =>
                {
                    int i = text.IndexOf("\"" + k + "\":\"");
                    if (i < 0) return "";
                    i += k.Length + 4;
                    int j = text.IndexOf('"', i);
                    return j < 0 ? "" : text.Substring(i, j - i);
                };
                int maps = zip.Entries.Count(x => x.FullName.StartsWith("server/Data/Studio/resources/") && x.FullName.EndsWith(".vxl"));
                return "saved " + field("saved").Replace("T", " ").Replace("Z", " UTC") + " with version " + field("mod") + ", " + maps + " Studio map(s)";
            }
        }

        // puts a save in place of this PC's profile; what was there goes to mod\backup\saves\<date>. Returns that folder.
        public static string Import(string file, string bin)
        {
            Describe(file);
            var keep = Path.Combine(Paths.Mod, "backup", "saves", DateTime.Now.ToString("yyyy-MM-dd_HH-mm-ss"));
            // this PC's profile out of the way first (moved, so nothing of it mixes with the one coming in)
            foreach (var f in Files(bin))
            {
                var to = Path.Combine(keep, f.Key.Replace('/', '\\'));
                Directory.CreateDirectory(Path.GetDirectoryName(to));
                File.Move(f.Value, to);
            }
            using (var zip = ZipFile.OpenRead(file))
                foreach (var e in zip.Entries)
                {
                    if (!Allowed(e.FullName))
                        continue;
                    var to = Target(e.FullName, bin);
                    if (to == null)
                        continue;
                    Directory.CreateDirectory(Path.GetDirectoryName(to));
                    e.ExtractToFile(to, true);
                }
            return keep;
        }
    }
}
