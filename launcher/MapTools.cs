// Map Editor, next to Mods in the main window: maps made with Hammer (or J.A.C.K., TrenchBroom) instead of the Studio. Puts in <game>\MapEditor what the
// editor needs: csnz.fgd (the game's own map entities, mod\tools\hammer) and the game's textures (.wad), models, sprites, skies,
// sounds and maps out of the player's own copy; starts new maps from mod\tools\hammer\templates; compiles a .map with the compile tools the player put in
// MapEditor\tools, straight into a mod; and says what a map still lacks. The guide: mod\tools\hammer\guide.html (MAPPING.md).
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace CsnzLauncher
{
    static class MapTools
    {
        public static string Folder(string game) => Path.Combine(game, "MapEditor");
        static string Wads(string game) => Path.Combine(Folder(game), "wads");
        static string Tools(string game) => Path.Combine(Folder(game), "tools");
        static readonly string[] Steps = { "csg", "bsp", "vis", "rad" };
        // the folder the editor is given as the game's: models, sprites, gfx\env, sound and maps as in the game
        public static string Content(string game) => Path.Combine(Folder(game), "game");

        // what can be taken out of the game: its name, its part of files.txt (null: wads.txt), its size in MB, whether it's on at first
        public class Part
        {
            public string Name, Match;
            public int Size;
            public bool On;
        }
        public static readonly Part[] Parts =
        {
            new Part { Name = "Textures (.wad)", Size = 700, On = true },
            new Part { Name = "Models: zombies, soldiers, players, furniture...", Match = "^models/", Size = 870, On = true },
            new Part { Name = "Sprites and skies", Match = "^(sprites|gfx)/", Size = 970, On = true },
            new Part { Name = "Sounds", Match = "^sound/", Size = 131, On = true },
            new Part { Name = "The game's maps (.bsp), to see how they're made", Match = "^maps/", Size = 700 },
        };

        public static void Prepare(string game, IEnumerable<Part> parts, Logger log)
        {
            var from = Path.Combine(Paths.Mod, "tools", "hammer");
            Func<string, List<string>> list = f => File.ReadAllLines(Path.Combine(from, f)).Select(n => n.Trim()).Where(n => n.Length > 0).ToList();
            Directory.CreateDirectory(Wads(game));
            Directory.CreateDirectory(Tools(game));
            File.Copy(Path.Combine(from, "csnz.fgd"), Path.Combine(Folder(game), "csnz.fgd"), true);
            File.WriteAllText(Path.Combine(Folder(game), "README.txt"), Readme.Replace("\r\n", "\n").Replace("\n", "\r\n"));
            foreach (var part in parts)
            {
                var to = part.Match == null ? Wads(game) : Content(game);
                var names = part.Match == null ? list("wads.txt") : list("files.txt").Where(n => Regex.IsMatch(n, part.Match)).ToList();
                var missing = names.Where(n => !File.Exists(Path.Combine(to, n))).ToList();
                if (missing.Count > 0)
                {
                    long need = (long)part.Size * missing.Count / names.Count + 200;
                    if (new DriveInfo(Path.GetPathRoot(Path.GetFullPath(game))).AvailableFreeSpace < need << 20)
                        throw new Exception(Lang.F("There isn't enough free space on the game's drive: {0} MB are needed.", need));
                    log("Map editor: taking out " + part.Name.TrimEnd('.') + "...");
                    var temp = Path.Combine(Folder(game), "new"); // (same drive: moved, not copied)
                    try
                    {
                        if (Directory.Exists(temp))
                            Directory.Delete(temp, true);
                        StudioSamples.Extract(game, temp, missing);
                        foreach (var n in missing)
                        {
                            string got = Path.Combine(temp, n), dest = Path.Combine(to, n);
                            if (!File.Exists(got))
                                continue;
                            if (n.EndsWith(".mdl"))
                                Readable(got, log);
                            Directory.CreateDirectory(Path.GetDirectoryName(dest));
                            File.Move(got, dest);
                        }
                    }
                    finally { try { Directory.Delete(temp, true); } catch { } }
                }
                log("Map editor: " + part.Name.TrimEnd('.') + ": " + names.Count(n => File.Exists(Path.Combine(to, n))) + " files in " + to + ".");
            }
        }

        // (the zombies' models and some others are ciphered: no editor opens them as they are)
        static void Readable(string file, Logger log)
        {
            try
            {
                using (var f = File.OpenRead(file))
                {
                    f.Position = 4;
                    int version = f.ReadByte();
                    if (version != 20 && version != 21)
                        return;
                }
                var data = File.ReadAllBytes(file);
                if (CsoModel.Plain(data))
                    File.WriteAllBytes(file, data);
            }
            catch (Exception e) { log("Map editor: " + Path.GetFileName(file) + ": " + e.Message); }
        }

        // hlcsg.exe, hlcsg_x64.exe, sdHLCSG.exe...: the 64-bit one first
        static string Tool(string game, string step) =>
            !Directory.Exists(Tools(game)) ? null : Directory.GetFiles(Tools(game), "*.exe", SearchOption.AllDirectories)
                .Where(f => Regex.IsMatch(Path.GetFileNameWithoutExtension(f), "^(sd)?hl" + step + "(_x64|_x86|64)?$", RegexOptions.IgnoreCase))
                .OrderByDescending(f => f.Contains("64")).ThenBy(f => f.Length).FirstOrDefault();

        public static string Guide => Path.Combine(Paths.Mod, "tools", "hammer", "guide.html");

        // the maps to start from: their file in templates, what the start of the map's name has to be, what it's called
        public static readonly string[][] Kinds =
        {
            new[] { "standard", "", "Team map: Original, Deathmatch, Zombie modes..." },
            new[] { "human_scenario", "hs_", "Human Scenario" },
            new[] { "zombie_scenario", "zs_", "Zombie Scenario" },
        };

        // <game>\MapEditor\maps\<name>.map, from a template; never over another
        public static string New(string game, string title, int kind)
        {
            var name = NameOf(title);
            if (!name.StartsWith(Kinds[kind][1]))
                name = NameOf(Kinds[kind][1] + name);
            else if (kind == 0 && Regex.IsMatch(name, "^[hz]s_"))
                name = NameOf("de_" + name.Substring(3)); // (hs_ and zs_ are the scenarios' names)
            var dir = Path.Combine(Folder(game), "maps");
            Directory.CreateDirectory(dir);
            var to = Path.Combine(dir, name + ".map");
            if (File.Exists(to))
                throw new Exception(Lang.F("There's a map called {0} already.", name));
            var wads = new[] { "halflife.wad", "cs_dust.wad" }.Select(w => Path.Combine(Wads(game), w));
            var text = File.ReadAllText(Path.Combine(Paths.Mod, "tools", "hammer", "templates", Kinds[kind][0] + ".map"), Encoding.ASCII);
            File.WriteAllText(to, text.Replace("%WADS%", string.Join(";", wads)).Replace("\"message\" \"New map\"", "\"message\" \"" + name + "\""), Encoding.Default);
            return to;
        }

        // the maps of a mod, and what each still lacks
        public static List<string> Check(Mods.Mod mod)
        {
            var said = new List<string>();
            var dir = Path.Combine(mod.Folder, "maps");
            foreach (var bsp in Directory.Exists(dir) ? Directory.GetFiles(dir, "*.bsp") : new string[0])
            {
                List<string> wrong;
                try { wrong = Mods.CheckMap(bsp); }
                catch (Exception e) { wrong = new List<string> { e.Message }; }
                said.Add(Path.GetFileName(bsp) + ": " + (wrong.Count == 0 ? "OK" : "") + string.Concat(wrong.Select(w => "\n   - " + w + ".")));
            }
            return said;
        }

        // the tables of a mod's scenario maps that aren't written yet, for the author to change them
        public static List<string> WriteTables(Mods.Mod mod)
        {
            var dir = Path.Combine(mod.Folder, "maps");
            var written = new List<string>();
            foreach (var bsp in Directory.Exists(dir) ? Directory.GetFiles(dir, "*.bsp") : new string[0])
            {
                var name = Path.GetFileNameWithoutExtension(bsp).ToLowerInvariant();
                int mode = name.StartsWith("hs_") ? Scenario.Humans : name.StartsWith("zs_") ? Scenario.Zombies : 0;
                if (mode != 0)
                    written.AddRange(Scenario.Write(dir, name, Mods.EntitiesOf(bsp), mode));
            }
            return written;
        }

        public static bool HasTools(string game) => Steps.All(s => Tool(game, s) != null);

        // the map's name in the game: what MapList and the engine take
        static string NameOf(string map)
        {
            var name = Regex.Replace(Path.GetFileNameWithoutExtension(map).ToLowerInvariant(), "[^a-z0-9_]+", "_").Trim('_');
            if (name.Length == 0)
                throw new Exception(Lang.T("Name the map with letters and numbers."));
            return name.Length > 40 ? name.Substring(0, 40) : name;
        }

        public static string Compile(string game, string map, Mods.Mod mod, bool fast, Logger log)
        {
            var name = NameOf(map);
            var work = Path.Combine(Folder(game), "compile", name);
            if (Directory.Exists(work))
                Directory.Delete(work, true);
            Directory.CreateDirectory(work);
            File.Copy(map, Path.Combine(work, name + ".map"));
            foreach (var step in Steps)
            {
                var tool = Tool(game, step);
                if (tool == null)
                    throw new Exception(Lang.F("The compile tool hl{0}.exe isn't in {1}.", step, Tools(game)));
                var options = step == "vis" && fast ? "-fast " : step == "rad" ? (fast ? "-fast " : "-extra ") : "";
                log("Map " + name + ": " + Path.GetFileName(tool) + "...");
                var said = Run(tool, options + "-low " + "\"" + name + "\"", work);
                var bad = said.FirstOrDefault(l => Regex.IsMatch(l, @"^\s*(Error\b|Fatal)|LEAK", RegexOptions.IgnoreCase));
                foreach (var l in said.Where(l => Regex.IsMatch(l, @"^\s*(Error\b|Fatal|Warning)|LEAK", RegexOptions.IgnoreCase)).Take(20))
                    log("  " + l.Trim());
                // (a leak only costs light and speed: the map still runs. Without these two files there is none)
                if ((step == "csg" || step == "bsp") && !File.Exists(Path.Combine(work, name + (step == "csg" ? ".p0" : ".bsp"))))
                    throw new Exception(Lang.F("The map didn't compile: {0}", bad != null ? bad.Trim() : Path.GetFileName(tool)) + "\n" + work);
            }
            var to = Path.Combine(mod.Folder, "maps");
            Directory.CreateDirectory(to);
            var bsp = Path.Combine(to, name + ".bsp");
            File.Copy(Path.Combine(work, name + ".bsp"), bsp, true);
            log("Map " + name + " compiled into the mod " + mod.Name + ".");
            return bsp;
        }

        static List<string> Run(string tool, string args, string folder)
        {
            var said = new List<string>();
            var psi = new ProcessStartInfo(tool, args) { WorkingDirectory = folder, UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true };
            using (var p = new Process { StartInfo = psi })
            {
                DataReceivedEventHandler hear = (s, e) => { if (e.Data != null) lock (said) said.Add(e.Data); };
                p.OutputDataReceived += hear;
                p.ErrorDataReceived += hear;
                p.Start();
                p.BeginOutputReadLine();
                p.BeginErrorReadLine();
                p.WaitForExit();
            }
            return said;
        }

        const string Readme = @"Maps made with J.A.C.K. or Hammer, for Counter-Strike Nexon: Revived
=====================================================================

The guide is in the launcher: Map Editor > Guide. It's also mod\tools\hammer\MAPPING.md in the launcher's folder.

You need two programs of other people, which aren't part of this mod:

- A map editor for GoldSrc (Half-Life 1 / Counter-Strike 1.6) maps: J.A.C.K., Valve Hammer Editor 3.5 or TrenchBroom.
  The Hammer of Source games (Garry's Mod, Counter-Strike: Source) makes another kind of map, which this game can't open.
- Compile tools for GoldSrc, such as VHLT or SDHLT: hlcsg, hlbsp, hlvis and hlrad. Put them in the folder tools, here.

csnz.fgd  the game's own map entities: add it to the editor after its Counter-Strike 1.6 .fgd
wads      the game's textures
game      the game's models, sprites, skies (gfx\env), sounds and maps: give the editor this folder as the game's
maps      the maps you start with New map...
tools     the compile tools go here
compile   what each tool said about your last compile (the .log files)
";
    }

    class MapToolsForm : Form
    {
        public MapToolsForm(string game, Logger log)
        {
            Text = Lang.T("Map Editor");
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = MinimizeBox = false;
            StartPosition = FormStartPosition.CenterParent;
            ClientSize = new Size(640, 470);
            const int Left = 16, Right = 324, Wide = 300;
            var about = new Label
            {
                Text = "Make maps with J.A.C.K. or Hammer 3.5 and play them here, in any mode: team maps, Human Scenario, Zombie Scenario... The guide explains everything, from the first room to the waves of enemies.",
                Bounds = new Rectangle(Left, 14, 608, 64), ForeColor = Theme.Muted,
            };
            Func<string, int, int, FlatButton> button = (text, x, y) => new FlatButton { Text = text, Bounds = new Rectangle(x, y, Wide, 36) };
            var guide = button("Guide", Left, 84);
            guide.Primary = true;
            var get = button("Get the game's files...", Right, 84);
            var fresh = button("New map...", Left, 130);
            var open = button("Open the folder", Right, 130);
            var into = new Label { Text = "The mod your maps go in:", Bounds = new Rectangle(Left, 190, Wide, 24) };
            var mods = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Bounds = new Rectangle(Right, 186, Wide, 28), FlatStyle = FlatStyle.Flat, BackColor = Theme.Field, ForeColor = Theme.Text };
            var fast = new Toggle { Text = "Fast compile, to try the map", Checked = true, Bounds = new Rectangle(Left, 222, 608, 28) };
            var compile = button("Compile a map...", Left, 258);
            var check = button("Check the maps", Right, 258);
            var tables = button("Write the wave tables", Left, 304);
            var mesh = button("Navigation mesh editor", Right, 304);
            var note = new Label
            {
                Text = "Wave tables: the rounds and enemies of Human Scenario (hs_) and Zombie Scenario (zs_) maps, as files you can change. Without them the launcher makes its own.",
                Bounds = new Rectangle(Left, 350, 608, 44), ForeColor = Theme.Muted,
            };
            var status = new Label { Bounds = new Rectangle(Left, 404, 608, 54), UseMnemonic = false, AutoEllipsis = true };
            var buttons = new Control[] { guide, get, fresh, open, mods, fast, compile, check, tables, mesh };
            Controls.AddRange(buttons);
            Controls.AddRange(new Control[] { about, into, note, status });
            List<Mods.Mod> all = null;
            bool busy = false;
            Logger say = s => { log(s); if (IsHandleCreated && !IsDisposed) BeginInvoke(new Action(() => status.Text = s.Trim())); };
            Func<Action, string, Task> work = async (job, done) =>
            {
                busy = true;
                foreach (var c in buttons)
                    c.Enabled = false;
                Exception wrong = null;
                try { await Task.Run(job); }
                catch (Exception e) { wrong = e; }
                busy = false;
                foreach (var c in buttons)
                    c.Enabled = true;
                status.Text = wrong == null ? done ?? "" : wrong.Message;
                if (wrong != null)
                {
                    log(wrong.Message);
                    DarkBox.Show(this, wrong.Message, "Map Editor", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
            };
            get.Click += (s, e) =>
            {
                using (var d = new GameFilesForm())
                    if (d.ShowDialog(this) == DialogResult.OK)
                        work(() => MapTools.Prepare(game, d.Chosen, say), Lang.T("Ready: the guide says how to set the editor up."));
            };
            open.Click += (s, e) =>
            {
                Directory.CreateDirectory(MapTools.Folder(game));
                Process.Start("explorer.exe", "\"" + MapTools.Folder(game) + "\"");
            };
            guide.Click += (s, e) =>
            {
                try { Process.Start(MapTools.Guide); }
                catch (Exception ex) { DarkBox.Show(this, ex.Message, "Map Editor", MessageBoxButtons.OK, MessageBoxIcon.Warning); }
            };
            fresh.Click += (s, e) =>
            {
                using (var d = new NewMapForm())
                    if (d.ShowDialog(this) == DialogResult.OK)
                    {
                        string made = null;
                        work(() => made = MapTools.New(game, d.MapName, d.Kind), null).ContinueWith(t =>
                        {
                            if (made == null)
                                return;
                            status.Text = Lang.F("{0} is ready: open it in your editor.", made);
                            Process.Start("explorer.exe", "/select,\"" + made + "\"");
                        }, TaskScheduler.FromCurrentSynchronizationContext());
                    }
            };
            check.Click += (s, e) =>
            {
                if (mods.SelectedIndex < 0)
                    return;
                var said = MapTools.Check(all[mods.SelectedIndex]);
                foreach (var l in said)
                    log(l);
                DarkBox.Show(this, said.Count > 0 ? string.Join("\n\n", said.Take(6)) : Lang.T("That mod has no maps yet: compile one into it."), "Map Editor");
            };
            tables.Click += (s, e) =>
            {
                if (mods.SelectedIndex < 0)
                    return;
                var mod = all[mods.SelectedIndex];
                List<string> written = null;
                work(() => written = MapTools.WriteTables(mod), null).ContinueWith(t =>
                {
                    if (written == null)
                        return;
                    status.Text = written.Count > 0 ? Lang.F("Written: {0}", string.Join(", ", written)) : Lang.T("Nothing to write: the mod has no hs_ or zs_ map without its tables.");
                    if (written.Count > 0)
                        Process.Start("explorer.exe", "/select,\"" + Path.Combine(mod.Folder, "maps", written[0]) + "\"");
                }, TaskScheduler.FromCurrentSynchronizationContext());
            };
            mesh.Click += (s, e) =>
            {
                try { Process.Start(NavEditor.Start(game, log)); }
                catch (Exception ex) { DarkBox.Show(this, ex.Message, "Map Editor", MessageBoxButtons.OK, MessageBoxIcon.Warning); }
            };
            compile.Click += (s, e) =>
            {
                if (mods.SelectedIndex < 0)
                    return;
                if (!MapTools.HasTools(game))
                {
                    DarkBox.Show(this, Lang.T("Put the compile tools (hlcsg, hlbsp, hlvis and hlrad, from VHLT for example) in the folder MapEditor\\tools first."), "Map Editor");
                    return;
                }
                using (var d = new OpenFileDialog { Filter = "Hammer, J.A.C.K. (*.map)|*.map", InitialDirectory = Path.Combine(MapTools.Folder(game), "maps") })
                    if (d.ShowDialog(this) == DialogResult.OK)
                    {
                        var mod = all[mods.SelectedIndex];
                        var file = d.FileName;
                        var quick = fast.Checked;
                        string bsp = null;
                        work(() => bsp = MapTools.Compile(game, file, mod, quick, say), Lang.T("The map is in the mod. Press Play to try it.")).ContinueWith(t =>
                        {
                            if (bsp == null)
                                return;
                            List<string> lacks;
                            try { lacks = Mods.CheckMap(bsp, game); }
                            catch (Exception ex) { lacks = new List<string> { ex.Message }; }
                            if (lacks.Count > 0)
                                DarkBox.Show(this, Lang.T("The map is in the mod. Before playing it:") + "\n" + string.Concat(lacks.Select(l => "\n- " + l + ".")), "Map Editor");
                        }, TaskScheduler.FromCurrentSynchronizationContext());
                    }
            };
            Load += (s, e) =>
            {
                Lang.Apply(this);
                try { Mods.EnsureFolder(game); } catch { }
                all = Mods.All(game);
                foreach (var m in all)
                    mods.Items.Add(m.Name);
                if (all.Count > 0)
                    mods.SelectedIndex = Math.Max(0, all.FindIndex(m => Directory.Exists(Path.Combine(m.Folder, "maps")) && Directory.GetFiles(Path.Combine(m.Folder, "maps"), "*.bsp").Length > 0)); // (the one that has maps already)
            };
            FormClosing += (s, e) =>
            {
                e.Cancel = busy; // (the compile tools still running)
                if (busy)
                    DarkBox.Show(this, "The map is still being compiled. This window can be closed when it ends.", Text);
            };
        }
    }

    class GameFilesForm : Form
    {
        readonly Toggle[] parts;
        public List<MapTools.Part> Chosen => MapTools.Parts.Where((p, i) => parts[i].Checked).ToList();

        public GameFilesForm()
        {
            Text = Lang.T("The game's files");
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = MinimizeBox = false;
            StartPosition = FormStartPosition.CenterParent;
            ClientSize = new Size(520, 340);
            Controls.Add(new Label
            {
                Text = "Copies of what the game's own maps are made with, taken out of your game for the map editor. What you already have isn't taken out again.",
                Bounds = new Rectangle(16, 14, 488, 62), ForeColor = Theme.Muted,
            });
            parts = MapTools.Parts.Select((p, i) => new Toggle { Text = Lang.T(p.Name) + " - " + p.Size + " MB", Checked = p.On, Bounds = new Rectangle(16, 84 + i * 36, 488, 28), UseMnemonic = false }).ToArray();
            var ok = new FlatButton { Text = "OK", Primary = true, DialogResult = DialogResult.OK, Bounds = new Rectangle(284, 288, 106, 36) };
            var no = new FlatButton { Text = "Cancel", DialogResult = DialogResult.Cancel, Bounds = new Rectangle(398, 288, 106, 36) };
            foreach (var p in parts)
                p.CheckedChanged += (s, e) => ok.Enabled = parts.Any(x => x.Checked);
            AcceptButton = ok;
            CancelButton = no;
            Controls.AddRange(parts);
            Controls.AddRange(new Control[] { ok, no });
            Load += (s, e) => Lang.Apply(this);
        }
    }

    class NewMapForm : Form
    {
        readonly TextBox name = new TextBox { MaxLength = 40, Bounds = new Rectangle(16, 44, 408, 28) };
        readonly RadioButton[] kinds;
        public string MapName => name.Text;
        public int Kind => Array.FindIndex(kinds, k => k.Checked);

        public NewMapForm()
        {
            Text = Lang.T("New map");
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = MinimizeBox = false;
            StartPosition = FormStartPosition.CenterParent;
            ClientSize = new Size(440, 250);
            Theme.Dark(name);
            kinds = MapTools.Kinds.Select((k, i) => new RadioButton { Text = k[2], Checked = i == 0, Bounds = new Rectangle(16, 88 + i * 30, 408, 28), UseMnemonic = false }).ToArray();
            var ok = new FlatButton { Text = "OK", Primary = true, DialogResult = DialogResult.OK, Enabled = false, Bounds = new Rectangle(204, 198, 106, 36) };
            var no = new FlatButton { Text = "Cancel", DialogResult = DialogResult.Cancel, Bounds = new Rectangle(318, 198, 106, 36) };
            name.TextChanged += (s, e) => ok.Enabled = Regex.IsMatch(name.Text, "[A-Za-z0-9]");
            AcceptButton = ok;
            CancelButton = no;
            Controls.Add(new Label { Text = "Its name, with letters and numbers:", Bounds = new Rectangle(16, 14, 408, 24) });
            Controls.Add(name);
            Controls.AddRange(kinds);
            Controls.AddRange(new Control[] { ok, no });
            Load += (s, e) => Lang.Apply(this);
        }
    }
}
