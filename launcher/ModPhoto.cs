// The pictures of a mod's things, taken of their own models: in the inventory, choosing a class, in the match, when they kill
// somebody. The launcher takes the ones a mod doesn't bring as it packs it (ModPictures.cs); in the window of ModPhotoForm.cs the
// modder poses the model and takes them. Both see the same through here.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    // one of the places of the game with a picture, and its setting in mod.json
    sealed class PhotoKind
    {
        public readonly string Key, Text;
        public readonly int W, H;
        PhotoKind(string key, string text, int w, int h) { Key = key; Text = text; W = w; H = h; }

        public static readonly PhotoKind Card = new PhotoKind("icon", "Inventory and shop", 235, 81), Small = new PhotoKind("icon", "Inventory and shop", 62, 81),
            Strip = new PhotoKind("hudIcon", "In the match", 170, 45), Kill = new PhotoKind("killIcon", "When it kills someone", 48, 16),
            Class = new PhotoKind("classPicture", "Choosing a class", 256, 196), Face = new PhotoKind("portrait", "Its face in the match", 99, 116);

        // small: a grenade's, or a pet's that shoots
        public static PhotoKind[] Of(string group, bool small) => group == "weapons" ? new[] { small ? Small : Card, Strip, Kill } :
            group == "characters" ? new[] { Card, Class, Face } : new[] { small ? Small : Card };
    }

    // how it's put before the camera
    sealed class PhotoPose
    {
        public double Turn, Tilt, Roll, Size = 1, X, Y, Light = 1; // degrees; times as big; moved, in heights of the picture; times as bright
        public int Animation;
        public double Moment; // of the animation, 0 to 1
        public bool Gun = true; // seen in its hands
        public bool Deep; // with perspective: what's nearer looks bigger. The game's own pictures have none
        public string Back = ""; // nothing, "t" or "ct" (their colours), "#rrggbb" or a picture's file
        public PhotoPose Copy() => (PhotoPose)MemberwiseClone();
    }

    sealed class PhotoSubject
    {
        public readonly ModScene Scene;
        public List<(string Name, int Sequence, int Move)> Animations;
        readonly string game;
        readonly bool stands, gun;
        readonly GunModel own; // of a weapon: its hands and its other parts can be taken off
        readonly Bitmap paint;
        readonly Mods.Mod mod;
        double[] middle = new double[3], size = { 1, 1, 1 };

        public bool Person => Scene.Group == "characters";
        public bool Weapon => Scene.Group == "weapons" || Scene.Group == "paints";

        // reads its models. The scene says which: its Files, its Carrier (of a weapon, or what a character holds: "" nothing)
        public PhotoSubject(string game, Mods.Mod mod, ModScene scene)
        {
            this.game = game;
            this.mod = mod;
            Scene = scene;
            var file = scene.Files[0];
            if (Weapon)
            {
                var kind = Mods.CarrierKind(scene.Carrier);
                stands = kind == "grenade";
                gun = kind == "gun";
                if (file.Length == 0)
                    file = "models/v_" + (scene.Carrier == "mp5navy" ? "mp5" : scene.Carrier == "grenade" ? "hegrenade" : scene.Carrier == "" ? "knife" : scene.Carrier) + ".mdl";
                ModModelFiles.Fetch(game, mod, new[] { file });
                var b = ModModelFiles.Bytes(mod, file) ?? throw new Exception(Lang.F("{0} isn't in the mod nor in the game.", file));
                own = new GunModel(b, ModModelFiles.Textures(mod, file), Mods.CarrierLength(scene.Carrier), true);
                if (scene.Paint.Length > 0 && ModModelFiles.Own(mod, scene.Paint) is string on)
                    paint = Mods.PaintPicture(on);
                Animations = new List<(string, int, int)> { ("idle", 0, -1) };
                Parts = own.Looks();
                Hands = Parts.Where(p => p.Hands.Count > 0).SelectMany(p => p.Hands.Count == p.Pieces ? new[] { p.Name } : p.Hands.Select(n => p.Name + "#" + n)).ToList();
                Weigh();
                return;
            }
            else
            {
                if (file.Length == 0)
                    throw new Exception(Lang.T("It has no model yet."));
                if (file.EndsWith(".spr", StringComparison.OrdinalIgnoreCase))
                    throw new Exception(Lang.T("A sprite (.spr) can't be seen here, only models."));
                ModModelFiles.Fetch(game, mod, new[] { file });
                scene.Main = ModModelFiles.Load(game, mod, file) ?? throw new Exception(Lang.F("{0} isn't in the mod nor in the game.", file));
                if (Person)
                {
                    scene.Player = scene.Main;
                    Hold(scene.Carrier);
                }
                Animations = Person ? scene.Animations() : scene.Main.Sequences.Select((s, i) => (s.Name.Any(c => c < ' ' || c > '~') ? "#" + i : s.Name, i, -1)).ToList();
            }
            if (Person)
                return;
            scene.Main.Box(scene.Main.World(scene.Main.Pose(FirstAnimation, 0), StudioModel.At(0, 0, 0)), out var lo, out var hi);
            for (int k = 0; k < 3; k++)
            {
                middle[k] = (lo[k] + hi[k]) / 2.0;
                size[k] = Math.Max(0.1, hi[k] - lo[k]);
            }
        }

        // ---- a weapon's parts: its textures, and the ones that are hands, as mod.json's "pictureHide" has them
        public readonly List<GunModel.Look> Parts = new List<GunModel.Look>();
        public readonly List<string> Hands = new List<string>();

        // null: without its hands. false: there would be nothing left, and it's as it was
        public bool Hide(ICollection<string> names)
        {
            if (own == null || !own.Show(names))
                return false;
            Weigh();
            return true;
        }

        void Weigh()
        {
            Scene.Main = ModModelFiles.Whole(game, mod, new StudioModel(own.Alone(gun, stands), null));
            if (paint != null)
                Scene.Main.Paint(new Bitmap(paint));
            size = own.Extent.Select(x => Math.Max(0.1, x)).ToArray();
        }

        // the part of a weapon at a point of its picture, w x h: "skin.bmp#2"
        public string Touched(PhotoKind k, PhotoPose p, double x, double y, double w, double h)
        {
            var s = Frame(k, p);
            return own?.Touched(s.From(x, y, w, h), s.Way(x, y, w, h));
        }

        public void Hold(string gun)
        {
            Scene.Carrier = gun;
            var model = "models/p_" + gun + ".mdl";
            if (gun.Length > 0)
                ModModelFiles.Fetch(game, null, new[] { model });
            Scene.Gun = gun.Length > 0 ? ModModelFiles.Load(game, null, model) : null;
        }

        public int FirstAnimation => Person ? 0 : Scene.Main.Sequences.Count == 0 ? -1 : Math.Max(0, Scene.Main.Sequences.FindIndex(s => s.Name.IndexOf("idle", StringComparison.OrdinalIgnoreCase) >= 0));

        double Seconds(PhotoPose p)
        {
            var s = Animations.Count == 0 ? null : Scene.Playing(Animations[p.Animation]);
            return s == null ? 0 : p.Moment * Math.Max(0, s.Frames - 1) / s.Fps * 0.999;
        }

        // how the picture is when nobody has touched it
        public PhotoPose First(PhotoKind k, bool terrorist)
        {
            var p = new PhotoPose { Animation = Math.Max(0, FirstAnimation) };
            if (Weapon)
                p.Turn = k == PhotoKind.Kill ? 90 : 270; // (in the list of kills they all point to the right)
            else if (Person)
            {
                p.Turn = 196;
                p.Tilt = 3;
                p.Back = k == PhotoKind.Face ? "" : terrorist ? "t" : "ct";
                p.Gun = k != PhotoKind.Face;
            }
            else
            {
                p.Turn = Scene.Place == "back" ? 25 : 215;
                p.Tilt = 8;
            }
            if (k == PhotoKind.Strip) // at the right: the weapon's kind is written at the left
                p.X = Math.Max(0, (81 - size[0] / Tall(k) * k.H / 2) / k.H);
            p.Light = Bright(k, p);
            return p;
        }

        // how much of the world goes from the bottom of the picture to its top
        double Tall(PhotoKind k)
        {
            if (Person)
                return k == PhotoKind.Class ? 27 : k == PhotoKind.Face ? 19 : 18.5;
            bool side = Weapon;
            double wide = side ? size[0] : Math.Max(size[0], size[1]);
            double roomW = k == PhotoKind.Strip ? 146.0 / 170 : k == PhotoKind.Kill ? 0.96 : 0.9, roomH = k == PhotoKind.Strip ? 40.0 / 45 : k == PhotoKind.Kill ? 0.9 : 0.8;
            if (gun) // (a pistol isn't as big as a rifle)
                roomW *= Math.Min(1, Math.Max(k == PhotoKind.Kill ? 0.7 : 0.5, size[0] / 30));
            return Math.Max(size[2] / roomH, wide / roomW * k.H / k.W);
        }

        public GlScene Frame(PhotoKind k, PhotoPose p)
        {
            var r = new GlScene { Fov = 14, Roll = p.Roll, ShiftX = 2 * p.X * k.H / k.W, ShiftY = 2 * p.Y, Light = p.Light };
            var centre = middle;
            if (Person)
            {
                r.Models.AddRange(Scene.Put(Animations[p.Animation], Seconds(p)).Where(m => p.Gun || m.Model != Scene.Gun));
                int head = Scene.Main.BoneAt("Bip01 Head");
                var at = head >= 0 ? r.Models[0].World[head] : StudioModel.At(0, 0, 26);
                centre = new[] { at[3], at[7], at[11] + (k == PhotoKind.Class ? -6 : k == PhotoKind.Face ? -1.5 : -0.5) };
            }
            else
            {
                var a = Animations.Count == 0 ? ("", -1, -1) : Animations[p.Animation];
                float frame = Animations.Count == 0 ? 0 : (float)(p.Moment * Math.Max(0, Scene.Main.Sequences[a.Item2].Frames - 1));
                r.Models.Add((Scene.Main, Scene.Main.World(Scene.Main.Pose(a.Item2, frame), StudioModel.At(0, 0, 0)), 1));
            }
            double t = p.Tilt * Math.PI / 180, y = p.Turn * Math.PI / 180;
            r.Look = centre;
            double tall = Tall(k) / Math.Max(0.05, p.Size);
            r.Eye = GlView.More(centre, new[] { -Math.Cos(t) * Math.Cos(y), -Math.Cos(t) * Math.Sin(y), Math.Sin(t) }, p.Deep ? tall / 2 / Math.Tan(r.Fov * Math.PI / 360) : 1000);
            if (!p.Deep)
                r.Flat = tall;
            return r;
        }

        // so much light that a dark model is seen as well as the game's pictures are
        public double Bright(PhotoKind k, PhotoPose p)
        {
            p = p.Copy();
            p.Light = 1;
            using (var b = Bare(k, p, 1))
            {
                var d = Pixels.Of(b);
                var seen = new List<double>();
                for (int i = 0; i < d.Length; i += 4)
                    if (d[i + 3] > 128)
                        seen.Add(0.11 * d[i] + 0.59 * d[i + 1] + 0.3 * d[i + 2]);
                if (seen.Count == 0)
                    return 1;
                seen.Sort();
                // (but its lightest parts, as a face, keep their shapes)
                return Math.Round(Math.Max(0.8, Math.Min(Math.Min(Person ? 1.6 : 2.5, Math.Max(1, 215 / Math.Max(1, seen[seen.Count * (Person ? 86 : 93) / 100]))), (Person ? 100 : 95) / Math.Max(1, seen.Average()))), 2);
            }
        }

        // it alone, with nothing behind: seen before black and before white, what changes is what's see-through
        Bitmap Bare(PhotoKind k, PhotoPose p, int times)
        {
            int w = k.W * times, h = k.H * times, big = Math.Max(2, Math.Min(8, 2 * 400 / Math.Max(w, h)));
            var s = Frame(k, p);
            byte[] black, white;
            s.Clear = Color.Black;
            using (var b = GlView.Picture(s, w * big, h * big))
                black = Pixels.Of(b);
            s.Clear = Color.White;
            using (var b = GlView.Picture(s, w * big, h * big))
                white = Pixels.Of(b);
            var r = new byte[w * h * 4];
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                {
                    int blue = 0, green = 0, red = 0, clear = 0;
                    for (int j = 0; j < big; j++)
                        for (int i = 0, o = 4 * ((y * big + j) * w * big + x * big); i < big; i++, o += 4)
                        {
                            blue += black[o];
                            green += black[o + 1];
                            red += black[o + 2];
                            clear += Math.Max(0, white[o + 1] - black[o + 1]);
                        }
                    int n = big * big, at = 4 * (y * w + x);
                    double alpha = 1 - clear / (255.0 * n);
                    if (alpha <= 0.004)
                        continue;
                    r[at] = (byte)Math.Min(255, blue / n / alpha);
                    r[at + 1] = (byte)Math.Min(255, green / n / alpha);
                    r[at + 2] = (byte)Math.Min(255, red / n / alpha);
                    r[at + 3] = (byte)(255 * alpha);
                }
            return Pixels.To(r, w, h);
        }

        // times: how many times as big as the game shows it
        public Bitmap Take(PhotoKind k, PhotoPose p, int times)
        {
            var b = Bare(k, p, times);
            if (k == PhotoKind.Strip || k == PhotoKind.Kill || (k == PhotoKind.Face && p.Back.Length == 0))
                return b;
            var r = p.Back.Length > 0 ? Behind(p.Back, b.Width, b.Height) : Shade(b, times);
            using (b)
            using (var g = Graphics.FromImage(r))
                g.DrawImage(b, new Rectangle(0, 0, b.Width, b.Height));
            return r;
        }

        // a soft shadow, down and to the right as the pictures of the game's weapons have
        static Bitmap Shade(Bitmap b, int times)
        {
            int w = b.Width, h = b.Height, by = 2 * times;
            var alpha = Pixels.Alpha(b);
            var soft = Pixels.Blur(Pixels.Blur(alpha, w, h, times), w, h, times);
            var r = new byte[w * h * 4];
            for (int y = by; y < h; y++)
                for (int x = by; x < w; x++)
                    r[4 * (y * w + x) + 3] = (byte)(255 * 0.6 * soft[(y - by) * w + x - by]);
            return Pixels.To(r, w, h);
        }

        static readonly Dictionary<string, Color> Teams = new Dictionary<string, Color> { { "t", Color.FromArgb(138, 34, 26) }, { "ct", Color.FromArgb(38, 78, 128) } };

        public static Bitmap Behind(string back, int w, int h)
        {
            var r = new Bitmap(w, h, PixelFormat.Format32bppArgb);
            Color c = Color.Empty;
            if (Teams.TryGetValue(back, out var team))
                c = team;
            else if (Regex.IsMatch(back, "^#[0-9a-fA-F]{6}$"))
                c = Color.FromArgb(255, Color.FromArgb(int.Parse(back.Substring(1), NumberStyles.HexNumber)));
            if (c.IsEmpty)
            {
                using (var g = Graphics.FromImage(r))
                using (var from = back.Length > 0 ? Mods.PaintPicture(back) : null)
                    if (from != null)
                        Pixels.Cover(g, from, w, h);
                return r;
            }
            var d = new byte[w * h * 4];
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                {
                    // light behind it, dark in the corners
                    double dx = (x - w * 0.5) / (w * 0.62), dy = (y - h * 0.42) / (h * 0.85), k = Math.Max(0, 1 - Math.Sqrt(dx * dx + dy * dy));
                    k = 0.16 + 0.95 * k * k * (3 - 2 * k);
                    int at = 4 * (y * w + x);
                    d[at] = (byte)Math.Min(255, c.B * k);
                    d[at + 1] = (byte)Math.Min(255, c.G * k);
                    d[at + 2] = (byte)Math.Min(255, c.R * k);
                    d[at + 3] = 255;
                }
            r.Dispose();
            return Pixels.To(d, w, h);
        }
    }

    static class Pixels
    {
        // blue, green, red, alpha
        public static byte[] Of(Bitmap b)
        {
            var r = new byte[b.Width * b.Height * 4];
            var d = b.LockBits(new Rectangle(0, 0, b.Width, b.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
            for (int y = 0; y < b.Height; y++)
                Marshal.Copy(d.Scan0 + y * d.Stride, r, y * b.Width * 4, b.Width * 4);
            b.UnlockBits(d);
            return r;
        }

        public static Bitmap To(byte[] p, int w, int h)
        {
            var b = new Bitmap(w, h, PixelFormat.Format32bppArgb);
            var d = b.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
            for (int y = 0; y < h; y++)
                Marshal.Copy(p, y * w * 4, d.Scan0 + y * d.Stride, w * 4);
            b.UnlockBits(d);
            return b;
        }

        public static float[] Alpha(Bitmap b)
        {
            var p = Of(b);
            var a = new float[p.Length / 4];
            for (int i = 0; i < a.Length; i++)
                a[i] = p[4 * i + 3] / 255f;
            return a;
        }

        // the mean of a square, 2 r + 1 to a side
        public static float[] Blur(float[] a, int w, int h, int r)
        {
            var one = new float[a.Length];
            var two = new float[a.Length];
            for (int y = 0; y < h; y++)
            {
                float sum = 0;
                for (int x = -r; x < w; x++)
                {
                    if (x + r < w) sum += a[y * w + x + r];
                    if (x - r - 1 >= 0) sum -= a[y * w + x - r - 1];
                    if (x >= 0) one[y * w + x] = sum / (2 * r + 1);
                }
            }
            for (int x = 0; x < w; x++)
            {
                float sum = 0;
                for (int y = -r; y < h; y++)
                {
                    if (y + r < h) sum += one[(y + r) * w + x];
                    if (y - r - 1 >= 0) sum -= one[(y - r - 1) * w + x];
                    if (y >= 0) two[y * w + x] = Math.Max(0, sum / (2 * r + 1));
                }
            }
            return two;
        }

        // all of w x h filled, what's left over cut off
        public static void Cover(Graphics g, Image from, int w, int h)
        {
            float k = Math.Max((float)w / from.Width, (float)h / from.Height);
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            float sw = Math.Min(from.Width, w / k), sh = Math.Min(from.Height, h / k);
            using (var edges = new ImageAttributes()) // (without it the edges mix with nothing)
            {
                edges.SetWrapMode(WrapMode.TileFlipXY);
                g.DrawImage(from, new Rectangle(0, 0, w, h), (from.Width - sw) / 2, (from.Height - sh) / 2, sw, sh, GraphicsUnit.Pixel, edges);
            }
        }
    }
}
