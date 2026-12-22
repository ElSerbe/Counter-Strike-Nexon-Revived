// "The game's models" (#289): every model of the game, by what it is and with a search, seen in 3D with its animations, and saved
// out of the archives to change it or to make another from it. From the Mods window, and from the mod editor to choose one.
// The list comes from the archives' own directories (ModPack.cs writes one the same way); a model, from nartool as always.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace CsnzLauncher
{
    static class GameModels
    {
        public sealed class Entry { public string File, Name, Kind; public string Title => Name.Length > 0 ? Name : Path.GetFileNameWithoutExtension(File); }

        // in this order in the window
        public static readonly string[] Kinds = { "Weapons, first person", "Weapons, in others' hands", "Weapons, on the ground", "Characters and zombies", "Costumes", "Monsters", "Shop and lobby", "Studio objects", "Objects of the maps", "Effects and the rest" };

        static readonly string[] Archives = { "valve", "cstrike", "cstrike_na", "cstrike_na_en", "dstrike", "estrike", "fstrike" }; // (nartool doesn't open lostcso.nar)
        static List<Entry> known;
        static string knownFor;

        static string KindOf(string file)
        {
            var p = file.ToLowerInvariant().Split('/'); // models/...
            string name = p[p.Length - 1], folder = p.Length > 2 ? p[1] : "";
            switch (folder)
            {
                case "player": return Kinds[3];
                case "costume": return Kinds[4];
                case "monster": case "boss": case "vxl_monster": case "zombiegiant": return Kinds[5];
                case "shop": case "playroom": case "quest_npc": return Kinds[6];
                case "voxel": case "studio_obj": case "vxlshelter": return Kinds[7];
            }
            if (name.StartsWith("v_"))
                return Kinds[0];
            if (name.StartsWith("p_"))
                return Kinds[1];
            if (name.StartsWith("w_"))
                return Kinds[2];
            return folder.Length > 0 || name.StartsWith("bg_") ? Kinds[8] : Kinds[9];
        }

        // Not on the window's thread: a second or two the first time
        public static List<Entry> All(string game)
        {
            lock (Archives)
            {
                if (known != null && knownFor == game)
                    return known;
                var files = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                foreach (var a in Archives)
                {
                    var nar = Path.Combine(game, "Data", a + ".nar");
                    if (!File.Exists(nar))
                        continue;
                    foreach (var n in Mods.NarNames(nar))
                    {
                        int cut = n.IndexOf('/', 1); // "/cstrike/models/v_ak47.mdl"
                        if (cut > 0 && n.EndsWith(".mdl", StringComparison.OrdinalIgnoreCase) && string.CompareOrdinal(n, cut + 1, "models/", 0, 7) == 0)
                            files.Add(n.Substring(cut + 1));
                    }
                }
                if (files.Count == 0)
                    throw new Exception(Lang.T("The game's models couldn't be read."));
                var names = Names(game);
                known = files.Where(f => !IsPart(f, files)).Select(f => new Entry { File = f, Kind = KindOf(f), Name = NameOf(f, names) }).OrderBy(e => e.File, StringComparer.OrdinalIgnoreCase).ToList();
                knownFor = game;
                return known;
            }
        }

        // the textures and the animations of a model that has them apart (v_ak47T.mdl, gign01.mdl)
        static bool IsPart(string f, HashSet<string> all)
        {
            var m = Regex.Match(f, @"\A(.+?)(t|0\d)\.mdl\z", RegexOptions.IgnoreCase);
            if (!m.Success || !all.Contains(m.Groups[1].Value + ".mdl"))
                return false;
            // (box01.mdl next to box.mdl is another box, not its animations: only the characters and what's in models itself have those)
            return m.Groups[2].Value.Length == 1 || f.StartsWith("models/player/", StringComparison.OrdinalIgnoreCase) || f.IndexOf('/', 7) < 0;
        }

        // what the game calls the item of each resource name, in English
        static Dictionary<string, string> named;
        static readonly object naming = new object();
        public static Dictionary<string, string> Names(string game)
        {
            lock (naming)
                return named != null && named.Count > 0 ? named : named = ReadNames(game);
        }

        static Dictionary<string, string> ReadNames(string game)
        {
            var r = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            var temp = Path.Combine(Path.GetTempPath(), "csnz_names_" + Guid.NewGuid().ToString("N").Substring(0, 8));
            try
            {
                StudioSamples.Extract(game, temp, new[] { "resource/cso_na_en.txt" });
                foreach (Match m in Regex.Matches(File.ReadAllText(Path.Combine(temp, "resource", "cso_na_en.txt")), "\"CSO_Item_Name_([^\"\\s]+)\"\\s+\"([^\"\\r\\n]{1,80})\"", RegexOptions.IgnoreCase))
                    r[m.Groups[1].Value] = m.Groups[2].Value.Trim();
            }
            catch (Exception) { } // (the list is still good without them)
            finally { try { Directory.Delete(temp, true); } catch { } }
            return r;
        }

        static string NameOf(string file, Dictionary<string, string> names)
        {
            var n = Regex.Replace(Path.GetFileNameWithoutExtension(file), @"\A[vpws]_", "", RegexOptions.IgnoreCase);
            return names.TryGetValue(n, out var name) ? name : "";
        }

        static readonly string[] Parts = { "", "T", "01", "02", "03", "04", "05", "06", "07", "08", "09" };
        static string With(string name, string part) => name.Substring(0, name.Length - 4) + part + ".mdl";

        // the model's files, as any GoldSrc program reads them (CsoModel.cs), by what follows its name
        static Dictionary<string, byte[]> Files(string game, string name)
        {
            var temp = Path.Combine(Path.GetTempPath(), "csnz_model_" + Guid.NewGuid().ToString("N").Substring(0, 8));
            try
            {
                StudioSamples.Extract(game, temp, Parts.Select(p => With(name, p)));
                var r = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
                foreach (var p in Parts)
                {
                    var file = Path.Combine(temp, With(name, p));
                    if (!File.Exists(file))
                        continue;
                    var b = File.ReadAllBytes(file);
                    CsoModel.Plain(b);
                    // (box01.mdl isn't box.mdl's: a file of animations says IDSQ)
                    if (p.Length < 2 || b.Length > 4 && b[0] == 'I' && b[1] == 'D' && b[2] == 'S' && b[3] == 'Q')
                        r[p] = b;
                }
                if (!r.ContainsKey(""))
                    throw new Exception(Lang.T("The game's models couldn't be read."));
                return r;
            }
            finally { try { Directory.Delete(temp, true); } catch { } }
        }

        static StudioModel Open(string game, Dictionary<string, byte[]> files) =>
            ModModelFiles.Whole(game, null, new StudioModel(files[""], p => files.TryGetValue(p, out var b) ? b : null));

        public static StudioModel Load(string game, string name) => Open(game, Files(game, name));

        // the model with all that goes with it, and its pictures as .png in a folder next to it. How many files
        public static int Save(string game, string name, string to)
        {
            var files = Files(game, name);
            foreach (var f in files)
                File.WriteAllBytes(With(to, f.Key), f.Value);
            var pictures = Path.Combine(Path.GetDirectoryName(to), Path.GetFileNameWithoutExtension(to) + "_textures");
            int n = files.Count;
            foreach (var t in Open(game, files).Textures.Where(t => t.Rgba != null && t.W > 0 && t.H > 0))
            {
                Directory.CreateDirectory(pictures);
                var clean = string.Concat(Path.GetFileNameWithoutExtension(t.Name).Select(c => Path.GetInvalidFileNameChars().Contains(c) ? '_' : c));
                var px = (byte[])t.Rgba.Clone();
                for (int i = 0; i < px.Length; i += 4)
                    (px[i], px[i + 2]) = (px[i + 2], px[i]);
                using (var b = new Bitmap(t.W, t.H, PixelFormat.Format32bppArgb))
                {
                    var d = b.LockBits(new Rectangle(0, 0, t.W, t.H), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
                    Marshal.Copy(px, 0, d.Scan0, t.W * t.H * 4);
                    b.UnlockBits(d);
                    b.Save(Path.Combine(pictures, clean + ".png"), ImageFormat.Png);
                }
                n++;
            }
            return n;
        }

        public static GlScene See(StudioModel m, int sequence, double seconds, bool own, double yaw, double pitch, double distance, double[] centre)
        {
            var s = m.Sequences.ElementAtOrDefault(sequence);
            var frame = s == null || s.Frames < 2 ? 0 : seconds * s.Fps % (s.Frames - (s.Loops ? 1 : 0));
            var r = new GlScene();
            r.Models.Add((m, m.World(m.Pose(sequence, (float)Math.Min(frame, Math.Max(0, (s?.Frames ?? 1) - 1))), StudioModel.At(0, 0, 0)), 1));
            if (own)
            {
                r.Eye = new double[] { 0, 0, 0 };
                r.Look = new double[] { 1, 0, 0 };
                r.Fov = 73.74;
                r.Mirror = true;
                return r;
            }
            double p = pitch * Math.PI / 180, y = yaw * Math.PI / 180;
            r.Fov = 45;
            r.Look = centre;
            r.Eye = GlView.More(centre, new[] { -Math.Cos(p) * Math.Cos(y), -Math.Cos(p) * Math.Sin(y), Math.Sin(p) }, distance);
            return r;
        }

        // the middle of the model and how far it's seen whole
        public static double Around(StudioModel m, double[] centre)
        {
            m.Box(m.World(m.Pose(Still(m), 0), StudioModel.At(0, 0, 0)), out var lo, out var hi);
            double size = 0;
            for (int i = 0; i < 3; i++)
            {
                centre[i] = (lo[i] + hi[i]) / 2;
                size += (hi[i] - lo[i]) * (hi[i] - lo[i]);
            }
            return Math.Max(4, Math.Min(20000, Math.Sqrt(size) * 1.35));
        }

        // what it does when it does nothing
        public static int Still(StudioModel m) => Math.Max(0, m.Sequences.FindIndex(s => Regex.IsMatch(s.Name, @"\A(idle|stand|ref_aim_onehanded)", RegexOptions.IgnoreCase)));

        // from how high: what lies on the ground, from above
        public static double High(string name) => Regex.IsMatch(name, @"/w_[^/]*\z", RegexOptions.IgnoreCase) ? 45 : 8;

        // for the tests, with no window: --game-models <game> list | see <model> <out.png> [animation] | save <model> <out.mdl>
        public static void Test(string[] a)
        {
            var watch = Stopwatch.StartNew();
            if (a[1] == "list")
            {
                var all = All(a[0]);
                Console.WriteLine(all.Count + " models, " + all.Count(e => e.Name.Length > 0) + " with a name, in " + watch.ElapsedMilliseconds + " ms");
                foreach (var g in all.GroupBy(e => e.Kind))
                    Console.WriteLine(g.Key + ": " + g.Count() + " (" + string.Join(", ", g.Where((e, i) => i % Math.Max(1, g.Count() / 4) == 0).Select(e => e.File + " = " + e.Title)) + ")");
                return;
            }
            if (a[1] == "check") // one of each so many: whether they open
            {
                int every = int.Parse(a[2]), good = 0;
                var some = All(a[0]).Where((e, i) => i % every == int.Parse(a[3])).ToList();
                foreach (var e in some)
                    try { var o = Load(a[0], e.File); Around(o, new double[3]); good++; } catch (Exception ex) { Console.WriteLine("FAIL " + e.File + ": " + ex.Message); }
                Console.WriteLine(good + " of " + some.Count + " in " + watch.ElapsedMilliseconds + " ms");
                return;
            }
            if (a[1] == "save")
            {
                Console.WriteLine(Save(a[0], a[2], a[3]) + " files in " + watch.ElapsedMilliseconds + " ms");
                return;
            }
            var m = Load(a[0], a[2]);
            var centre = new double[3];
            double far = Around(m, centre);
            Console.WriteLine(a[2] + ": " + m.Sequences.Count + " animations, " + m.Textures.Count + " textures, in " + watch.ElapsedMilliseconds + " ms, from " + (int)far);
            using (var b = GlView.Picture(See(m, a.Length > 4 ? int.Parse(a[4]) : Still(m), 0.2, Path.GetFileName(a[2]).StartsWith("v_"), 200, High(a[2]), far, centre), 480, 440))
                b.Save(a[3]);
        }
    }

    sealed class GameModelsForm : Form
    {
        readonly string game;
        readonly bool choose;
        readonly TextBox find = new TextBox { Bounds = new Rectangle(16, 16, 396, 28), BackColor = Theme.Field, ForeColor = Theme.Text, BorderStyle = BorderStyle.FixedSingle };
        readonly ComboBox kinds = Choice(), animation = Choice();
        readonly ListView list = new ListView { View = View.Details, VirtualMode = true, FullRowSelect = true, MultiSelect = false, HideSelection = false, HeaderStyle = ColumnHeaderStyle.None, BorderStyle = BorderStyle.None, BackColor = Theme.Field, ForeColor = Theme.Text };
        readonly Label note = new Label { ForeColor = Theme.Muted, UseMnemonic = false }, count = new Label { ForeColor = Theme.Muted, UseMnemonic = false };
        readonly GlView view = new GlView();
        readonly FlatButton play = new FlatButton(), side = new FlatButton(), save = new FlatButton(), copy = new FlatButton(), use = new FlatButton { Primary = true };
        readonly Timer timer = new Timer { Interval = 16 }, wait = new Timer { Interval = 200 };
        readonly Stopwatch clock = Stopwatch.StartNew();
        List<GameModels.Entry> all = new List<GameModels.Entry>(), shown = new List<GameModels.Entry>();
        GameModels.Entry open; // the one that's seen
        StudioModel model;
        readonly double[] centre = new double[3];
        double at, last, yaw = 200, pitch = 8, distance = 100, whole = 100;
        bool playing = true, own, saving;
        int token;
        Point from;
        readonly string start;

        public string Chosen { get; private set; }

        static ComboBox Choice() => new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, BackColor = Theme.Field, ForeColor = Theme.Text, MaxDropDownItems = 24 };

        // kind: which ones to begin with; choose: with a button to take the one that's seen
        public GameModelsForm(string game, string kind = null, bool choose = false)
        {
            this.game = game;
            this.choose = choose;
            start = kind;
            Text = Lang.T("The game's models");
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            ClientSize = new Size(1060, 690);
            MinimumSize = new Size(900, 520);
            StartPosition = FormStartPosition.CenterParent;
            MinimizeBox = false;
            ShowInTaskbar = false;
            KeyPreview = true;

            find.HandleCreated += (s, e) => ModsForm.Hint(find, Lang.T("Search"));
            kinds.AccessibleName = Lang.T("The game's models");
            animation.AccessibleName = Lang.T("Animation");
            list.Columns.Add("", 210);
            list.Columns.Add("", 160);
            ModsForm.Dark(list);
            list.RetrieveVirtualItem += (s, e) =>
            {
                var i = shown[e.ItemIndex];
                e.Item = new ListViewItem(new[] { Path.GetFileNameWithoutExtension(i.File), i.Name.Length > 0 ? i.Name : i.File.Split('/').Length > 2 ? i.File.Split('/')[1] : "" }) { ToolTipText = i.File };
            };
            list.SelectedIndexChanged += (s, e) => { wait.Stop(); wait.Start(); }; // (not each one that's passed by)
            list.DoubleClick += (s, e) => { if (choose) Take(); };
            wait.Tick += (s, e) => { wait.Stop(); See(); };
            find.TextChanged += (s, e) => Fill();
            kinds.SelectedIndexChanged += (s, e) => Fill();
            animation.SelectedIndexChanged += (s, e) => { at = 0; Draw(); };

            view.MouseDown += (s, e) => { from = e.Location; view.Focus(); };
            view.MouseMove += (s, e) =>
            {
                if (e.Button == MouseButtons.None)
                    return;
                if (own)
                {
                    own = false; // (turned round, it's seen from outside)
                    Buttons();
                }
                yaw -= (e.X - from.X) * 0.5;
                pitch = Math.Max(-89, Math.Min(89, pitch + (e.Y - from.Y) * 0.5));
                from = e.Location;
                Draw();
            };
            view.MouseWheel += (s, e) => { distance = Math.Max(whole / 12, Math.Min(whole * 5, distance * Math.Pow(0.88, e.Delta / 120.0))); Draw(); };
            play.Click += (s, e) => { playing = !playing; Buttons(); };
            side.Click += (s, e) => { own = !own; Buttons(); Draw(); };
            save.Click += (s, e) => Save();
            copy.Click += (s, e) => { if (open != null) try { Clipboard.SetText(open.File); } catch (ExternalException) { } };
            use.Click += (s, e) => Take();
            timer.Tick += (s, e) => Tick();
            foreach (var b in new[] { play, side, save, copy, use })
                b.Font = Theme.Display(15);
            save.Text = Lang.T("Save the model...");
            copy.Text = Lang.T("Copy its name");
            use.Text = Lang.T("Use this one");
            use.Visible = choose;
            Controls.AddRange(new Control[] { find, kinds, list, count, view, animation, play, side, note, save, copy, use });
            Resize += (s, e) => Arrange();
            KeyDown += (s, e) => { if (e.KeyCode == Keys.Escape) Close(); };
            FormClosed += (s, e) => { token++; timer.Dispose(); wait.Dispose(); };
            Arrange();
            Buttons();
            Load += async (s, e) =>
            {
                count.Text = Lang.T("Reading the game's models...");
                try { all = await Task.Run(() => GameModels.All(game)); }
                catch (Exception ex) { if (!IsDisposed) count.Text = ex.Message; return; }
                if (IsDisposed)
                    return;
                kinds.Items.Add(Lang.T("Everything") + " (" + all.Count + ")");
                foreach (var k in GameModels.Kinds)
                    kinds.Items.Add(Lang.T(k) + " (" + all.Count(i => i.Kind == k) + ")");
                kinds.SelectedIndex = Array.IndexOf(GameModels.Kinds, start) + 1;
                timer.Start();
                find.Focus();
            };
        }

        void Arrange()
        {
            int w = ClientSize.Width, h = ClientSize.Height, x = 428, wide = w - x - 16;
            kinds.Bounds = new Rectangle(16, 52, 396, 28);
            list.Bounds = new Rectangle(16, 90, 396, h - 90 - 44);
            count.Bounds = new Rectangle(16, h - 34, 396, 22);
            animation.Bounds = new Rectangle(x, 16, wide - 260, 28);
            play.Bounds = new Rectangle(w - 16 - 252, 14, 100, 32);
            side.Bounds = new Rectangle(w - 16 - 146, 14, 146, 32);
            view.Bounds = new Rectangle(x, 54, wide, h - 54 - 104);
            note.Bounds = new Rectangle(x, h - 96, wide, 42);
            save.Bounds = new Rectangle(x, h - 48, 200, 34);
            copy.Bounds = new Rectangle(x + 208, h - 48, 170, 34);
            use.Bounds = new Rectangle(w - 16 - 200, h - 48, 200, 34);
        }

        void Buttons()
        {
            play.Text = Lang.T(playing ? "Pause" : "Play it");
            side.Text = Lang.T(own ? "From outside" : "In first person");
            side.Visible = open != null && Path.GetFileName(open.File).StartsWith("v_", StringComparison.OrdinalIgnoreCase);
            save.Enabled = open != null && !saving;
            copy.Enabled = use.Enabled = open != null;
        }

        void Fill()
        {
            if (kinds.SelectedIndex < 0)
                return;
            var kind = kinds.SelectedIndex == 0 ? null : GameModels.Kinds[kinds.SelectedIndex - 1];
            var words = find.Text.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
            var was = list.SelectedIndices.Count > 0 && list.SelectedIndices[0] < shown.Count ? shown[list.SelectedIndices[0]] : null;
            list.SelectedIndices.Clear();
            list.VirtualListSize = 0;
            shown = all.Where(i => (kind == null || i.Kind == kind) && words.All(w => i.File.IndexOf(w, StringComparison.OrdinalIgnoreCase) >= 0 || i.Name.IndexOf(w, StringComparison.OrdinalIgnoreCase) >= 0)).ToList();
            list.VirtualListSize = shown.Count;
            count.Text = string.Format(Lang.T("{0} models"), shown.Count);
            int again = Math.Max(0, shown.IndexOf(was));
            if (shown.Count > 0)
            {
                list.SelectedIndices.Add(again);
                list.EnsureVisible(again);
            }
            list.Invalidate();
        }

        async void See()
        {
            if (list.SelectedIndices.Count == 0 || list.SelectedIndices[0] >= shown.Count)
                return;
            var i = shown[list.SelectedIndices[0]];
            if (i == open)
                return;
            int mine = ++token;
            note.Text = i.File;
            StudioModel fresh = null;
            string wrong = null;
            try { fresh = await Task.Run(() => GameModels.Load(game, i.File)); }
            catch (Exception ex) { wrong = ex.Message; }
            if (IsDisposed || mine != token)
                return;
            if (model != null)
                view.Forget(model);
            model = fresh;
            open = i;
            own = Path.GetFileName(i.File).StartsWith("v_", StringComparison.OrdinalIgnoreCase);
            at = 0;
            animation.Items.Clear();
            if (model != null)
            {
                distance = whole = GameModels.Around(model, centre);
                yaw = 200;
                pitch = GameModels.High(i.File);
                foreach (var s in model.Sequences)
                    animation.Items.Add(s.Name);
                if (animation.Items.Count > 0)
                    animation.SelectedIndex = GameModels.Still(model);
            }
            note.Text = i.File + (i.Name.Length > 0 ? "   " + i.Name : "") + "\n" + (wrong ?? Lang.T("Drag: look around. Wheel: nearer or farther."));
            Buttons();
            Draw();
        }

        void Tick()
        {
            double now = clock.Elapsed.TotalSeconds, passed = Math.Min(0.1, now - last);
            last = now;
            if (!playing || model == null || model.Sequences.Count == 0)
                return;
            at += passed;
            Draw();
        }

        void Draw()
        {
            view.Scene = model == null ? new GlScene() : GameModels.See(model, Math.Max(0, animation.SelectedIndex), at, own, yaw, pitch, distance, centre);
            view.Invalidate();
        }

        void Take()
        {
            if (!choose || list.SelectedIndices.Count == 0 || list.SelectedIndices[0] >= shown.Count)
                return;
            Chosen = shown[list.SelectedIndices[0]].File;
            DialogResult = DialogResult.OK;
        }

        async void Save()
        {
            if (open == null || saving)
                return;
            var name = open.File;
            using (var d = new SaveFileDialog { Filter = "MDL|*.mdl", FileName = Path.GetFileName(name) })
            {
                if (d.ShowDialog(this) != DialogResult.OK)
                    return;
                saving = true;
                Buttons();
                try
                {
                    var to = d.FileName;
                    int n = await Task.Run(() => GameModels.Save(game, name, to));
                    if (!IsDisposed)
                        note.Text = name + "\n" + string.Format(Lang.T("Saved: {0} files, the pictures in a folder next to the model."), n);
                }
                catch (Exception ex) { if (!IsDisposed) DarkBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning); }
                saving = false;
                if (!IsDisposed)
                    Buttons();
            }
        }
    }
}
