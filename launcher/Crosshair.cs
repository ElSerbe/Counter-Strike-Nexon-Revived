// The player's own crosshair, made here or with a code of Counter-Strike's own, and how much the camera shakes (More > Crosshair and
// camera). The game's side is mod\tools\botassist\view_options.inl, which reads <game>\Bin\botassist_view.txt as soon as it changes,
// so what's moved here is seen at once in a match that's on.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace CsnzLauncher
{
    // a crosshair and its code, the same as crosshair_code.inl
    sealed class Crosshair
    {
        public double Length = 5, Thickness = 1, Gap = 0, Outline = 1; // on a screen 480 lines high; Outline in pixels
        public int R = 50, G = 250, B = 50, A = 255;
        public int Style = 4; // 4 (and 1) still, 5 opens when shooting, the others with the aim
        public bool Outlined, Dot, Tee, Bars = true;

        const string Letters = "ABCDEFGHJKLMNOPQRSTUVWXYZabcdefhijkmnopqrstuvwxyz23456789";
        static readonly int[][] Colours = { new[] { 250, 50, 50 }, new[] { 50, 250, 50 }, new[] { 250, 250, 50 }, new[] { 50, 50, 250 }, new[] { 50, 250, 250 } };

        static byte[] Bytes(string letters, int count, int size)
        {
            if (letters.Length != count)
                return null;
            var d = new byte[size];
            foreach (char c in letters.Reverse())
            {
                int carry = Letters.IndexOf(c);
                if (carry < 0)
                    return null;
                for (int k = size - 1; k >= 0; k--)
                {
                    carry += d[k] * 57;
                    d[k] = (byte)carry;
                    carry >>= 8;
                }
                if (carry != 0)
                    return null;
            }
            return d[0] == (byte)d.Skip(1).Sum(x => x) ? d : null;
        }

        // null: it isn't one. It may come with other text around it, as copied from a page or a chat
        public static Crosshair Read(string text)
        {
            var old = Regex.Match(text ?? "", @"CSGO(-?[A-Za-z2-9]{5}){5}(?![A-Za-z0-9])");
            if (old.Success)
            {
                var d = Bytes(old.Value.Substring(4).Replace("-", ""), 25, 18);
                if (d != null && d[1] == 1)
                {
                    int colour = d[10] & 7;
                    var own = colour < 5 ? Colours[colour] : new int[] { d[4], d[5], d[6] };
                    return new Crosshair
                    {
                        Gap = (sbyte)d[2] / 10.0, Outline = d[3] / 2.0, R = own[0], G = own[1], B = own[2], A = (d[13] & 0x40) != 0 ? d[7] : 200, Outlined = (d[10] & 8) != 0, Thickness = d[12] / 10.0,
                        Style = d[13] >> 1 & 7, Dot = (d[13] & 0x10) != 0, Tee = (d[13] & 0x80) != 0, Length = d[14] / 10.0,
                    };
                }
                if (d != null && (d[1] == 3 || d[1] == 4))
                {
                    uint bits = BitConverter.ToUInt32(d, 10);
                    return Pixels(d[14] | d[15] << 8, d[8], (int)(bits >> 23 & 31), d[7], d[2] & 15, new Crosshair
                    {
                        R = d[3], G = d[4], B = d[5], A = d[6], Dot = (d[2] & 0x40) != 0, Tee = (d[2] & 0x80) != 0, Outlined = d[1] == 3 ? (d[2] & 0x20) != 0 : (bits >> 28 & 3) != 0,
                    });
                }
                return null;
            }
            var fresh = Regex.Match(text ?? "", @"(?<![A-Za-z0-9])CS([A-Za-z2-9]{44})(?![A-Za-z0-9])");
            var e = fresh.Success ? Bytes(fresh.Groups[1].Value, 44, 32) : null;
            return e == null || e[1] != 1 ? null : Pixels(e[2] | e[3] << 8, e[16], e[13] & 63, BitConverter.ToInt16(e, 14), e[4] & 31, new Crosshair
            {
                R = e[5], G = e[6], B = e[7], A = e[8], Dot = (e[4] & 0x40) != 0, Tee = (e[4] & 0x80) != 0, Outlined = e[13] >> 6 != 0,
            });
        }

        // the newer codes are in pixels of the screen they were made on
        static Crosshair Pixels(int height, int length, int thickness, int gap, int style, Crosshair c)
        {
            double k = 480.0 / (height >= 240 && height <= 8640 ? height : 1080);
            c.Length = length * k;
            c.Thickness = thickness * k;
            c.Gap = gap * k - 4;
            c.Bars = style != 6;
            c.Dot |= style == 6;
            c.Style = style == 3 || style == 4 || style == 8 || style == 9 ? 4 : style == 5 ? 5 : 2;
            return c;
        }

        public string Code()
        {
            byte Part(double v, double most = 255) => (byte)Math.Max(0, Math.Min(most, Math.Round(v)));
            var d = new byte[18];
            d[1] = 1;
            d[2] = (byte)(sbyte)Math.Max(-128, Math.Min(127, Math.Round(Gap * 10)));
            d[3] = Part(Outline * 2);
            d[4] = Part(R);
            d[5] = Part(G);
            d[6] = Part(B);
            d[7] = Part(A);
            d[8] = 3;                                          // (what Counter-Strike's own have for what isn't here)
            d[10] = (byte)(5 | (Outlined ? 8 : 0) | 10 << 4);
            d[11] = 5 | 3 << 4;
            d[12] = Part(Thickness * 10);
            d[13] = (byte)(Style << 1 | (Dot ? 0x10 : 0) | 0x40 | (Tee ? 0x80 : 0));
            d[14] = Part(Bars ? Length * 10 : 0);
            d[0] = (byte)d.Skip(1).Sum(x => x);
            var s = new StringBuilder("CSGO");
            for (int i = 0; i < 25; i++)
            {
                int rest = 0;
                for (int k = 0; k < d.Length; k++)
                {
                    rest = rest << 8 | d[k];
                    d[k] = (byte)(rest / 57);
                    rest %= 57;
                }
                s.Append(i % 5 == 0 ? "-" : "").Append(Letters[rest]);
            }
            return s.ToString();
        }

        // the pixels it's made of, from the middle of the screen
        public List<(Rectangle At, bool Edge)> Shape(int height, double open = 0, double longer = 0)
        {
            double k = height / 480.0;
            int Round(double v) => (int)Math.Floor(v + 0.5);
            int length = Length > 0 ? Round(Length * k + longer) : 0, thick = Math.Max(1, Round(Thickness * k)), d = Round((Gap + 4) * k + open), edge = Outlined ? Math.Max(1, Round(Outline)) : 0, half = thick / 2, odd = thick & 1;
            var parts = new List<Rectangle>();
            if (Bars && length > 0)
            {
                parts.Add(new Rectangle(-d - length, -half, length, thick));
                parts.Add(new Rectangle(d + odd, -half, length, thick));
                if (!Tee)
                    parts.Add(new Rectangle(-half, -d - length, thick, length));
                parts.Add(new Rectangle(-half, d + odd, thick, length));
            }
            if (Dot)
                parts.Add(new Rectangle(-half, -half, thick, thick));
            return (edge > 0 ? parts.Select(p => (Rectangle.Inflate(p, edge, edge), true)) : new (Rectangle, bool)[0]).Concat(parts.Select(p => (p, false))).ToList();
        }
    }

    // what the game reads
    sealed class ViewFile
    {
        public int Kick = 100, Shake = 100;
        public string Code = "";
        public bool On, Spread; // Spread: it opens as far as the weapon's bullets can go (crosshair_spread.inl)
        public int Amount = 100, Stretch, Jump, Close = 200;
        // the weapon in hand (view_weapon.inl): tenths of a unit from the game's place, its field of view, and how much of each movement
        public int GunRight, GunForward, GunUp, GunFov = 90, GunWalk = 100, CameraWalk = 100, GunLag, GunCamera = 100;
        public bool GunSide;
        public int Filter = 0; // texture_filter.inl: textures sharp in the distance, 2 to 16
        public int MvpMusic = 1; // music_kit.inl: the music kit of whoever is the best of the round is heard (cl_mvp_music)
        public int Holes = 1; // bullet_holes.inl: the marks of bullets by what they hit
        public int Hud; // hud_style.inl: 0 as the mode has it, 1 the new HUD, 2 the old one
        public int Shoulder = 1, Third, ThirdBack = 110; // view_third.inl: the camera of third person (0 as the game, 1 right, 2 left); in every mode; how far behind
        public int Feet = 1, Tracers, Combos; // own_effects.inl: a tracer every how many bullets, one's own legs, the signs of the combos (1: one's own, 2: everybody's)

        // the view's width, typed in the game's console (view_fov.inl: fov_angle, fov_horplus, fov_lerp): kept as it is
        public readonly List<string> Fov = new List<string>();

        static string Name(string game) => Path.Combine(game, "Bin", "botassist_view.txt");

        public static ViewFile Read(string game)
        {
            var v = new ViewFile();
            if (!File.Exists(Name(game)))
                return v;
            v.On = true;
            foreach (var l in File.ReadAllLines(Name(game)).Select(l => l.Split(new[] { '=' }, 2)).Where(l => l.Length == 2))
            {
                int n = int.TryParse(l[1].Trim(), out int x) ? x : 100;
                switch (l[0].Trim())
                {
                    case "kick": v.Kick = Math.Max(0, Math.Min(100, n)); break;
                    case "shake": v.Shake = Math.Max(0, Math.Min(100, n)); break;
                    case "crosshair": v.Code = l[1].Trim(); break;
                    case "crosshair_on": v.On = n != 0; break;
                    case "crosshair_moves": v.Spread = l[1].Trim() == "spread"; break;
                    case "crosshair_amount": v.Amount = Math.Max(0, Math.Min(300, n)); break;
                    case "crosshair_stretch": v.Stretch = Math.Max(0, Math.Min(200, n)); break;
                    case "crosshair_jump": v.Jump = Math.Max(0, Math.Min(200, n)); break;
                    case "crosshair_close": v.Close = Math.Max(0, Math.Min(2000, n)); break;
                    case "gun_right": v.GunRight = Math.Max(-100, Math.Min(100, n)); break;
                    case "gun_forward": v.GunForward = Math.Max(-100, Math.Min(100, n)); break;
                    case "gun_up": v.GunUp = Math.Max(-100, Math.Min(100, n)); break;
                    case "gun_fov": v.GunFov = Math.Max(54, Math.Min(150, n)); break;
                    case "gun_walk": v.GunWalk = Math.Max(0, Math.Min(300, n)); break;
                    case "gun_walk_style": v.GunSide = l[1].Trim() == "side"; break;
                    case "camera_walk": v.CameraWalk = Math.Max(0, Math.Min(100, n)); break;
                    case "gun_lag": v.GunLag = Math.Max(0, Math.Min(300, n)); break;
                    case "gun_camera": v.GunCamera = Math.Max(0, Math.Min(200, n)); break;
                    case "tracers": v.Tracers = Math.Max(0, Math.Min(10, n)); break;
                    case "feet": v.Feet = Math.Max(0, Math.Min(1, n)); break;
                    case "shoulder": v.Shoulder = Math.Max(0, Math.Min(2, n)); break;
                    case "third": v.Third = Math.Max(0, Math.Min(1, n)); break;
                    case "third_distance": v.ThirdBack = Math.Max(50, Math.Min(250, n)); break;
                    case "combos": v.Combos = Math.Max(0, Math.Min(2, n)); break;
                    case "hud": v.Hud = Math.Max(0, Math.Min(2, n)); break;
                    case "filter": v.Filter = Math.Max(0, Math.Min(16, n)); break;
                    case "mvp_music": v.MvpMusic = Math.Max(0, Math.Min(1, n)); break;
                    case "holes": v.Holes = Math.Max(0, Math.Min(1, n)); break;
                    case "fov_angle": case "fov_horplus": case "fov_lerp": v.Fov.Add(l[0].Trim() + "=" + l[1].Trim() + "\r\n"); break;
                }
            }
            v.On &= v.Code.Length > 0;
            return v;
        }

        public void Write(string game)
        {
            string file = Name(game), fresh = file + ".new";
            File.WriteAllText(fresh, "kick=" + Kick + "\r\nshake=" + Shake + "\r\ncrosshair=" + Code + "\r\ncrosshair_on=" + (On ? 1 : 0) + "\r\ncrosshair_moves=" + (Spread ? "spread" : "code") +
                "\r\ncrosshair_amount=" + Amount + "\r\ncrosshair_stretch=" + Stretch + "\r\ncrosshair_jump=" + Jump + "\r\ncrosshair_close=" + Close +
                "\r\ngun_right=" + GunRight + "\r\ngun_forward=" + GunForward + "\r\ngun_up=" + GunUp + "\r\ngun_fov=" + GunFov + "\r\ngun_walk=" + GunWalk + "\r\ngun_walk_style=" + (GunSide ? "side" : "game") +
                "\r\ncamera_walk=" + CameraWalk + "\r\ngun_lag=" + GunLag + "\r\ngun_camera=" + GunCamera +
                "\r\ntracers=" + Tracers + "\r\nfeet=" + Feet + "\r\ncombos=" + Combos + "\r\nholes=" + Holes + "\r\nmvp_music=" + MvpMusic + "\r\nhud=" + Hud + "\r\nfilter=" + Filter + "\r\nshoulder=" + Shoulder + "\r\nthird=" + Third + "\r\nthird_distance=" + ThirdBack + "\r\n" + string.Concat(Fov), new UTF8Encoding(false));
            if (File.Exists(file))
                File.Replace(fresh, file, null);
            else
                File.Move(fresh, file);
        }
    }

    // how it moves in the window: somebody who fires a burst of an AK-47 standing, then running, over and over. The same sums as
    // the game's side (crosshair_spread.inl), with that weapon's own spread and the opening the game gives it
    sealed class CrosshairMoves
    {
        public double Open, Longer;
        public string Doing = "";
        double at, wide = Standing, shot = Standing, shotAt = -9, smooth, jump, game;
        int fired;
        const double Round = 5.6, Standing = 0.0275 * 0.35, Running = 0.04 + 0.07 * 0.35;

        static double Ease(double from, double to, double dt, double seconds) => to + (from - to) * Math.Exp(-dt / seconds);

        public void Step(double dt, ViewFile f, Crosshair c, int height)
        {
            at += dt;
            double t = at % Round, k = height / 480.0;
            bool runs = t > Round / 2;
            double into = runs ? t - Round / 2 : t;
            Doing = runs ? "Running" : "Standing";
            // ten shots, from half a second on
            int shots = into < 0.5 ? 0 : Math.Min(10, 1 + (int)((into - 0.5) / 0.1));
            if (shots > fired)
            {
                int n = shots - 1;
                double accuracy = Math.Min(1.25, n * n * n / 200.0 + 0.35);
                shot = runs ? 0.04 + 0.07 * accuracy : 0.0275 * accuracy;
                shotAt = at;
                jump = 1;
                game = Math.Min(11, game + 3);
            }
            else
            {
                jump = Ease(jump, 0, dt, 0.05);
                game = Ease(game, 0, dt, 0.25);
            }
            fired = shots;
            double close = Math.Max(0.01, f.Close / 3000.0), to = runs ? Running : Standing;
            if (at - shotAt < 0.12)
                to = Math.Max(to, shot);
            wide = Ease(wide, to, dt, to > wide ? 0.025 : close);
            if (f.Spread)
                Open = Math.Max(0, wide * height * 8 / 9 * f.Amount / 100 - Math.Max(0, (c.Gap + 4) * k)); // (16:9: 90 degrees across)
            else
            {
                double its = (c.Style == 1 || c.Style == 4 ? 0 : c.Style == 5 ? game : game + (runs ? 2 : 0)) * height * 16 / 9 / 640 * f.Amount / 100;
                Open = smooth = its >= smooth ? its : Ease(smooth, its, dt, close);
            }
            Open = !f.Spread && (c.Style == 1 || c.Style == 4) ? 0 : Math.Min(Open + jump * f.Jump / 100.0 * height / 60, height / 2.5);
            Longer = Open * f.Stretch / 100;
        }
    }

    sealed class CrosshairForm : Form
    {
        // how it looks, twice as big, on something like a match, and at its real size on dark and on light
        sealed class Preview : Control
        {
            public Crosshair Cross;
            public CrosshairMoves Moves; // null: still
            public int Lines = 1080;
            public Preview() { SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer, true); }
            protected override void OnPaint(PaintEventArgs e)
            {
                var g = e.Graphics;
                int small = Moves != null ? 0 : 92; // (moving: the whole picture, at its real size, or it opens out of it)
                var big = new Rectangle(0, 0, Width, Height - small);
                using (var sky = new SolidBrush(Color.FromArgb(118, 138, 150)))
                using (var wall = new SolidBrush(Color.FromArgb(158, 138, 104)))
                using (var shade = new SolidBrush(Color.FromArgb(70, 62, 50)))
                using (var floor = new SolidBrush(Color.FromArgb(126, 112, 88)))
                {
                    g.FillRectangle(sky, big);
                    g.FillRectangle(wall, 0, big.Height / 4, big.Width, big.Height);
                    g.FillRectangle(shade, big.Width / 2, big.Height / 3, big.Width / 3, big.Height);
                    g.FillRectangle(floor, 0, big.Height * 3 / 4, big.Width, big.Height);
                }
                Draw(g, big, Moves != null ? 1 : 2);
                if (Moves != null)
                {
                    TextRenderer.DrawText(g, Lang.T(Moves.Doing), Font, new Rectangle(big.X, big.Bottom - 28, big.Width, 24), Color.White, TextFormatFlags.HorizontalCenter | TextFormatFlags.NoPrefix);
                    return;
                }
                g.FillRectangle(Brushes.Black, 0, big.Height, Width / 2, small);
                g.FillRectangle(Brushes.White, Width / 2, big.Height, Width - Width / 2, small);
                Draw(g, new Rectangle(0, big.Height, Width / 2, small), 1);
                Draw(g, new Rectangle(Width / 2, big.Height, Width - Width / 2, small), 1);
            }
            void Draw(Graphics g, Rectangle at, int times)
            {
                if (Cross == null)
                    return;
                g.SetClip(at);
                foreach (var (r, edge) in Cross.Shape(Lines, Moves?.Open ?? 0, Moves?.Longer ?? 0))
                    using (var b = new SolidBrush(edge ? Color.FromArgb(Cross.A, 0, 0, 0) : Color.FromArgb(Cross.A, Cross.R, Cross.G, Cross.B)))
                        g.FillRectangle(b, at.X + at.Width / 2 + r.X * times, at.Y + at.Height / 2 + r.Y * times, r.Width * times, r.Height * times);
                g.ResetClip();
            }
        }

        static readonly (string Name, string Code)[] Ready =
        {
            ("Classic", new Crosshair().Code()),
            ("Small", new Crosshair { Length = 2, Thickness = 0.5, Gap = -3, R = 0, G = 255, B = 255 }.Code()),
            ("Dot", new Crosshair { Bars = false, Dot = true, Thickness = 1.5, R = 255, G = 60, B = 60, Outlined = true }.Code()),
            ("T with outline", new Crosshair { Tee = true, Length = 4, Gap = -1, Outlined = true, R = 255, G = 255, B = 255 }.Code()),
            ("It moves with the aim", new Crosshair { Style = 2, Length = 4, Gap = -2, R = 255, G = 230, B = 0 }.Code()),
        };
        // the kinds of movement, and which of the numbers of the codes they are
        static readonly (string Name, int Style)[] Kinds = { ("Always still", 4), ("Opens when you shoot", 5), ("Opens as the aim gets worse", 2), ("The weapon's real spread", 0) };

        readonly string game;
        readonly Logger log;
        readonly ViewFile file;
        Crosshair cross;
        readonly Preview preview = new Preview { Bounds = new Rectangle(16, 54, 330, 330) };
        readonly TextBox code = new TextBox { Bounds = new Rectangle(16, 422, 330, 28), BackColor = Theme.Field, ForeColor = Theme.Text, BorderStyle = BorderStyle.FixedSingle };
        readonly Label said = new Label { Bounds = new Rectangle(16, 490, 330, 40), ForeColor = Theme.Muted, UseMnemonic = false };
        readonly Toggle on, bars, dot, tee, outlined;
        readonly Slider length, thickness, gap, outline, red, green, blue, alpha, kick, shake, amount, stretch, jump, close, gunRight, gunForward, gunUp, gunFov, gunWalk, cameraWalk, gunLag, gunCamera;
        readonly Toggle gunSide, feet, holes, third;
        static readonly (string Name, int Value)[] TracerKinds = { ("As in the game", 0), ("Every bullet", 1), ("One of every two", 2), ("One of every three", 3), ("One of every five", 5) };
        static readonly (string Name, int Value)[] ComboKinds = { ("Off", 0), ("My kills", 1), ("Everybody's kills", 2) };
        static readonly (string Name, int Value)[] Shoulders = { ("Behind the head, as the game", 0), ("Over the right shoulder", 1), ("Over the left shoulder", 2) };
        static readonly (string Name, int Value)[] Huds = { ("As each mode has it", 0), ("The new one in every mode", 1), ("The old one in every mode", 2) };
        static readonly (string Name, int Value)[] Filters = { ("As the game has them", 0), ("2x", 2), ("4x", 4), ("8x", 8), ("16x", 16) };
        readonly ComboBox tracers, combos, shoulder, hud, filter;
        readonly Slider thirdBack;
        readonly GunPreview gun;
        readonly ComboBox kind = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, BackColor = Theme.Field, ForeColor = Theme.Text, Bounds = new Rectangle(190, 8, 344, 28) };
        readonly Panel[] pages = new Panel[5];
        readonly FlatButton[] tabs = new FlatButton[5];
        readonly Timer moves = new Timer { Interval = 15 };
        readonly CrosshairMoves movement = new CrosshairMoves();
        readonly FlatButton pick;
        readonly Timer later = new Timer { Interval = 250 };
        bool filling;

        public CrosshairForm(string game, Logger log)
        {
            this.game = game;
            this.log = log;
            file = ViewFile.Read(game);
            cross = Crosshair.Read(file.Code) ?? new Crosshair();
            Text = Lang.T("Crosshair and camera");
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = MinimizeBox = false;
            StartPosition = FormStartPosition.CenterParent;
            ClientSize = new Size(920, 664);
            preview.Lines = Math.Max(480, Screen.PrimaryScreen.Bounds.Height);

            Control page = this;
            Toggle Switch(string text, Rectangle at, Action<bool> put)
            {
                var t = new Toggle { Text = Lang.T(text), Bounds = at };
                t.CheckedChanged += (s, e) => { if (!filling) { put(t.Checked); Changed(true); } };
                page.Controls.Add(t);
                return t;
            }
            Slider Bar(string text, int row, double min, double max, double step, double normal, Action<double> put, string unit = "")
            {
                var b = new Slider { Text = Lang.T(text), AccessibleName = Lang.T(text), Min = min, Max = max, Step = step, Default = normal, Unit = unit, Bounds = new Rectangle(0, row, 534, 28), BackColor = Theme.Panel };
                b.Moved += done => { put(b.Value); Changed(true); };
                page.Controls.Add(b);
                return b;
            }
            FlatButton Button(string text, Rectangle at, Action click, bool primary = false)
            {
                var b = new FlatButton { Text = Lang.T(text), Primary = primary, Font = Theme.Display(15), Bounds = at };
                b.Click += (s, e) => click();
                page.Controls.Add(b);
                return b;
            }
            void Head(string text, int y, int w) => page.Controls.Add(new Label { Text = Lang.T(text), Font = Theme.Display(18), ForeColor = Theme.Accent, Bounds = new Rectangle(0, y, w, 26), UseMnemonic = false });
            void Note(string text, int y, int h) => page.Controls.Add(new Label { Text = Lang.T(text), ForeColor = Theme.Muted, Bounds = new Rectangle(0, y, 534, h), UseMnemonic = false });

            on = Switch("Use my own crosshair", new Rectangle(16, 16, 330, 28), v => file.On = v);
            for (int n = 0; n < 5; n++)
            {
                int which = n;
                tabs[n] = Button(new[] { "Shape", "Movement", "Camera", "Weapon", "Effects" }[n], new Rectangle(370 + 108 * n, 14, 102, 32), () => Open(which));
                pages[n] = new Panel { Bounds = new Rectangle(370, 58, 534, 536), BackColor = Theme.Panel, Visible = false };
            }

            page = pages[0];
            bars = Switch("Lines", new Rectangle(0, 4, 260, 28), v => { cross.Bars = v; if (v && cross.Length < 0.5) cross.Length = 5; });
            dot = Switch("Dot in the middle", new Rectangle(270, 4, 264, 28), v => cross.Dot = v);
            tee = Switch("Without the line above", new Rectangle(0, 38, 260, 28), v => cross.Tee = v);
            outlined = Switch("Black outline", new Rectangle(270, 38, 264, 28), v => cross.Outlined = v);
            length = Bar("Length", 78, 0, 25, 0.5, 5, v => cross.Length = v);
            thickness = Bar("Thickness", 108, 0.5, 10, 0.5, 1, v => cross.Thickness = v);
            gap = Bar("Gap", 138, -5, 12, 0.5, 0, v => cross.Gap = v);
            outline = Bar("Width of the outline", 168, 0.5, 3, 0.5, 1, v => cross.Outline = v);
            Head("Its colour", 216, 300);
            pick = Button("Choose a colour...", new Rectangle(320, 214, 214, 30), Pick);
            red = Bar("Red", 256, 0, 255, 1, 50, v => cross.R = (int)v);
            green = Bar("Green", 286, 0, 255, 1, 250, v => cross.G = (int)v);
            blue = Bar("Blue", 316, 0, 255, 1, 50, v => cross.B = (int)v);
            alpha = Bar("Opacity", 346, 0, 255, 1, 255, v => cross.A = (int)v);

            page = pages[1];
            page.Controls.Add(new Label { Text = Lang.T("How it opens"), ForeColor = Theme.Muted, Bounds = new Rectangle(0, 12, 186, 24), UseMnemonic = false });
            foreach (var k in Kinds)
                kind.Items.Add(Lang.T(k.Name));
            kind.AccessibleName = Lang.T("How it opens");
            kind.SelectedIndexChanged += (s, e) =>
            {
                if (filling)
                    return;
                file.Spread = Kinds[kind.SelectedIndex].Style == 0;
                if (!file.Spread)
                    cross.Style = Kinds[kind.SelectedIndex].Style;
                Changed(true);
            };
            page.Controls.Add(kind);
            amount = Bar("How much", 52, 25, 300, 5, 100, v => file.Amount = (int)v, "%");
            stretch = Bar("Lines get longer", 82, 0, 200, 5, 0, v => file.Stretch = (int)v, "%");
            jump = Bar("Jump at each shot", 112, 0, 200, 5, 0, v => file.Jump = (int)v, "%");
            close = Bar("Time to close", 142, 0, 1000, 20, 200, v => file.Close = (int)v, " ms");
            Button("Calm", new Rectangle(0, 190, 170, 32), () => Movement(100, 0, 0, 300));
            Button("Lively", new Rectangle(178, 190, 170, 32), () => Movement(100, 40, 40, 220));
            Button("Snappy", new Rectangle(356, 190, 178, 32), () => Movement(130, 80, 100, 120));
            Note("With the real spread, the lines open up to where the weapon's bullets can go: standing, crouched, running or in the air, and more and more while you hold the trigger. It works with the game's crosshair too.", 240, 74);
            Note("Each weapon shows its own from its first shot on. Weapons that don't fire bullets open as the game's do.", 322, 56);

            page = pages[2];
            kick = Bar("Kick when you shoot", 6, 0, 100, 5, 100, v => file.Kick = (int)v, "%");
            shake = Bar("Shake by explosions", 36, 0, 100, 5, 100, v => file.Shake = (int)v, "%");
            Button("Reduced (60%)", new Rectangle(0, 82, 170, 32), () => Camera(60));
            Button("The game's (100%)", new Rectangle(178, 82, 170, 32), () => Camera(100));
            Button("Still (0%)", new Rectangle(356, 82, 178, 32), () => Camera(0));
            Note("The camera moves less, but the crosshair and the weapon in your hands move as always: the shots still go where the crosshair is. With a scope the camera moves as always.", 130, 80);

            page = pages[3];
            gunRight = Bar("To the right", 6, -10, 10, 0.1, 0, v => file.GunRight = (int)Math.Round(v * 10));
            gunForward = Bar("Forward", 36, -10, 10, 0.1, 0, v => file.GunForward = (int)Math.Round(v * 10));
            gunUp = Bar("Up", 66, -10, 10, 0.1, 0, v => file.GunUp = (int)Math.Round(v * 10));
            gunFov = Bar("Field of view", 96, 54, 150, 1, 90, v => file.GunFov = (int)v, "\u00B0");
            Button("The game's", new Rectangle(0, 136, 128, 32), () => Gun(0, 0, 0, 90));
            Button("Bigger", new Rectangle(134, 136, 94, 32), () => Gun(0, 0, -5, 78));
            Button("Smaller", new Rectangle(234, 136, 94, 32), () => Gun(0, 0, 0, 104));
            Button("Aside", new Rectangle(334, 136, 94, 32), () => Gun(25, 0, -10, 84));
            Button("Middle", new Rectangle(434, 136, 100, 32), () => Gun(-55, -10, -10, 90));
            gunWalk = Bar("Moves when walking", 190, 0, 300, 5, 100, v => file.GunWalk = (int)v, "%");
            gunSide = Switch("From side to side, instead of forward and back", new Rectangle(0, 222, 534, 28), v => file.GunSide = v);
            gunLag = Bar("Falls behind when turning", 256, 0, 300, 5, 0, v => file.GunLag = (int)v, "%");
            cameraWalk = Bar("The camera when walking", 286, 0, 100, 5, 100, v => file.CameraWalk = (int)v, "%");
            gunCamera = Bar("The weapon's own camera", 316, 0, 200, 5, 100, v => file.GunCamera = (int)v, "%");
            Note("The last one is for weapons whose animations move the camera: those of mods with a bone called \"camera\". Where the shots go never changes.", 354, 56);
            Note("In the game's console too, as in CS:GO: viewmodel_fov, viewmodel_offset_x, _y and _z, viewmodel_presetpos 0 to 4, viewmodel_bob, viewmodel_bob_style, viewmodel_lag, viewmodel_camera and camera_bob.", 416, 78);

            page = pages[2];
            ComboBox Choice(string text, int row, (string Name, int Value)[] all, Action<int> put)
            {
                page.Controls.Add(new Label { Text = Lang.T(text), ForeColor = Theme.Text, Bounds = new Rectangle(0, row + 4, 250, 24), UseMnemonic = false, AutoEllipsis = true });
                var c = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, BackColor = Theme.Field, ForeColor = Theme.Text, Bounds = new Rectangle(256, row, 278, 28), AccessibleName = Lang.T(text) };
                foreach (var a in all)
                    c.Items.Add(Lang.T(a.Name));
                c.SelectedIndexChanged += (s, e) => { if (!filling && c.SelectedIndex >= 0) { put(all[c.SelectedIndex].Value); Changed(true); } };
                page.Controls.Add(c);
                return c;
            }
            Head("Third person", 226, 534);
            shoulder = Choice("The camera", 260, Shoulders, v => file.Shoulder = v);
            Note("In the modes seen from behind (Manhunt, Beast...) and with the weapons that change to it. The shots go where the crosshair is.", 296, 46);
            third = Switch("Third person in every mode", new Rectangle(0, 350, 534, 28), v => file.Third = v ? 1 : 0);
            thirdBack = Bar("How far behind", 384, 50, 250, 5, 110, v => file.ThirdBack = (int)v);
            Note("It goes to first person while you look through a scope. In the game's console too: cl_shoulder 0, 1 or 2, cl_thirdperson 0 or 1 and cl_thirdperson_distance. For a key: bind v \"cl_thirdperson toggle\".", 420, 66);
            filter = Choice("Sharp textures in the distance", 494, Filters, v => file.Filter = v);
            page = pages[4];
            tracers = Choice("Bullet tracers", 6, TracerKinds, v => file.Tracers = v);
            Note("A line of light behind the bullets. Some of the game's weapons have their own; this gives them to all.", 40, 46);
            feet = Switch("See my own legs when I look down", new Rectangle(0, 100, 534, 28), v => file.Feet = v ? 1 : 0);
            Note("They stand, walk, run, crouch and jump as you do. Only you see them.", 132, 46);
            combos = Choice("Kill combos", 192, ComboKinds, v => file.Combos = v);
            Note("\"3 COMBO!\" over whoever you kill, for kills with less than five seconds between them, and a sign for head shots, knife and grenades.", 226, 66);
            holes = Switch("Bullet holes that depend on what they hit", new Rectangle(0, 276, 534, 28), v => file.Holes = v ? 1 : 0);
            Note("Concrete, metal, wood, tiles, earth, plastic, glass and snow, bigger or smaller by the calibre, instead of black dots.", 306, 46);
            Note("All of this is only on your screen, in anybody's match. In the game's console too: cl_tracers, cl_feet, cl_combos and cl_holes. For bodies that burst, the room's host has Extra Settings > Blood.", 354, 62);
            hud = Choice("The match's HUD", 430, Huds, v => file.Hud = v);
            Note("The new one has white numbers and your character's picture, the old one (Metal Arena, Bazooka Battle...) yellow numbers and boxes. In the console: cl_hud_style 0, 1 or 2.", 464, 68);
            page = this;
            gun = new GunPreview(game, file) { Location = new Point(16, 54), Visible = false };
            Controls.Add(gun);

            Controls.Add(new Label { Text = Lang.T("Its code (Counter-Strike's work too)"), ForeColor = Theme.Muted, Bounds = new Rectangle(16, 396, 330, 22), UseMnemonic = false, AutoEllipsis = true });
            code.AccessibleName = Lang.T("Its code (Counter-Strike's work too)");
            code.TextChanged += (s, e) => { if (!filling) Take(code.Text); };
            Button("Copy", new Rectangle(16, 454, 161, 32), Copy);
            Button("Paste", new Rectangle(185, 454, 161, 32), Paste);
            var menu = new ContextMenuStrip { Renderer = new DarkMenuRenderer(), Font = Font };
            foreach (var r in Ready)
                menu.Items.Add(Lang.T(r.Name), null, (s, e) => Take(r.Code));
            FlatButton ready = null;
            ready = Button("Ready-made ones...", new Rectangle(16, 536, 330, 32), () => menu.Show(ready, new Point(0, ready.Height)));
            Controls.Add(new Label { Text = Lang.T("It's kept as you change it, and seen at once in a match that's on. Weapons with a crosshair of their own keep it."), ForeColor = Theme.Muted, Bounds = new Rectangle(16, 614, 710, 40), UseMnemonic = false });
            Button("Close", new Rectangle(762, 616, 142, 34), Close, true);
            Controls.AddRange(new Control[] { preview, code, said });
            Controls.AddRange(pages);
            moves.Tick += (s, e) => { movement.Step(moves.Interval / 1000.0, file, cross, preview.Lines); preview.Invalidate(); };
            later.Tick += (s, e) => Keep();
            FormClosing += (s, e) => { if (later.Enabled) Keep(); };
            FormClosed += (s, e) => { later.Dispose(); moves.Dispose(); };
            Open(0);
            Fill();
        }

        // the page of its shape, of its movement (seen in the picture, over and over) or of the camera
        public void Open(int which)
        {
            for (int n = 0; n < pages.Length; n++)
            {
                pages[n].Visible = n == which;
                tabs[n].Primary = n == which;
                tabs[n].Invalidate();
            }
            gun.Visible = which == 3;
            preview.Visible = which != 3;
            preview.Moves = which == 1 ? movement : null;
            moves.Enabled = which == 1;
            preview.Invalidate();
        }

        // (for its picture: the movement at some moment of it)
        public Bitmap GunSeen => gun.Visible && gun.Loaded ? gun.Seen() : null;
        public bool GunReady => !gun.Visible || gun.Loaded;
        public void Pass(double seconds)
        {
            if (gun.Visible)
            {
                gun.Stop(seconds);
                return;
            }
            moves.Stop();
            for (double t = 0; t < seconds; t += 0.005)
                movement.Step(0.005, file, cross, preview.Lines);
            preview.Refresh();
        }

        void Gun(int right, int forward, int up, int fov)
        {
            file.GunRight = right;
            file.GunForward = forward;
            file.GunUp = up;
            file.GunFov = fov;
            Changed(true);
        }

        void Movement(int much, int longer, int jumps, int closes)
        {
            file.Amount = much;
            file.Stretch = longer;
            file.Jump = jumps;
            file.Close = closes;
            Changed(true);
        }

        void Fill()
        {
            filling = true;
            on.Checked = file.On;
            bars.Checked = cross.Bars && cross.Length > 0;
            dot.Checked = cross.Dot;
            tee.Checked = cross.Tee;
            outlined.Checked = cross.Outlined;
            length.Value = cross.Length;
            thickness.Value = cross.Thickness;
            gap.Value = cross.Gap;
            outline.Value = cross.Outline;
            red.Value = cross.R;
            green.Value = cross.G;
            blue.Value = cross.B;
            alpha.Value = cross.A;
            kick.Value = file.Kick;
            shake.Value = file.Shake;
            amount.Value = file.Amount;
            stretch.Value = file.Stretch;
            jump.Value = file.Jump;
            close.Value = file.Close;
            gunRight.Value = file.GunRight / 10.0;
            gunForward.Value = file.GunForward / 10.0;
            gunUp.Value = file.GunUp / 10.0;
            gunFov.Value = file.GunFov;
            gunWalk.Value = file.GunWalk;
            gunSide.Checked = file.GunSide;
            gunLag.Value = file.GunLag;
            cameraWalk.Value = file.CameraWalk;
            gunCamera.Value = file.GunCamera;
            feet.Checked = file.Feet > 0;
            third.Checked = file.Third > 0;
            thirdBack.Value = file.ThirdBack;
            shoulder.SelectedIndex = file.Shoulder;
            holes.Checked = file.Holes > 0;
            hud.SelectedIndex = file.Hud;
            filter.SelectedIndex = file.Filter >= 16 ? 4 : file.Filter >= 8 ? 3 : file.Filter >= 4 ? 2 : file.Filter >= 2 ? 1 : 0;
            tracers.SelectedIndex = Math.Max(0, Array.FindLastIndex(TracerKinds, k => k.Value <= file.Tracers));
            combos.SelectedIndex = file.Combos;
            kind.SelectedIndex = file.Spread ? 3 : cross.Style == 5 ? 1 : cross.Style == 4 || cross.Style == 1 ? 0 : 2;
            outline.Enabled = cross.Outlined;
            length.Enabled = gap.Enabled = tee.Enabled = bars.Checked;
            amount.Enabled = stretch.Enabled = jump.Enabled = close.Enabled = file.Spread || cross.Style != 1 && cross.Style != 4;
            if (!code.Focused)
                code.Text = cross.Code();
            preview.Cross = cross;
            preview.Invalidate();
            filling = false;
        }

        // whatever is changed about it puts it on, but for its own switch
        void Changed(bool keep)
        {
            Say("");
            Fill();
            if (keep)
            {
                later.Stop();
                later.Start();
            }
        }

        void Say(string text, bool bad = false)
        {
            said.ForeColor = bad ? Theme.Warn : Theme.Muted;
            said.Text = Lang.T(text);
        }

        void Keep()
        {
            later.Stop();
            try
            {
                file.Code = cross.Code();
                file.Write(game);
            }
            catch (Exception ex)
            {
                log("Crosshair and camera: " + ex.Message);
                Say(ex.Message, true);
            }
        }

        void Camera(int percent)
        {
            file.Kick = file.Shake = percent;
            Changed(true);
        }

        void Take(string text)
        {
            var c = Crosshair.Read(text);
            if (c == null)
            {
                Say(string.IsNullOrWhiteSpace(text) ? "" : "That code can't be read. They look like CSGO-xxxxx-xxxxx-xxxxx-xxxxx-xxxxx.", true);
                return;
            }
            cross = c;
            file.On = true;
            Changed(true);
        }

        void Copy()
        {
            try
            {
                Clipboard.SetText(cross.Code());
                Say("Copied.");
            }
            catch (System.Runtime.InteropServices.ExternalException ex) { Say(ex.Message, true); } // (another program has the clipboard)
        }

        void Paste()
        {
            try
            {
                var text = Clipboard.GetText();
                preview.Focus();
                if (text.Trim().Length == 0)
                    Say("There's no code to paste.", true);
                else
                    Take(text);
            }
            catch (System.Runtime.InteropServices.ExternalException ex) { Say(ex.Message, true); }
        }

        void Pick()
        {
            using (var d = new ColorDialog { FullOpen = true, Color = Color.FromArgb(cross.R, cross.G, cross.B) })
                if (d.ShowDialog(this) == DialogResult.OK)
                {
                    cross.R = d.Color.R;
                    cross.G = d.Color.G;
                    cross.B = d.Color.B;
                    Changed(true);
                }
        }
    }
}
