// "Take pictures": the camera of the mod editor. What the picture is for is chosen above; the model is turned, moved and brought
// nearer inside the frame, which is the picture as it's going to be; below, how the game shows it. The picture taken goes into the
// mod's icons folder and its setting into mod.json.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace CsnzLauncher
{
    sealed class ModPhotoForm : Form
    {
        const int Times = 4; // bigger than the game shows them: there may be a use for it, and they're only made smaller

        readonly string game, group, id, text;
        readonly Mods.Mod mod;
        readonly Func<string, object> value;   // a setting of the thing
        readonly Action<string, object> set;   // changes it; null: it goes back to not having it
        readonly bool terrorist;
        readonly PhotoKind[] kinds;
        readonly Dictionary<PhotoKind, PhotoPose> poses = new Dictionary<PhotoKind, PhotoPose>(), first = new Dictionary<PhotoKind, PhotoPose>(); // first: as they were before being touched
        readonly Label loading = new Label { ForeColor = Theme.Muted, TextAlign = ContentAlignment.MiddleCenter, UseMnemonic = false };
        readonly Label note = new Label { ForeColor = Theme.Muted, UseMnemonic = false };
        readonly GlView view = new GlView { Visible = false };
        readonly Panel stage = new Panel { BackColor = Color.FromArgb(12, 14, 15) };
        readonly PictureBox shown = new PictureBox { BackColor = Theme.Panel };
        readonly List<FlatButton> tabs = new List<FlatButton>();
        readonly ComboBox animation = Choice(), held = Choice(), back = Choice();
        readonly Slider turn, tilt, roll, size, across, up, light, moment;
        readonly Button take = new FlatButton { Font = Theme.Display(16) }, all = new FlatButton { Font = Theme.Display(16) };
        readonly Timer wait = new Timer { Interval = 180 };
        // a weapon's hands, and whatever else isn't wanted in its pictures
        readonly Toggle bare = new Toggle { Visible = false }, deep = new Toggle();
        readonly FlatButton choose = new FlatButton { Font = Theme.Display(15), Visible = false };
        readonly Label hint = new Label { ForeColor = Theme.Muted, UseMnemonic = false, Visible = false };
        readonly HashSet<string> hidden = new HashSet<string>(StringComparer.OrdinalIgnoreCase); // "skin.bmp", or a piece of it: "skin.bmp#2"
        readonly HashSet<PhotoKind> old = new HashSet<PhotoKind>(); // taken with other parts seen
        ICollection<string> hideWanted; // by the camera's too; null: nobody has chosen
        PhotoSubject seen, camera; // the same twice: one is drawn by the window, the other by the camera
        PhotoKind kind;
        PhotoPose pose;
        StudioModel.Texture behind;
        string behindOf;
        bool filling, busy, again;
        Point from;

        static ComboBox Choice() => new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, BackColor = Theme.Field, ForeColor = Theme.Text, MaxDropDownItems = 24 };
        static readonly string[] Guns = { "", "ak47", "m4a1", "awp", "m3", "p90", "deagle", "elite", "knife", "hegrenade" };
        static readonly string[] GunNames = { "Nothing", "AK-47", "M4A1", "AWP", "M3", "P90", "Desert Eagle", "Dual Berettas", "Knife", "Grenade" };

        public ModPhotoForm(string game, Mods.Mod mod, string group, Func<ModScene> scene, bool small, bool terrorist, Func<string, object> value, Action<string, object> set)
        {
            this.game = game;
            this.mod = mod;
            this.group = group;
            this.value = value;
            this.set = set;
            this.terrorist = terrorist;
            id = value("id") as string ?? "";
            var s = scene();
            var how = Mods.CarrierKind(s.Carrier);
            text = Mods.StripText((value("hudText") as string ?? "").Trim(), how == "grenade" ? "6" : how == "melee" ? "11" : Mods.IsPistol(s.Carrier) ? "1" : "2", s.Carrier == "hegrenade" || s.Carrier == "grenade" ? 31 : 0);
            kinds = PhotoKind.Of(group, small);
            kind = kinds[0];
            Text = Lang.T("Take pictures") + ": " + (value("name") as string ?? id);
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = MinimizeBox = ShowInTaskbar = false;
            StartPosition = FormStartPosition.CenterParent;
            ClientSize = new Size(824, 700);
            KeyPreview = true;

            int x = 12, wide = (800 - 8 * (kinds.Length - 1)) / Math.Max(3, kinds.Length);
            foreach (var k in kinds)
            {
                var b = new FlatButton { Text = Lang.T(k.Text), Font = Theme.Display(16), Bounds = new Rectangle(x, 10, wide, 34) };
                b.Click += (o, e) => Choose(k);
                tabs.Add(b);
                Controls.Add(b);
                x += wide + 8;
            }
            stage.Bounds = new Rectangle(12, 52, 800, 300);
            loading.Bounds = new Rectangle(0, 0, 800, 300);
            loading.Text = Lang.T("Loading...");
            stage.Controls.AddRange(new Control[] { view, loading });
            Controls.Add(stage);

            x = 12;
            foreach (var (name, t, p) in group == "weapons" || group == "paints" ?
                new[] { ("Left side", 270.0, 0.0), ("Right side", 90.0, 0.0), ("Three quarters", 300.0, 18.0), ("Above", 270.0, 60.0) } :
                new[] { ("Front", 180.0, 2.0), ("Three quarters", 205.0, 4.0), ("Side", 270.0, 2.0), ("Behind", 20.0, 6.0) })
            {
                var b = new FlatButton { Text = Lang.T(name), Font = Theme.Display(15), Bounds = new Rectangle(x, 360, 128, 30) };
                b.Click += (o, e) => { pose.Turn = t; pose.Tilt = p; pose.Roll = 0; Fill(); Changed(); };
                Controls.Add(b);
                x += 134;
            }
            var centre = new FlatButton { Text = Lang.T("Start again"), Font = Theme.Display(15), Bounds = new Rectangle(812 - 150, 360, 150, 30) };
            deep.Text = Lang.T("Perspective");
            deep.Bounds = new Rectangle(552, 362, 108, 26);
            deep.CheckedChanged += (o, e) => { if (!filling && pose != null) { pose.Deep = deep.Checked; Changed(); } };
            Controls.Add(deep);
            centre.Click += (o, e) =>
            {
                if (camera == null || busy)
                    return;
                poses.Remove(kind);
                Choose(kind);
            };
            Controls.Add(centre);

            Slider One(string name, double min, double max, double step, double normal, int column, int row, Action<double> to)
            {
                var one = new Slider { Text = Lang.T(name), NameWidth = 130, Min = min, Max = max, Step = step, Default = normal, Bounds = new Rectangle(12 + 404 * column, 398 + 29 * row, 396, 27) };
                one.Moved += done => { if (!filling && pose != null) { to(one.Value); Changed(); } };
                Controls.Add(one);
                return one;
            }
            turn = One("Turned (degrees)", 0, 360, 1, 270, 0, 0, v => pose.Turn = v);
            tilt = One("Seen from above", -85, 85, 1, 0, 0, 1, v => pose.Tilt = v);
            roll = One("Leaning", -90, 90, 1, 0, 0, 2, v => pose.Roll = v);
            light = One("Light", 0.3, 4, 0.05, 1, 0, 3, v => pose.Light = v);
            size = One("Size", 0.2, 5, 0.02, 1, 1, 0, v => pose.Size = v);
            across = One("To the right", -2, 2, 0.01, 0, 1, 1, v => pose.X = v);
            up = One("Up", -1, 1, 0.01, 0, 1, 2, v => pose.Y = v);
            moment = One("Moment", 0, 100, 1, 0, 1, 3, v => pose.Moment = v / 100);

            x = 12;
            moment.Visible = group != "weapons" && group != "paints";
            void Box(ComboBox c, string name, int w)
            {
                Controls.Add(new Label { Name = name, Text = Lang.T(name), ForeColor = Theme.Muted, Bounds = new Rectangle(x, 520, w, 20), UseMnemonic = false });
                c.Bounds = new Rectangle(x, 542, w, 28);
                c.AccessibleName = Lang.T(name);
                Controls.Add(c);
                x += w + 10;
            }
            Box(back, "Behind it", 190);
            if (group != "weapons" && group != "paints")
                Box(animation, "Animation", 250);
            if (group == "characters")
                Box(held, "In its hands", 190);
            if (group == "weapons" || group == "paints")
            {
                bare.Text = Lang.T("Without hands");
                bare.Bounds = new Rectangle(212, 543, 196, 26);
                bare.CheckedChanged += (o, e) =>
                {
                    if (filling || seen == null)
                        return;
                    if (bare.Checked)
                        Hide(hidden.Concat(seen.Hands));
                    else
                        Hide(hidden.Where(n => !IsHand(n)));
                };
                choose.Text = Lang.T("Its parts...");
                choose.Bounds = new Rectangle(412, 541, 150, 30);
                choose.Click += (o, e) => Choosing();
                hint.Text = Lang.T("Double-click a hand, or any other part, to take it off.");
                hint.Bounds = new Rectangle(574, 522, 238, 50);
                hint.TextAlign = ContentAlignment.MiddleLeft;
                Controls.AddRange(new Control[] { bare, choose, hint });
                view.MouseDoubleClick += (o, e) =>
                {
                    if (e.Button != MouseButtons.Left || pose == null || !(seen.Touched(kind, pose, e.X, e.Y, view.Width, view.Height) is string piece))
                        return;
                    if (Hide(hidden.Concat(new[] { piece })))
                        Say(Lang.F("Taken off: {0}", PartOf(piece)));
                };
            }
            foreach (var g in GunNames)
                held.Items.Add(Lang.T(g));
            animation.SelectedIndexChanged += (o, e) =>
            {
                if (filling || animation.SelectedIndex < 0)
                    return;
                pose.Animation = animation.SelectedIndex;
                Changed();
            };
            held.SelectedIndexChanged += (o, e) =>
            {
                if (filling || held.SelectedIndex < 0)
                    return;
                pose.Gun = held.SelectedIndex > 0;
                if (pose.Gun && seen.Scene.Carrier != Guns[held.SelectedIndex])
                    Try(() =>
                    {
                        view.Forget(seen.Scene.Gun);
                        seen.Hold(Guns[held.SelectedIndex]);
                        gunWanted = Guns[held.SelectedIndex];
                    });
                Changed();
            };
            back.SelectedIndexChanged += (o, e) => { if (!filling) Behind(); };

            shown.Bounds = new Rectangle(12, 580, 560, 108);
            note.Bounds = new Rectangle(580, 640, 232, 48);
            take.Text = Lang.T("Take this picture");
            all.Text = Lang.T("Take them all");
            take.Bounds = new Rectangle(580, 578, 232, 30);
            all.Bounds = new Rectangle(580, 612, 232, 26);
            all.Visible = kinds.Length > 1;
            take.Enabled = all.Enabled = false;
            take.Click += (o, e) => Shoot(new[] { kind });
            all.Click += (o, e) => Shoot(kinds);
            Controls.AddRange(new Control[] { shown, note, take, all });

            view.MouseDown += (o, e) => { from = e.Location; view.Focus(); };
            view.MouseMove += Drag;
            view.MouseWheel += (o, e) =>
            {
                if (pose == null)
                    return;
                pose.Size = Math.Max(0.2, Math.Min(5, pose.Size * Math.Pow(1.1, e.Delta / 120.0)));
                Fill();
                Changed();
            };
            wait.Tick += (o, e) => { wait.Stop(); Show(); };
            KeyDown += (o, e) => { if (e.KeyCode == Keys.Escape) Close(); };
            FormClosed += (o, e) => wait.Dispose();
            Shown += (o, e) => Task.Run(() =>
            {
                PhotoSubject one = null, two = null;
                string wrong = null;
                try
                {
                    one = new PhotoSubject(game, mod, scene());
                    two = new PhotoSubject(game, mod, scene());
                }
                catch (Exception ex) { wrong = ex is IndexOutOfRangeException || ex is ArgumentException || ex is OverflowException ? Lang.T("The model is damaged.") : ex.Message; }
                try { BeginInvoke(new Action(() => Loaded(one, two, wrong))); }
                catch (InvalidOperationException) { } // (closed meanwhile)
            });
        }

        string gunWanted; // what the camera's one has to hold too

        void Try(Action what)
        {
            try { what(); }
            catch (Exception ex) { Say(ex.Message, true); }
        }

        void Say(string what, bool bad = false)
        {
            note.ForeColor = bad ? Theme.Warn : Theme.Muted;
            note.Text = what;
        }

        void Loaded(PhotoSubject one, PhotoSubject two, string wrong)
        {
            if (IsDisposed)
                return;
            if (wrong != null)
            {
                loading.Text = wrong;
                loading.ForeColor = Theme.Warn;
                return;
            }
            seen = one;
            camera = two;
            filling = true;
            animation.Items.AddRange(seen.Animations.Select(a => (object)a.Name).ToArray());
            filling = false;
            if (seen.Weapon)
            {
                bare.Visible = choose.Visible = hint.Visible = true;
                hidden.UnionWith(seen.Hands);
                if (value("pictureHide") is List<object> chosen)
                    Hide(chosen.OfType<string>());
                HandsNow();
            }
            view.Visible = true;
            loading.Visible = false;
            take.Enabled = all.Enabled = true;
            if (view.Failed)
                Say(Lang.T("This PC can't draw in 3D (OpenGL is missing)."), true);
            else
                Say(Lang.T("Drag: turn it. Right button: move it. Wheel: its size."));
            Choose(kind);
        }

        // ---- which picture
        void Choose(PhotoKind k)
        {
            if (seen == null)
                return;
            kind = k;
            pose = null;
            Try(() => pose = Posed(k));
            if (pose == null)
                return;
            for (int i = 0; i < kinds.Length; i++)
            {
                tabs[i].Primary = kinds[i] == k;
                tabs[i].Invalidate();
            }
            // the frame has the picture's own shape, as big as there's room
            double by = Math.Min(800.0 / k.W, 300.0 / k.H);
            int w = (int)(k.W * by), h = (int)(k.H * by);
            view.Bounds = new Rectangle((800 - w) / 2, (300 - h) / 2, w, h);
            Fill();
            Changed();
        }

        // how it's put for that picture. With other parts seen, its light and its place are worked out again if nobody has moved them
        PhotoPose Posed(PhotoKind k)
        {
            if (!poses.TryGetValue(k, out var p))
            {
                first[k] = (poses[k] = p = seen.First(k, terrorist)).Copy();
                old.Remove(k);
            }
            else if (old.Contains(k))
            {
                var now = seen.First(k, terrorist);
                if (p.Light == first[k].Light)
                    p.Light = now.Light;
                if (p.X == first[k].X)
                    p.X = now.X;
                first[k] = now;
                old.Remove(k);
            }
            return p;
        }

        // ---- what's seen of a weapon
        static string PartOf(string piece) => System.Text.RegularExpressions.Regex.Replace(piece, @"(?<=.)#\d+$", "");
        bool IsHand(string name) => seen.Hands.Contains(name, StringComparer.OrdinalIgnoreCase) || seen.Hands.Contains(PartOf(name), StringComparer.OrdinalIgnoreCase);

        bool Hide(IEnumerable<string> names)
        {
            var now = new HashSet<string>(names, StringComparer.OrdinalIgnoreCase);
            foreach (var p in seen.Parts) // all the pieces of one: all of it
                if (now.Contains(p.Name) || Enumerable.Range(1, p.Pieces).All(n => now.Contains(p.Name + "#" + n)))
                {
                    now.RemoveWhere(n => PartOf(n).Equals(p.Name, StringComparison.OrdinalIgnoreCase));
                    now.Add(p.Name);
                }
            var before = seen.Scene.Main;
            bool done = false;
            Try(() =>
            {
                done = seen.Hide(now);
                if (!done)
                    Say(Lang.T("Something has to be left in the picture."), true);
            });
            if (done)
            {
                view.Forget(before);
                hidden.Clear();
                hidden.UnionWith(now);
                hideWanted = now;
                old.UnionWith(kinds);
            }
            HandsNow();
            if (pose != null)
            {
                Try(() => Posed(kind));
                Fill();
                Changed();
            }
            return done;
        }

        void HandsNow()
        {
            filling = true;
            bare.Enabled = seen.Hands.Count > 0;
            bare.ForeColor = bare.Enabled ? Theme.Text : Theme.Muted;
            bare.Text = Lang.T(bare.Enabled ? "Without hands" : "No hands recognised");
            bare.Checked = bare.Enabled && seen.Hands.All(h => hidden.Contains(h) || hidden.Contains(PartOf(h)));
            filling = false;
        }

        // its textures, one by one: seen or not
        void Choosing()
        {
            if (seen == null)
                return;
            var menu = new ContextMenuStrip { Renderer = new DarkMenuRenderer(), BackColor = Theme.Panel, ForeColor = Theme.Text, Font = Font, ImageScalingSize = new Size(32, 32), ShowItemToolTips = false };
            void Names()
            {
                foreach (ToolStripItem i in menu.Items)
                    if (i.Tag is GunModel.Look p)
                    {
                        int off = hidden.Contains(p.Name) ? p.Pieces : hidden.Count(n => n != p.Name && PartOf(n).Equals(p.Name, StringComparison.OrdinalIgnoreCase));
                        i.Text = (off == 0 ? "\u2713  " : off < p.Pieces ? "\u2013  " : "     ") + (p.Name.Length > 40 ? p.Name.Substring(0, 39) + "\u2026" : p.Name).Replace("&", "&&") + (p.Hands.Count == 0 ? "" : "  (" + Lang.T("hands") + ")");
                    }
            }
            foreach (var p in seen.Parts)
            {
                var item = new ToolStripMenuItem { Tag = p, Image = p.Picture };
                item.Click += (o, e) =>
                {
                    bool all = !hidden.Any(n => PartOf(n).Equals(p.Name, StringComparison.OrdinalIgnoreCase));
                    Hide(hidden.Where(n => !PartOf(n).Equals(p.Name, StringComparison.OrdinalIgnoreCase)).Concat(all ? new[] { p.Name } : new string[0]));
                    Names();
                };
                menu.Items.Add(item);
            }
            menu.Items.Add(new ToolStripSeparator());
            menu.Items.Add(Lang.T("All but the hands"), null, (o, e) => { Hide(seen.Hands); Names(); });
            Names();
            menu.Closing += (o, e) => e.Cancel = e.CloseReason == ToolStripDropDownCloseReason.ItemClicked; // (several, one after another)
            menu.Closed += (o, e) => BeginInvoke(new Action(menu.Dispose));
            menu.Show(choose, new Point(0, choose.Height));
        }

        void Fill()
        {
            filling = true;
            pose.Turn = (pose.Turn % 360 + 360) % 360;
            turn.Value = pose.Turn;
            tilt.Value = pose.Tilt;
            roll.Value = pose.Roll;
            size.Value = Math.Round(pose.Size, 2);
            deep.Checked = pose.Deep;
            across.Value = Math.Round(pose.X, 2);
            up.Value = Math.Round(pose.Y, 2);
            light.Value = pose.Light;
            moment.Value = Math.Round(pose.Moment * 100);
            if (animation.Items.Count > 0)
                animation.SelectedIndex = Math.Min(animation.Items.Count - 1, pose.Animation);
            held.SelectedIndex = pose.Gun ? Math.Max(0, Array.IndexOf(Guns, seen.Scene.Carrier)) : 0;
            // what may go behind: in the match's there's nothing, they are drawn as light
            bool dark = kind == PhotoKind.Strip || kind == PhotoKind.Kill;
            back.Items.Clear();
            back.Items.AddRange(new object[] { Lang.T(kind == PhotoKind.Class ? "Dark" : "Nothing"), Lang.T("Red"), Lang.T("Blue"), Lang.T("A colour..."), Lang.T("A picture...") });
            back.Visible = Controls["Behind it"].Visible = !dark;
            back.SelectedIndex = pose.Back == "" ? 0 : pose.Back == "t" ? 1 : pose.Back == "ct" ? 2 : pose.Back[0] == '#' ? 3 : 4;
            filling = false;
        }

        void Behind()
        {
            int n = back.SelectedIndex;
            if (n < 3)
                pose.Back = n == 0 ? "" : n == 1 ? "t" : "ct";
            else if (n == 3)
                using (var d = new ColorDialog { FullOpen = true })
                {
                    if (d.ShowDialog(this) == DialogResult.OK)
                        pose.Back = "#" + d.Color.R.ToString("x2") + d.Color.G.ToString("x2") + d.Color.B.ToString("x2");
                }
            else
                using (var d = new OpenFileDialog { Filter = "PNG, JPG, BMP, TGA|*.png;*.jpg;*.jpeg;*.bmp;*.tga", InitialDirectory = mod.Folder })
                    if (d.ShowDialog(this) == DialogResult.OK)
                    {
                        using (var b = Mods.PaintPicture(d.FileName))
                            if (b == null)
                                Say(Lang.T("That picture can't be read."), true);
                            else
                                pose.Back = d.FileName;
                    }
            Fill();
            Changed();
        }

        void Drag(object sender, MouseEventArgs e)
        {
            int dx = e.X - from.X, dy = e.Y - from.Y;
            from = e.Location;
            if (pose == null || dx == 0 && dy == 0 || e.Button != MouseButtons.Left && e.Button != MouseButtons.Right)
                return;
            if (e.Button == MouseButtons.Left)
            {
                pose.Turn -= dx * 0.5;
                pose.Tilt = Math.Max(-85, Math.Min(85, pose.Tilt + dy * 0.4));
            }
            else
            {
                pose.X = Math.Max(-2, Math.Min(2, pose.X + (double)dx / view.Height));
                pose.Y = Math.Max(-1, Math.Min(1, pose.Y - (double)dy / view.Height));
            }
            Fill();
            Changed();
        }

        // ---- the frame, at once; how the game shows it, when it has been still a moment
        void Changed()
        {
            if (seen == null || pose == null)
                return;
            var s = seen.Frame(kind, pose);
            var of = kind.Key + "|" + pose.Back;
            if (of != behindOf)
            {
                view.Forget(behind);
                behindOf = of;
                using (var b = Sheet())
                {
                    var p = Pixels.Of(b);
                    for (int i = 0; i < p.Length; i += 4)
                        (p[i], p[i + 2], p[i + 3]) = (p[i + 2], p[i], 255);
                    behind = new StudioModel.Texture { Name = "", W = b.Width, H = b.Height, Rgba = p };
                }
            }
            s.Back = behind;
            view.Scene = s;
            view.Invalidate();
            wait.Stop();
            wait.Start();
        }

        // what's seen behind it in the frame: squares where there's nothing
        Bitmap Sheet()
        {
            if (kind == PhotoKind.Strip)
                return Mods.Grey(Mods.Strip(null, false, text, false), Mods.StripW, Mods.StripH);
            int w = view.Width, h = view.Height;
            if (pose.Back.Length > 0 && kind != PhotoKind.Kill)
                return PhotoSubject.Behind(pose.Back, w, h);
            var r = new Bitmap(w, h, PixelFormat.Format32bppArgb);
            using (var g = Graphics.FromImage(r))
            using (var brush = new HatchBrush(HatchStyle.LargeCheckerBoard, Color.FromArgb(44, 48, 50), Color.FromArgb(34, 38, 40)))
                if (kind == PhotoKind.Kill || kind == PhotoKind.Class)
                    g.Clear(kind == PhotoKind.Kill ? Color.Black : Color.FromArgb(16, 18, 20));
                else
                    g.FillRectangle(brush, 0, 0, w, h);
            return r;
        }

        void Show()
        {
            if (busy)
            {
                again = true;
                return;
            }
            busy = true;
            var (k, p, gun, hide) = (kind, pose.Copy(), gunWanted, hideWanted);
            Task.Run(() =>
            {
                Bitmap b = null;
                string wrong = null;
                try
                {
                    Same(gun, hide);
                    using (var photo = camera.Take(k, p, 2))
                        b = InGame(k, photo, text);
                }
                catch (Exception ex) { wrong = ex.Message; }
                Back(() =>
                {
                    if (b != null)
                    {
                        shown.Image?.Dispose();
                        shown.Image = b;
                    }
                    else
                        Say(wrong, true);
                });
            });
        }

        ICollection<string> hiddenThere;
        void Same(string gun, ICollection<string> hide)
        {
            if (hide != null && hide != hiddenThere)
            {
                camera.Hide(hide);
                hiddenThere = hide;
            }
            if (gun != null && camera.Scene.Carrier != gun)
                camera.Hold(gun);
        }

        // on the window again
        void Back(Action what)
        {
            try
            {
                BeginInvoke(new Action(() =>
                {
                    busy = false;
                    if (IsDisposed)
                        return;
                    take.Enabled = all.Enabled = true;
                    what();
                    if (again)
                    {
                        again = false;
                        Show();
                    }
                }));
            }
            catch (InvalidOperationException) { }
        }

        // the picture as the game will have it, at its own size
        internal static Bitmap InGame(PhotoKind k, Bitmap photo, string text)
        {
            var r = new Bitmap(560, 108, PixelFormat.Format32bppArgb);
            using (var g = Graphics.FromImage(r))
            using (var font = new Font("Segoe UI", 12, FontStyle.Bold, GraphicsUnit.Pixel))
            {
                g.Clear(Color.FromArgb(48, 54, 58));
                g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.AntiAliasGridFit;
                if (k == PhotoKind.Strip)
                    for (int i = 0; i < 2; i++)
                        using (var b = Mods.Grey(Mods.Strip(photo, true, text, i == 1), Mods.StripW, Mods.StripH))
                            g.DrawImageUnscaled(b, 20 + 190 * i, 30);
                else if (k == PhotoKind.Kill)
                {
                    // two of those lines: they're drawn as light over whatever there is
                    var v = Mods.KillSign(photo, false);
                    var p = new byte[v.Length * 4];
                    for (int i = 0; i < v.Length; i++)
                        (p[4 * i], p[4 * i + 1], p[4 * i + 2], p[4 * i + 3]) = (255, 255, 255, (byte)Math.Max(0, Math.Min(255, v[i])));
                    using (var b = Pixels.To(p, Mods.KillW, Mods.KillH))
                    using (var plate = new SolidBrush(Color.FromArgb(150, 0, 0, 0)))
                    {
                        g.FillRectangle(plate, 16, 38, 200, 28);
                        g.DrawString("Player", font, Brushes.IndianRed, 24, 44);
                        g.DrawImageUnscaled(b, 78, 44);
                        g.DrawString("Enemy", font, Brushes.CornflowerBlue, 146, 44);
                        g.InterpolationMode = InterpolationMode.NearestNeighbor;
                        g.DrawImage(b, new Rectangle(260, 22, 192, 64));
                    }
                }
                else
                {
                    float by = Math.Min(1, 104f / k.H), w = k.W * by, h = k.H * by;
                    g.DrawImage(photo, 16, (108 - h) / 2, w, h);
                    if (k == PhotoKind.Card || k == PhotoKind.Small)
                        g.DrawImage(photo, 40 + w, 32, k.W * 44f / 81, 44);
                }
            }
            return r;
        }

        // ---- the pictures, into the mod
        void Shoot(PhotoKind[] which)
        {
            if (camera == null || busy)
            {
                if (busy) // (what's shown below is being made: in a moment)
                    BeginInvoke(new Action(async () => { await Task.Delay(150); if (!IsDisposed) Shoot(which); }));
                return;
            }
            foreach (var k in which)
                Try(() => Posed(k));
            var ask = which.Where(poses.ContainsKey).Select(k => (Kind: k, Pose: poses[k].Copy(), File: FileOf(k))).ToList();
            var (gun, hide) = (gunWanted, hideWanted);
            busy = true;
            take.Enabled = all.Enabled = false;
            Say(Lang.T("Taking it..."));
            Task.Run(() =>
            {
                string wrong = null;
                try
                {
                    Same(gun, hide);
                    Directory.CreateDirectory(Path.Combine(mod.Folder, "icons"));
                    foreach (var (k, p, file) in ask)
                        using (var b = camera.Take(k, p, Times))
                            b.Save(Path.Combine(mod.Folder, file), ImageFormat.Png);
                }
                catch (Exception ex) { wrong = ex.Message; }
                Back(() =>
                {
                    if (wrong != null)
                    {
                        Say(wrong, true);
                        return;
                    }
                    foreach (var (k, p, file) in ask)
                        set(k.Key, file.Replace('\\', '/'));
                    // the pictures the launcher takes by itself go the same way
                    if (hide != null && !new HashSet<string>(hide, StringComparer.OrdinalIgnoreCase).SetEquals(seen.Hands))
                        set("pictureHide", hide.OrderBy(n => n, StringComparer.OrdinalIgnoreCase).Cast<object>().ToList());
                    else if (value("pictureHide") != null && hide != null)
                        set("pictureHide", null);
                    Say(ask.Count == 1 ? Lang.F("Done: {0}", ask[0].File.Replace('\\', '/')) : Lang.F("Done: {0} pictures.", ask.Count));
                });
            });
        }

        // taken again it's the same file; one of the modder's own with that name stays
        string FileOf(PhotoKind k)
        {
            var bare = System.Text.RegularExpressions.Regex.Replace(id.ToLowerInvariant(), "[^a-z0-9_]+", "").PadRight(1, 'x');
            var now = (value(k.Key) as string ?? "").Replace('/', '\\');
            for (int n = 1; ; n++)
            {
                var file = "icons\\" + bare + "_" + k.Key.ToLowerInvariant() + (n > 1 ? n.ToString() : "") + ".png";
                if (file.Equals(now, StringComparison.OrdinalIgnoreCase) || !File.Exists(Path.Combine(mod.Folder, file)))
                    return file;
            }
        }
    }
}
