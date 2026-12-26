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
    // option on, from the start of the game (-amxx). A mod brings plugins as text, and the player is asked before they
    // are compiled and put here (ModPlugins.cs).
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

        static string packageSum;
        public static string PackageSum => packageSum ?? (packageSum = Sum(Package)); // (it only changes with a new version: the launcher starts again)

        static void Install(string game, Logger log)
        {
            var root = Path.GetFullPath(Folder(game));
            var sum = PackageSum;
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

        // ---- a plugin of the player's own: its text (.sma) turned into what the game loads (.amxx), in the plugins folder. The
        // compiler is AMX Mod X's, in the same package; docs/plugins-tutorial.md is the tutorial
        public const string Tutorial = "https://github.com/ElSerbe/Counter-Strike-Nexon-Revived/blob/main/docs/plugins-tutorial.md";
        public static string SourceFolder(string game) => Path.Combine(Folder(game), "amxmodx", "scripting");
        static string Configs(string game) => Path.Combine(Folder(game), "amxmodx", "configs");

        // what the compiler says about it, line by line; "" when there is nothing wrong
        // "into": the file to make, instead of the one of its name in the plugins folder; "also": where its own includes are
        public static bool Compile(string game, string sma, Logger log, out string says, string into = null, string also = null)
        {
            says = "";
            Prepare(game, false, log);
            var folder = SourceFolder(game);
            var compiler = Path.Combine(folder, "amxxpc.exe");
            if (!File.Exists(compiler))
            {
                says = "The compiler isn't in the game's folder: " + compiler;
                return false;
            }
            Directory.CreateDirectory(PluginFolder(game));
            string name = Path.GetFileNameWithoutExtension(sma), to = into ?? Path.Combine(PluginFolder(game), name + ".amxx"), made = Path.Combine(folder, name + ".amxx");
            File.Delete(made);
            // (beside its text, so that what it includes from its own folder is found)
            var start = new ProcessStartInfo(compiler, "\"" + Path.GetFileName(sma) + "\" \"-i" + Path.Combine(folder, "include") + "\"" + (also == null ? "" : " \"-i" + also + "\"") + " \"-o" + made + "\"")
            { WorkingDirectory = Path.GetDirectoryName(Path.GetFullPath(sma)), UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true };
            string text;
            using (var p = Process.Start(start))
            {
                p.ErrorDataReceived += (o, e) => { };
                p.BeginErrorReadLine();
                text = p.StandardOutput.ReadToEnd();
                if (!p.WaitForExit(60000))
                {
                    p.Kill();
                    says = "The compiler didn't end.";
                    return false;
                }
            }
            says = string.Join("\n", text.Split('\n').Select(l => l.Trim()).Where(l => l.Contains(" error ") || l.Contains(" warning ") || l.Contains("fatal "))
                .Select(l => l.Replace(Path.GetFullPath(sma), Path.GetFileName(sma)).Replace(Path.GetFullPath(sma).Replace('\\', '/'), Path.GetFileName(sma))));
            if (!File.Exists(made))
            {
                if (says.Length == 0)
                    says = text.Trim();
                return false;
            }
            if (File.Exists(to))
                File.Delete(to);
            File.Move(made, to);
            log(string.Format("Server plugins: {0} compiled.", name + ".amxx"));
            return true;
        }

        // what it asks AMX Mod X and its modules for: the names in the table of natives of the compiled file (its sections are packed
        // with zlib; the program's head says where the table is)
        public static List<string> Natives(string amxx)
        {
            var b = File.ReadAllBytes(amxx);
            if (b.Length < 24 || BitConverter.ToUInt32(b, 0) != 0x414D5858 || b[6] < 1)
                throw new InvalidDataException(Path.GetFileName(amxx));
            int at = (int)BitConverter.ToUInt32(b, 20), packed = (int)BitConverter.ToUInt32(b, 8);
            byte[] p;
            using (var from = new DeflateStream(new MemoryStream(b, at + 2, packed - 2), CompressionMode.Decompress))
            using (var to = new MemoryStream())
            {
                from.CopyTo(to);
                p = to.ToArray();
            }
            int each = BitConverter.ToInt16(p, 10), first = BitConverter.ToInt32(p, 36), end = BitConverter.ToInt32(p, 40);
            var all = new List<string>();
            for (int i = first; each >= 8 && i + each <= end && i + each <= p.Length; i += each)
            {
                int n = BitConverter.ToInt32(p, i + 4), m = n;
                while (m > 0 && m < p.Length && p[m] != 0)
                    m++;
                if (n > 0 && n < p.Length)
                    all.Add(System.Text.Encoding.ASCII.GetString(p, n, m - n));
            }
            return all;
        }

        // the mode of the "Other" section it is, by the lines of configs\modes*.txt; null: none
        public static string ModeOf(string game, string name)
        {
            if (Directory.Exists(Configs(game)))
                foreach (var f in Directory.GetFiles(Configs(game), "modes*.txt"))
                    foreach (var part in File.ReadAllLines(f).Where(l => !l.TrimStart().StartsWith(";")).Select(l => l.Split('|')))
                        if (part.Length > 2 && part[0].Trim().Equals(name, StringComparison.OrdinalIgnoreCase))
                            return part[2].Trim();
            return null;
        }

        static string Inis(string game) => Path.Combine(Configs(game), "plugins.ini");
        static string FirstWord(string line) => line.Split(';')[0].Trim().Split(' ', '\t')[0];
        public static bool InEveryMatch(string game, string name) =>
            File.Exists(Inis(game)) && File.ReadAllLines(Inis(game)).Any(l => FirstWord(l).Equals(name + ".amxx", StringComparison.OrdinalIgnoreCase));
        public static void AddToEveryMatch(string game, string name)
        {
            if (InEveryMatch(game, name))
                return;
            var before = File.Exists(Inis(game)) ? File.ReadAllText(Inis(game)) : "";
            File.WriteAllText(Inis(game), before + (before.Length == 0 || before.EndsWith("\n") ? "" : "\r\n") + name + ".amxx\r\n");
        }

        public static void Open(string game)
        {
            Directory.CreateDirectory(PluginFolder(game));
            Process.Start("explorer.exe", "\"" + PluginFolder(game) + "\"");
        }
    }
}
