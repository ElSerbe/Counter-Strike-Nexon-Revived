// More > Mods > Map editor...: maps made with Hammer (or J.A.C.K., TrenchBroom) instead of the Studio. Puts in <game>\MapEditor what the
// editor needs: csnz.fgd (the game's own map entities, mod\tools\hammer) and the game's textures (.wad) out of the player's
// own copy; and compiles a .map with the compile tools the player put in MapEditor\tools, straight into a mod.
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
        const long Room = 900L << 20; // (the textures are some 670 MB)

        public static void Prepare(string game, Logger log)
        {
            var from = Path.Combine(Paths.Mod, "tools", "hammer");
            var names = File.ReadAllLines(Path.Combine(from, "wads.txt")).Select(n => n.Trim()).Where(n => n.Length > 0).ToList();
            Directory.CreateDirectory(Wads(game));
            Directory.CreateDirectory(Tools(game));
            File.Copy(Path.Combine(from, "csnz.fgd"), Path.Combine(Folder(game), "csnz.fgd"), true);
            File.WriteAllText(Path.Combine(Folder(game), "README.txt"), Readme.Replace("\r\n", "\n").Replace("\n", "\r\n"));
            var missing = names.Where(n => !File.Exists(Path.Combine(Wads(game), n))).ToList();
            if (missing.Count > 0)
            {
                if (new DriveInfo(Path.GetPathRoot(Path.GetFullPath(game))).AvailableFreeSpace < Room)
                    throw new Exception(Lang.T("There isn't enough free space on the game's drive for its textures (700 MB)."));
                var temp = Path.Combine(Folder(game), "new"); // (same drive: moved, not copied)
                try
                {
                    StudioSamples.Extract(game, temp, missing);
                    foreach (var n in missing)
                        if (File.Exists(Path.Combine(temp, n)))
                            File.Move(Path.Combine(temp, n), Path.Combine(Wads(game), n));
                }
                finally { try { Directory.Delete(temp, true); } catch { } }
            }
            log("Map editor: csnz.fgd and " + Directory.GetFiles(Wads(game), "*.wad").Length + " texture files in " + Folder(game) + ".");
        }

        // hlcsg.exe, hlcsg_x64.exe, sdHLCSG.exe...: the 64-bit one first
        static string Tool(string game, string step) =>
            !Directory.Exists(Tools(game)) ? null : Directory.GetFiles(Tools(game), "*.exe", SearchOption.AllDirectories)
                .Where(f => Regex.IsMatch(Path.GetFileNameWithoutExtension(f), "^(sd)?hl" + step + "(_x64|_x86|64)?$", RegexOptions.IgnoreCase))
                .OrderByDescending(f => f.Contains("64")).ThenBy(f => f.Length).FirstOrDefault();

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

        const string Readme = @"Maps made with Hammer, for Counter-Strike Nexon: Revived
=======================================================

You need two programs of other people, which aren't part of this mod:

- A map editor for GoldSrc (Half-Life 1 / Counter-Strike 1.6) maps: Valve Hammer Editor 3.5, J.A.C.K. or TrenchBroom.
  The Hammer of Source games (Garry's Mod, Counter-Strike: Source) makes another kind of map, which this game can't open.
- Compile tools for GoldSrc, such as VHLT or SDHLT: hlcsg, hlbsp, hlvis and hlrad. Put them in the folder tools, here.

Setting up the editor (Hammer 3.5: Tools > Options; J.A.C.K.: a Counter-Strike game profile)

1. Game Data files: the editor's Counter-Strike 1.6 .fgd first (cs16 / counter-strike), then csnz.fgd from this folder.
   csnz.fgd only has what Counter-Strike Nexon adds: jump pads, gauge buttons, countdowns, Zombie Escape exits...
2. Textures: the .wad files you want from the folder wads. Those are the game's own, every player has them.
   halflife.wad and the one named like a map you like are a good start; adding all of them makes the editor slow.

Making the map

1. Spawns: info_player_start for the Counter-Terrorists, info_player_deathmatch for the Terrorists. Put as many as players
   you want in each team. Zombie modes use both.
2. Save the .map, then in the launcher: More > Mods... > Map editor... > Compile a map. It goes into the mod you choose.
   A fast compile is for trying things; untick it for the one you share (better light, smoother game, slower to make).
3. Textures of your own: put their .wad in the mod's folder too, so the other players get them.
4. Bots need a navigation mesh: More > Navigation mesh editor..., open the map, Generate, Save.
5. Press Play: the map is in the room window under the modes it can be played in. Which modes, its title and its text are in
   the mod's mod.json (see Mods\README.txt).
";
    }

    class MapToolsForm : Form
    {
        public MapToolsForm(string game, Logger log)
        {
            Text = "Map editor";
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = MinimizeBox = false;
            StartPosition = FormStartPosition.CenterParent;
            ClientSize = new Size(560, 336);
            var about = new Label
            {
                Text = "Make maps with Hammer 3.5 or J.A.C.K. The first button gets the game's textures and its own entities ready for the editor (700 MB); README.txt explains the rest. Compiling needs tools such as VHLT in the tools folder.",
                Bounds = new Rectangle(16, 14, 528, 82), ForeColor = Theme.Muted,
            };
            var get = new FlatButton { Text = "Get the editor's files", Primary = true, Bounds = new Rectangle(16, 104, 260, 36) };
            var open = new FlatButton { Text = "Open the folder", Bounds = new Rectangle(284, 104, 260, 36) };
            var into = new Label { Text = "Put the map in this mod:", Bounds = new Rectangle(16, 162, 260, 24) };
            var mods = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Bounds = new Rectangle(284, 158, 260, 28), FlatStyle = FlatStyle.Flat, BackColor = Theme.Field, ForeColor = Theme.Text };
            var fast = new Toggle { Text = "Fast compile, to try the map", Checked = true, Bounds = new Rectangle(16, 198, 528, 28) };
            var compile = new FlatButton { Text = "Compile a map...", Bounds = new Rectangle(16, 238, 528, 36) };
            var status = new Label { Bounds = new Rectangle(16, 284, 528, 42), ForeColor = Theme.Muted, UseMnemonic = false, AutoEllipsis = true };
            Controls.AddRange(new Control[] { about, get, open, into, mods, fast, compile, status });
            List<Mods.Mod> all = null;
            bool busy = false;
            Logger say = s => { log(s); if (IsHandleCreated && !IsDisposed) BeginInvoke(new Action(() => status.Text = s.Trim())); };
            Action<Action, string> work = async (job, done) =>
            {
                busy = true;
                foreach (var c in new Control[] { get, open, mods, fast, compile })
                    c.Enabled = false;
                Exception wrong = null;
                try { await Task.Run(job); }
                catch (Exception e) { wrong = e; }
                busy = false;
                foreach (var c in new Control[] { get, open, mods, fast, compile })
                    c.Enabled = true;
                status.Text = wrong == null ? done : wrong.Message;
                if (wrong != null)
                {
                    log(wrong.Message);
                    DarkBox.Show(this, wrong.Message, "Map editor", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
            };
            get.Click += (s, e) => work(() => MapTools.Prepare(game, say), Lang.T("Ready: set the editor up as README.txt says."));
            open.Click += (s, e) =>
            {
                Directory.CreateDirectory(MapTools.Folder(game));
                Process.Start("explorer.exe", "\"" + MapTools.Folder(game) + "\"");
            };
            compile.Click += (s, e) =>
            {
                if (mods.SelectedIndex < 0)
                    return;
                if (!MapTools.HasTools(game))
                {
                    DarkBox.Show(this, Lang.T("Put the compile tools (hlcsg, hlbsp, hlvis and hlrad, from VHLT for example) in the folder MapEditor\\tools first."), "Map editor");
                    return;
                }
                using (var d = new OpenFileDialog { Filter = "Hammer (*.map)|*.map" })
                    if (d.ShowDialog(this) == DialogResult.OK)
                    {
                        var mod = all[mods.SelectedIndex];
                        var file = d.FileName;
                        var quick = fast.Checked;
                        work(() => MapTools.Compile(game, file, mod, quick, say), Lang.T("The map is in the mod. Press Play to try it."));
                    }
            };
            Load += (s, e) =>
            {
                Lang.Apply(this);
                all = Mods.All(game);
                foreach (var m in all)
                    mods.Items.Add(m.Name);
                if (all.Count > 0)
                    mods.SelectedIndex = 0;
            };
            FormClosing += (s, e) => e.Cancel = busy; // (the compile tools still running)
        }
    }
}
