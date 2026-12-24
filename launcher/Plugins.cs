using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;

namespace CsnzLauncher
{
    // Server plugins (More > Server plugins): Metamod and AMX Mod X built for this game (mod/amxx, its README says how). Play
    // puts mod/amxx/amxx.zip in <game>\Bin\cstrike\addons, where plugins expect to be. Nothing reads those files until a match
    // of the mode list's "Other" section starts (botassist's other_modes.inl loads them then), or, when the player turns the
    // option on, from the start of the game (-amxx). A mod can't bring plugins (Mods.Allowed): they are programs, and only the
    // player puts them here.
    static class Plugins
    {
        static string Package => Path.Combine(Paths.Mod, "amxx", "amxx.zip");
        public static bool Present => File.Exists(Package);
        public static string Folder(string game) => Path.Combine(game, "Bin", "cstrike", "addons");
        public static string PluginFolder(string game) => Path.Combine(Folder(game), "amxmodx", "plugins");
        // what the last Play put there: "name|sha256" lines, the package's own first
        static string Stamp(string game) => Path.Combine(Folder(game), "csnz-files.txt");

        static string Sum(Stream s)
        {
            using (var sha = SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(s)).Replace("-", "");
        }
        static string Sum(string file)
        {
            using (var f = File.OpenRead(file))
                return Sum(f);
        }

        // the settings a player writes: once changed they are theirs, and a new version leaves them alone
        // (modes.txt is ours: their modes go in a modes-<name>.txt next to it)
        static bool Settings(string name) => !name.Equals("amxmodx/configs/modes.txt", StringComparison.OrdinalIgnoreCase) && (name.StartsWith("amxmodx/configs/", StringComparison.OrdinalIgnoreCase) || name.Equals("metamod/plugins.ini", StringComparison.OrdinalIgnoreCase));

        // before the game starts; the game's parameter, or "" when they are off or can't be used
        public static string Prepare(string game, bool on, Logger log)
        {
            if (!Present)
            {
                if (on)
                    log("Server plugins: this version of the mod doesn't bring them. The game starts without plugins.");
                return "";
            }
            try
            {
                Install(game, log);
                return on ? " -amxx" : "";
            }
            catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException || ex is InvalidDataException)
            {
                log("Server plugins: they couldn't be put in the game's folder (" + ex.Message + "). The game starts without plugins, and without the modes of the \"Other\" section.");
                return "";
            }
        }

        static void Install(string game, Logger log)
        {
            var root = Path.GetFullPath(Folder(game));
            var sum = Sum(Package);
            var before = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            if (File.Exists(Stamp(game)))
                foreach (var l in File.ReadAllLines(Stamp(game)).Select(x => x.Split('|')).Where(x => x.Length == 2))
                    before[l[0]] = l[1];
            var now = new List<string> { "|" + sum };
            int written = 0, kept = 0;
            using (var zip = ZipFile.OpenRead(Package))
            {
                if (before.TryGetValue("", out var last) && last == sum && zip.Entries.All(e => e.Name.Length == 0 || File.Exists(Path.Combine(root, e.FullName))))
                    return; // (nothing new, nothing missing)
                foreach (var e in zip.Entries.Where(e => e.Name.Length > 0))
                {
                    var to = Path.GetFullPath(Path.Combine(root, e.FullName));
                    if (!to.StartsWith(root + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase))
                        throw new InvalidDataException(e.FullName);
                    string ours;
                    using (var s = e.Open())
                        ours = Sum(s);
                    now.Add(e.FullName + "|" + ours);
                    if (File.Exists(to))
                    {
                        var there = Sum(to);
                        if (there == ours)
                            continue;
                        if (Settings(e.FullName) && !(before.TryGetValue(e.FullName, out var given) && given == there))
                        {
                            kept++;
                            continue;
                        }
                    }
                    Directory.CreateDirectory(Path.GetDirectoryName(to));
                    var part = to + ".new"; // (whole or not at all)
                    e.ExtractToFile(part, true);
                    if (File.Exists(to))
                        File.Delete(to);
                    File.Move(part, to);
                    written++;
                }
            }
            Directory.CreateDirectory(Path.Combine(root, "amxmodx", "logs"));
            File.WriteAllLines(Stamp(game), now);
            log("Server plugins: AMX Mod X is ready (" + written + " files" + (kept > 0 ? ", " + kept + " of your own settings kept" : "") + ").");
        }

        public static void Open(string game)
        {
            Directory.CreateDirectory(PluginFolder(game));
            Process.Start("explorer.exe", "\"" + PluginFolder(game) + "\"");
        }
    }
}
