// A HUD of the player's own: the health, the ammunition and the rest as they like them, instead of the game's or over it. The ones
// to start from come with the launcher (mod/huds), the player's are in Bin\botassist_huds and the mods' in their "huds" folder; the
// one in use is Bin\botassist_hud.json, which the game looks at once a second (botassist's hud_custom.inl, where the format is), so
// what is changed here is seen in a match at once.
using System;
using System.Collections;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace CsnzLauncher
{
    // one thing of a HUD, as the file has it: what this window doesn't know stays in it
    sealed class HudPart
    {
        public readonly Dictionary<string, object> Json;
        public HudPart(Dictionary<string, object> json) { Json = json; }
        public HudPart Copy() => new HudPart(new Dictionary<string, object>(Json));
        public string S(string key, string def = "") => Json.TryGetValue(key, out var v) && v is string s ? s : def;
        public float F(string key, float def = 0) =>
            Json.TryGetValue(key, out var v) && v != null && !(v is string) && !(v is bool) && !(v is IEnumerable) ? Convert.ToSingle(v, CultureInfo.InvariantCulture) : def;
        public bool B(string key, bool def) => Json.TryGetValue(key, out var v) && v is bool b ? b : def;
        public void Put(string key, object value)
        {
            if (value == null || value is string s && s.Length == 0)
                Json.Remove(key);
            else
                Json[key] = value;
        }
        public string Type => S("type", "text");
        public int AX => S("at", "bottom left").Contains("left") ? 0 : S("at", "bottom left").Contains("right") ? 2 : 1;
        public int AY => S("at", "bottom left").Contains("top") ? 0 : S("at", "bottom left").Contains("bottom") ? 2 : 1;
        public Color Colour(string key, Color def)
        {
            var s = S(key);
            if (!Regex.IsMatch(s, "^#[0-9A-Fa-f]{6}([0-9A-Fa-f]{2})?$"))
                return def;
            uint n = Convert.ToUInt32(s.Substring(1), 16);
            return s.Length == 9 ? Color.FromArgb((int)(n & 255), (int)(n >> 24), (int)(n >> 16 & 255), (int)(n >> 8 & 255)) : Color.FromArgb(255, (int)(n >> 16), (int)(n >> 8 & 255), (int)(n & 255));
        }
        public void PutColour(string key, Color c) => Json[key] = "#" + c.R.ToString("x2") + c.G.ToString("x2") + c.B.ToString("x2") + (c.A == 255 ? "" : c.A.ToString("x2"));
        public string Title
        {
            get
            {
                switch (Type)
                {
                    case "bar": return Lang.T("Bar") + ": " + S("value", "health");
                    case "box": return Lang.T("Box");
                    case "picture": return Lang.T("Picture") + ": " + S("file").Split('/').Last();
                    default: return Lang.T("Text") + ": " + S("text");
                }
            }
        }
    }

    sealed class HudFile
    {
        public string Name = "", About = "", From = ""; // From: the file it was opened from ("" one of the launcher's)
        public string Mod;                               // the mod's name, if it's one's
        public readonly List<string> Hide = new List<string>();
        public readonly List<HudPart> Parts = new List<HudPart>();
        public bool On = true;

        // what can be hidden of the game's, as botassist calls it
        public static readonly (string Key, string Name)[] Game =
        {
            ("health", "Health"), ("armor", "Armor"), ("ammo", "Ammo and weapons"), ("money", "Money"), ("clock", "Clock"), ("score", "Score"),
            ("plates", "Face and plates"), ("radar", "Radar"), ("kills", "Kill list"), ("icons", "Buy icons"), ("flashlight", "Flashlight"), ("speed", "Speed"),
        };

        public static string Folder(string game) => Path.Combine(game, "Bin", "botassist_huds");
        public static string Used(string game) => Path.Combine(game, "Bin", "botassist_hud.json");

        public static HudFile Read(string json)
        {
            var d = MiniJson.Parse(json) as Dictionary<string, object> ?? throw new FormatException("it isn't a HUD");
            var h = new HudFile();
            string S(string key) => d.TryGetValue(key, out var v) && v is string s ? s : "";
            h.Name = S("name");
            h.About = S("about");
            h.From = S("from");
            h.On = !(d.TryGetValue("on", out var on) && on is bool b) || b;
            if (d.TryGetValue("hide", out var hide) && hide is IEnumerable all && !(hide is string))
                h.Hide.AddRange(all.OfType<string>());
            if (d.TryGetValue("elements", out var parts) && parts is IEnumerable list && !(parts is string))
                h.Parts.AddRange(list.OfType<Dictionary<string, object>>().Select(p => new HudPart(p)));
            return h;
        }

        public string Text(bool used)
        {
            var sb = new StringBuilder("{\n");
            if (used)
                sb.Append("  \"on\": ").Append(On ? "true" : "false").Append(",\n  \"from\": ").Append(MiniJson.Serialize(From)).Append(",\n");
            sb.Append("  \"name\": ").Append(MiniJson.Serialize(Name)).Append(",\n");
            if (About.Length > 0)
                sb.Append("  \"about\": ").Append(MiniJson.Serialize(About)).Append(",\n");
            sb.Append("  \"hide\": ").Append(MiniJson.Serialize(Hide)).Append(",\n  \"elements\": [\n    ");
            return sb.Append(string.Join(",\n    ", Parts.Select(p => MiniJson.Serialize(p.Json)))).Append("\n  ]\n}\n").ToString();
        }

        public static void Write(string file, string text)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(file));
            File.WriteAllText(file + ".new", text, new UTF8Encoding(false));
            if (File.Exists(file))
                File.Replace(file + ".new", file, null);
            else
                File.Move(file + ".new", file);
        }

        // the launcher's, the player's and the mods'
        public static List<HudFile> All(string game)
        {
            var all = new List<HudFile>();
            var a = Assembly.GetExecutingAssembly();
            foreach (var name in a.GetManifestResourceNames().Where(n => n.StartsWith("CsnzLauncher.huds.")).OrderBy(n => n))
                using (var r = new StreamReader(a.GetManifestResourceStream(name), Encoding.UTF8))
                {
                    var h = Read(r.ReadToEnd());
                    h.From = "";
                    all.Add(h);
                }
            void Add(string folder, string mod)
            {
                if (Directory.Exists(folder))
                    foreach (var f in Directory.GetFiles(folder, "*.json").OrderBy(f => f))
                        try
                        {
                            var h = Read(File.ReadAllText(f, Encoding.UTF8));
                            h.From = f;
                            h.Mod = mod;
                            if (h.Name.Length == 0)
                                h.Name = Path.GetFileNameWithoutExtension(f);
                            all.Add(h);
                        }
                        catch { } // (somebody's half written one)
            }
            Add(Folder(game), null);
            foreach (var m in Mods.All(game).Where(m => m.Active))
                Add(Path.Combine(m.Folder, "huds"), m.Name);
            return all;
        }
    }

    sealed class HudForm : Form
    {
        // a match, with the HUD over it: parts are taken and moved with the mouse
        sealed class Preview : Control
        {
            public HudFile Hud;
            public HudPart Chosen;
            public bool Low; // hurt and with the magazine nearly empty
            public Func<string, Bitmap> PictureOf;
            public event Action<HudPart, bool> Moved; // done: let go of
            public event Action<HudPart> Picked;
            Point last;
            bool held;
            float restX, restY;

            public Preview()
            {
                SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.Selectable, true);
                TabStop = true;
                // a rainbow goes round here too
                turning.Tick += (s, e) => { if (Visible && Hud != null && Hud.Parts.Any(p => p.B("rainbow", false) && p.F("turn", 6) >= 0.1)) Invalidate(); };
                turning.Start();
            }

            readonly Timer turning = new Timer { Interval = 66 };

            protected override void Dispose(bool disposing)
            {
                if (disposing)
                    turning.Dispose();
                base.Dispose(disposing);
            }

            float Scale => Height / 1080f;

            bool Value(string name, out float v)
            {
                switch (name)
                {
                    case "health": v = Low ? 18 : 100; return true;
                    case "maxhealth": case "maxarmor": v = 100; return true;
                    case "armor": v = Low ? 12 : 85; return true;
                    case "clip": v = Low ? 4 : 24; return true;
                    case "maxclip": v = 30; return true;
                    case "ammo": v = 90; return true;
                    case "money": v = 4150; return true;
                    case "time": v = 94; return true;
                    case "kills": v = 12; return true;
                    case "deaths": v = 5; return true;
                    case "score_t": v = 3; return true;
                    case "score_ct": v = 5; return true;
                    case "speed": v = 250; return true;
                    case "fps": v = 100; return true;
                }
                v = 0;
                return false;
            }

            bool True(string rule, bool without)
            {
                var m = Regex.Match(rule, @"^\s*(\w+)\s*(<|>|=|!)=?\s*(-?[\d.]+)");
                if (!m.Success)
                    return without;
                float than = float.Parse(m.Groups[3].Value, CultureInfo.InvariantCulture);
                if (!Value(m.Groups[1].Value.ToLowerInvariant(), out float v))
                    return false;
                return m.Groups[2].Value == "<" ? v < than : m.Groups[2].Value == ">" ? v > than : m.Groups[2].Value == "=" ? v == than : v != than;
            }

            string Words(string text) => Regex.Replace(text, @"\{(\w+)\}", m =>
                m.Groups[1].Value == "weapon" ? "AK-47" : m.Groups[1].Value == "time" ? "1:34" : Value(m.Groups[1].Value, out float v) ? ((int)v).ToString() : "?");

            static readonly StringFormat Tight = new StringFormat(StringFormat.GenericTypographic) { FormatFlags = StringFormatFlags.MeasureTrailingSpaces | StringFormatFlags.NoWrap };
            static Font Letters(HudPart p, float scale) // (the game measures a letter from the top of its line to the bottom)
            {
                var style = p.B("bold", false) ? FontStyle.Bold : FontStyle.Regular;
                FontFamily f;
                try { f = new FontFamily(p.S("font", "Tahoma")); } catch { f = new FontFamily("Tahoma"); }
                if (!f.IsStyleAvailable(style))
                    style = f.IsStyleAvailable(FontStyle.Regular) ? FontStyle.Regular : FontStyle.Bold;
                float line = (float)(f.GetCellAscent(style) + f.GetCellDescent(style)) / f.GetEmHeight(style);
                return new Font(f, Math.Max(1, p.F("size", 24) * scale / line), style, GraphicsUnit.Pixel);
            }

            RectangleF Place(Graphics g, HudPart p)
            {
                float s = Scale, w = p.F("w") * s, h = p.F("h") * s;
                if (p.Type == "text")
                    using (var f = Letters(p, s))
                    {
                        if (w < 1)
                            w = g.MeasureString(Words(p.S("text")), f, 9999, Tight).Width;
                        h = p.F("size", 24) * s;
                    }
                float x = p.F("x") * s, y = p.F("y") * s;
                return new RectangleF(p.AX == 0 ? x : p.AX == 2 ? Width - x - w : Width / 2f + x - w / 2, p.AY == 0 ? y : p.AY == 2 ? Height - y - h : Height / 2f + y - h / 2, w, h);
            }

            // as the game draws it (hud_custom.inl, HcRainbow)
            Color Rainbow(HudPart p, float at, int alpha)
            {
                double turn = p.F("turn", 6), hue = at / (Math.Max(20, p.F("spread", 430)) * Scale) - (turn >= 0.1 ? Environment.TickCount / 1000.0 / turn % 1 : 0);
                hue = (hue - Math.Floor(hue)) * 6;
                int One(double by) => (int)(255 * (0.2 + 0.8 * Math.Max(0, Math.Min(1, Math.Abs((hue + by) % 6 - 3) - 1))));
                return Color.FromArgb(alpha, One(0), One(4), One(2));
            }

            void Fill(Graphics g, HudPart p, bool rainbow, bool rows, RectangleF r, float slant, Color c)
            {
                if (!rainbow || r.Width <= 0 || r.Height <= 0)
                {
                    Lean(g, r, slant, c);
                    return;
                }
                float all = rows ? r.Height : r.Width;
                int n = Math.Max(1, Math.Min(64, (int)(all / 3)));
                var before = g.SmoothingMode;
                g.SmoothingMode = SmoothingMode.None; // (no seams between the pieces)
                for (int k = 0; k < n; k++)
                {
                    float from = all * k / n, size = all / n;
                    var mine = Rainbow(p, (rows ? r.Y : r.X) + from + size / 2, c.A);
                    if (rows)
                        Lean(g, new RectangleF(r.X + slant * (r.Height - from) / r.Height, r.Y + from, r.Width, size), 0, mine);
                    else
                        Lean(g, new RectangleF(r.X + from, r.Y, size, r.Height), slant, mine);
                }
                g.SmoothingMode = before;
            }

            static void Lean(Graphics g, RectangleF r, float slant, Color c)
            {
                if (r.Width <= 0 || r.Height <= 0 || c.A == 0)
                    return;
                using (var b = new SolidBrush(c))
                    g.FillPolygon(b, new[] { new PointF(r.X + slant, r.Y), new PointF(r.Right + slant, r.Y), new PointF(r.Right, r.Bottom), new PointF(r.X, r.Bottom) });
            }

            void Paint(Graphics g, HudPart p)
            {
                if (!True(p.S("when"), true) && p != Chosen)
                    return;
                float s = Scale, slant = p.F("slant") * s;
                var r = Place(g, p);
                bool low = True(p.S("low"), false), rainbow = p.B("rainbow", false) && !low;
                var c = low ? p.Colour("lowColor", Color.FromArgb(255, 60, 50)) : p.Colour("color", Color.White);
                if (p.Type == "text")
                    using (var f = Letters(p, s))
                    {
                        var text = Words(p.S("text"));
                        float wide = g.MeasureString(text, f, 9999, Tight).Width;
                        var align = p.S("align");
                        int a = align == "left" ? 0 : align == "center" ? 1 : align == "right" ? 2 : p.AX;
                        float x = a == 0 ? r.X : a == 2 ? r.Right - wide : r.X + (r.Width - wide) / 2;
                        float by = Math.Max(1, p.F("size", 24) * s / 22);
                        if (p.B("shadow", true))
                            using (var b = new SolidBrush(Color.FromArgb(c.A * 7 / 10, 0, 0, 0)))
                                g.DrawString(text, f, b, x + by, r.Y + by, Tight);
                        if (rainbow)
                            foreach (char letter in text)
                            {
                                float one = g.MeasureString(letter.ToString(), f, 9999, Tight).Width;
                                using (var b = new SolidBrush(Rainbow(p, x + one / 2, c.A)))
                                    g.DrawString(letter.ToString(), f, b, x, r.Y, Tight);
                                x += one;
                            }
                        else
                            using (var b = new SolidBrush(c))
                                g.DrawString(text, f, b, x, r.Y, Tight);
                    }
                else if (p.Type == "box")
                    Fill(g, p, rainbow, r.Height > r.Width * 3, r, slant, c);
                else if (p.Type == "picture")
                {
                    var picture = PictureOf?.Invoke(p.S("file"));
                    if (picture != null)
                        using (var tint = new System.Drawing.Imaging.ImageAttributes())
                        {
                            if (rainbow)
                                c = Rainbow(p, r.X + r.Width / 2, c.A);
                            tint.SetColorMatrix(new System.Drawing.Imaging.ColorMatrix { Matrix00 = c.R / 255f, Matrix11 = c.G / 255f, Matrix22 = c.B / 255f, Matrix33 = c.A / 255f });
                            g.DrawImage(picture, Rectangle.Round(r), 0, 0, picture.Width, picture.Height, GraphicsUnit.Pixel, tint);
                        }
                    else
                        using (var pen = new Pen(Color.FromArgb(160, 255, 255, 255)))
                            g.DrawRectangle(pen, r.X, r.Y, r.Width, r.Height);
                }
                else
                {
                    if (!Value(p.S("value", "health"), out float v) || !(Value(p.S("most", "max" + p.S("value", "health")), out float most) || float.TryParse(p.S("most", "100"), out most)))
                        return;
                    float part = most > 0 ? Math.Max(0, Math.Min(1, v / most)) : 0;
                    int n = Math.Max(1, (int)p.F("parts"));
                    var fill = p.S("fill", "right");
                    bool up = fill == "up" || fill == "down", back = fill == "left" || fill == "up";
                    float all = up ? r.Height : r.Width, gap = n > 1 ? Math.Max(1, 2 * s) : 0, each = Math.Max(1, (all - gap * (n - 1)) / n);
                    for (int k = 0; k < n; k++)
                    {
                        float at = back ? all - k * (each + gap) - each : k * (each + gap), full = each * Math.Max(0, Math.Min(1, part * n - k)), from = at + (back ? each - full : 0);
                        Lean(g, up ? new RectangleF(r.X, r.Y + at, r.Width, each) : new RectangleF(r.X + at, r.Y, each, r.Height), up ? 0 : slant, p.Colour("back", Color.Transparent));
                        Fill(g, p, rainbow, up, up ? new RectangleF(r.X, r.Y + from, r.Width, full) : new RectangleF(r.X + from, r.Y, full, r.Height), up ? 0 : slant, c);
                    }
                }
            }

            protected override void OnPaint(PaintEventArgs e)
            {
                var g = e.Graphics;
                float s = Scale;
                using (var sky = new SolidBrush(Color.FromArgb(118, 138, 150)))
                using (var wall = new SolidBrush(Color.FromArgb(158, 138, 104)))
                using (var shade = new SolidBrush(Color.FromArgb(70, 62, 50)))
                using (var floor = new SolidBrush(Color.FromArgb(126, 112, 88)))
                {
                    g.FillRectangle(sky, ClientRectangle);
                    g.FillRectangle(wall, 0, Height / 4, Width, Height);
                    g.FillRectangle(shade, Width / 2, Height / 3, Width / 5, Height);
                    g.FillRectangle(floor, 0, Height * 3 / 4, Width, Height);
                }
                if (Hud == null)
                    return;
                // where the game's own is, if it stays
                void Theirs(string key, float x, float y, float w, float h, string what)
                {
                    if (Hud.Hide.Contains(key))
                        return;
                    var r = new RectangleF(x * s, y * s, w * s, h * s);
                    using (var b = new SolidBrush(Color.FromArgb(70, 0, 0, 0)))
                        g.FillRectangle(b, r);
                    TextRenderer.DrawText(g, what, Font, Rectangle.Round(r), Color.FromArgb(215, 220, 220), TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPadding);
                }
                Theirs("plates", 0, 920, 280, 104, "");
                Theirs("health", 0, 1026, 130, 54, "100");
                Theirs("armor", 134, 1026, 130, 54, "85");
                Theirs("ammo", 1740, 940, 180, 140, "24 | 90");
                Theirs("money", 0, 152, 190, 34, "$4150");
                Theirs("score", 840, 0, 240, 56, "3    5");
                Theirs("clock", 900, 58, 120, 26, "1:34");
                Theirs("radar", 0, 22, 128, 128, Lang.T("Radar"));
                Theirs("kills", 1640, 8, 276, 60, Lang.T("Kill list"));
                g.SmoothingMode = SmoothingMode.AntiAlias;
                g.TextRenderingHint = TextRenderingHint.AntiAlias;
                foreach (var p in Hud.Parts)
                    try { Paint(g, p); } catch { }
                if (Chosen != null)
                {
                    g.SmoothingMode = SmoothingMode.None;
                    var r = Place(g, Chosen);
                    using (var pen = new Pen(Theme.Accent) { DashStyle = DashStyle.Dash })
                        g.DrawRectangle(pen, r.X - 3, r.Y - 3, Math.Max(6, r.Width + 6), Math.Max(6, r.Height + 6));
                }
            }

            protected override void OnMouseDown(MouseEventArgs e)
            {
                Focus();
                if (Hud == null || e.Button != MouseButtons.Left)
                    return;
                using (var g = CreateGraphics())
                {
                    bool Over(HudPart p) { var r = Place(g, p); r.Inflate(3, 3); return r.Contains(e.Location); }
                    // the one on top; the one already chosen first, so that it can be taken from under another
                    var hit = Chosen != null && Over(Chosen) ? Chosen : Enumerable.Reverse(Hud.Parts).FirstOrDefault(Over);
                    if (hit != Chosen)
                        Picked?.Invoke(hit);
                    held = hit != null;
                    last = e.Location;
                    restX = restY = 0;
                }
            }

            public void Nudge(float dx, float dy, bool done) // in the HUD's own measures, to the right and down
            {
                if (Chosen == null)
                    return;
                restX += dx;
                restY += dy;
                int x = (int)restX, y = (int)restY;
                restX -= x;
                restY -= y;
                Chosen.Json["x"] = (double)Math.Round(Chosen.F("x") + (Chosen.AX == 2 ? -x : x));
                Chosen.Json["y"] = (double)Math.Round(Chosen.F("y") + (Chosen.AY == 2 ? -y : y));
                Invalidate();
                Moved?.Invoke(Chosen, done);
            }

            protected override void OnMouseMove(MouseEventArgs e)
            {
                if (!held || Chosen == null || e.Location == last)
                    return;
                Nudge((e.X - last.X) / Scale, (e.Y - last.Y) / Scale, false);
                last = e.Location;
            }
            protected override void OnMouseUp(MouseEventArgs e)
            {
                if (held && Chosen != null)
                    Moved?.Invoke(Chosen, true);
                held = false;
            }
            protected override bool IsInputKey(Keys k) => (k & Keys.KeyCode) >= Keys.Left && (k & Keys.KeyCode) <= Keys.Down || base.IsInputKey(k);
            protected override void OnKeyDown(KeyEventArgs e)
            {
                int by = e.Shift ? 10 : 1;
                if (e.KeyCode == Keys.Left) Nudge(-by, 0, true);
                else if (e.KeyCode == Keys.Right) Nudge(by, 0, true);
                else if (e.KeyCode == Keys.Up) Nudge(0, -by, true);
                else if (e.KeyCode == Keys.Down) Nudge(0, by, true);
                base.OnKeyDown(e);
            }
        }

        static readonly (string Name, string Key)[] Values =
        {
            ("Health", "health"), ("Armor", "armor"), ("Rounds in the magazine", "clip"), ("Rounds left", "ammo"), ("Money", "money"), ("Time left", "time"), ("Weapon", "weapon"),
            ("Kills", "kills"), ("Deaths", "deaths"), ("Terrorists' score", "score_t"), ("Counter-Terrorists' score", "score_ct"), ("Speed", "speed"), ("Frames per second", "fps"),
        };
        static readonly (string Name, string At)[] Places =
        {
            ("Top left", "top left"), ("Top", "top"), ("Top right", "top right"), ("Left", "left"), ("The middle", "center"), ("Right", "right"),
            ("Bottom left", "bottom left"), ("Bottom", "bottom"), ("Bottom right", "bottom right"),
        };
        static readonly (string Name, string Rule)[] Rules =
        {
            ("Never", ""), ("Health under 25", "health < 26"), ("Health under 50", "health < 51"), ("Five rounds left", "clip < 6"), ("Empty magazine", "clip = 0"), ("No armor", "armor = 0"),
            ("Ten seconds left", "time < 11"),
        };
        static readonly (string Name, string Rule)[] Whens =
        {
            ("Always", ""), ("With armor", "armor > 0"), ("With money", "money > 0"), ("With a gun in hand", "clip > -1"), ("Health under 50", "health < 51"), ("Five rounds left", "clip < 6"),
        };
        static readonly (string Name, string Key)[] Fills = { ("To the right", "right"), ("To the left", "left"), ("Up", "up"), ("Down", "down") };
        static readonly (string Name, string Key)[] Sides = { ("As its place", ""), ("Left", "left"), ("The middle", "center"), ("Right", "right") };

        readonly string game;
        readonly Logger log;
        readonly Preview preview = new Preview { Bounds = new Rectangle(16, 58, 704, 396) };
        readonly ComboBox which = Combo(new Rectangle(16, 16, 330, 30));
        readonly Toggle use;
        readonly ListBox list = new ListBox { Bounds = new Rectangle(16, 498, 344, 146), BackColor = Theme.Field, ForeColor = Theme.Text, BorderStyle = BorderStyle.FixedSingle, IntegralHeight = false };
        readonly Panel side = new Panel { Bounds = new Rectangle(740, 58, 364, 586), BackColor = Theme.Panel, AutoScroll = true };
        readonly Dictionary<string, Toggle> hides = new Dictionary<string, Toggle>();
        readonly Timer later = new Timer { Interval = 200 };
        readonly Dictionary<string, Bitmap> pictures = new Dictionary<string, Bitmap>();
        List<HudFile> all = new List<HudFile>();
        HudFile hud;
        bool filling, changed;

        static ComboBox Combo(Rectangle at) => new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, BackColor = Theme.Field, ForeColor = Theme.Text, Bounds = at };

        public HudForm(string game, Logger log)
        {
            this.game = game;
            this.log = log;
            Text = Lang.T("HUD");
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = MinimizeBox = false;
            StartPosition = FormStartPosition.CenterParent;
            ClientSize = new Size(1120, 704);

            FlatButton Button(string text, Rectangle at, Action click, bool primary = false)
            {
                var b = new FlatButton { Text = Lang.T(text), Primary = primary, Font = Theme.Display(15), Bounds = at };
                b.Click += (s, e) => click();
                Controls.Add(b);
                return b;
            }
            Controls.Add(which);
            use = new Toggle { Text = Lang.T("Use this HUD in the game"), Bounds = new Rectangle(362, 17, 358, 28) };
            use.CheckedChanged += (s, e) => { if (!filling) Give(); };
            Controls.Add(use);
            var low = new Toggle { Text = Lang.T("See it hurt and out of ammunition"), Bounds = new Rectangle(740, 17, 364, 28) };
            low.CheckedChanged += (s, e) => { preview.Low = low.Checked; preview.Invalidate(); };
            Controls.Add(low);
            preview.PictureOf = PictureOf;
            preview.Picked += Choose;
            preview.Moved += (p, done) => { Changed(); if (done) Fields(); };
            Controls.Add(preview);

            Button("+ Text", new Rectangle(16, 462, 82, 30), () => Add(new Dictionary<string, object> { { "type", "text" }, { "text", "{health}" }, { "at", "center" }, { "x", 0.0 }, { "y", 0.0 }, { "size", 40.0 }, { "color", "#ffffff" } }));
            Button("+ Bar", new Rectangle(103, 462, 82, 30), () => Add(new Dictionary<string, object> { { "type", "bar" }, { "value", "health" }, { "at", "center" }, { "x", 0.0 }, { "y", 0.0 }, { "w", 240.0 }, { "h", 12.0 }, { "color", "#ffffff" }, { "back", "#00000080" } }));
            Button("+ Box", new Rectangle(190, 462, 82, 30), () => Add(new Dictionary<string, object> { { "type", "box" }, { "at", "center" }, { "x", 0.0 }, { "y", 0.0 }, { "w", 300.0 }, { "h", 80.0 }, { "color", "#000000a0" } }, true));
            Button("+ Picture", new Rectangle(277, 462, 83, 30), AddPicture);
            list.SelectedIndexChanged += (s, e) => { if (!filling && list.SelectedIndex >= 0) Choose(hud.Parts[hud.Parts.Count - 1 - list.SelectedIndex]); };
            list.KeyDown += (s, e) => { if (e.KeyCode == Keys.Delete) Delete(); };
            Controls.Add(list);
            Controls.Add(new Label { Text = Lang.T("Hide of the game's"), Font = Theme.Display(16), ForeColor = Theme.Accent, Bounds = new Rectangle(376, 462, 344, 24) });
            for (int i = 0; i < HudFile.Game.Length; i++)
            {
                var (key, name) = HudFile.Game[i];
                var t = new Toggle { Text = Lang.T(name), Bounds = new Rectangle(376 + 174 * (i % 2), 488 + 26 * (i / 2), 172, 24), Font = Theme.UiFont(13) };
                t.CheckedChanged += (s, e) =>
                {
                    if (filling)
                        return;
                    hud.Hide.Remove(key);
                    if (t.Checked)
                        hud.Hide.Add(key);
                    preview.Invalidate();
                    Changed();
                };
                hides[key] = t;
                Controls.Add(t);
            }
            Controls.Add(side);
            Button("New", new Rectangle(16, 656, 110, 34), () => Take(new HudFile { Name = Lang.T("My HUD"), Hide = { "health", "armor", "ammo", "plates", "speed" } }, true));
            Button("Save", new Rectangle(132, 656, 110, 34), () => Save(false), true);
            Button("Save as...", new Rectangle(248, 656, 112, 34), () => Save(true));
            Button("Make a mod of it...", new Rectangle(376, 656, 190, 34), MakeMod);
            Button("Close", new Rectangle(984, 656, 120, 34), Close);
            later.Tick += (s, e) => { later.Stop(); Give(); };
            FormClosing += (s, e) =>
            {
                if (later.Enabled)
                {
                    later.Stop();
                    Give();
                }
                if (changed && DarkBox.Show(this, Lang.T("This HUD has changes that aren't saved. Save them?"), Lang.T("HUD"), MessageBoxButtons.YesNo) == DialogResult.Yes && !Save(false))
                    e.Cancel = true;
            };
            FormClosed += (s, e) => { foreach (var b in pictures.Values) b?.Dispose(); };

            HudFile now = null;
            try { if (File.Exists(HudFile.Used(game))) now = HudFile.Read(File.ReadAllText(HudFile.Used(game), Encoding.UTF8)); }
            catch (Exception ex) { log(Lang.T("The HUD in use can't be read") + " (" + ex.Message + ")"); }
            Load_(now);
            which.SelectedIndexChanged += (s, e) =>
            {
                if (filling || which.SelectedIndex < 0 || which.SelectedIndex >= all.Count || all[which.SelectedIndex] == hud)
                    return;
                if (changed && DarkBox.Show(this, Lang.T("This HUD has changes that aren't saved. Save them?"), Lang.T("HUD"), MessageBoxButtons.YesNo) == DialogResult.Yes)
                {
                    var to = all[which.SelectedIndex];
                    if (!Save(false))
                        return;
                    Take(all.FirstOrDefault(h => h.From == to.From && h.Name == to.Name) ?? all[0], false);
                }
                else
                {
                    var to = all[which.SelectedIndex];
                    Load_(null); // (what was changed and not saved goes)
                    Take(all.FirstOrDefault(h => h.From == to.From && h.Name == to.Name) ?? all[0], false);
                }
                if (use.Checked)
                    Give();
            };
        }

        void Load_(HudFile now)
        {
            all = HudFile.All(game);
            var same = now == null ? null : all.FirstOrDefault(h => h.From == now.From && h.Name == now.Name);
            filling = true;
            use.Checked = now != null ? now.On : use.Checked;
            filling = false;
            if (now != null && same == null)
            {
                now.From = "";
                all.Add(same = now); // (its file is gone: what the game has)
            }
            else if (now != null && now.Text(false) != same.Text(false)) // changed and not saved, last time
            {
                same.Hide.Clear();
                same.Hide.AddRange(now.Hide);
                same.Parts.Clear();
                same.Parts.AddRange(now.Parts);
            }
            Take(same ?? all[0], false);
        }

        void Take(HudFile h, bool fresh)
        {
            hud = h;
            if (fresh)
                all.Add(h);
            filling = true;
            which.Items.Clear();
            foreach (var x in all)
                which.Items.Add((x.From.Length == 0 && x.Mod == null && x != h || !fresh && x.From.Length == 0 ? Lang.T(x.Name) : x.Name) + (x.Mod != null ? "  (" + x.Mod + ")" : ""));
            which.SelectedIndex = all.IndexOf(h);
            foreach (var kv in hides)
                kv.Value.Checked = h.Hide.Contains(kv.Key);
            filling = false;
            changed = fresh;
            preview.Hud = h;
            Choose(h.Parts.LastOrDefault());
        }

        void Names()
        {
            filling = true;
            list.BeginUpdate();
            list.Items.Clear();
            foreach (var p in Enumerable.Reverse(hud.Parts)) // the one on top first
                list.Items.Add(p.Title);
            list.SelectedIndex = preview.Chosen == null ? -1 : hud.Parts.Count - 1 - hud.Parts.IndexOf(preview.Chosen);
            list.EndUpdate();
            filling = false;
        }

        void Choose(HudPart p)
        {
            preview.Chosen = p;
            preview.Invalidate();
            Names();
            Fields();
        }

        void Add(Dictionary<string, object> json, bool under = false)
        {
            var p = new HudPart(json);
            hud.Parts.Insert(under ? 0 : hud.Parts.Count, p);
            Changed();
            Choose(p);
        }

        void Delete()
        {
            if (preview.Chosen == null)
                return;
            int at = hud.Parts.IndexOf(preview.Chosen);
            hud.Parts.RemoveAt(at);
            Changed();
            Choose(hud.Parts.Count == 0 ? null : hud.Parts[Math.Min(at, hud.Parts.Count - 1)]);
        }

        void Changed()
        {
            changed = true;
            preview.Invalidate();
            if (use.Checked)
            {
                later.Stop();
                later.Start();
            }
        }

        // to the game, which reads it again within a second
        void Give()
        {
            try
            {
                if (use.Checked)
                {
                    hud.On = true;
                    HudFile.Write(HudFile.Used(game), hud.Text(true));
                }
                else if (File.Exists(HudFile.Used(game)))
                    File.Delete(HudFile.Used(game));
            }
            catch (Exception ex) { log(Lang.T("The HUD couldn't be saved") + " (" + ex.Message + ")"); }
        }

        // ---- the settings of the part chosen
        void Fields()
        {
            var p = preview.Chosen;
            side.SuspendLayout();
            var old = side.Controls.Cast<Control>().ToList();
            side.Controls.Clear();
            foreach (var c in old)
                c.Dispose();
            if (p == null)
            {
                side.Controls.Add(new Label { Text = Lang.T("Add a text, a bar or a box, and drag it to its place. The arrows of the keyboard move it little by little."), ForeColor = Theme.Muted, Bounds = new Rectangle(0, 4, 340, 80), UseMnemonic = false });
                side.ResumeLayout();
                return;
            }
            int y = 0;
            const int W = 340, Name = 124;
            void Row(string name, Control c, int h = 28)
            {
                side.Controls.Add(new Label { Text = Lang.T(name), ForeColor = Theme.Muted, Bounds = new Rectangle(0, y + 5, Name - 6, h - 4), AutoEllipsis = true, UseMnemonic = false });
                c.Bounds = new Rectangle(Name, y, W - Name, h);
                c.AccessibleName = Lang.T(name);
                side.Controls.Add(c);
                y += h + 6;
            }
            void Pick(string name, (string Name, string Key)[] from, string key, string def)
            {
                var c = Combo(Rectangle.Empty);
                var now = p.S(key, def);
                foreach (var f in from)
                    c.Items.Add(Lang.T(f.Name));
                int at = Array.FindIndex(from, f => f.Key == now);
                if (at < 0)
                    c.Items.Add(now); // (written by hand)
                c.SelectedIndex = at < 0 ? from.Length : at;
                c.SelectedIndexChanged += (s, e) =>
                {
                    p.Put(key, c.SelectedIndex < from.Length ? from[c.SelectedIndex].Key : now);
                    Changed();
                    if (key == "value")
                        Names();
                };
                Row(name, c);
            }
            void Number(string name, string key, double min, double max, double def, double step = 1)
            {
                var s = new Slider { Text = Lang.T(name), AccessibleName = Lang.T(name), NameWidth = Name - 8, Min = min, Max = max, Step = step, Default = def, Bounds = new Rectangle(0, y, W, 28), Value = p.F(key, (float)def) };
                s.Moved += done => { p.Json[key] = s.Value; Changed(); };
                side.Controls.Add(s);
                y += 32;
            }
            void Yes(string name, string key, bool def)
            {
                var t = new Toggle { Text = Lang.T(name), Checked = p.B(key, def), Bounds = new Rectangle(0, y, W, 26) };
                t.CheckedChanged += (s, e) => { p.Json[key] = t.Checked; Changed(); if (key == "rainbow") BeginInvoke((Action)Fields); };
                side.Controls.Add(t);
                y += 30;
            }
            void Colour(string name, string key, Color def)
            {
                var b = new FlatButton { Font = Theme.UiFont(13), Text = Lang.T("Choose...") };
                var sample = new Panel { BackColor = Color.FromArgb(255, p.Colour(key, def)), Bounds = new Rectangle(Name, y, 40, 28) };
                b.Click += (s, e) =>
                {
                    using (var d = new ColorDialog { FullOpen = true, Color = Color.FromArgb(255, p.Colour(key, def)) })
                        if (d.ShowDialog(this) == DialogResult.OK)
                        {
                            int alpha = p.Colour(key, def).A;
                            p.PutColour(key, Color.FromArgb(alpha == 0 ? 255 : alpha, d.Color));
                            sample.BackColor = d.Color;
                            Changed();
                        }
                };
                Row(name, b);
                b.SetBounds(Name + 46, b.Top, W - Name - 46, 28);
                side.Controls.Add(sample);
                var a = new Slider { Text = Lang.T("Solid"), AccessibleName = Lang.T(name) + ", " + Lang.T("Solid"), NameWidth = Name - 8, Min = 0, Max = 100, Unit = "%", Default = 100, Bounds = new Rectangle(0, y, W, 28), Value = Math.Round(p.Colour(key, def).A / 2.55) };
                a.Moved += done => { p.PutColour(key, Color.FromArgb((int)Math.Round(a.Value * 2.55), p.Colour(key, def))); Changed(); };
                side.Controls.Add(a);
                y += 32;
            }

            if (p.Type == "text")
            {
                var text = new TextBox { Text = p.S("text"), MaxLength = 120 };
                Theme.Dark(text);
                text.TextChanged += (s, e) => { p.Json["text"] = text.Text; Changed(); Names(); };
                Row("Text", text);
                var put = Combo(Rectangle.Empty);
                put.Items.Add(Lang.T("Put in it..."));
                foreach (var v in Values)
                    put.Items.Add(Lang.T(v.Name));
                put.SelectedIndex = 0;
                put.SelectedIndexChanged += (s, e) =>
                {
                    if (put.SelectedIndex < 1)
                        return;
                    int at = text.SelectionStart;
                    text.Text = text.Text.Substring(0, at) + "{" + Values[put.SelectedIndex - 1].Key + "}" + text.Text.Substring(at + text.SelectionLength);
                    put.SelectedIndex = 0;
                };
                Row("", put);
                Number("Size", "size", 8, 160, 24);
                var font = Combo(Rectangle.Empty);
                using (var installed = new InstalledFontCollection())
                    font.Items.AddRange(installed.Families.Select(f => f.Name).Where(n => n.Length > 0 && n.Length < 32).Cast<object>().ToArray());
                font.SelectedItem = p.S("font", "Tahoma");
                font.SelectedIndexChanged += (s, e) => { p.Json["font"] = (string)font.SelectedItem; Changed(); };
                Row("Font", font);
                Yes("Bold", "bold", false);
                Yes("Shadow", "shadow", true);
            }
            else if (p.Type == "bar")
            {
                Pick("Shows", Values.Where(v => v.Key != "weapon").ToArray(), "value", "health");
                Pick("Fills", Fills, "fill", "right");
                Number("Parts", "parts", 0, 30, 0);
            }
            else if (p.Type == "picture")
                side.Controls.Add(new Label { Text = p.S("file"), ForeColor = Theme.Muted, Bounds = new Rectangle(0, y, W, 24), AutoEllipsis = true, UseMnemonic = false });
            if (p.Type == "picture")
                y += 28;
            Pick("Counted from", Places.Select(q => (q.Name, q.At)).ToArray(), "at", "bottom left");
            Number("Across", "x", p.AX == 1 ? -960 : 0, p.AX == 1 ? 960 : 1900, 0);
            Number("Up and down", "y", p.AY == 1 ? -540 : 0, p.AY == 1 ? 540 : 1060, 0);
            Number("Width", "w", p.Type == "text" ? 0 : 1, 1920, p.Type == "text" ? 0 : 100);
            if (p.Type == "text")
                Pick("Side", Sides, "align", "");
            else
                Number("Height", "h", 1, 1080, 10);
            if (p.Type == "bar" || p.Type == "box")
                Number("Leaning", "slant", -100, 100, 0);
            Colour("Color", "color", Color.White);
            Yes("Rainbow", "rainbow", false);
            if (p.B("rainbow", false))
            {
                Number("Turn, seconds", "turn", 0, 30, 6);
                Number("Its width", "spread", 50, 1920, 430);
            }
            if (p.Type == "bar")
                Colour("Behind", "back", Color.Transparent);
            Pick("Only seen", Whens, "when", "");
            Pick("Other color", Rules, "low", "");
            Colour("That color", "lowColor", Color.FromArgb(255, 60, 50));
            Yes("And it blinks", "blink", false);

            void Small(string text, int x, int w, Action click)
            {
                var b = new FlatButton { Text = Lang.T(text), Font = Theme.UiFont(13), Bounds = new Rectangle(x, y + 4, w, 28) };
                b.Click += (s, e) => BeginInvoke(click); // (it takes this very button away)
                side.Controls.Add(b);
            }
            Small("Delete", 0, 80, Delete);
            Small("Copy", 86, 80, () => { var c = p.Copy(); c.Json["y"] = (double)p.F("y") + 20; Add(c.Json); });
            Small("In front", 172, 82, () => Shift(p, 1));
            Small("Behind", 260, 80, () => Shift(p, -1));
            side.ResumeLayout();
        }

        void Shift(HudPart p, int by)
        {
            int at = hud.Parts.IndexOf(p), to = Math.Max(0, Math.Min(hud.Parts.Count - 1, at + by));
            hud.Parts.RemoveAt(at);
            hud.Parts.Insert(to, p);
            Changed();
            Names();
        }

        // ---- keeping it
        static string Clean(string name)
        {
            var s = Regex.Replace(name ?? "", @"[^\w \-]", "").Trim();
            return s.Length > 40 ? s.Substring(0, 40).Trim() : s;
        }

        bool Save(bool other)
        {
            var file = hud.From;
            int chosen = hud.Parts.IndexOf(preview.Chosen);
            if (other || file.Length == 0)
            {
                var name = DarkBox.Prompt(this, Lang.T("The HUD's name:"), Lang.T("HUD"), hud.From.Length == 0 && !changed ? "" : hud.Name);
                if (name == null)
                    return false;
                if (Clean(name).Length == 0)
                    name = Lang.T("My HUD");
                file = Path.Combine(HudFile.Folder(game), Clean(name).Length == 0 ? "hud.json" : Clean(name) + ".json");
                if (File.Exists(file) && DarkBox.Show(this, Lang.T("There's already one with that name. Put this one in its place?"), Lang.T("HUD"), MessageBoxButtons.YesNo) != DialogResult.Yes)
                    return false;
                hud = new HudFile { Name = name.Trim(), About = "", On = hud.On, Hide = { }, }.With(hud);
            }
            try
            {
                hud.From = file;
                HudFile.Write(file, hud.Text(false));
            }
            catch (Exception ex)
            {
                DarkBox.Show(this, Lang.T("The HUD couldn't be saved") + " (" + ex.Message + ")", Lang.T("HUD"));
                return false;
            }
            changed = false;
            if (use.Checked)
                Give();
            all = HudFile.All(game);
            Take(all.FirstOrDefault(h => string.Equals(h.From, file, StringComparison.OrdinalIgnoreCase)) ?? all[0], false);
            if (chosen >= 0 && chosen < hud.Parts.Count)
                Choose(hud.Parts[chosen]);
            return true;
        }

        // a mod with it, to share: its folder is the player's, as any other mod they make
        void MakeMod()
        {
            var name = DarkBox.Prompt(this, Lang.T("The mod's name. It's made in your Mods folder, with this HUD inside, and it can be shared from the Mods window like any other."), Lang.T("HUD"), hud.Name + " (Mod)");
            if (name == null)
                return;
            try
            {
                var dir = Mods.CreateFor(game, name.Trim().Length == 0 ? hud.Name : name.Trim());
                var file = Path.Combine(dir, "huds", (Clean(hud.Name).Length == 0 ? "hud" : Clean(hud.Name)) + ".json");
                HudFile.Write(file, hud.Text(false));
                log(string.Format(Lang.T("The HUD's mod is made: {0}"), dir));
                changed = false;
                all = HudFile.All(game);
                Take(all.FirstOrDefault(h => string.Equals(h.From, file, StringComparison.OrdinalIgnoreCase)) ?? all[0], false);
                if (use.Checked)
                    Give();
            }
            catch (Exception ex) { DarkBox.Show(this, Lang.T("The mod couldn't be made") + " (" + ex.Message + ")", Lang.T("HUD")); }
        }

        // ---- pictures: a mod's, since the game takes them from there
        string ModFolder()
        {
            var huds = hud.Mod == null ? null : Path.GetDirectoryName(hud.From);
            return huds == null ? null : Path.GetDirectoryName(huds);
        }

        void AddPicture()
        {
            var dir = ModFolder();
            if (dir == null)
            {
                DarkBox.Show(this, Lang.T("The game takes pictures from mods. Press \"Make a mod of it...\" first, and add them to the HUD of that mod."), Lang.T("HUD"));
                return;
            }
            using (var d = new OpenFileDialog { Filter = Lang.T("Pictures") + "|*.png;*.tga;*.jpg;*.jpeg;*.bmp" })
            {
                if (d.ShowDialog(this) != DialogResult.OK)
                    return;
                try
                {
                    var name = Regex.Replace(Path.GetFileNameWithoutExtension(d.FileName).ToLowerInvariant(), "[^a-z0-9_]", "_");
                    var own = Regex.Replace(Path.GetFileName(dir).ToLowerInvariant(), "[^a-z0-9_]", "_");
                    var at = "gfx/hud/" + own + "/" + name;
                    int w, h;
                    using (var b = Mods.PaintPicture(d.FileName) ?? throw new FormatException(Path.GetFileName(d.FileName)))
                    {
                        w = b.Width;
                        h = b.Height;
                        float k = Math.Min(1, 1024f / Math.Max(w, h));
                        using (var fit = new Bitmap(Math.Max(1, (int)(w * k)), Math.Max(1, (int)(h * k)), System.Drawing.Imaging.PixelFormat.Format32bppArgb))
                        {
                            using (var g = Graphics.FromImage(fit))
                            {
                                g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                                g.DrawImage(b, new Rectangle(0, 0, fit.Width, fit.Height));
                            }
                            var to = Path.Combine(dir, at.Replace('/', '\\') + ".tga");
                            Directory.CreateDirectory(Path.GetDirectoryName(to));
                            File.WriteAllBytes(to, Mods.TgaBytes(fit));
                        }
                    }
                    if (pictures.TryGetValue(at, out var old))
                    {
                        old?.Dispose();
                        pictures.Remove(at);
                    }
                    float s = Math.Min(1, 400f / Math.Max(w, h));
                    Add(new Dictionary<string, object> { { "type", "picture" }, { "file", at }, { "at", "center" }, { "x", 0.0 }, { "y", 0.0 }, { "w", Math.Round((double)w * s) }, { "h", Math.Round((double)h * s) } });
                    log(Lang.T("New pictures of a HUD are seen in the game from the next Play on."));
                }
                catch (Exception ex) { DarkBox.Show(this, Lang.T("That picture can't be used") + " (" + ex.Message + ")", Lang.T("HUD")); }
            }
        }

        Bitmap PictureOf(string file)
        {
            if (pictures.TryGetValue(file, out var b))
                return b;
            var dir = ModFolder();
            try
            {
                var at = dir == null || file.Contains("..") ? null : Path.Combine(dir, file.Replace('/', '\\') + (file.EndsWith(".tga", StringComparison.OrdinalIgnoreCase) ? "" : ".tga"));
                b = at != null && File.Exists(at) ? Mods.PaintPicture(at) : null;
            }
            catch { b = null; }
            return pictures[file] = b;
        }

        // for --preview-hud
        internal void See(int n) => Choose(n >= 0 && n < hud.Parts.Count ? hud.Parts[n] : null);
        internal void Open(int n) => Take(all[Math.Max(0, Math.Min(all.Count - 1, n))], false);
    }

    static class HudFileCopy
    {
        public static HudFile With(this HudFile to, HudFile from)
        {
            to.Hide.AddRange(from.Hide);
            to.Parts.AddRange(from.Parts.Select(p => p.Copy()));
            return to;
        }
    }
}
