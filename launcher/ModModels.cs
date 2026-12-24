using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    // What a mod's weapon lacks, made from the one model every weapon has, the first person's (v_): the one in somebody's hands
    // (p_), the one on the ground (w_), the one on the character of the lobby (s_) and the item's picture. And the point where the
    // game draws the flash of a shot, which many models of Counter-Strike 1.6 don't have where this game looks for it.
    // Only for models the mod brings (studio models, version 10): nothing of the game's is read or copied here.
    sealed class GunModel
    {
        sealed class Bone { public string Name; public int Parent; public float[] Value = new float[6], Scale = new float[6]; public double[] World; }
        sealed class Texture { public string Name; public int Flags, W, H; public byte[] Data, Palette, Rgb; } // Rgb: a paint's picture over it
        sealed class Mesh { public int Texture, At; public List<int[]> Runs = new List<int[]>(); } // a run: its length (a fan's is negative), then vertex, normal, s, t
        sealed class Part { public double[][] V, N; public byte[] Vb; public List<Mesh> Meshes = new List<Mesh>(); }
        sealed class ShopPlace { public double[] Rest, Move; public double[][] Turn; }

        readonly byte[] b, tex;
        readonly List<Bone> bones = new List<Bone>();
        readonly List<Texture> textures = new List<Texture>();
        readonly List<Part> parts = new List<Part>(), all = new List<Part>(); // what's shown of it; everything, as the file has it
        readonly Dictionary<int[], int> pieces = new Dictionary<int[], int>(); // each run's: the pieces of a texture aren't joined, from 1
        readonly HashSet<int[]> hands = new HashSet<int[]>(), away = new HashSet<int[]>(); // left out: the arms; what waits far from it
        int[] joints;          // which bone of the arms is each one (HandRig.Part), null when they aren't known
        readonly double length;
        public bool Claws { get; private set; } // it's nothing but hands
        double[][] shown;      // every corner of the weapon's triangles, without the hands
        double[] hand;         // the right hand's matrix, null when its skeleton isn't the usual one
        double scale = 1;      // of the view model against the game's other models
        double[][] axes;       // forward, left, up of the weapon, in the view model's space (as it's made: mirrored)
        double[] middle, thin, tall, lengthwise;

        int I(int at) => BitConverter.ToInt32(b, at);
        static string Text(byte[] b, int at, int size) { int n = 0; while (n < size && b[at + n] != 0) n++; return Encoding.ASCII.GetString(b, at, n); }
        static byte[] Cut(byte[] from, int at, int n) { var r = new byte[n]; Buffer.BlockCopy(from, at, r, 0, n); return r; }

        // "file": the v_ model; "with": the file of its textures, when they're apart (v_...T.mdl); length: the carrier's, in the game's units
        // whole: when nothing but hands is found in it (a zombie's claws), it's all of it
        public GunModel(byte[] file, byte[] with, double length, bool whole = false)
        {
            b = file;
            this.length = length;
            if (b.Length < 244 || Text(b, 0, 4) != "IDST" || I(4) != 10)
                throw new Exception("not a model of Counter-Strike 1.6");
            tex = I(180) == 0 && with != null && with.Length > 244 && Text(with, 0, 4) == "IDST" ? with : b;
            for (int i = 0; i < I(140); i++)
            {
                int o = I(144) + 112 * i;
                var bone = new Bone { Name = Text(b, o, 32).Trim(), Parent = I(o + 32) };
                for (int k = 0; k < 6; k++)
                {
                    bone.Value[k] = BitConverter.ToSingle(b, o + 64 + 4 * k);
                    bone.Scale[k] = BitConverter.ToSingle(b, o + 88 + 4 * k);
                }
                bones.Add(bone);
            }
            int T(int at) => BitConverter.ToInt32(tex, at);
            for (int i = 0; i < T(180); i++)
            {
                int o = T(184) + 80 * i, w = T(o + 68), h = T(o + 72), d = T(o + 76);
                if (w < 1 || h < 1 || w > 4096 || h > 4096)
                    throw new Exception("a texture of it is damaged");
                textures.Add(new Texture { Name = Text(tex, o, 64), Flags = T(o + 64), W = w, H = h, Data = Cut(tex, d, w * h), Palette = Cut(tex, d + w * h, 768) });
            }
            Pose(Sequence(false, out int frame), frame);
            Read(whole);
            Measure();
        }

        // the sequence that shoots (and the frame of its flash; -1: none), or the one that does nothing
        int Sequence(bool shoots, out int frame)
        {
            frame = 0;
            for (int i = 0; i < I(164); i++)
            {
                int o = I(168) + 176 * i;
                if (!shoots && Regex.IsMatch(Text(b, o, 32), "idle", RegexOptions.IgnoreCase))
                    return i;
                for (int k = 0; shoots && k < I(o + 48); k++)
                {
                    int e = I(o + 52) + 76 * k, what = I(e + 4);
                    if (what >= 5001 && what <= 5031 && what % 10 == 1)
                    {
                        frame = I(e);
                        return i;
                    }
                }
            }
            return shoots ? -1 : 0;
        }

        // ---- the skeleton in a frame of a sequence
        void Pose(int sequence, int frame)
        {
            int q = I(168) + 176 * sequence, anim = I(q + 124);
            bool apart = I(q + 156) != 0; // (in another file)
            frame = Math.Max(0, Math.Min(frame, I(q + 56) - 1));
            for (int i = 0; i < bones.Count; i++)
            {
                var v = new double[6];
                for (int k = 0; k < 6; k++)
                {
                    v[k] = bones[i].Value[k];
                    int o = apart ? 0 : BitConverter.ToUInt16(b, anim + 12 * i + 2 * k);
                    if (o != 0)
                        v[k] += Frame(anim + 12 * i + o, frame) * bones[i].Scale[k];
                }
                double sy = Math.Sin(v[5]), cy = Math.Cos(v[5]), sp = Math.Sin(v[4]), cp = Math.Cos(v[4]), sr = Math.Sin(v[3]), cr = Math.Cos(v[3]);
                var m = new[]
                {
                    cp * cy, sr * sp * cy - cr * sy, cr * sp * cy + sr * sy, v[0],
                    cp * sy, sr * sp * sy + cr * cy, cr * sp * sy - sr * cy, v[1],
                    -sp, sr * cp, cr * cp, v[2],
                };
                int p = bones[i].Parent;
                bones[i].World = p >= 0 && p < i ? Join(bones[p].World, m) : m;
            }
        }

        double Frame(int p, int k)
        {
            for (; ; )
            {
                int valid = b[p], total = b[p + 1];
                if (total == 0)
                    return 0;
                if (total > k)
                    return BitConverter.ToInt16(b, p + 2 * (Math.Min(k, valid - 1) + 1));
                k -= total;
                p += 2 * (valid + 1);
            }
        }

        static double[] Join(double[] a, double[] c)
        {
            var r = new double[12];
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 4; j++)
                    r[4 * i + j] = a[4 * i] * c[j] + a[4 * i + 1] * c[4 + j] + a[4 * i + 2] * c[8 + j] + (j == 3 ? a[4 * i + 3] : 0);
            return r;
        }
        static double[] Turn(double[] m, double x, double y, double z) => new[] { m[0] * x + m[1] * y + m[2] * z, m[4] * x + m[5] * y + m[6] * z, m[8] * x + m[9] * y + m[10] * z };
        static double[] Put(double[] m, double x, double y, double z) { var r = Turn(m, x, y, z); r[0] += m[3]; r[1] += m[7]; r[2] += m[11]; return r; }
        static double[] Back(double[] m, double[] p) // the other way round
        {
            double x = p[0] - m[3], y = p[1] - m[7], z = p[2] - m[11];
            return new[] { m[0] * x + m[4] * y + m[8] * z, m[1] * x + m[5] * y + m[9] * z, m[2] * x + m[6] * y + m[10] * z };
        }
        static double Dot(double[] a, double[] c) => a[0] * c[0] + a[1] * c[1] + a[2] * c[2];
        public static bool IsHand(string texture) => HandTexture.IsMatch(Regex.Replace(texture, @"\.\w+$", ""));

        // another picture on one of its textures, for Picture()
        public void Paint(int texture, Bitmap with)
        {
            if (with == null || texture < 0 || texture >= textures.Count || textures[texture].Name.StartsWith("#", StringComparison.Ordinal))
                return;
            var t = textures[texture];
            using (var b = new Bitmap(with, t.W, t.H))
            {
                var d = b.LockBits(new Rectangle(0, 0, t.W, t.H), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
                var px = new byte[t.W * t.H * 4];
                Marshal.Copy(d.Scan0, px, 0, px.Length);
                b.UnlockBits(d);
                t.Rgb = new byte[t.W * t.H * 3];
                for (int i = 0; i < t.W * t.H; i++)
                    for (int k = 0; k < 3; k++)
                        t.Rgb[3 * i + k] = px[4 * i + 2 - k];
            }
        }

        static double[] Cross(double[] a, double[] c) => new[] { a[1] * c[2] - a[2] * c[1], a[2] * c[0] - a[0] * c[2], a[0] * c[1] - a[1] * c[0] };
        static double[] Unit(double[] a) { double n = Math.Sqrt(Dot(a, a)); return n < 1e-9 ? a : new[] { a[0] / n, a[1] / n, a[2] / n }; }
        static double[] Mix(double[] a, double x, double[] c, double y) => new[] { a[0] * x + c[0] * y, a[1] * x + c[1] * y, a[2] * x + c[2] * y };

        // ---- the triangles, without those of the hands: by the bones they follow, or by the name of their texture
        static readonly Regex HandBone = new Regex("hand(?!le|guard)|finger|thumb|forearm|upperarm|clavicle|foretwist", RegexOptions.IgnoreCase);
        static readonly Regex ArmBone = new Regex("finger|thumb|forearm|upperarm|clavicle|foretwist", RegexOptions.IgnoreCase); // (many weapons are on the hand's own bone)
        static readonly Regex HandTexture = new Regex(@"hand(?!le|guard)|glove|finger|sleeve|view_skin|^skin\d*$|\barms?\b|^battery$", RegexOptions.IgnoreCase);

        // (a few have the weapon on the bones of the hands too: then only the names tell)
        void Read(bool whole = false)
        {
            Load();
            var arms = Arms();
            if ((arms != null && Read(true, arms)) || Read(true, null) || Read(false, null))
                return;
            hands.Clear();
            Claws = true;
            if (!whole || !Only(run => true))
                throw new Exception("only hands were found in it");
        }

        // these of its runs, without what's far from them. false: there's next to nothing
        bool Only(Func<int[], bool> which)
        {
            These(Some(which));
            Together();
            These(parts.ToList());
            return shown.Length >= 12;
        }

        List<Part> Some(Func<int[], bool> which) => all.Select(p => new Part
        {
            V = p.V, N = p.N, Vb = p.Vb,
            Meshes = p.Meshes.Select(m => new Mesh { Texture = m.Texture, At = m.At, Runs = m.Runs.Where(which).ToList() }).Where(m => m.Runs.Count > 0).ToList(),
        }).Where(p => p.Meshes.Count > 0).ToList();

        // the arms as the ones of the first person are told apart (HandSwap.cs): by the fingers of any skeleton, whatever its bones and
        // textures are called. With the names alone, some weapons had arms on the ground and in others' hands (#311)
        HashSet<(int, int)> Arms()
        {
            try
            {
                joints = null;
                var m = new StudioModel(b, name => name == "T" && tex != b ? tex : null);
                var rig = HandRig.Of(m);
                if (rig == null)
                    return null;
                joints = rig.Part;
                var r = new HandSwap.Raw(m);
                var found = HandSwap.ArmsOf(r, rig);
                return found.Count == 0 ? null : new HashSet<(int, int)>(r.Parts.SelectMany((p, i) => p.Models[0].Meshes.Select((x, k) => (x, i, k))).Where(x => found.Contains(x.x)).Select(x => (x.i, x.k)));
            }
            catch { return null; }
        }

        bool Read(bool byBones, HashSet<(int, int)> arms)
        {
            hands.Clear();
            var bone = arms != null ? ArmBone : HandBone;
            for (int i = 0; i < all.Count; i++)
                foreach (var mesh in all[i].Meshes)
                {
                    var on = mesh.Runs.SelectMany(run => Corners(run).Select(j => (int)all[i].Vb[run[j]])).ToList();
                    if ((byBones && on.Count(v => bone.IsMatch(bones[v].Name)) * 2 > on.Count) || (arms != null && arms.Contains((i, mesh.At))) || IsHand(textures[mesh.Texture].Name))
                        hands.UnionWith(mesh.Runs);
                    else if (byBones && joints != null)
                        hands.UnionWith(Fingers(all[i], mesh));
                }
            return Only(run => !hands.Contains(run));
        }

        // the arms of a mesh that has the weapon too, on one texture: the pieces that bend with the fingers, and then the sleeves
        IEnumerable<int[]> Fingers(Part p, Mesh mesh)
        {
            var on = mesh.Runs.GroupBy(run => pieces[run]).Select(g =>
            {
                var of = g.SelectMany(run => Corners(run).Select(j => joints[p.Vb[run[j]]])).ToList();
                return (Runs: g.ToList(), Hand: of.Where(j => j % 100 >= 10).Distinct().Count() >= 4 && of.Count(j => j >= 0) > of.Count * 0.9, Sleeve: of.All(j => j >= 0 && j % 100 == 0));
            }).ToList();
            return on.Any(x => x.Hand) ? on.Where(x => x.Hand || x.Sleeve).SelectMany(x => x.Runs) : new int[0][];
        }

        void Load()
        {
            all.Clear();
            pieces.Clear();
            int T(int at) => BitConverter.ToInt32(tex, at);
            for (int i = 0; i < I(204); i++)
            {
                int m = I(I(208) + 76 * i + 72), nv = I(m + 80), nn = I(m + 92);
                var p = new Part { V = new double[nv][], N = new double[nn][], Vb = Cut(b, I(m + 84), nv) };
                for (int k = 0; k < nv; k++)
                {
                    int o = I(m + 88) + 12 * k;
                    p.V[k] = Put(bones[p.Vb[k]].World, BitConverter.ToSingle(b, o), BitConverter.ToSingle(b, o + 4), BitConverter.ToSingle(b, o + 8));
                }
                for (int k = 0; k < nn; k++)
                {
                    int o = I(m + 100) + 12 * k;
                    p.N[k] = Turn(bones[b[I(m + 96) + k]].World, BitConverter.ToSingle(b, o), BitConverter.ToSingle(b, o + 4), BitConverter.ToSingle(b, o + 8));
                }
                for (int k = 0; k < I(m + 72); k++)
                {
                    int q = I(m + 76) + 20 * k, at = I(q + 4);
                    var mesh = new Mesh { At = k, Texture = BitConverter.ToInt16(tex, T(200) + 2 * I(q + 8)) };
                    for (int n; (n = BitConverter.ToInt16(b, at)) != 0;)
                    {
                        at += 2;
                        var run = new int[1 + 4 * Math.Abs(n)];
                        run[0] = n;
                        for (int j = 1; j < run.Length; j++, at += 2)
                            run[j] = BitConverter.ToInt16(b, at);
                        mesh.Runs.Add(run);
                    }
                    if (mesh.Texture >= 0 && mesh.Texture < textures.Count)
                        p.Meshes.Add(mesh);
                }
                all.Add(p);
            }
            foreach (var t in all.SelectMany(p => p.Meshes.Select(m => (Part: p, Mesh: m))).GroupBy(x => textures[x.Mesh.Texture].Name, StringComparer.OrdinalIgnoreCase))
            {
                int n = 0;
                foreach (var one in Joined(t.SelectMany(x => x.Mesh.Runs.Select(run => (x.Part, x.Mesh, run)))))
                {
                    n++;
                    foreach (var x in one)
                        pieces[x.Run] = n;
                }
            }
        }

        // the runs that touch each other, together
        static List<List<(Part Part, Mesh Mesh, int[] Run)>> Joined(IEnumerable<(Part Part, Mesh Mesh, int[] Run)> of)
        {
            var up = new List<int>();
            int Root(int i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; }
            var places = new Dictionary<(int, int, int), int>();
            var runs = of.ToList();
            foreach (var x in runs)
            {
                int mine = up.Count;
                up.Add(mine);
                foreach (var j in Corners(x.Run))
                {
                    var v = x.Part.V[x.Run[j]];
                    var at = ((int)Math.Round(v[0] * 50), (int)Math.Round(v[1] * 50), (int)Math.Round(v[2] * 50));
                    if (places.TryGetValue(at, out int other))
                        up[Root(mine)] = Root(other);
                    else
                        places[at] = mine;
                }
            }
            return runs.Select((x, i) => (Run: x, Of: Root(i))).GroupBy(x => x.Of).Select(g => g.Select(x => x.Run).ToList()).ToList();
        }
        // drawn as light: flashes, the glow of something
        static bool IsLight(Texture t) => (t.Flags & 0x20) != 0 || Regex.IsMatch(t.Name, @"^\$0[ab]_", RegexOptions.IgnoreCase);
        static IEnumerable<int> Corners(int[] run) { for (int j = 1; j < run.Length; j += 4) yield return j; }

        // the second magazine, the bullets: what waits away from the weapon, out of the player's sight, until a reload
        void Together()
        {
            away.Clear();
            var found = Joined(parts.SelectMany(p => p.Meshes.SelectMany(m => m.Runs.Select(run => (p, m, run))))).Select(g =>
            {
                Box(g.SelectMany(x => Corners(x.Run).Select(j => x.Part.V[x.Run[j]])), out var lo, out var hi);
                return (Runs: g.Select(x => x.Run).ToList(), Lo: lo, Hi: hi, Size: Math.Sqrt(Enumerable.Range(0, 3).Sum(k => (hi[k] - lo[k]) * (hi[k] - lo[k]))), Corners: g.Sum(x => Math.Abs(x.Run[0])), Light: g.All(x => IsLight(textures[x.Mesh.Texture])));
            }).OrderByDescending(x => x.Size).ToList();
            if (found.Count < 2)
                return;
            // its body: the biggest one with something to it. (A flash or a sign out of sight may be bigger, and it's two triangles: with
            // that one taken for the body, 60 of the game's weapons, the M134 among them, were what was away)
            int sum = found.Where(x => !x.Light).Sum(x => x.Corners), body = Math.Max(0, found.FindIndex(x => !x.Light && x.Corners >= sum * 0.02));
            var near = new Queue<int>(new[] { body });
            var left = new HashSet<int>(Enumerable.Range(0, found.Count).Where(i => i != body));
            while (near.Count > 0)
            {
                var a = found[near.Dequeue()];
                foreach (int i in left.ToList())
                {
                    var c = found[i];
                    double gap = Enumerable.Range(0, 3).Max(k => Math.Max(a.Lo[k] - c.Hi[k], c.Lo[k] - a.Hi[k]));
                    if (gap > found[body].Size * 0.05)
                        continue;
                    left.Remove(i);
                    near.Enqueue(i);
                }
            }
            if (left.Count == 0)
                return;
            foreach (int i in left)
                away.UnionWith(found[i].Runs);
            foreach (var p in parts)
            {
                foreach (var m in p.Meshes)
                    m.Runs.RemoveAll(away.Contains);
                p.Meshes.RemoveAll(m => m.Runs.Count == 0);
            }
            parts.RemoveAll(p => p.Meshes.Count == 0);
        }

        // ---- what's seen of it in its pictures (ModPhotoForm.cs): its textures, and which of the pieces of each one are hands
        public sealed class Look { public string Name; public int Pieces; public readonly HashSet<int> Hands = new HashSet<int>(); public Bitmap Picture; }
        public List<Look> Looks()
        {
            var r = new List<Look>();
            foreach (var t in all.SelectMany(p => p.Meshes).GroupBy(m => textures[m.Texture].Name, StringComparer.OrdinalIgnoreCase))
            {
                var runs = t.SelectMany(m => m.Runs).ToList();
                if (runs.All(away.Contains))
                    continue;
                var look = new Look { Name = t.Key, Pieces = runs.Max(run => pieces[run]) };
                foreach (var g in runs.GroupBy(run => pieces[run]))
                    if (g.Count(hands.Contains) * 2 > g.Count())
                        look.Hands.Add(g.Key);
                var x = textures[t.First().Texture];
                if (!x.Name.StartsWith("#", StringComparison.Ordinal)) // (those are in another file)
                {
                    var d = new byte[x.W * x.H * 4];
                    for (int i = 0; i < x.W * x.H; i++)
                        for (int k = 0; k < 4; k++)
                            d[4 * i + k] = k == 3 ? (byte)255 : x.Rgb != null ? x.Rgb[3 * i + 2 - k] : x.Palette[3 * x.Data[i] + 2 - k];
                    look.Picture = Pixels.To(d, x.W, x.H);
                }
                r.Add(look);
            }
            return r;
        }

        static string PieceName(string texture, int piece) => texture + "#" + piece;

        // hide: textures that aren't seen, by their names, or one piece of them ("skin.bmp#2"); null: the hands. How big it is and where
        // it points go on being the weapon's. false: there would be nothing left
        public bool Show(ICollection<string> hide)
        {
            var names = new HashSet<string>(hide ?? new string[0], StringComparer.OrdinalIgnoreCase);
            var seen = new HashSet<int[]>(all.SelectMany(p => p.Meshes).SelectMany(m => m.Runs.Where(run => !away.Contains(run) &&
                (hide == null ? !hands.Contains(run) : !names.Contains(textures[m.Texture].Name) && !names.Contains(PieceName(textures[m.Texture].Name, pieces[run]))))));
            if (seen.Count == 0)
                return false;
            These(Some(run => seen.Contains(run) && !hands.Contains(run)));
            if (shown.Length < 12)
                These(Some(seen.Contains));
            Measure();
            parts.Clear();
            parts.AddRange(Some(seen.Contains));
            return true;
        }

        void These(List<Part> now)
        {
            parts.Clear();
            parts.AddRange(now);
            shown = parts.SelectMany(p => p.Meshes.SelectMany(m => m.Runs.SelectMany(run => Corners(run).Select(j => p.V[run[j]])))).ToArray();
        }

        // what a line touches first of what's shown, "skin.bmp#2", as Alone() has it; null: nothing
        public string Touched(double[] from, double[] way)
        {
            string r = null;
            double nearest = double.MaxValue;
            foreach (var p in parts)
            {
                var at = p.V.Select(placed).ToArray();
                foreach (var m in p.Meshes)
                    foreach (var run in m.Runs)
                        for (int j = 0, n = Math.Abs(run[0]); j < n - 2; j++)
                        {
                            double[] a = at[run[1 + 4 * (run[0] < 0 ? 0 : j)]], one = Mix(at[run[5 + 4 * j]], 1, a, -1), two = Mix(at[run[9 + 4 * j]], 1, a, -1), c = Cross(way, two);
                            double d = Dot(one, c);
                            if (Math.Abs(d) < 1e-12)
                                continue;
                            var s = Mix(from, 1, a, -1);
                            double u = Dot(s, c) / d, v = Dot(way, Cross(s, one)) / d, t = Dot(two, Cross(s, one)) / d;
                            if (u < 0 || v < 0 || u + v > 1 || t <= 0 || t >= nearest)
                                continue;
                            nearest = t;
                            r = PieceName(textures[m.Texture].Name, pieces[run]);
                        }
            }
            return r;
        }
        Func<double[], double[]> placed; // where Alone() has put a point of it
        public double[] Extent { get; private set; } // how big it is there, without what isn't the weapon

        static void Box(IEnumerable<double[]> points, out double[] lo, out double[] hi)
        {
            lo = new[] { 1e9, 1e9, 1e9 };
            hi = new[] { -1e9, -1e9, -1e9 };
            foreach (var p in points)
                for (int k = 0; k < 3; k++)
                {
                    lo[k] = Math.Min(lo[k], p[k]);
                    hi[k] = Math.Max(hi[k], p[k]);
                }
        }

        // ---- where it points, how big it is, where it's held
        void Measure()
        {
            double[] M(string name) => bones.FirstOrDefault(x => x.Name.Equals(name, StringComparison.OrdinalIgnoreCase))?.World;
            hand = M("Bip01 R Hand");
            var arm = M("Bip01 R Forearm");
            var mean = new double[3];
            foreach (var p in shown)
                for (int k = 0; k < 3; k++)
                    mean[k] += p[k] / shown.Length;
            // guns are thin: their sides are the direction in which they spread the least
            var c = new double[3, 3];
            foreach (var p in shown)
                for (int i = 0; i < 3; i++)
                    for (int j = 0; j < 3; j++)
                        c[i, j] += (p[i] - mean[i]) * (p[j] - mean[j]) / shown.Length;
            var e = Axes(c);
            thin = e[0]; tall = e[1]; lengthwise = e[2];
            var left = Math.Abs(thin[1]) > 0.85 ? Mix(thin, Math.Sign(thin[1]), thin, 0) : new double[] { 0, 1, 0 };
            // it points ahead (+X), more or less: straightened by its long edges, those of the barrel and the body, side by side
            var ahead = Unit(Mix(new double[] { 1, 0, 0 }, 1, left, -left[0]));
            var up = Cross(ahead, left);
            var ways = new double[281]; // from -35 to 35 degrees
            foreach (var p in parts)
                foreach (var run in p.Meshes.SelectMany(m => m.Runs))
                    for (int j = 5; j < run.Length; j += 4)
                        foreach (int other in run[0] < 0 ? new[] { 1, j - 4 } : new[] { j - 4, Math.Max(1, j - 8) })
                        {
                            var d = Mix(p.V[run[j]], 1, p.V[run[other]], -1);
                            double x = Dot(d, ahead), z = Dot(d, up), y = Dot(d, left), angle = Math.Atan2(x < 0 ? -z : z, Math.Abs(x)) * 180 / Math.PI;
                            if (Math.Abs(angle) < 35 && Math.Abs(y) < Math.Abs(x) * 0.1)
                                ways[(int)Math.Round((angle + 35) * 4)] += x * x + z * z;
                        }
            double best = -1, turn = 0;
            for (int i = 0; i < ways.Length; i++)
            {
                double sum = 0;
                for (int k = Math.Max(0, i - 3); k <= Math.Min(ways.Length - 1, i + 3); k++)
                    sum += ways[k] * (4 - Math.Abs(i - k));
                if (sum > best)
                {
                    best = sum;
                    turn = (i / 4.0 - 35) * Math.PI / 180;
                }
            }
            axes = new[] { Mix(ahead, Math.Cos(turn), up, Math.Sin(turn)), left, Mix(up, Math.Cos(turn), ahead, -Math.Sin(turn)) };
            Box(shown.Select(p => new[] { Dot(p, axes[0]), Dot(p, axes[1]), Dot(p, axes[2]) }), out var min, out var max);
            middle = new[] { (min[0] + max[0]) / 2, (min[1] + max[1]) / 2, (min[2] + max[2]) / 2 };
            if (hand != null && arm != null)
            {
                double d = Math.Sqrt(Math.Pow(hand[3] - arm[3], 2) + Math.Pow(hand[7] - arm[7], 2) + Math.Pow(hand[11] - arm[11], 2));
                scale = d > 1 ? 9.67 / d : 1; // (a forearm of the game's people)
            }
            else
            {
                hand = null;
                scale = length / Math.Max(1e-3, max[0] - min[0]);
            }
        }

        // the axes of a spread, the least first (Jacobi)
        static double[][] Axes(double[,] a)
        {
            var v = new double[,] { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
            for (int round = 0; round < 60; round++)
                for (int p = 0; p < 2; p++)
                    for (int q = p + 1; q < 3; q++)
                    {
                        if (Math.Abs(a[p, q]) < 1e-12)
                            continue;
                        double t = 0.5 * Math.Atan2(2 * a[p, q], a[q, q] - a[p, p]), c = Math.Cos(t), s = Math.Sin(t);
                        for (int k = 0; k < 3; k++) { double x = a[k, p], y = a[k, q]; a[k, p] = c * x - s * y; a[k, q] = s * x + c * y; }
                        for (int k = 0; k < 3; k++) { double x = a[p, k], y = a[q, k]; a[p, k] = c * x - s * y; a[q, k] = s * x + c * y; }
                        for (int k = 0; k < 3; k++) { double x = v[k, p], y = v[k, q]; v[k, p] = c * x - s * y; v[k, q] = s * x + c * y; }
                    }
            return Enumerable.Range(0, 3).OrderBy(i => a[i, i]).Select(i => new[] { v[0, i], v[1, i], v[2, i] }).ToArray();
        }

        // a point as the gun has it: forward, left and up from the hand, in the game's units. View models are made mirrored
        // (the game turns them round as it draws them), so what's on their left goes to the right
        double[] OfGun(double[] p)
        {
            var from = hand != null ? new[] { hand[3], hand[7], hand[11] } : null;
            var r = new double[3];
            for (int k = 0; k < 3; k++)
                r[k] = (Dot(p, axes[k]) - (from != null ? Dot(from, axes[k]) : middle[k])) * scale;
            if (from == null) // (about where the game's are held)
            {
                r[0] += 8;
                r[2] += 4;
            }
            r[1] = -r[1];
            return r;
        }
        double[] WayOfGun(double[] n) => new[] { Dot(n, axes[0]), -Dot(n, axes[1]), Dot(n, axes[2]) };
        // and as the hand has it, for what isn't held like a gun
        double[] OfHand(double[] p) { var r = Back(hand, p); return new[] { -r[0] * scale, r[1] * scale, r[2] * scale }; }
        double[] WayOfHand(double[] n) => new[] { -(hand[0] * n[0] + hand[4] * n[1] + hand[8] * n[2]), hand[1] * n[0] + hand[5] * n[1] + hand[9] * n[2], hand[2] * n[0] + hand[6] * n[1] + hand[10] * n[2] };

        // ---- the models
        // how the game's guns go in the hand of a player (three axes: the gun's forward, left and up) and on the lobby's character
        static readonly double[][] InHand = { new[] { 0.984, 0, -0.18 }, new double[] { 0, 1, 0 }, new[] { 0.18, 0, 0.984 } };
        static readonly Dictionary<string, ShopPlace> ShopPlaces = new Dictionary<string, ShopPlace>
        {
            { "Bip01 R Hand", new ShopPlace { Rest = new double[] { 11.78, -5.929, 45.29, 0.07233, -0.1033, 1.408 }, Move = new double[] { 0, 0, 0 },
                Turn = new[] { new double[] { 0.9485, 0.3122, -0.05325 }, new double[] { -0.3164, 0.9411, -0.1189 }, new double[] { 0.01298, 0.1297, 0.9915 } } } },
            { "Bip01 L Hand", new ShopPlace { Rest = new double[] { 11.78, 6.16, 45.29, 3.069, -0.1033, -1.408 }, Move = new double[] { 0, 0, 0 },
                Turn = new[] { new double[] { 0.9932, -0.0544, -0.1027 }, new double[] { -0.06807, -0.9886, -0.1346 }, new double[] { -0.09421, 0.1407, -0.9856 } } } },
            { "Bip01 R Thigh", new ShopPlace { Rest = new double[] { 0.8954, -1.775, 1.903, 0.8739, 1.415, -0.2213 }, Move = new double[] { 2.637, 0.4907, 5.235 },
                Turn = new[] { new double[] { 0.9838, 0.1143, -0.1381 }, new double[] { -0.09817, -0.301, -0.9485 }, new double[] { -0.15, 0.9467, -0.2849 } } } },
        };
        static double[] Place(double[][] to, double[] g) => Enumerable.Range(0, 3).Select(k => to[0][k] * g[0] + to[1][k] * g[1] + to[2][k] * g[2]).ToArray();

        public byte[] Player(bool gun) // null: there's no telling how it's held
        {
            if (!gun && hand == null)
                return null;
            return gun ? Build("Bip01 R Hand", new double[6], p => Place(InHand, OfGun(p)), n => Place(InHand, WayOfGun(n)), Place(InHand, OfGun(Muzzle())))
                : Build("Bip01 R Hand", new double[6], OfHand, WayOfHand, null);
        }

        public byte[] World(bool gun) // lying on its side
        {
            double[][] a = gun ? axes : new[] { lengthwise, thin, Cross(lengthwise, thin) };
            Box(shown.Select(p => new[] { Dot(p, a[0]), Dot(p, a[2]), Dot(p, a[1]) }), out var lo, out var hi);
            // (forward, up and left become x, y and z: mirrored again, as it should)
            return Build("gun", new double[6], p => new[] { (Dot(p, a[0]) - (lo[0] + hi[0]) / 2) * scale, (Dot(p, a[2]) - (lo[1] + hi[1]) / 2) * scale, (Dot(p, a[1]) - lo[2]) * scale },
                n => new[] { Dot(n, a[0]), Dot(n, a[2]), Dot(n, a[1]) }, null);
        }

        // by itself for its pictures (ModPhoto.cs), whole: ahead, to its left and up from its middle
        public byte[] Alone(bool gun, bool stands)
        {
            var a = gun ? axes : Lying(stands ? 70 : 12);
            Box(shown.Select(p => new[] { Dot(p, a[0]), Dot(p, a[1]), Dot(p, a[2]) }), out var lo, out var hi);
            Extent = new[] { (hi[0] - lo[0]) * scale, (hi[1] - lo[1]) * scale, (hi[2] - lo[2]) * scale };
            placed = p => new[] { (Dot(p, a[0]) - (lo[0] + hi[0]) / 2) * scale, -(Dot(p, a[1]) - (lo[1] + hi[1]) / 2) * scale, (Dot(p, a[2]) - (lo[2] + hi[2]) / 2) * scale };
            return Build("gun", new double[6], placed, n => new[] { Dot(n, a[0]), -Dot(n, a[1]), Dot(n, a[2]) }, null, true);
        }

        // where: "Bip01 R Hand", "Bip01 L Hand" or "Bip01 R Thigh", as the model of the gun it works like has it
        public byte[] Shop(string where)
        {
            var s = ShopPlaces[where];
            return Build(where, s.Rest, p =>
            {
                var r = Place(s.Turn, OfGun(p));
                for (int k = 0; k < 3; k++)
                    r[k] += s.Move[k];
                return r;
            }, n => Place(s.Turn, WayOfGun(n)), null);
        }

        double[] Muzzle()
        {
            double front = shown.Max(p => Dot(p, axes[0])), back = shown.Min(p => Dot(p, axes[0]));
            Box(shown.Where(p => Dot(p, axes[0]) > front - (front - back) * 0.015), out var lo, out var hi);
            return new[] { (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2 };
        }

        // a model of one bone with the weapon alone. Every way it's put mirrors it, so the triangles are turned round
        byte[] Build(string bone, double[] rest, Func<double[], double[]> at, Func<double[], double[]> way, double[] muzzle, bool whole = false)
        {
            var o = new MemoryStream();
            var w = new BinaryWriter(o);
            void Pad() { while (o.Length % 4 != 0) w.Write((byte)0); }
            int Here() { Pad(); return (int)o.Position; }
            void Name(string s, int n) { var t = new byte[n]; var x = Encoding.ASCII.GetBytes(s); Array.Copy(x, t, Math.Min(x.Length, n - 1)); w.Write(t); }
            void Vec(double[] v) { foreach (var x in v) w.Write((float)x); }
            w.Write(new byte[244]);
            Box(shown.Select(at), out var lo, out var hi);

            int boneAt = Here();
            Name(bone, 32); w.Write(-1); w.Write(0);
            for (int k = 0; k < 6; k++)
                w.Write(-1);
            Vec(rest);
            w.Write(new byte[24]);

            int animAt = Here();
            w.Write(new byte[12]);
            int seqAt = Here();
            Name("idle", 32); w.Write(30f);
            w.Write(new byte[20]); // flags, activity, its weight, events
            w.Write(1);            // frames
            w.Write(new byte[36]);
            Vec(lo); Vec(hi);
            w.Write(1); w.Write(animAt);
            w.Write(new byte[48]);
            int groupAt = Here();
            Name("default", 32); Name("", 64); w.Write(0); w.Write(0);

            var used = parts.SelectMany(p => p.Meshes).Select(m => m.Texture).Distinct().ToList();
            var small = used.Select(i => whole ? textures[i] : Half(textures[i])).ToList();
            var models = new List<int>();
            foreach (var p in parts)
            {
                var vs = new List<int>();
                var ns = new List<int>();
                var vOf = new Dictionary<int, int>();
                var meshes = new List<int[]>();
                foreach (var m in p.Meshes)
                {
                    var nOf = new Dictionary<int, int>(); // (the normals go mesh by mesh)
                    int tri = Here(), tris = 0, big = used.IndexOf(m.Texture), k = small[big].W < textures[m.Texture].W ? 2 : 1;
                    void Corner(int[] r, int j)
                    {
                        int v = r[1 + 4 * j], n = r[2 + 4 * j];
                        if (!vOf.TryGetValue(v, out int nv)) { vOf[v] = nv = vs.Count; vs.Add(v); }
                        if (!nOf.TryGetValue(n, out int nn)) { nOf[n] = nn = ns.Count; ns.Add(n); }
                        w.Write((short)nv); w.Write((short)nn); w.Write((short)(r[3 + 4 * j] / k)); w.Write((short)(r[4 + 4 * j] / k));
                    }
                    foreach (var r in m.Runs)
                    {
                        int n = Math.Abs(r[0]);
                        tris += Math.Max(0, n - 2);
                        if (r[0] < 0) // a fan: round the other way
                        {
                            w.Write((short)-n);
                            Corner(r, 0);
                            for (int j = n - 1; j > 0; j--)
                                Corner(r, j);
                        }
                        else // a strip: its first corner twice
                        {
                            w.Write((short)(n + 1));
                            Corner(r, 0);
                            for (int j = 0; j < n; j++)
                                Corner(r, j);
                        }
                    }
                    w.Write((short)0);
                    meshes.Add(new[] { tris, tri, big, nOf.Count, 0 });
                }
                if (vs.Count > (whole ? 32000 : 2048))
                    throw new Exception("a part of it has too many points");
                int vb = Here(); w.Write(new byte[vs.Count]);
                int nb = Here(); w.Write(new byte[ns.Count]);
                int va = Here(); foreach (var v in vs) Vec(at(p.V[v]));
                int na = Here(); foreach (var n in ns) Vec(Unit(way(p.N[n])));
                int ma = Here(); foreach (var m in meshes) foreach (var x in m) w.Write(x);
                models.Add(Here());
                Name("gun", 64); w.Write(0); w.Write(0f); w.Write(meshes.Count); w.Write(ma);
                w.Write(vs.Count); w.Write(vb); w.Write(va); w.Write(ns.Count); w.Write(nb); w.Write(na); w.Write(0); w.Write(0);
            }
            int bodyAt = Here();
            foreach (var m in models) { Name("gun", 64); w.Write(1); w.Write(1); w.Write(m); }
            int attachAt = Here();
            if (muzzle != null) { w.Write(new byte[40]); Vec(muzzle); w.Write(new byte[36]); }
            int skinAt = Here();
            for (int i = 0; i < used.Count; i++)
                w.Write((short)i);
            int texAt = Here(), data = texAt + 80 * used.Count, texData = data;
            foreach (var t in small) { Name(t.Name, 64); w.Write(t.Flags); w.Write(t.W); w.Write(t.H); w.Write(data); data += t.W * t.H + 768; }
            foreach (var t in small) { w.Write(t.Data); w.Write(t.Palette); }
            Pad();

            int size = (int)o.Length;
            o.Position = 0;
            w.Write(Encoding.ASCII.GetBytes("IDST")); w.Write(10); Name("csnzmods", 64); w.Write(size);
            w.Write(new byte[12]); Vec(lo); Vec(hi); Vec(lo); Vec(hi); w.Write(0);
            foreach (var x in new[] { 1, boneAt, 0, 0, 0, 0, 1, seqAt, 1, groupAt, used.Count, texAt, texData, used.Count, 1, skinAt, parts.Count, bodyAt, muzzle != null ? 1 : 0, attachAt })
                w.Write(x);
            return o.ToArray();
        }

        // half as big: what's made is seen from farther away
        static Texture Half(Texture t)
        {
            if (t.W < 128 || t.H < 128 || t.W % 2 != 0 || t.H % 2 != 0)
                return t;
            var r = new Texture { Name = t.Name, Flags = t.Flags, W = t.W / 2, H = t.H / 2, Palette = t.Palette, Data = new byte[t.W * t.H / 4] };
            bool holes = (t.Flags & 0x40) != 0; // (the last colour is none)
            var near = new Dictionary<int, byte>();
            for (int y = 0; y < r.H; y++)
                for (int x = 0; x < r.W; x++)
                {
                    int red = 0, green = 0, blue = 0, none = 0;
                    for (int k = 0; k < 4; k++)
                    {
                        int c = t.Data[(2 * y + k / 2) * t.W + 2 * x + k % 2];
                        if (holes && c == 255) { none++; continue; }
                        red += t.Palette[3 * c]; green += t.Palette[3 * c + 1]; blue += t.Palette[3 * c + 2];
                    }
                    if (none > 2) { r.Data[y * r.W + x] = 255; continue; }
                    int n = 4 - none, key = (red / n >> 1) << 14 | (green / n >> 1) << 7 | blue / n >> 1;
                    if (!near.TryGetValue(key, out byte best))
                    {
                        int least = int.MaxValue;
                        for (int c = 0; c < (holes ? 255 : 256); c++)
                        {
                            int a = t.Palette[3 * c] - red / n, g = t.Palette[3 * c + 1] - green / n, l = t.Palette[3 * c + 2] - blue / n, d = a * a + g * g + l * l;
                            if (d < least) { least = d; best = (byte)c; }
                        }
                        near[key] = best;
                    }
                    r.Data[y * r.W + x] = best;
                }
            return r;
        }

        // ---- the flash of a shot: the game draws it at the first of the model's marked points (the third for a gun without its
        // silencer). Many have none, and others are several times the game's size: the flash is too far away to be seen.
        // null: it's right as it is. It moves the model to its shot: the last thing to ask for
        // onto: the same model with other hands (HandSwap.cs)
        public byte[] View(byte[] onto = null)
        {
            int shot = Sequence(true, out int frame);
            double k = hand != null ? Math.Min(1, 0.7 * scale) : 1;
            if (shot < 0 || (I(212) > 0 && k > 0.6))
                return null;
            Pose(shot, frame);
            Read();
            var tip = Muzzle();
            double front = shown.Max(p => Dot(p, axes[0])), back = shown.Min(p => Dot(p, axes[0])), length = front - back;
            var side = shown.Where(p => Math.Abs(Dot(p, axes[0]) - back - length * 0.45) < length * 0.1).DefaultIfEmpty(tip).ToList();
            Box(side, out var lo, out var hi);
            var shells = new[] { (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, hi[2] };
            var r = new MemoryStream();
            var w = new BinaryWriter(r);
            foreach (var p in new[] { tip, shells, tip, tip })
            {
                w.Write(new byte[40]); // (no name, on the first bone)
                foreach (var x in Back(bones[0].World, new[] { p[0] * k, p[1] * k, p[2] * k }))
                    w.Write((float)x);
                w.Write(new byte[36]);
            }
            return HandSwap.Added(onto ?? b, r.ToArray(), 4, 212);
        }

        // ---- the item's picture: from its left side, pointing left, as the game's
        // the axes of what isn't a gun: a blade lies, its point a bit up; a grenade stands, a bit to a side
        double[][] Lying(double degrees)
        {
            var l = lengthwise[2] < 0 || (Math.Abs(lengthwise[2]) < 0.2 && lengthwise[0] < 0) ? Mix(lengthwise, -1, thin, 0) : lengthwise;
            double t = degrees * Math.PI / 180;
            var up = Cross(l, thin);
            if (up[2] < 0)
                up = Mix(up, -1, thin, 0);
            return new[] { Mix(l, Math.Cos(t), up, -Math.Sin(t)), thin, Mix(l, Math.Sin(t), up, Math.Cos(t)) };
        }

        public Bitmap Picture(int w, int h, bool gun, bool stands = false, bool shadow = true)
        {
            const int S = 4;
            int W = w * S, H = h * S;
            var a = gun ? axes : Lying(stands ? 70 : 12);
            Box(shown.Select(p => new[] { Dot(p, a[0]), Dot(p, a[1]), Dot(p, a[2]) }), out var lo, out var hi);
            double length = hi[0] - lo[0], k = Math.Min(W * 0.9 / length * (gun ? Math.Min(1, Math.Max(0.5, length * scale / 30)) : 1), H * 0.8 / (hi[2] - lo[2])); // (a pistol isn't as big as a rifle)
            // (mirrored: what the view model has on its right is the gun's left)
            double[] Flat(double[] p) => new[] { W / 2.0 - (Dot(p, a[0]) - (lo[0] + hi[0]) / 2) * k, H / 2.0 - (Dot(p, a[2]) - (lo[2] + hi[2]) / 2) * k, -Dot(p, a[1]) };
            var depth = Enumerable.Repeat(-1e18, W * H).ToArray();
            var color = new float[W * H * 4];
            foreach (var p in parts)
            {
                var at = p.V.Select(Flat).ToArray();
                foreach (var m in p.Meshes)
                {
                    var t = textures[m.Texture];
                    if (t.Name.StartsWith("$0b_", StringComparison.OrdinalIgnoreCase)) // (the game's flashes: only light)
                        continue;
                    foreach (var r in m.Runs)
                        for (int j = 0, n = Math.Abs(r[0]); j < n - 2; j++)
                            Triangle(r, r[0] < 0 ? 0 : j, j + 1, j + 2);
                    void Triangle(int[] r, int i0, int i1, int i2)
                    {
                        int[] c = { 1 + 4 * i0, 1 + 4 * i1, 1 + 4 * i2 };
                        double[] p0 = at[r[c[0]]], p1 = at[r[c[1]]], p2 = at[r[c[2]]];
                        double area = (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p2[0] - p0[0]) * (p1[1] - p0[1]);
                        if (Math.Abs(area) < 1e-6)
                            return;
                        var light = new double[3];
                        for (int q = 0; q < 3; q++)
                        {
                            var nn = Unit(p.N[r[c[q] + 1]]);
                            double side = -Dot(nn, a[1]), top = Dot(nn, a[2]), front = Dot(nn, a[0]);
                            light[q] = 0.62 + 0.5 * Math.Max(0, 0.55 * side + 0.8 * top + 0.2 * front) + 0.18 * Math.Pow(Math.Max(0, 0.85 * side + 0.5 * top), 12);
                        }
                        int x0 = Math.Max(0, (int)Math.Min(p0[0], Math.Min(p1[0], p2[0]))), x1 = Math.Min(W - 1, (int)Math.Max(p0[0], Math.Max(p1[0], p2[0])) + 1);
                        int y0 = Math.Max(0, (int)Math.Min(p0[1], Math.Min(p1[1], p2[1]))), y1 = Math.Min(H - 1, (int)Math.Max(p0[1], Math.Max(p1[1], p2[1])) + 1);
                        for (int y = y0; y <= y1; y++)
                            for (int x = x0; x <= x1; x++)
                            {
                                double X = x + 0.5, Y = y + 0.5;
                                double b1 = ((X - p0[0]) * (p2[1] - p0[1]) - (p2[0] - p0[0]) * (Y - p0[1])) / area, b2 = ((p1[0] - p0[0]) * (Y - p0[1]) - (X - p0[0]) * (p1[1] - p0[1])) / area, b0 = 1 - b1 - b2;
                                if (b0 < -1e-6 || b1 < -1e-6 || b2 < -1e-6)
                                    continue;
                                double z = b0 * p0[2] + b1 * p1[2] + b2 * p2[2];
                                int o = y * W + x;
                                if (z <= depth[o])
                                    continue;
                                int u = (int)(b0 * r[c[0] + 2] + b1 * r[c[1] + 2] + b2 * r[c[2] + 2]), v = (int)(b0 * r[c[0] + 3] + b1 * r[c[1] + 3] + b2 * r[c[2] + 3]);
                                int texel = (v % t.H + t.H) % t.H * t.W + (u % t.W + t.W) % t.W, i = t.Data[texel];
                                if (((t.Flags & 0x40) != 0 && i == 255) || ((t.Flags & 0x20) != 0 && color[4 * o + 3] > 0)) // (a hole, light on glass)
                                    continue;
                                depth[o] = z;
                                double f = b0 * light[0] + b1 * light[1] + b2 * light[2];
                                for (int q = 0; q < 3; q++)
                                    color[4 * o + q] = (float)Math.Min(255, ((t.Rgb != null ? t.Rgb[3 * texel + q] : t.Palette[3 * i + q]) + 10) * f * 1.15);
                                color[4 * o + 3] = 1;
                            }
                    }
                }
            }
            // smaller, with a soft shadow under it
            var sum = new float[w * h * 4];
            for (int y = 0; y < H; y++)
                for (int x = 0; x < W; x++)
                {
                    int o = 4 * (y * W + x), q = 4 * (y / S * w + x / S);
                    for (int c = 0; c < 4 && color[o + 3] > 0; c++)
                        sum[q + c] += color[o + c] / (S * S);
                }
            double all = 0, lit = 1;
            for (int q = 0; q < sum.Length; q += 4)
            {
                lit += (sum[q] + sum[q + 1] + sum[q + 2]) / 3;
                all += sum[q + 3];
            }
            double more = Math.Min(1.9, Math.Max(1, 72 / (lit / Math.Max(1, all))));
            var bytes = new byte[w * h * 4];
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                {
                    int q = 4 * (y * w + x);
                    double alpha = Math.Min(1, sum[q + 3]), shade = 0;
                    for (int sy = Math.Max(0, y - 4); shadow && sy <= y; sy++)
                        for (int sx = Math.Max(0, x - 4); sx <= x; sx++)
                            shade += Math.Min(1, sum[4 * (sy * w + sx) + 3]) / 25;
                    double total = alpha + (1 - alpha) * shade * 0.6;
                    if (total <= 0)
                        continue;
                    for (int c = 0; c < 3; c++)
                        bytes[q + 2 - c] = (byte)Math.Min(255, sum[q + c] * more / total);
                    bytes[q + 3] = (byte)(255 * total);
                }
            var bmp = new Bitmap(w, h, PixelFormat.Format32bppArgb);
            var d = bmp.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
            for (int y = 0; y < h; y++)
                Marshal.Copy(bytes, y * w * 4, d.Scan0 + y * d.Stride, w * 4);
            bmp.UnlockBits(d);
            return bmp;
        }
    }
}
