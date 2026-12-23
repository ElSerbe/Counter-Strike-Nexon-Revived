using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    // What the game shows of a mod's things during a match: the strip of a weapon (chosen and not), the little one of who killed whom,
    // the picture of a character as a class is chosen, its face. Those the mod brings ("hudIcon", "killIcon", "classPicture",
    // "portrait"), or taken of its models (ModPhoto.cs). botassist puts them in their places (mod_pictures.inl).
    public static partial class Mods
    {
        internal const int StripW = 170, StripH = 45, KillW = 48, KillH = 16;

        // ---- the strips: as the game's, light on black
        internal static string StripText(string own, string category, int item) => own.Length > 0 ? own.ToUpperInvariant() :
            item == 31 ? "HE GRENADE" : category == "6" ? "GRENADE" : category == "11" || item == 161 ? "MELEE" : category == "1" ? "SECONDARY" : "PRIMARY";

        // what isn't see-through, by itself. A picture with no holes loses the colour round it, when it's one
        static Bitmap Alone(Bitmap from, out Rectangle at)
        {
            var p = Pixels.Of(from);
            int w = from.Width, h = from.Height;
            bool holes = false;
            for (int i = 3; i < p.Length && !holes; i += 4)
                holes = p[i] < 200;
            int Off(int a, int b) => Math.Abs(p[4 * a] - p[4 * b]) + Math.Abs(p[4 * a + 1] - p[4 * b + 1]) + Math.Abs(p[4 * a + 2] - p[4 * b + 2]);
            if (!holes && new[] { w - 1, (h - 1) * w, h * w - 1 }.All(c => Off(0, c) < 40))
            {
                var left = new Stack<int>();
                void Ask(int i, int of)
                {
                    if (p[4 * i + 3] == 0 || Off(i, 0) >= 60)
                        return;
                    p[4 * i + 3] = 0;
                    left.Push(i);
                }
                for (int x = 1; x < w; x++) { Ask(x, 0); Ask((h - 1) * w + x, 0); }
                for (int y = 0; y < h; y++) { Ask(y * w + w - 1, 0); if (y > 0) Ask(y * w, 0); }
                while (left.Count > 0)
                {
                    int i = left.Pop(), x = i % w, y = i / w;
                    if (x > 0 && i - 1 > 0) Ask(i - 1, i);
                    if (x < w - 1) Ask(i + 1, i);
                    if (y > 0 && i - w > 0) Ask(i - w, i);
                    if (y < h - 1) Ask(i + w, i);
                }
                p[3] = 0;
            }
            int x0 = w, x1 = -1, y0 = h, y1 = -1;
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                    if (p[4 * (y * w + x) + 3] > 24)
                    {
                        x0 = Math.Min(x0, x); x1 = Math.Max(x1, x); y0 = Math.Min(y0, y); y1 = Math.Max(y1, y);
                    }
            at = x1 < 0 ? new Rectangle(0, 0, w, h) : Rectangle.FromLTRB(x0, y0, x1 + 1, y1 + 1);
            return Pixels.To(p, w, h);
        }

        // it in greys on a sheet of w x h: how light (0 to 1, its own darkest to its own lightest) and how solid.
        // A picture with the sheet's own shape stays where it is, another goes in `room`: at its right, or in its middle
        static void Greys(Bitmap from, int w, int h, RectangleF room, bool right, bool whole, bool turned, out float[] light, out float[] solid)
        {
            using (var one = Alone(from, out var at))
            using (var b = new Bitmap(w, h, PixelFormat.Format32bppPArgb))
            {
                using (var g = Graphics.FromImage(b))
                {
                    g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                    if (turned)
                    {
                        g.TranslateTransform(w, 0);
                        g.ScaleTransform(-1, 1);
                    }
                    if (whole && Math.Abs((double)from.Width / from.Height - (double)w / h) < 0.04 * w / h)
                        g.DrawImage(one, new RectangleF(0, 0, w, h), new RectangleF(0, 0, one.Width, one.Height), GraphicsUnit.Pixel);
                    else
                    {
                        float k = Math.Min(room.Width / at.Width, room.Height / at.Height), dw = at.Width * k, dh = at.Height * k;
                        float x = right ? room.Right - dw : room.X + (room.Width - dw) / 2;
                        g.DrawImage(one, new RectangleF(x, room.Y + (room.Height - dh) / 2, dw, dh), at, GraphicsUnit.Pixel);
                    }
                }
                var p = Pixels.Of(b);
                light = new float[w * h];
                solid = new float[w * h];
                var seen = new List<float>();
                for (int i = 0; i < light.Length; i++)
                {
                    solid[i] = p[4 * i + 3] / 255f;
                    light[i] = (0.11f * p[4 * i] + 0.59f * p[4 * i + 1] + 0.3f * p[4 * i + 2]) / 255;
                    if (solid[i] > 0.6f)
                        seen.Add(light[i]);
                }
                if (seen.Count == 0)
                    return;
                seen.Sort();
                float lo = seen[seen.Count / 25], hi = seen[seen.Count - 1 - seen.Count / 25], mid = seen[seen.Count / 2];
                if (hi - lo < 0.08f)
                {
                    lo = Math.Max(0, mid - 0.04f);
                    hi = lo + 0.08f;
                }
                double half = Math.Max(0.05, Math.Min(0.95, (mid - lo) / (hi - lo))), bend = Math.Max(0.5, Math.Min(1.5, Math.Log(0.5) / Math.Log(half)));
                for (int i = 0; i < light.Length; i++)
                    light[i] = (float)Math.Pow(Math.Max(0, Math.Min(1, (light[i] - lo) / (hi - lo))), bend);
                // the small parts clearer: it's very small
                var soft = Pixels.Blur(light, w, h, 1);
                for (int i = 0; i < light.Length; i++)
                    if (solid[i] > 0.9f)
                        light[i] = Math.Max(0, Math.Min(1, light[i] + 0.55f * (light[i] - soft[i])));
            }
        }

        // the strip, as the game's own: dark stripes, the weapon's edge in black with light round it, its kind written below
        internal static float[] Strip(Bitmap weapon, bool whole, string text, bool chosen)
        {
            int w = StripW, h = StripH;
            var r = new float[w * h];
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                {
                    int dx = Math.Max(0, Math.Max(4 - x, x - (w - 5))), dy = Math.Max(0, Math.Max(4 - y, y - (h - 5)));
                    double corner = Math.Sqrt(dx * dx + dy * dy);
                    r[y * w + x] = corner > 5 ? 0 : (y == 0 || y == h - 1 || x == 0 || x == w - 1 ? 14 : y % 2 == 0 ? 21 : 29) * (float)Math.Min(1, 5.5 - corner);
                }
            if (weapon != null)
            {
                Greys(weapon, w, h, new RectangleF(22, 2.5f, 143, 39.5f), true, whole, false, out var light, out var solid);
                var edge = new float[w * h];
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++)
                        for (int j = Math.Max(0, y - 1); j <= Math.Min(h - 1, y + 1); j++)
                            for (int i = Math.Max(0, x - 1); i <= Math.Min(w - 1, x + 1); i++)
                                edge[y * w + x] = Math.Max(edge[y * w + x], solid[j * w + i]);
                var glow = Pixels.Blur(Pixels.Blur(edge, w, h, 2), w, h, 2);
                for (int i = 0; i < r.Length; i++)
                {
                    float back = r[i] > 3 ? r[i] + glow[i] * (chosen ? 175 : 45) : 0;
                    r[i] = Math.Min(255, back * (1 - edge[i]) + solid[i] * (52 + 176 * light[i]));
                }
            }
            var letters = Letters(text, w, h);
            float bright = chosen ? 255 : 157;
            for (int i = 0; i < r.Length; i++)
                r[i] = r[i] * (1 - letters[i]) + bright * letters[i];
            return r;
        }

        // who killed whom: the weapon pointing to the right, on black
        internal static float[] KillSign(Bitmap weapon, bool turned)
        {
            var r = new float[KillW * KillH];
            if (weapon == null)
                return r;
            Greys(weapon, KillW, KillH, new RectangleF(1, 1, 46, 14), false, !turned, turned, out var light, out var solid);
            for (int i = 0; i < r.Length; i++)
                r[i] = solid[i] * (85 + 165 * light[i]);
            return r;
        }

        // the letters of the strips: strokes on a grid of 4 x 4, leaning
        static readonly Dictionary<char, string> Strokes = new Dictionary<char, string>
        {
            { 'A', "04 01 10 40 44|02 42" }, { 'B', "04 00 30 41 32 02|32 43 34 04" }, { 'C', "40 00 04 44" }, { 'D', "00 30 41 43 34 04 00" }, { 'E', "40 00 04 44|02 32" },
            { 'F', "40 00 04|02 32" }, { 'G', "40 00 04 44 42 22" }, { 'H', "00 04|40 44|02 42" }, { 'I', "00 04" }, { 'J', "40 44 04 03" }, { 'K', "00 04|40 02 44" }, { 'L', "00 04 44" },
            { 'M', "04 00 22 40 44" }, { 'N', "04 00 44 40" }, { 'O', "00 40 44 04 00" }, { 'P', "04 00 40 42 02" }, { 'Q', "00 40 44 04 00|33 44" }, { 'R', "04 00 40 42 02|22 44" },
            { 'S', "40 00 02 42 44 04" }, { 'T', "00 40|20 24" }, { 'U', "00 04 44 40" }, { 'V', "00 24 40" }, { 'W', "00 04 22 44 40" }, { 'X', "00 44|40 04" }, { 'Y', "00 02 42|40 42 24" },
            { 'Z', "00 40 04 44" }, { '0', "00 40 44 04 00" }, { '1', "20 24" }, { '2', "00 40 42 02 04 44" }, { '3', "00 40 44 04|02 42" }, { '4', "00 02 42|40 44" }, { '5', "40 00 02 42 44 04" },
            { '6', "40 00 04 44 42 02" }, { '7', "00 40 14" }, { '8', "00 40 44 04 00|02 42" }, { '9', "42 02 00 40 44 04" }, { '-', "12 32" }, { '\'', "10 11" },
        };

        static float[] Letters(string text, int w, int h)
        {
            const int S = 4;
            using (var b = new Bitmap(w * S, h * S, PixelFormat.Format32bppRgb))
            {
                using (var g = Graphics.FromImage(b))
                using (var pen = new Pen(Color.White, 1.75f * S) { LineJoin = LineJoin.Miter, StartCap = LineCap.Square, EndCap = LineCap.Square, MiterLimit = 2 })
                {
                    g.SmoothingMode = SmoothingMode.AntiAlias;
                    float x = 12.6f;
                    foreach (char c in text)
                    {
                        if (Strokes.TryGetValue(c, out var strokes))
                            foreach (var line in strokes.Split('|'))
                                g.DrawLines(pen, line.Split(' ').Select(p =>
                                {
                                    float px = (p[0] - '0') / 4f * 5.6f, py = (p[1] - '0') / 4f * 6.2f;
                                    return new PointF((x + px + (6.2f - py) * 0.24f) * S, (33.9f + py) * S);
                                }).ToArray());
                        x += c == 'I' || c == '\'' ? 3.4f : c == ' ' ? 5 : 8.6f;
                    }
                }
                var p1 = Pixels.Of(b);
                var r = new float[w * h];
                for (int y = 0; y < h * S; y++)
                    for (int x = 0; x < w * S; x++)
                        r[y / S * w + x / S] += p1[4 * (y * w * S + x)] / (255f * S * S);
                return r;
            }
        }

        internal static Bitmap Grey(float[] v, int w, int h)
        {
            var p = new byte[w * h * 4];
            for (int i = 0; i < v.Length; i++)
            {
                p[4 * i] = p[4 * i + 1] = p[4 * i + 2] = (byte)Math.Max(0, Math.Min(255, v[i]));
                p[4 * i + 3] = 255;
            }
            return Pixels.To(p, w, h);
        }

        // the three in one sprite of 256 x 128: the strip at 0 0, chosen at 0 45, the sign of a kill at 0 96
        static byte[] MatchSprite(Bitmap weapon, bool whole, Bitmap kill, bool turned, string text)
        {
            const int W = 256, H = 128;
            var to = new byte[W * H];
            void Put(float[] v, int w, int h, int top)
            {
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++)
                        to[(top + y) * W + x] = (byte)Math.Max(0, Math.Min(255, v[y * w + x]));
            }
            Put(Strip(weapon, whole, text, false), StripW, StripH, 0);
            Put(Strip(weapon, whole, text, true), StripW, StripH, StripH);
            Put(KillSign(kill, turned), KillW, KillH, 96);
            using (var m = new MemoryStream())
            using (var w = new BinaryWriter(m))
            {
                w.Write(new[] { (byte)'I', (byte)'D', (byte)'S', (byte)'P' });
                w.Write(2); w.Write(2); w.Write(1); // version, faces the screen, drawn as light
                w.Write((float)Math.Sqrt(W * W + H * H) / 2);
                w.Write(W); w.Write(H); w.Write(1); w.Write(0f); w.Write(1);
                w.Write((short)256);
                for (int c = 0; c < 256; c++)
                    for (int k = 0; k < 3; k++)
                        w.Write((byte)c);
                w.Write(0); w.Write(-W / 2); w.Write(H / 2); w.Write(W); w.Write(H);
                w.Write(to);
                return m.ToArray();
            }
        }

        static bool SeeThrough(Bitmap b)
        {
            if (b == null)
                return false;
            var a = Pixels.Alpha(b);
            return a.Count(v => v < 0.1f) > a.Length / 10;
        }

        static void MatchPictures(List<ItemInfo> items, Dictionary<int, string[]> rows, Dictionary<string, Item> files, Logger log)
        {
            foreach (var i in items.Where(i => i.Kind == "gun" || i.Kind == "knife"))
                using (var strip = PaintPicture(i.HudIcon))
                using (var kill = PaintPicture(i.KillIcon))
                using (var card = PaintPicture(i.Icon))
                using (i.Flat)
                {
                    // the mod's; made from its model; its picture of the inventory, when there's nothing behind it
                    var weapon = strip ?? i.Flat ?? (SeeThrough(card) ? card : null);
                    if (weapon == null && kill == null)
                        continue;
                    var name = "sprites/csnzmods/h_" + i.Id + ".spr";
                    files[name] = new Item { Name = name, Bytes = MatchSprite(weapon ?? kill, weapon == strip, kill ?? weapon, kill == null, StripText(i.HudText, rows[i.Base][4], i.Base)) };
                }
        }

        // ---- characters, and whatever else has a model and no picture. theirs: the game has pictures of that model;
        // taken: and one of its face in a match
        static void Portraits(string game, ItemInfo i, bool theirs, bool taken, bool terrorist, Dictionary<string, Item> files, Logger log)
        {
            bool person = i.Kind == "character", own = i.Player.Length > 0 && !theirs;
            Bitmap card = null, face = null, whole = null;
            try
            {
                whole = PaintPicture(i.ClassPicture);
                face = PaintPicture(i.Portrait);
                if (own && (i.Icon == null || person && (whole == null || face == null)))
                {
                    var s = new PhotoSubject(game, i.Mod, new ModScene { Group = person ? "characters" : i.Kind == "accessory" ? "accessories" : "pets", Place = i.Place, Carrier = person ? "ak47" : "", Files = new[] { i.Player, "", "" } });
                    Bitmap Take(PhotoKind k) => s.Take(k, s.First(k, terrorist), 2);
                    if (i.Icon == null)
                        card = Take(i.Base == 31 ? PhotoKind.Small : PhotoKind.Card);
                    if (person)
                    {
                        whole = whole ?? Take(PhotoKind.Class);
                        face = face ?? Take(PhotoKind.Face);
                    }
                }
                if (card != null)
                    i.Drawn = card;
            }
            catch (Exception ex) { log("Mod " + i.Mod.Name + ": the pictures of " + i.Id + " couldn't be taken of its model (" + ex.Message + "): it has the game's."); }
            if (!person)
                return;
            using (whole = whole ?? PaintPicture(i.Icon))
                if (whole != null)
                {
                    var name = "gfx/vgui/" + i.Res + ".tga";
                    files[name] = new Item { Name = name, Bytes = Solid(whole, PhotoKind.Class.W, PhotoKind.Class.H) };
                }
            // the match looks for these by the name of the model's folder
            var names = new List<string> { i.Res };
            var folder = NameOf(i.Player);
            if (own && !taken && Regex.IsMatch(folder, @"^[a-z0-9_\-]{1,60}$"))
                names.Add(folder);
            i.Faces = names;
            using (face)
                if (face != null)
                    foreach (var n in names)
                    {
                        var name = "resource/hud/portrait/hud_" + n + ".tga";
                        files[name] = new Item { Name = name, Bytes = FaceOf(face) };
                    }
        }

        static byte[] Solid(Bitmap from, int w, int h)
        {
            using (var b = new Bitmap(w, h, PixelFormat.Format32bppArgb))
            {
                using (var g = Graphics.FromImage(b))
                {
                    g.Clear(Color.FromArgb(16, 18, 20));
                    Pixels.Cover(g, from, w, h);
                }
                var p = Pixels.Of(b);
                var tga = new byte[18 + w * h * 3]; // (24 bits, as the game's)
                tga[2] = 2;
                tga[12] = (byte)w; tga[13] = (byte)(w >> 8); tga[14] = (byte)h; tga[15] = (byte)(h >> 8);
                tga[16] = 24;
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++)
                        Buffer.BlockCopy(p, 4 * ((h - 1 - y) * w + x), tga, 18 + 3 * (y * w + x), 3);
                return tga;
            }
        }

        // it goes away towards its bottom, as the game's do
        static byte[] FaceOf(Bitmap from)
        {
            int w = PhotoKind.Face.W, h = PhotoKind.Face.H;
            using (var b = new Bitmap(w, h, PixelFormat.Format32bppArgb))
            {
                using (var g = Graphics.FromImage(b))
                    Pixels.Cover(g, from, w, h);
                return TgaBytes(Faded(b, (x, y) => Math.Min(1, (h - y) / 14.0) * Math.Min(1, Math.Min(x + 1, w - x) / 6.0)));
            }
        }

        // the small one of the lists: the inventory's, going away to its right
        static byte[] SmallCard(byte[] card)
        {
            const int W = 128, H = 44;
            using (var from = TgaOf(card))
            using (var b = new Bitmap(W, H, PixelFormat.Format32bppArgb))
            {
                using (var g = Graphics.FromImage(b))
                    Pixels.Cover(g, from, W, H);
                return TgaBytes(Faded(b, (x, y) => Math.Min(1, (W - x) / 40.0) * Math.Min(1, (x + 1) / 8.0)));
            }
        }

        static Bitmap Faded(Bitmap b, Func<int, int, double> by)
        {
            var p = Pixels.Of(b);
            for (int y = 0; y < b.Height; y++)
                for (int x = 0; x < b.Width; x++)
                    p[4 * (y * b.Width + x) + 3] = (byte)(p[4 * (y * b.Width + x) + 3] * by(x, y));
            return Pixels.To(p, b.Width, b.Height);
        }
    }
}
