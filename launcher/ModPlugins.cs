using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace CsnzLauncher
{
    // Plugins inside mods (GameBanana's "Plugins and Modes"): <mod>\plugins\x.sma, the text of an AMX Mod X plugin, never the
    // compiled file: those of Counter-Strike 1.6 don't work in this game, and a text can be read before running it. In mod.json,
    //   "plugins": [ { "file": "plugins/x.sma", "name": "...", "description": "...", "base": 2, "picture": 32, "maps": "surf_*" } ]
    // with "base" it's a mode of the "Other" section over that mode of the game; without it, it runs in every match the player hosts
    // (with More > Server plugins on). One that isn't in mod.json runs in every match.
    // A plugin is somebody else's program, so the player is asked once for each mod (and again when a downloaded one changes), told
    // what it does besides playing: the natives it asks AMX Mod X for say it. What plugins can't do at all is in AMX Mod X itself
    // (mod/amxx: files out of the game's folder, anything that can be run). Here: the Internet isn't for the plugins of mods.
    // Play leaves in the game's folder those of the mods that are on (Give), under names of ours, and takes away the rest.
    static class ModPlugins
    {
        public class Item
        {
            public string File = "", Name = "", About = "", Maps = "", Id = "", Says = "", Made; // Made: the compiled one, null: it can't be
            public int Base = -1, Picture = -1;
            public bool Mode => Base >= 0;
            public List<string> Natives = new List<string>();
        }

        static string Folder(Mods.Mod m) => Path.Combine(m.Folder, "plugins");
        static string Text(Dictionary<string, object> d, string key, int max) =>
            d.TryGetValue(key, out var v) && v is string s ? Regex.Replace(s, @"[\p{C}\s|]+", " ").Trim() is string t && t.Length > max ? t.Substring(0, max) : Regex.Replace(s, @"[\p{C}\s|]+", " ").Trim() : "";
        static int Number(Dictionary<string, object> d, string key) => d.TryGetValue(key, out var v) && v != null && !(v is bool) &&
            double.TryParse(Convert.ToString(v, System.Globalization.CultureInfo.InvariantCulture), System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out var n) ? (int)Math.Max(-1, Math.Min(999, n)) : -1;

        static string Hash(string text)
        {
            using (var sha = SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(Encoding.UTF8.GetBytes(text))).Replace("-", "").ToLowerInvariant();
        }

        public static List<Item> Of(Mods.Mod m)
        {
            var all = new List<Item>();
            if (!Directory.Exists(Folder(m)))
                return all;
            var texts = Directory.GetFiles(Folder(m), "*.sma").OrderBy(f => f, StringComparer.OrdinalIgnoreCase).Take(20).ToList();
            var said = m.Json.TryGetValue("plugins", out var p) && p is IEnumerable l && !(p is string) ? l.OfType<Dictionary<string, object>>().ToList() : new List<Dictionary<string, object>>();
            foreach (var f in texts)
            {
                var name = Path.GetFileNameWithoutExtension(f);
                var d = said.FirstOrDefault(x => Path.GetFileName(Text(x, "file", 200).Replace('/', '\\')).Equals(Path.GetFileName(f), StringComparison.OrdinalIgnoreCase)) ?? new Dictionary<string, object>();
                // (letters, digits and "_", 40 at most: what the game's side takes; the same one on every PC)
                var tidy = Regex.Replace(name.ToLowerInvariant(), "[^a-z0-9_]+", "_");
                all.Add(new Item
                {
                    File = f, Name = Text(d, "name", 40) is string n && n.Length > 0 ? n : name, About = Text(d, "description", 150), Maps = Text(d, "maps", 300),
                    Base = Number(d, "base"), Picture = Number(d, "picture"),
                    Id = "mod_" + Hash(Path.GetFileName(m.Folder).TrimStart('_').ToLowerInvariant() + "/" + name.ToLowerInvariant()).Substring(0, 6) + "_" + (tidy.Length > 28 ? tidy.Substring(0, 28) : tidy),
                });
            }
            return all;
        }

        // everything the compiler reads of the mod, and what mod.json says of its plugins
        static string Sum(Mods.Mod m)
        {
            var s = new StringBuilder();
            foreach (var f in Directory.GetFiles(Folder(m), "*", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.OrdinalIgnoreCase))
                using (var sha = SHA256.Create())
                using (var from = File.OpenRead(f))
                    s.Append(f.Substring(m.Folder.Length).ToLowerInvariant()).Append(':').Append(Convert.ToBase64String(sha.ComputeHash(from))).Append('\n');
            return Hash(s.ToString());
        }

        // ---- what the player said, in the launcher's settings: "folder|when it was made|what it had|yes or no", a line for each mod.
        // One of the player's own (not downloaded) stays allowed when it changes: they are writing it
        static string Key(Mods.Mod m) => Path.GetFileName(m.Folder).TrimStart('_') + "|" + Directory.GetCreationTimeUtc(m.Folder).Ticks;
        static bool? Said(Settings s, Mods.Mod m)
        {
            foreach (var l in (s.PluginsAllowed ?? "").Split('\n').Select(x => x.Trim().Split('|')).Where(x => x.Length == 4))
                if (l[0] + "|" + l[1] == Key(m))
                    return l[3] == "yes" && (l[2] == Sum(m) || !Catalog.Downloaded(m)) ? true : l[3] == "no" && l[2] == Sum(m) ? (bool?)false : null;
            return null;
        }
        public static bool Allowed(Settings s, Mods.Mod m) => Said(s, m) == true;
        static void Say(Settings s, Mods.Mod m, bool yes)
        {
            var rest = (s.PluginsAllowed ?? "").Split('\n').Select(x => x.Trim()).Where(x => x.Length > 0 && !x.StartsWith(Key(m) + "|")).ToList();
            rest.Add(Key(m) + "|" + Sum(m) + "|" + (yes ? "yes" : "no"));
            s.PluginsAllowed = string.Join("\n", rest.Skip(Math.Max(0, rest.Count - 200)));
            s.Save();
        }

        // ---- compiled, in a folder of the launcher's until Play takes them
        static string Built(string game) => Path.Combine(Plugins.Folder(game), "amxmodx", "data", "mods");
        public static void Compile(string game, Mods.Mod m, List<Item> all, Logger log)
        {
            Directory.CreateDirectory(Built(game));
            string sum = null;
            foreach (var i in all)
            {
                var to = Path.Combine(Built(game), i.Id + ".amxx");
                var note = to + ".txt"; // of what it was made, and what the compiler said
                sum = sum ?? Sum(m) + " " + Plugins.PackageSum;
                if (File.Exists(to) && File.Exists(note) && File.ReadAllText(note) is string before && before.StartsWith(sum + "\n"))
                    i.Says = before.Substring(sum.Length + 1);
                else
                {
                    File.Delete(note);
                    if (!Plugins.Compile(game, i.File, log, out i.Says, to, Folder(m)))
                    {
                        File.Delete(to);
                        continue;
                    }
                    File.WriteAllText(note, sum + "\n" + i.Says);
                }
                i.Natives = Plugins.Natives(to);
                i.Made = to;
                if (i.Natives.FirstOrDefault(n => n.StartsWith("socket_", StringComparison.OrdinalIgnoreCase)) != null)
                {
                    i.Made = null;
                    i.Says = Lang.T("It talks to other computers over the Internet. The launcher doesn't take that from a mod: whoever trusts it can compile it by hand (More > Compile a plugin).");
                }
            }
        }

        // besides playing: by the natives it uses
        static readonly (string Text, string Natives)[] Besides =
        {
            ("it gives orders to your game's console", "server_cmd|server_exec"),
            ("it sends orders to the games of the players in the match", "client_cmd|amxclient_cmd|query_client_cvar"),
            ("it reads or keeps files in the game's cstrike folder", @"fopen|write_file|read_file|delete_file|rename_file|mkdir|rmdir|open_dir|copy_file|LoadFileForMe|json_serial_to_file|json_parse|nvault_\w+|SQL_\w+|dbi_\w+|log_to_file"),
            ("it reads who the players are (their Steam numbers and addresses)", "get_user_authid|get_user_ip"),
            ("it decides who is an administrator", @"set_user_flags|remove_user_flags|admins_push|admins_flush|get_user_password"),
            ("it writes straight into the game's memory: a mistake there closes the game", @"set_pdata_\w+|set_ent_data\w*|set_gamerules_\w+|OrpheuMemorySet\w*"),
        };
        static List<string> Does(IEnumerable<Item> all)
        {
            var used = new HashSet<string>(all.SelectMany(i => i.Natives), StringComparer.OrdinalIgnoreCase);
            return Besides.Where(b => used.Any(n => Regex.IsMatch(n, "^(" + b.Natives + ")$", RegexOptions.IgnoreCase))).Select(b => Lang.T(b.Text)).ToList();
        }

        // asks about the plugins of a mod, when it has some and nobody has said yet (again: even if they had). True: they can run
        public static bool Ask(IWin32Window owner, string game, Mods.Mod m, Settings settings, Logger log, bool again = false)
        {
            try
            {
                var all = Of(m);
                if (all.Count == 0 || !Plugins.Present)
                    return false;
                if (!again && Said(settings, m) is bool before)
                    return before;
                Plugins.Prepare(game, false, log);
                Compile(game, m, all, log);
                var bad = all.Where(i => i.Made == null).ToList();
                var good = all.Where(i => i.Made != null).ToList();
                string Clean(string s) => s.Length > 600 ? s.Substring(0, 600) + "..." : s;
                var wrong = string.Join("\n\n", bad.Take(3).Select(i => Path.GetFileName(i.File) + "\n" + Clean(i.Says)));
                foreach (var i in bad)
                    log("Mod " + m.Name + ": the plugin " + Path.GetFileName(i.File) + " can't be used. " + Clean(i.Says).Replace("\n", " / "));
                if (good.Count == 0)
                {
                    DarkBox.Show(owner, Lang.T("Its plugins can't be used in this game:") + "\n\n" + wrong, m.Name, MessageBoxButtons.OK, MessageBoxIcon.Warning);
                    Say(settings, m, false);
                    return false;
                }
                var does = Does(good);
                bool everywhere = good.Any(i => !i.Mode);
                var yes = DarkBox.Show(owner, Lang.T("This mod has plugins: programs that run in the matches you host. Whoever joins needs nothing.") + "\n\n" +
                    string.Join("\n", good.Take(8).Select(i => "•  " + i.Name + "  (" + (i.Mode ? Lang.T("a mode of the \"Other\" section") : Lang.T("in every match you host")) + ")")) +
                    (does.Count > 0 ? "\n\n" + Lang.T("Besides playing:") + "\n" + string.Join("\n", does.Select(d => "•  " + d)) : "") +
                    (bad.Count > 0 ? "\n\n" + Lang.T("Left out, they can't be used:") + "\n" + wrong : "") +
                    "\n\n" + Lang.T("They were written by the mod's author, not by us, and nobody has checked them. Allow them only if you trust who made them.") +
                    (everywhere && !settings.PluginsOn ? " " + Lang.T("Server plugins is turned on with them.") : ""),
                    m.Name, MessageBoxButtons.YesNo, MessageBoxIcon.Question, new[] { Lang.T("Allow"), Lang.T("Don't allow") }) == DialogResult.Yes;
                Say(settings, m, yes);
                if (yes && everywhere && !settings.PluginsOn)
                {
                    settings.PluginsOn = true;
                    settings.Save();
                }
                log("Mod " + m.Name + ": its plugins " + (yes ? "are allowed." : "aren't allowed: the rest of the mod works without them."));
                return yes;
            }
            catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException || ex is InvalidDataException || ex is System.ComponentModel.Win32Exception)
            {
                log("Mod " + m.Name + ": its plugins couldn't be read (" + ex.Message + ").");
                return false;
            }
        }

        // before Play: about the mods that are on and haven't been asked about (put there by hand, or updated by themselves)
        public static void AskAll(IWin32Window owner, string game, Settings settings, Logger log)
        {
            if (Plugins.Present)
                foreach (var m in Mods.All(game).Where(m => m.On && Of(m).Count > 0))
                    Ask(owner, game, m, settings, log);
        }

        // ---- Play: the allowed ones into the game's folder. After Plugins.Prepare
        static string List(string game) => Path.Combine(Plugins.Folder(game), "csnz-mods.txt"); // what the last Play put there
        public static void Give(string game, Settings settings, Logger log)
        {
            if (!Plugins.Present)
                return;
            try
            {
                string amxx = Path.Combine(Plugins.Folder(game), "amxmodx"), configs = Path.Combine(amxx, "configs");
                var now = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                var before = File.Exists(List(game)) ? File.ReadAllLines(List(game)).Where(l => Regex.IsMatch(l, @"\A(plugins\\mod_[a-z0-9_]+\.amxx|data\\lang\\[A-Za-z0-9_.-]+\.txt)\z")).ToList() : new List<string>();
                var modes = new List<string>();
                var always = new List<string>();
                foreach (var m in Mods.All(game).Where(m => m.On))
                {
                    var all = Of(m);
                    if (all.Count == 0)
                        continue;
                    if (!Allowed(settings, m))
                    {
                        log("Mod " + m.Name + ": its plugins aren't allowed, they don't run.");
                        continue;
                    }
                    Compile(game, m, all, log);
                    foreach (var i in all)
                    {
                        if (i.Made == null)
                        {
                            log("Mod " + m.Name + ": the plugin " + Path.GetFileName(i.File) + " can't be used. " + i.Says.Replace("\n", " / "));
                            continue;
                        }
                        Put(i.Made, amxx, "plugins\\" + i.Id + ".amxx", now);
                        if (i.Mode)
                            modes.Add(i.Id + " | " + i.Base + " | " + i.Name + " | " + (i.About.Length > 0 ? i.About : "A mode of the mod " + m.Name.Replace("|", " ") + ".") + " | " + (i.Picture >= 0 ? i.Picture : i.Base) +
                                (i.Maps.Length > 0 ? " | " + i.Maps : ""));
                        else if (settings.PluginsOn)
                            always.Add(i.Id + ".amxx");
                    }
                    var lang = Path.Combine(Folder(m), "lang"); // (its texts in the players' languages; never over one that isn't a mod's)
                    if (Directory.Exists(lang))
                        foreach (var f in Directory.GetFiles(lang, "*.txt").Where(f => Regex.IsMatch(Path.GetFileName(f), @"\A[A-Za-z0-9_.-]+\z")))
                        {
                            var rel = "data\\lang\\" + Path.GetFileName(f);
                            if (!now.Contains(rel) && (!File.Exists(Path.Combine(amxx, rel)) || before.Contains(rel, StringComparer.OrdinalIgnoreCase)))
                                Put(f, amxx, rel, now);
                        }
                }
                foreach (var old in before.Where(b => !now.Contains(b)))
                    File.Delete(Path.Combine(amxx, old));
                Write(Path.Combine(configs, "modes-mods.txt"), "; the modes of the mods that are on. The launcher writes this file with each Play\r\n", modes);
                Write(Path.Combine(configs, "plugins-mods.ini"), "; the plugins of the mods that are on. The launcher writes this file with each Play\r\n", always);
                if (now.Count > 0)
                    File.WriteAllLines(List(game), now);
                else
                    File.Delete(List(game));
                if (modes.Count + always.Count > 0)
                    log("Server plugins: " + modes.Count + " modes and " + always.Count + " plugins of your mods.");
            }
            catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException || ex is InvalidDataException || ex is System.ComponentModel.Win32Exception)
            {
                log("Server plugins: those of your mods couldn't be put in the game's folder (" + ex.Message + ").");
            }
        }

        static void Put(string from, string amxx, string rel, HashSet<string> now)
        {
            var to = Path.Combine(amxx, rel);
            Directory.CreateDirectory(Path.GetDirectoryName(to));
            if (!File.Exists(to) || new FileInfo(to).Length != new FileInfo(from).Length || !File.ReadAllBytes(to).SequenceEqual(File.ReadAllBytes(from)))
                File.Copy(from, to, true);
            now.Add(rel);
        }

        static void Write(string file, string head, List<string> lines)
        {
            if (lines.Count == 0)
                File.Delete(file);
            else
                File.WriteAllText(file, head + string.Concat(lines.Select(l => l + "\r\n")), new UTF8Encoding(false));
        }
    }
}
