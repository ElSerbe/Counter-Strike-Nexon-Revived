// A mod's weapon with the hands of whoever carries it. The models people make for Counter-Strike 1.6 bring arms of their own, always
// the same; the game's weapons have two pairs, a man's and a woman's (the game shows the one of the character's), painted with the
// gloves of the character, a tattoo or a mod's character's hands (mod_hands.inl). Here the arms of the model are taken out and the
// game's put on its bones, so they do what the animations of the weapon do. The mod's file isn't touched: it's done when packing.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    sealed class HandSwap
    {
        // whose hands: a weapon of the game with the best made ones, that the most of its weapons have (with the whole arm, up to the elbow)
        public const string From = "models/v_p228.mdl";

        public byte[] Model, Textures; // Textures: the file they have apart, or null
        public string Why;             // it was left as it was

        // the hands of a weapon of the game
        public sealed class Donor
        {
            public readonly StudioModel Model;
            public readonly HandRig Rig;
            public readonly List<Hands> Pairs = new List<Hands>(); // a man's, a woman's
            public Donor(StudioModel m)
            {
                Model = m;
                Rig = HandRig.Of(m);
                if (Rig == null)
                    return;
                var r = new Raw(m);
                foreach (var part in r.Parts)
                {
                    var pairs = part.Models.Select(x => Hands.Of(r, x)).Where(x => x != null).ToList();
                    if (pairs.Count == 2)
                        Pairs = pairs;
                }
            }
        }

        public sealed class Hands
        {
            public string Texture;
            public byte[] Vb, Nb;
            public double[][] V, N;
            public short[] Runs; // as the file has them
            public int Triangles;
            public static Hands Of(Raw r, Raw.Body x)
            {
                if (x.Meshes.Count != 1 || !Regex.IsMatch(r.TextureOf(x.Meshes[0]), @"^#\d{6}.*hand", RegexOptions.IgnoreCase))
                    return null;
                return new Hands { Texture = r.TextureOf(x.Meshes[0]), Vb = x.Vb, Nb = x.Nb, V = x.V, N = x.N, Runs = x.Meshes[0].Runs, Triangles = x.Meshes[0].Triangles };
            }
        }

        // the file, as it's written: what StudioModel doesn't keep
        public sealed class Raw
        {
            public sealed class Mesh { public int Skin, Triangles, Normals; public short[] Runs; public IEnumerable<int> Corners() { for (int p = 0; p < Runs.Length && Runs[p] != 0; p += 1 + 4 * Math.Abs(Runs[p])) for (int j = 0; j < Math.Abs(Runs[p]); j++) yield return p + 1 + 4 * j; } }
            public sealed class Body { public int At; public byte[] Vb, Nb; public double[][] V, N; public List<Mesh> Meshes = new List<Mesh>(); }
            public sealed class Group { public int At, Base; public List<Body> Models = new List<Body>(); }
            public readonly byte[] B, T;
            public readonly List<Group> Parts = new List<Group>();
            public readonly List<string> TextureNames = new List<string>();
            public int I(int at) => BitConverter.ToInt32(B, at);

            public Raw(StudioModel m)
            {
                B = m.File;
                T = m.TextureFile;
                int Of(int at) => BitConverter.ToInt32(T, at);
                for (int i = 0; i < Of(180); i++)
                    TextureNames.Add(Text(T, Of(184) + 80 * i, 64));
                double[][] Points(int at, int n) => Enumerable.Range(0, n).Select(i => Enumerable.Range(0, 3).Select(k => (double)BitConverter.ToSingle(B, at + 12 * i + 4 * k)).ToArray()).ToArray();
                for (int i = 0; i < I(204); i++)
                {
                    int o = I(208) + 76 * i;
                    var g = new Group { At = o, Base = I(o + 68) };
                    for (int j = 0; j < I(o + 64); j++)
                    {
                        int a = I(o + 72) + 112 * j, nv = I(a + 80), nn = I(a + 92);
                        var x = new Body { At = a, Vb = Cut(B, I(a + 84), nv), Nb = Cut(B, I(a + 96), nn), V = Points(I(a + 88), nv), N = Points(I(a + 100), nn) };
                        for (int k = 0; k < I(a + 72); k++)
                        {
                            int q = I(a + 76) + 20 * k, p = I(q + 4), from = p;
                            for (int n; (n = BitConverter.ToInt16(B, p)) != 0; p += 2 + 8 * Math.Abs(n)) { }
                            var runs = new short[(p + 2 - from) / 2];
                            Buffer.BlockCopy(B, from, runs, 0, p + 2 - from);
                            x.Meshes.Add(new Mesh { Skin = I(q + 8), Triangles = I(q), Normals = I(q + 12), Runs = runs });
                        }
                        g.Models.Add(x);
                    }
                    Parts.Add(g);
                }
            }
            public string TextureOf(Mesh m)
            {
                int i = BitConverter.ToInt16(T, BitConverter.ToInt32(T, 200) + 2 * m.Skin);
                return i >= 0 && i < TextureNames.Count ? TextureNames[i] : "";
            }
        }
        static byte[] Cut(byte[] b, int at, int n) { var r = new byte[n]; Buffer.BlockCopy(b, at, r, 0, n); return r; }
        static string Text(byte[] b, int at, int size) { int n = 0; while (n < size && b[at + n] != 0) n++; return Encoding.ASCII.GetString(b, at, n); }

        // which meshes are arms: what bends with the fingers, what's named as hands are, and the rest of a part that's all arms
        public static HashSet<Raw.Mesh> ArmsOf(Raw r, HandRig rig)
        {
            var arms = new HashSet<Raw.Mesh>();
            foreach (var x in r.Parts.SelectMany(p => p.Models))
            {
                var on = x.Meshes.Select(m =>
                {
                    var parts = m.Corners().Select(c => rig.Part[x.Vb[m.Runs[c]]]).ToList();
                    return (Mesh: m, Share: parts.Count == 0 ? 0 : parts.Count(p => p >= 0) / (double)parts.Count, Fingers: parts.Where(p => p % 100 >= 10).Distinct().Count());
                }).ToList();
                foreach (var m in on.Where(m => m.Fingers >= 4 && m.Share > 0.9 || m.Share > 0.5 && GunModel.IsHand(r.TextureOf(m.Mesh))))
                    arms.Add(m.Mesh);
                if (on.Any(m => arms.Contains(m.Mesh)) && on.All(m => m.Share > 0.97))
                    arms.UnionWith(on.Select(m => m.Mesh));
            }
            return arms;
        }

        // m: the mod's weapon. It's left as it is (Why) when its arms can't be told apart
        public static HandSwap Make(StudioModel m, Donor from)
        {
            var r = new Raw(m);
            if (r.TextureNames.Any(n => Regex.IsMatch(n, @"^#\d{6}.*hand", RegexOptions.IgnoreCase)))
                return new HandSwap { Why = "it already has the game's hands" };
            var rig = HandRig.Of(m);
            if (rig == null)
                return new HandSwap { Why = "the bones of its hands aren't known" };
            var arms = ArmsOf(r, rig);
            if (arms.Count == 0)
                return new HandSwap { Why = "no arms were found in it" };
            if (from?.Rig == null || from.Pairs.Count != 2)
                return new HandSwap { Why = "the game's hands couldn't be read" };
            if (rig.Arms.Any(a => a.Hand >= 0 && a.Count < 4))
                return new HandSwap { Why = "its hands have fewer fingers" };
            // (some name the hands the other way round)
            int Theirs(int arm) => rig.Arms[arm].Hand >= 0 && rig.Arms[arm].Turns == from.Rig.Arms[arm].Turns || rig.Arms[1 - arm].Hand < 0 || rig.Arms[1 - arm].Turns != from.Rig.Arms[arm].Turns ? arm : 1 - arm;
            var move = new Fit(m, rig, r, arms, from, new[] { Theirs(0), Theirs(1) });
            return Write(m, r, arms, from.Pairs.Select(p => move.Put(p)).ToList());
        }

        // the game's hands on the bones of the mod's
        sealed class Fit
        {
            readonly StudioModel m;
            readonly HandRig rig;
            readonly Donor from;
            readonly int[] theirs;
            readonly double[] size = { 1, 1 }, palm = { 1, 1 }, reach = { 0, 0 };
            readonly float[][] idle;
            readonly (double[] Wrist, HandRig.Axes Axes)[] fore = new (double[], HandRig.Axes)[2], foreFrom = new (double[], HandRig.Axes)[2];
            readonly List<(double[] At, int Bone)>[] sleeve = { new List<(double[], int)>(), new List<(double[], int)>() }; // the mod's own, as it stands

            public Fit(StudioModel m, HandRig rig, Raw r, HashSet<Raw.Mesh> arms, Donor from, int[] theirs)
            {
                this.m = m; this.rig = rig; this.from = from; this.theirs = theirs;
                int s = m.Sequences.FindIndex(x => x.Name.IndexOf("idle", StringComparison.OrdinalIgnoreCase) >= 0);
                idle = m.World(m.Pose(Math.Max(0, s), 0), StudioModel.At(0, 0, 0));
                for (int i = 0; i < 2; i++)
                {
                    int t = theirs[i];
                    if (rig.Arms[t].Hand < 0 || from.Rig.Arms[i].Hand < 0)
                        continue;
                    size[i] = HandRig.Bigger(rig.Arms[t], from.Rig.Arms[i]);
                    // (the palm's own: as wide as the knuckles are)
                    double Wide(HandRig.Arm x) => x.Knuckles[1] != null && x.Knuckles[4] != null ? HandRig.Size(HandRig.Less(x.Knuckles[1], x.Knuckles[4])) : 0;
                    double wide = Wide(rig.Arms[t]) / Math.Max(1e-6, Wide(from.Rig.Arms[i]));
                    palm[i] = wide > 0 ? Math.Max(0.8 * size[i], Math.Min(1.3 * size[i], wide)) : size[i];
                    fore[i] = rig.Forearm(t, idle);
                    foreFrom[i] = from.Rig.Forearm(i, from.Rig.Rest);
                    foreach (var h in from.Pairs)
                        for (int v = 0; v < h.V.Length; v++)
                            if (from.Rig.Part[h.Vb[v]] == i * 100)
                                reach[i] = Math.Max(reach[i], foreFrom[i].Axes.In(HandRig.Less(HandRig.Put(from.Rig.Rest[h.Vb[v]], h.V[v]), foreFrom[i].Wrist))[0]);
                    foreach (var x in r.Parts.SelectMany(p => p.Models))
                        foreach (int v in x.Meshes.Where(arms.Contains).SelectMany(a => a.Corners().Select(c => (int)a.Runs[c])).Distinct())
                            if (rig.Part[x.Vb[v]] == t * 100)
                                sleeve[i].Add((HandRig.Put(idle[x.Vb[v]], x.V[v]), x.Vb[v]));
                }
            }

            public Hands Put(Hands h)
            {
                var r = new Hands { Texture = h.Texture, Runs = h.Runs, Triangles = h.Triangles, Vb = new byte[h.Vb.Length], Nb = new byte[h.Nb.Length], V = new double[h.V.Length][], N = new double[h.N.Length][] };
                for (int i = 0; i < h.V.Length; i++)
                {
                    int to = Bone(h.Vb[i], h.V[i], out var place);
                    r.Vb[i] = (byte)to;
                    r.V[i] = place(h.V[i], true);
                }
                // (a normal goes as a point next to it would: with its bone)
                var near = new Dictionary<int, int>();
                foreach (int c in Corners(h.Runs))
                    if (!near.ContainsKey(h.Runs[c + 1]))
                        near[h.Runs[c + 1]] = h.Runs[c];
                for (int i = 0; i < h.N.Length; i++)
                {
                    int v = near.TryGetValue(i, out int w) ? w : 0, to = Bone(h.Vb[v], h.V[v], out var place);
                    var n = h.Nb[i] == h.Vb[v] ? h.N[i] : HandRig.TurnBack(from.Rig.Rest[h.Vb[v]], HandRig.Turn(from.Rig.Rest[h.Nb[i]], h.N[i]));
                    r.Nb[i] = (byte)to;
                    r.N[i] = HandRig.Unit(place(n, false));
                }
                return r;
            }

            // the bone of the mod's that a point of the game's goes on, and how it goes there
            int Bone(int bone, double[] v, out Func<double[], bool, double[]> place)
            {
                var rest = from.Rig.Rest;
                int part = from.Rig.Part[bone], arm = part < 0 ? 1 : part / 100, what = part < 0 ? 0 : part % 100, t = theirs[arm];
                HandRig.Arm a = from.Rig.Arms[arm], to = rig.Arms[t];
                if (to.Hand < 0) // (a weapon of one hand: the other one is nowhere to be seen)
                {
                    place = (p, point) => point ? new double[3] : new double[] { 0, 0, 1 };
                    return Math.Max(0, rig.Arms[1 - t].Hand);
                }
                double k = size[arm];
                // (the wrist and what's behind it may be on a bone of the hand that turns by itself)
                if (what == 1 && bone != a.Hand && a.OfHand.In(HandRig.Back(rest[a.Hand], HandRig.Put(rest[bone], v)))[0] < 0.12 * a.OfHand.Length)
                    what = 0;
                if (what == 0)
                {
                    var (wrist, axes) = foreFrom[arm];
                    var (wristTo, axesTo) = fore[arm];
                    double[] Out(double[] p, bool point)
                    {
                        var q = point ? HandRig.Times(axes.In(HandRig.Less(HandRig.Put(rest[bone], p), wrist)), k) : axes.In(HandRig.Turn(rest[bone], p));
                        if (point && q[0] > 0.75 * k * reach[arm]) // (its end goes further back: these animations were made for longer sleeves)
                            q[0] += 3 * (q[0] - 0.75 * k * reach[arm]);
                        return point ? HandRig.More(wristTo, axesTo.Out(q)) : axesTo.Out(q);
                    }
                    var there = Out(v, true);
                    int best = to.Fore;
                    double least = double.MaxValue;
                    foreach (var x in sleeve[arm])
                    {
                        var d = HandRig.Less(x.At, there);
                        double n = HandRig.Dot(d, d);
                        if (n < least) { least = n; best = x.Bone; }
                    }
                    place = (p, point) => point ? HandRig.Back(idle[best], Out(p, true)) : HandRig.TurnBack(idle[best], Out(p, false));
                    return best;
                }
                // (a finger with fewer joints than the game's: its last one carries the rest, straight; one it hasn't, with the next)
                int f = what / 10 - 1, joint = 0, finger = f;
                if (what > 1)
                {
                    if (to.Fingers[f].Length == 0)
                        finger = Enumerable.Range(1, 4).OrderBy(x => Math.Abs(x - f)).First(x => to.Fingers[x].Length > 0);
                    joint = Math.Min(what % 10, to.Fingers[finger].Length - 1);
                }
                int was = what == 1 ? a.Hand : a.Fingers[f][joint], target = what == 1 ? to.Hand : to.Fingers[finger][joint];
                HandRig.Axes x0 = what == 1 ? a.OfHand : a.OfFingers[f][joint], x1 = what == 1 ? to.OfHand : to.OfFingers[finger][joint];
                double longer = x0.Length > 0 && x1.Length > 0 ? Math.Max(k * 0.6, Math.Min(k * 1.6, x1.Length / x0.Length)) : k;
                place = (p, point) =>
                {
                    if (bone != was)
                        p = point ? HandRig.Back(rest[was], HandRig.Put(rest[bone], p)) : HandRig.TurnBack(rest[was], HandRig.Turn(rest[bone], p));
                    var q = x0.In(p);
                    double wide = what == 1 ? k + (palm[arm] - k) * Math.Max(0, Math.Min(1, q[0] / x0.Length * 1.5)) : k;
                    return x1.Out(point ? new[] { q[0] * longer, q[1] * k, q[2] * wide } : q);
                };
                return target;
            }
        }
        static IEnumerable<int> Corners(short[] runs) { for (int p = 0; p < runs.Length && runs[p] != 0; p += 1 + 4 * Math.Abs(runs[p])) for (int j = 0; j < Math.Abs(runs[p]); j++) yield return p + 1 + 4 * j; }

        // ---- the new file: all the old one's but the arms' meshes, then the game's hands as the part that the game changes (the first
        // of all: which of a part's models is shown depends on how many the parts before have)
        static HandSwap Write(StudioModel m, Raw r, HashSet<Raw.Mesh> arms, List<Hands> pairs)
        {
            bool apart = !ReferenceEquals(r.B, r.T);
            var o = new MemoryStream();
            var w = new BinaryWriter(o);
            int Here() { while (o.Length % 4 != 0) w.Write((byte)0); return (int)o.Position; }
            void Name(string s, int n) { var t = new byte[n]; var x = Encoding.ASCII.GetBytes(s); Array.Copy(x, t, Math.Min(x.Length, n - 1)); w.Write(t); }
            void Vec(double[] v) { foreach (var x in v) w.Write((float)x); }
            void Patch(int at, params int[] v) { long back = o.Position; o.Position = at; foreach (var x in v) w.Write(x); o.Position = back; }
            w.Write(r.B, 0, Before(r.B));

            int first = BitConverter.ToInt32(r.T, 192); // (the pictures' numbers: the two new ones go last)
            var bodies = new List<(string Name, int Count, int At)>();
            var models = new List<int[]>();
            int k = 0;
            foreach (var h in pairs)
            {
                int runs = Here(); foreach (var x in h.Runs) w.Write(x);
                int vb = Here(); w.Write(h.Vb);
                int nb = Here(); w.Write(h.Nb);
                int va = Here(); foreach (var v in h.V) Vec(v);
                int na = Here(); foreach (var n in h.N) Vec(n);
                int mesh = Here(); foreach (var x in new[] { h.Triangles, runs, first + k++, h.N.Length, 0 }) w.Write(x);
                models.Add(new[] { 1, mesh, h.V.Length, vb, va, h.N.Length, nb, na, 0, 0 });
            }
            int hands = Here();
            for (int i = 0; i < 2; i++)
            {
                Name(i == 0 ? "male_hand" : "female_hand", 64); w.Write(0); w.Write(0f);
                foreach (var x in models[i])
                    w.Write(x);
            }
            bodies.Add(("hands", 2, hands));
            foreach (var part in r.Parts)
            {
                if (part.Models.Count == 1 && part.Models[0].Meshes.All(arms.Contains))
                    continue;
                foreach (var x in part.Models.Where(x => x.Meshes.Any(arms.Contains)))
                {
                    // (the normals go mesh by mesh, in the meshes' order)
                    int skipped = 0, at = 0;
                    var keep = new List<int>();
                    var kept = new List<int[]>();
                    foreach (var mesh in x.Meshes)
                    {
                        if (arms.Contains(mesh))
                            skipped += mesh.Normals;
                        else
                        {
                            var runs = (short[])mesh.Runs.Clone();
                            foreach (int c in mesh.Corners())
                                runs[c + 1] -= (short)skipped;
                            int here = Here();
                            foreach (var v in runs)
                                w.Write(v);
                            kept.Add(new[] { mesh.Triangles, here, mesh.Skin, mesh.Normals, 0 });
                            keep.AddRange(Enumerable.Range(at, mesh.Normals));
                        }
                        at += mesh.Normals;
                    }
                    int nb = Here(); foreach (int n in keep) w.Write(x.Nb[n]);
                    int na = Here(); foreach (int n in keep) Vec(x.N[n]);
                    int meshes = Here(); foreach (var v in kept) foreach (var y in v) w.Write(y);
                    Patch(x.At + 72, kept.Count, meshes);
                    Patch(x.At + 92, keep.Count, nb, na);
                }
                bodies.Add((Text(r.B, part.At, 64), part.Models.Count, r.I(part.At + 72)));
            }
            int list = Here(), before = 1;
            foreach (var b in bodies)
            {
                Name(b.Name, 64); w.Write(b.Count); w.Write(before); w.Write(b.At);
                before *= b.Count;
            }
            Patch(204, bodies.Count, list);

            var s = new HandSwap();
            if (!apart)
                Pictures(o, w, r.T, pairs);
            else
            {
                var t = new MemoryStream();
                var tw = new BinaryWriter(t);
                tw.Write(r.T, 0, Before(r.T));
                Pictures(t, tw, r.T, pairs);
                s.Textures = Done(t);
            }
            s.Model = Done(o);
            return s;
        }

        // ---- the game only keeps a model up to where its pictures' points start (hw 0x02429cc0: they go to the graphics card), so
        // whatever is added has to be before them
        // more: its bytes, given where they go. What says where they are, in the header: at (count, place)
        public static byte[] Added(byte[] b, byte[] more, int count, int at)
        {
            var o = new MemoryStream();
            var w = new BinaryWriter(o);
            w.Write(b, 0, Before(b));
            while (o.Length % 4 != 0) w.Write((byte)0);
            int here = (int)o.Position;
            w.Write(more);
            o.Position = at; w.Write(count); w.Write(here);
            o.Position = o.Length;
            if (BitConverter.ToInt32(b, 180) > 0)
                Pictures(o, w, b, new List<Hands>());
            return Done(o);
        }

        // how much of a file goes before its pictures, when they are the last thing in it as they should; else all of it
        static int Before(byte[] b)
        {
            int I(int at) => BitConverter.ToInt32(b, at);
            int n = I(180);
            if (n <= 0)
                return b.Length;
            int start = Enumerable.Range(0, n).Select(i => I(I(184) + 80 * i + 76)).Concat(new[] { I(184), I(200) }).Min();
            var others = new List<int> { I(144), I(152), I(160), I(168), I(176), I(208), I(216), I(240) };
            for (int i = 0; i < I(164); i++) // each animation's events, pivots, bones and blends
                others.AddRange(new[] { 52, 68, 124, 128, 132 }.Select(k => I(168) + 176 * i + k).Where(k => k + 4 <= b.Length).Select(I).Where(k => k > 0 && k < b.Length && I(I(168) + 176 * i + 156) == 0));
            for (int i = 0; i < I(204); i++)
                for (int j = 0; j < I(I(208) + 76 * i + 64); j++)
                    others.AddRange(new[] { 76, 84, 88, 96, 100 }.Select(k => I(I(I(208) + 76 * i + 72) + 112 * j + k)));
            return start >= 244 && others.All(x => x < start) ? start : b.Length;
        }

        // the list of the pictures with the hands' two (a few pixels: the game puts the big ones), all of them at the end of the file
        static void Pictures(MemoryStream o, BinaryWriter w, byte[] t, List<Hands> pairs)
        {
            int I(int at) => BitConverter.ToInt32(t, at);
            int count = I(180), per = I(192), families = I(196);
            while (o.Length % 4 != 0) w.Write((byte)0);
            int skins = (int)o.Position;
            for (int f = 0; f < families; f++)
            {
                for (int i = 0; i < per; i++)
                    w.Write(BitConverter.ToInt16(t, I(200) + 2 * (f * per + i)));
                for (int i = 0; i < pairs.Count; i++)
                    w.Write((short)(count + i));
            }
            while (o.Length % 4 != 0) w.Write((byte)0);
            int list = (int)o.Position, data = list + 80 * (count + pairs.Count), start = data;
            for (int i = 0; i < count; i++)
            {
                int at = I(184) + 80 * i;
                w.Write(t, at, 76);
                w.Write(data);
                data += I(at + 68) * I(at + 72) + 768;
            }
            foreach (var h in pairs)
            {
                var name = new byte[64];
                Encoding.ASCII.GetBytes(h.Texture, 0, Math.Min(63, h.Texture.Length), name, 0);
                w.Write(name); w.Write(0); w.Write(4); w.Write(1); w.Write(data);
                data += 4 + 768;
            }
            for (int i = 0; i < count; i++)
            {
                int at = I(184) + 80 * i;
                w.Write(t, I(at + 76), I(at + 68) * I(at + 72) + 768);
            }
            foreach (var h in pairs)
                w.Write(Enumerable.Range(0, 4 + 768).Select(i => (byte)(i < 4 ? 0 : 128)).ToArray());
            o.Position = 180;
            foreach (int x in new[] { count + pairs.Count, list, start, per + pairs.Count, families, skins })
                w.Write(x);
            o.Position = o.Length;
        }

        // for the tests: each model in first person, as it comes and with a man's and a woman's hands. The arguments: game folder,
        // out.png, seconds, an animation ("-": standing), models (files)...
        public static void Preview(string[] a)
        {
            ModModelFiles.Fetch(a[0], null, new[] { From });
            var donor = new Donor(ModModelFiles.Load(a[0], null, From));
            var files = a.Skip(4).ToList();
            const int W = 480, H = 270;
            using (var sheet = new System.Drawing.Bitmap(3 * W, files.Count * H))
            using (var g = System.Drawing.Graphics.FromImage(sheet))
            {
                for (int i = 0; i < files.Count; i++)
                {
                    byte[] More(string x) { var f = Regex.Replace(files[i], @"\.mdl$", x + ".mdl"); return File.Exists(f) ? File.ReadAllBytes(f) : null; }
                    var own = new StudioModel(File.ReadAllBytes(files[i]), More);
                    var watch = System.Diagnostics.Stopwatch.StartNew();
                    var s = Make(own, donor);
                    Console.WriteLine(Path.GetFileName(files[i]) + ": " + (s.Why ?? own.File.Length + " -> " + s.Model.Length + " bytes, " + watch.ElapsedMilliseconds + " ms"));
                    for (int k = 0; k < (s.Why == null ? 3 : 1); k++)
                    {
                        var m = k == 0 ? own : ModModelFiles.Whole(a[0], null, new StudioModel(s.Model, x => x == "T" && s.Textures != null ? s.Textures : More(x), k - 1));
                        int q = a[3] == "-" ? Math.Max(0, m.Sequences.FindIndex(x => x.Name.IndexOf("idle", StringComparison.OrdinalIgnoreCase) >= 0)) : Math.Max(0, m.Sequences.FindIndex(x => x.Name.IndexOf(a[3], StringComparison.OrdinalIgnoreCase) >= 0));
                        double at = double.Parse(a[2].Split(',')[0], System.Globalization.CultureInfo.InvariantCulture);
                        var world = m.World(m.Pose(q, (float)Math.Min(m.Sequences[q].Frames - 1, at * m.Sequences[q].Fps)), StudioModel.At(0, 0, 0));
                        var scene = new GlScene { Eye = new double[] { 0, 0, 0 }, Look = new double[] { 1, 0, 0 }, Fov = 73.74, Mirror = true };
                        if (a[2].Contains(",")) // (from near: the side it's seen from, and which hand)
                        {
                            var o = a[2].Split(',');
                            var rig = HandRig.Of(m);
                            int hand = rig.Arms[int.Parse(o[2])].Hand >= 0 ? int.Parse(o[2]) : 1;
                            var c = HandRig.Put(world[rig.Arms[hand].Hand], HandRig.Times(rig.Arms[hand].OfHand.Along, rig.Arms[hand].OfHand.Length));
                            double far = 6 * rig.Arms[hand].OfHand.Length, turn = double.Parse(o[1]) * Math.PI / 180;
                            scene.Look = c;
                            scene.Eye = new[] { c[0] - far * Math.Cos(turn), c[1] - far * Math.Sin(turn), c[2] + far * 0.45 };
                            scene.Fov = 45;
                        }
                        scene.Models.Add((m, world, 1));
                        using (var b = GlView.Picture(scene, W, H))
                            g.DrawImage(b, k * W, i * H);
                    }
                }
                sheet.Save(a[1]);
            }
        }

        static byte[] Done(MemoryStream o)
        {
            while (o.Length % 4 != 0) o.WriteByte(0);
            var b = o.ToArray();
            Buffer.BlockCopy(BitConverter.GetBytes(b.Length), 0, b, 72, 4);
            return b;
        }
    }
}
