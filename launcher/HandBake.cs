// The first-person hands of a mod's character, made from its own model. The game's hands are always the same model with a picture on
// (ModHands.cs), so what's made is that picture: the game's hand is put on the character's arm, in its place and of its size, and each
// point of the picture takes the colour the character has there: its sleeve, its glove or its skin. A player's model is small, so
// where both have bare skin the drawing of the game's stays (nails, creases), in the character's tone.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading.Tasks;

namespace CsnzLauncher
{
    static class HandBake
    {
        const int Side = 512;

        // a triangle of the character's arm
        sealed class Tri { public double[] A, Ab, Ac, N; public double[] St; public StudioModel.Texture Texture; public double[] Centre; public double Around; public bool Loose; } // Loose: a bracelet or something else that doesn't reach the fingers

        // game: the game's picture (the long layout). null: its arms can't be told apart
        public static Bitmap Make(StudioModel who, HandSwap.Donor from, bool woman, Bitmap game)
        {
            var rig = HandRig.Of(who, true);
            if (rig == null || from?.Rig == null || from.Pairs.Count != 2)
                return null;
            var arms = Enumerable.Range(0, 2).Select(s => ArmOf(who, rig, s)).ToArray();
            if (arms.All(a => a.Count == 0))
                return null;
            Measure(who, rig, from, woman);
            var raw = new float[Side * Side * 3];
            var known = new bool[Side * Side];
            Put(from, from.Pairs[woman ? 1 : 0], rig, arms, raw, known);
            return Finish(raw, known, Pixels(game), Face(who, rig));
        }

        // a picture of hands (the long layout) on a weapon of the game, as mod_hands.inl puts it
        public static void PutOn(StudioModel weapon, Bitmap hands, bool woman)
        {
            var all = Mods.HandPictures(hands, woman);
            foreach (var t in weapon.Textures.Where(t => t.Name.StartsWith("#") && t.Name.IndexOf("hand", StringComparison.OrdinalIgnoreCase) >= 0))
            {
                bool Has(string s) => t.Name.IndexOf(s, StringComparison.OrdinalIgnoreCase) >= 0;
                using (var picture = new Bitmap(new System.IO.MemoryStream(all[Has("long") ? woman ? "wl" : "ml" : woman ? "ws" : Has("highq") ? "ms" : "mo"])))
                using (var copy = new Bitmap(picture, Side, Side))
                    t.Set(copy);
                t.Apart = false;
            }
        }

        static void Measure(StudioModel who, HandRig rig, HandSwap.Donor from, bool woman)
        {
            var h = from.Pairs[woman ? 1 : 0];
            middleFrom = Middles(from.Rig, h.V.Select((v, i) => ((int)h.Vb[i], v)));
            middle = Middles(rig, who.Skin.SelectMany(p => p.Vb.Select((b, i) => ((int)b, P(p.V, i)))));
        }

        static double[] P(float[] v, int i) => new double[] { v[3 * i], v[3 * i + 1], v[3 * i + 2] };

        static List<Tri> ArmOf(StudioModel who, HandRig rig, int arm)
        {
            var r = new List<Tri>();
            if (rig.Arms[arm].Hand < 0)
                return r;
            // (the upper arm too: what's above the elbow is seen now and then)
            int top = who.Bones[rig.Arms[arm].Fore].Parent;
            bool On(int bone) => rig.Part[bone] >= 0 ? rig.Part[bone] / 100 == arm : bone == top;
            var a = rig.Arms[arm];
            foreach (var p in who.Skin)
            {
                // its pieces: what's joined, and how far each one goes along the hand
                var piece = Enumerable.Range(0, p.Vb.Length).ToArray();
                int Of(int v) { while (piece[v] != v) v = piece[v] = piece[piece[v]]; return v; }
                foreach (var m in p.Meshes)
                    for (int i = 0; i + 2 < m.Vertex.Length; i += 3)
                    {
                        piece[Of(m.Vertex[i + 1])] = Of(m.Vertex[i]);
                        piece[Of(m.Vertex[i + 2])] = Of(m.Vertex[i]);
                    }
                var reach = new Dictionary<int, double>();
                for (int v = 0; v < p.Vb.Length; v++)
                    if (rig.Part[p.Vb[v]] > arm * 100 && rig.Part[p.Vb[v]] < arm * 100 + 100)
                    {
                        double x = a.OfHand.In(HandRig.Back(rig.Rest[a.Hand], HandRig.Put(rig.Rest[p.Vb[v]], P(p.V, v))))[0];
                        reach[Of(v)] = reach.TryGetValue(Of(v), out var had) ? Math.Max(had, x) : x;
                    }
                foreach (var m in p.Meshes.Where(m => !m.Texture.Additive && !m.Texture.Chrome && m.Texture.Rgba != null))
                    for (int i = 0; i + 2 < m.Vertex.Length; i += 3)
                    {
                        if (Enumerable.Range(0, 3).Count(k => On(p.Vb[m.Vertex[i + k]])) < 2)
                            continue;
                        var c = Enumerable.Range(0, 3).Select(k => HandRig.Put(rig.Rest[p.Vb[m.Vertex[i + k]]], P(p.V, m.Vertex[i + k]))).ToArray();
                        var n = new double[3];
                        for (int k = 0; k < 3; k++)
                            n = HandRig.More(n, HandRig.Turn(rig.Rest[p.Nb[m.Normal[i + k]]], P(p.N, m.Normal[i + k])));
                        var centre = HandRig.Times(HandRig.More(HandRig.More(c[0], c[1]), c[2]), 1 / 3.0);
                        r.Add(new Tri
                        {
                            Loose = !(reach.TryGetValue(Of(m.Vertex[i]), out var far) && far > a.OfHand.Length),
                            A = c[0], Ab = HandRig.Less(c[1], c[0]), Ac = HandRig.Less(c[2], c[0]), N = HandRig.Unit(n), Texture = m.Texture,
                            St = Enumerable.Range(0, 6).Select(k => (double)m.St[2 * i + k]).ToArray(), Centre = centre, Around = c.Max(x => HandRig.Size(HandRig.Less(x, centre)))
                        });
                    }
            }
            return r;
        }

        // ---- the game's hand on the character's arm, and what it has there
        static void Put(HandSwap.Donor from, HandSwap.Hands h, HandRig rig, List<Tri>[] arms, float[] raw, bool[] known)
        {
            // (what's on the hand itself; if nothing reaches the fingers, all of it)
            var bare = arms.Select(a => a.Any(t => !t.Loose) ? a.Where(t => !t.Loose).ToList() : a).ToArray();
            bool Fore(int v)
            {
                int part = from.Rig.Part[h.Vb[v]];
                if (part % 100 != 1)
                    return part < 0 || part % 100 == 0;
                var a = from.Rig.Arms[part / 100];
                return a.OfHand.In(HandRig.Back(from.Rig.Rest[a.Hand], HandRig.Put(from.Rig.Rest[h.Vb[v]], h.V[v])))[0] < 0.12 * a.OfHand.Length;
            }
            var places = new (double[] At, double[] N, int Arm)[h.V.Length];
            for (int i = 0; i < h.V.Length; i++)
                places[i] = Place(from.Rig, rig, h.Vb[i], h.V[i], arms);
            // (which way it looks: from the normals of its own corners)
            var looks = new double[h.V.Length][];
            var jobs = new List<(int[] V, double[] S, double[] T, int[] N)>();
            for (int p = 0; p < h.Runs.Length && h.Runs[p] != 0; p += 1 + 4 * Math.Abs(h.Runs[p]))
                for (int j = 0, n = h.Runs[p]; j + 2 < Math.Abs(n); j++)
                {
                    var c = new[] { n < 0 ? 0 : j, j + 1, j + 2 }.Select(k => p + 1 + 4 * k).ToArray();
                    jobs.Add((c.Select(x => (int)h.Runs[x]).ToArray(), c.Select(x => (double)h.Runs[x + 2]).ToArray(), c.Select(x => (double)h.Runs[x + 3]).ToArray(), c.Select(x => (int)h.Runs[x + 1]).ToArray()));
                }
            foreach (var j in jobs)
                for (int k = 0; k < 3; k++)
                    if (looks[j.V[k]] == null)
                        looks[j.V[k]] = Look(from.Rig, rig, h.Vb[j.V[k]], h.V[j.V[k]], HandRig.TurnBack(from.Rig.Rest[h.Vb[j.V[k]]], HandRig.Turn(from.Rig.Rest[h.Nb[j.N[k]]], h.N[j.N[k]])), arms);
            // (the right one's first: where both have the same piece of the picture, it's the one that's seen the most)
            foreach (int arm in new[] { 1, 0 })
            {
                var mine = jobs.Where(j => places[j.V[0]].Arm == arm).ToList();
                var done = (bool[])known.Clone();
                // (several fingers share pieces of the picture: put in order at the end, or each time another one's colours would stay)
                var found = new List<(int At, bool Inside, float[] Colour)>[mine.Count];
                Parallel.For(0, mine.Count, n =>
                {
                    var j = mine[n];
                    var its = found[n] = new List<(int, bool, float[])>();
                    double x0 = j.S[0], y0 = j.T[0], x1 = j.S[1] - x0, y1 = j.T[1] - y0, x2 = j.S[2] - x0, y2 = j.T[2] - y0, area = x1 * y2 - x2 * y1;
                    if (Math.Abs(area) < 1e-6)
                        return;
                    var on = (j.V.Count(Fore) >= 2 ? arms : bare)[places[j.V[0]].Arm];
                    double slack = 1.5 / Math.Sqrt(Math.Abs(area)) + 0.02; // (a bit past its edges)
                    for (int y = Math.Max(0, (int)j.T.Min() - 1); y <= Math.Min(Side - 1, (int)j.T.Max() + 1); y++)
                        for (int x = Math.Max(0, (int)j.S.Min() - 1); x <= Math.Min(Side - 1, (int)j.S.Max() + 1); x++)
                        {
                            double u = ((x + 0.5 - x0) * y2 - (y + 0.5 - y0) * x2) / area, v = ((y + 0.5 - y0) * x1 - (x + 0.5 - x0) * y1) / area;
                            int at = y * Side + x;
                            if (u < -slack || v < -slack || u + v > 1 + slack || known[at])
                                continue;
                            bool inside = u >= 0 && v >= 0 && u + v <= 1;
                            double w = 1 - u - v;
                            double[] Mix(double[] a, double[] b, double[] c) => new[] { a[0] * w + b[0] * u + c[0] * v, a[1] * w + b[1] * u + c[1] * v, a[2] * w + b[2] * u + c[2] * v };
                            var c3 = Near(on, Mix(places[j.V[0]].At, places[j.V[1]].At, places[j.V[2]].At), HandRig.Unit(Mix(looks[j.V[0]], looks[j.V[1]], looks[j.V[2]])));
                            if (c3[3] == 0)
                                continue; // (the colour next to it goes there)
                            its.Add((at, inside, c3));
                        }
                });
                foreach (var c in found.SelectMany(l => l))
                {
                    if (done[c.At] && !c.Inside)
                        continue;
                    for (int k = 0; k < 3; k++)
                        raw[3 * c.At + k] = c.Colour[k];
                    done[c.At] = true;
                }
                Array.Copy(done, known, done.Length);
            }
        }

        // the middle of an arm round its bones, from the bones: their skeletons aren't all inside of it. [arm, 0 forearm / 1 hand]
        static double[][,] Middles(HandRig r, IEnumerable<(int Bone, double[] V)> points)
        {
            var all = points.ToList();
            var m = new[] { new double[2, 2], new double[2, 2] };
            for (int s = 0; s < 2; s++)
            {
                var a = r.Arms[s];
                if (a.Hand < 0)
                    continue;
                var (wrist, axes) = r.Forearm(s, r.Rest);
                double length = HandRig.Size(HandRig.Less(HandRig.At(r.Rest[a.Fore]), wrist));
                for (int w = 0; w < 2; w++)
                {
                    var on = all.Where(p => r.Part[p.Bone] == s * 100 + w).Select(p => HandRig.Put(r.Rest[p.Bone], p.V))
                        .Select(p => w == 0 ? axes.In(HandRig.Less(p, wrist)) : a.OfHand.In(HandRig.Back(r.Rest[a.Hand], p)))
                        .Where(q => w == 0 ? q[0] > 0.15 * length && q[0] < 0.9 * length : q[0] > 0.2 * a.OfHand.Length && q[0] < 1.05 * a.OfHand.Length).ToList();
                    if (on.Count >= 6)
                        for (int k = 0; k < 2; k++)
                        {
                            var x = on.Select(q => q[1 + k]).OrderBy(v => v).ToList();
                            m[s][w, k] = (x[x.Count / 10] + x[x.Count - 1 - x.Count / 10]) / 2;
                        }
                }
            }
            return m;
        }
        [ThreadStatic] static double[][,] middle, middleFrom; // (the character's and the game's hand's)

        // where a point of the game's hand is on the character, standing as its model was made
        static (double[] At, double[] N, int Arm) Place(HandRig f, HandRig rig, int bone, double[] v, List<Tri>[] arms) { int arm = Which(f, rig, bone, arms, out _, out _); return (Move(f, rig, bone, v, v, arms, true), null, arm); }
        static double[] Look(HandRig f, HandRig rig, int bone, double[] v, double[] n, List<Tri>[] arms) => Move(f, rig, bone, v, n, arms, false);

        static int Which(HandRig f, HandRig rig, int bone, List<Tri>[] arms, out int t, out int what)
        {
            int part = f.Part[bone], arm = part < 0 ? 1 : part / 100;
            what = part < 0 ? 0 : part % 100;
            t = rig.Arms[arm].Hand >= 0 && rig.Arms[arm].Turns == f.Arms[arm].Turns || rig.Arms[1 - arm].Hand < 0 || rig.Arms[1 - arm].Turns != f.Arms[arm].Turns ? arm : 1 - arm;
            if (arms[t].Count == 0)
                t = 1 - t;
            return arm;
        }

        static double[] Move(HandRig f, HandRig rig, int bone, double[] v, double[] p, List<Tri>[] arms, bool point)
        {
            int arm = Which(f, rig, bone, arms, out int t, out int what);
            HandRig.Arm a = f.Arms[arm], to = rig.Arms[t];
            double k = to.OfHand.Length / a.OfHand.Length;
            double Off(int w, int n) => to.Count > 0 ? 0 : middle[t][w, n] - k * middleFrom[arm][w, n]; // (where there are fingers, the bones are in their place)
            if (what == 1 && a.OfHand.In(HandRig.Back(f.Rest[a.Hand], HandRig.Put(f.Rest[bone], v)))[0] < 0.12 * a.OfHand.Length)
                what = 0;
            if (what == 0)
            {
                var (wrist, axes) = f.Forearm(arm, f.Rest);
                var (wristTo, axesTo) = rig.Forearm(t, rig.Rest);
                if (point)
                    p = v;
                double length = HandRig.Size(HandRig.Less(HandRig.At(f.Rest[a.Fore]), wrist)), lengthTo = HandRig.Size(HandRig.Less(HandRig.At(rig.Rest[to.Fore]), wristTo));
                var at = axes.In(HandRig.Less(HandRig.Put(f.Rest[bone], v), wrist));
                var q = point ? new[] { at[0] * lengthTo / length, at[1] * k + Off(0, 0), at[2] * k + Off(0, 1) } : axes.In(HandRig.Turn(f.Rest[bone], p));
                int above = rig.Model.Bones[to.Fore].Parent;
                if (at[0] <= length || above < 0)
                    return point ? HandRig.More(wristTo, axesTo.Out(q)) : axesTo.Out(q);
                // above the elbow: along the upper arm
                var elbow = HandRig.At(rig.Rest[to.Fore]);
                var along = HandRig.Unit(HandRig.Less(HandRig.At(rig.Rest[above]), elbow));
                var across = HandRig.Unit(HandRig.Less(axesTo.Across, HandRig.Times(along, HandRig.Dot(axesTo.Across, along))));
                var upper = new HandRig.Axes { Along = along, Across = across, Third = HandRig.Cross(across, along) };
                return point ? HandRig.More(elbow, upper.Out(new[] { q[0] - lengthTo, q[1], q[2] })) : upper.Out(q);
            }
            int finger = what / 10 - 1, joint = 0, theirs = finger;
            int Theirs(int f1) => to.Fingers[f1].Length > 0 ? f1 : Enumerable.Range(1, 4).OrderBy(x => Math.Abs(x - f1)).First(x => to.Fingers[x].Length > 0); // (they often have one for the four)
            if (what > 1 && to.Count == 0)
            {
                // no fingers: where they'd be, a bit bent, from the knuckles on
                joint = what % 10;
                var o = a.OfFingers[finger][joint];
                int own = a.Fingers[finger][joint];
                var y = o.In(bone == own ? p : point ? HandRig.Back(f.Rest[own], HandRig.Put(f.Rest[bone], p)) : HandRig.TurnBack(f.Rest[own], HandRig.Turn(f.Rest[bone], p)));
                double bent = 0, side = finger == 0 ? 0.6 : 0, ax = a.Knuckles[finger][0], ay = a.Knuckles[finger][1];
                double inward = to.Turns ? 1 : -1;
                for (int j = 0; ; j++)
                {
                    bent += finger == 0 ? 0.1 : 0.35;
                    if (j == joint)
                        break;
                    ax += Math.Cos(bent) * a.OfFingers[finger][j].Length;
                    ay += inward * Math.Sin(bent) * a.OfFingers[finger][j].Length;
                }
                double c = Math.Cos(bent), s = inward * Math.Sin(bent), z = y[2] + (point ? a.Knuckles[finger][2] : 0) + side * Math.Max(0, y[0]);
                var w = point ? new[] { (ax + c * y[0] - s * y[1]) * k, (ay + s * y[0] + c * y[1]) * k + Off(1, 0), z * k + Off(1, 1) } : new[] { c * y[0] - s * y[1], s * y[0] + c * y[1], y[2] };
                return point ? HandRig.Put(rig.Rest[to.Hand], to.OfHand.Out(w)) : HandRig.Turn(rig.Rest[to.Hand], to.OfHand.Out(w));
            }
            if (what > 1)
            {
                theirs = Theirs(finger);
                joint = Math.Min(what % 10, to.Fingers[theirs].Length - 1);
            }
            int was = what == 1 ? a.Hand : a.Fingers[finger][joint], target = what == 1 ? to.Hand : to.Fingers[theirs][joint];
            HandRig.Axes x0 = what == 1 ? a.OfHand : a.OfFingers[finger][joint], x1 = what == 1 ? to.OfHand : to.OfFingers[theirs][joint];
            if (bone != was)
                p = point ? HandRig.Back(f.Rest[was], HandRig.Put(f.Rest[bone], p)) : HandRig.TurnBack(f.Rest[was], HandRig.Turn(f.Rest[bone], p));
            var r = x0.In(p);
            if (!point)
                return HandRig.Turn(rig.Rest[target], x1.Out(r));
            double longer = x0.Length > 0 && x1.Length > 0 ? x1.Length / x0.Length : k;
            r = new[] { r[0] * longer, r[1] * k, r[2] * k };
            if (what == 1)
            {
                r[1] += Off(1, 0);
                r[2] += Off(1, 1);
            }
            if (what > 10 + 9) // each finger to its side of the one that stands for several
                r[2] += k * (a.Knuckles[finger][2] - Enumerable.Range(1, 4).Where(x => Theirs(x) == theirs).Average(x => a.Knuckles[x][2]));
            return HandRig.Put(rig.Rest[target], x1.Out(r));
        }

        // the colour of the character's nearest point that looks the same way
        static float[] Near(List<Tri> arm, double[] p, double[] n)
        {
            HashSet<Tri> holes = null;
            float[] last = null;
            for (int again = 0; again < 8; again++) // (a point where the picture is cut out: what's under it is seen)
            {
                var (best, bu, bv) = Nearest(arm, p, n, holes);
                if (best == null)
                    break;
                double s = best.St[0] * (1 - bu - bv) + best.St[2] * bu + best.St[4] * bv, q = best.St[1] * (1 - bu - bv) + best.St[3] * bu + best.St[5] * bv;
                var c = Sample(best.Texture, s, q);
                if (c[3] > 0.5f)
                    return c;
                if (c[3] > 0.05f && last == null)
                    last = c;
                (holes = holes ?? new HashSet<Tri>()).Add(best);
            }
            return last ?? new float[4];
        }

        static (Tri, double, double) Nearest(List<Tri> arm, double[] p, double[] n, HashSet<Tri> not)
        {
            double least = double.MaxValue, bu = 0, bv = 0;
            Tri best = null;
            foreach (var t in arm)
            {
                if (not != null && not.Contains(t))
                    continue;
                double turned = 1 - (t.N[0] * n[0] + t.N[1] * n[1] + t.N[2] * n[2]), more = 1 + 2 * turned * turned; // (0: the same way, 2: the opposite)
                double cx = p[0] - t.Centre[0], cy = p[1] - t.Centre[1], cz = p[2] - t.Centre[2], far = Math.Sqrt(cx * cx + cy * cy + cz * cz) - t.Around;
                if (far > 0 && far * far * more >= least)
                    continue;
                double d = Distance(t, p, out double u, out double v) * more + 1e-9 * more;
                if (d < least) { least = d; best = t; bu = u; bv = v; }
            }
            return (best, bu, bv);
        }

        // (squared, from a point to a triangle, and where on it)
        static double Distance(Tri t, double[] p, out double u, out double v)
        {
            double[] ab = t.Ab, ac = t.Ac, ap = HandRig.Less(p, t.A);
            double d1 = HandRig.Dot(ab, ap), d2 = HandRig.Dot(ac, ap), aa = HandRig.Dot(ab, ab), bb = HandRig.Dot(ac, ac), c = HandRig.Dot(ab, ac), det = aa * bb - c * c;
            u = v = 0;
            double Of(double x, double y) { double[] q = { ap[0] - ab[0] * x - ac[0] * y, ap[1] - ab[1] * x - ac[1] * y, ap[2] - ab[2] * x - ac[2] * y }; return HandRig.Dot(q, q); }
            if (det > 1e-12)
            {
                u = (bb * d1 - c * d2) / det;
                v = (aa * d2 - c * d1) / det;
                if (u >= 0 && v >= 0 && u + v <= 1)
                    return Of(u, v);
            }
            double e1 = aa > 0 ? Math.Max(0, Math.Min(1, d1 / aa)) : 0, e2 = bb > 0 ? Math.Max(0, Math.Min(1, d2 / bb)) : 0, l = aa + bb - 2 * c, e3 = l > 0 ? Math.Max(0, Math.Min(1, (d2 - d1 + aa - c) / l)) : 0;
            double r1 = Of(e1, 0), r2 = Of(0, e2), r3 = Of(1 - e3, e3);
            if (r1 <= r2 && r1 <= r3) { u = e1; v = 0; return r1; }
            if (r2 <= r3) { u = 0; v = e2; return r2; }
            u = 1 - e3; v = e3;
            return r3;
        }

        static float[] Sample(StudioModel.Texture t, double s, double q)
        {
            double x = s * t.W - 0.5, y = q * t.H - 0.5;
            int x0 = (int)Math.Floor(x), y0 = (int)Math.Floor(y);
            double fx = x - x0, fy = y - y0;
            var r = new float[4]; // (the last one: how much of it there is, 0 where it's cut out)
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++)
                {
                    int at = 4 * (Math.Max(0, Math.Min(t.H - 1, y0 + j)) * t.W + Math.Max(0, Math.Min(t.W - 1, x0 + i)));
                    double w = t.Rgba[at + 3] < 128 ? 0 : (i == 0 ? 1 - fx : fx) * (j == 0 ? 1 - fy : fy);
                    for (int k = 0; k < 3; k++)
                        r[k] += (float)(w * t.Rgba[at + k]);
                    r[3] += (float)w;
                }
            for (int k = 0; k < 3 && r[3] > 0; k++)
                r[k] /= r[3];
            return r;
        }

        // ---- the picture
        static float[] Pixels(Bitmap from)
        {
            var r = new float[Side * Side * 3];
            using (var b = new Bitmap(from, Side, Side))
            {
                var d = b.LockBits(new Rectangle(0, 0, Side, Side), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
                var px = new byte[Side * Side * 4];
                Marshal.Copy(d.Scan0, px, 0, px.Length);
                b.UnlockBits(d);
                for (int i = 0; i < Side * Side; i++)
                    for (int k = 0; k < 3; k++)
                        r[3 * i + k] = px[4 * i + 2 - k];
            }
            return r;
        }

        static bool SkinLike(float r, float g, float b)
        {
            float hi = Math.Max(r, Math.Max(g, b)), lo = Math.Min(r, Math.Min(g, b));
            return hi > 45 && r >= g && g >= b * 0.95f && r - b > 0.16f * hi && r - b < 0.68f * hi && (r - g) < 0.42f * hi;
        }

        // the tone of the character's face; null: it's covered
        static float[] Face(StudioModel who, HandRig rig)
        {
            int head = who.Bones.FindIndex(b => b.Name.IndexOf("head", StringComparison.OrdinalIgnoreCase) >= 0);
            if (head < 0)
                return null;
            var found = new List<float[]>();
            int all = 0;
            foreach (var p in who.Skin)
                foreach (var m in p.Meshes.Where(m => m.Texture.Rgba != null && !m.Texture.Additive))
                    for (int i = 0; i + 2 < m.Vertex.Length; i += 3)
                        if (p.Vb[m.Vertex[i]] == head && p.Vb[m.Vertex[i + 1]] == head && p.Vb[m.Vertex[i + 2]] == head)
                            foreach (var w in new[] { (0.34, 0.33), (0.6, 0.2), (0.2, 0.6), (0.2, 0.2) })
                            {
                                double u = w.Item1, v = w.Item2, z = 1 - u - v;
                                var c = Sample(m.Texture, z * m.St[2 * i] + u * m.St[2 * i + 2] + v * m.St[2 * i + 4], z * m.St[2 * i + 1] + u * m.St[2 * i + 3] + v * m.St[2 * i + 5]);
                                all++;
                                if (c[3] > 0.5f && SkinLike(c[0], c[1], c[2]))
                                    found.Add(c);
                            }
            if (found.Count < Math.Max(12, all / 12))
                return null;
            return Enumerable.Range(0, 3).Select(k => found.Select(c => c[k]).OrderBy(x => x).ElementAt(found.Count / 2)).ToArray();
        }

        static float Light(float[] c, int i) => 0.3f * c[3 * i] + 0.59f * c[3 * i + 1] + 0.11f * c[3 * i + 2];

        // the average around each point, only of those in the mask
        static float[] Blur(float[] from, int per, float[] mask, int radius)
        {
            float[] Pass(float[] a, int n, bool down)
            {
                var r = new float[a.Length];
                Parallel.For(0, Side, line =>
                {
                    for (int k = 0; k < n; k++)
                    {
                        double sum = 0;
                        int At(int i) => (down ? i * Side + line : line * Side + i) * n + k;
                        for (int i = 0; i < Math.Min(Side, radius); i++) sum += a[At(i)];
                        for (int i = 0; i < Side; i++)
                        {
                            if (i + radius < Side) sum += a[At(i + radius)];
                            if (i - radius - 1 >= 0) sum -= a[At(i - radius - 1)];
                            r[At(i)] = (float)(sum / (2 * radius + 1));
                        }
                    }
                });
                return r;
            }
            var v = new float[from.Length];
            for (int i = 0; i < Side * Side; i++)
                for (int k = 0; k < per; k++)
                    v[per * i + k] = from[per * i + k] * mask[i];
            var w = mask;
            for (int n = 0; n < 2; n++)
            {
                v = Pass(Pass(v, per, false), per, true);
                w = Pass(Pass(w, 1, false), 1, true);
            }
            for (int i = 0; i < Side * Side; i++)
                for (int k = 0; k < per; k++)
                    v[per * i + k] = w[i] > 1e-4 ? v[per * i + k] / w[i] : 0;
            return v;
        }

        // small spots with skin all around: the inside of a sleeve or of a bracelet that showed through. They're skin too
        static void Specks(float[] skin, bool[] known, float[] raw, float[] there)
        {
            var seen = new bool[skin.Length];
            var wrong = new List<int>();
            for (int first = 0; first < skin.Length; first++)
            {
                if (seen[first] || !known[first] || skin[first] > 0.5f)
                    continue;
                var spot = new List<int> { first };
                seen[first] = true;
                int beside = 0, edge = 0;
                for (int i = 0; i < spot.Count; i++)
                    foreach (var (dx, dy) in new[] { (1, 0), (-1, 0), (0, 1), (0, -1) })
                    {
                        int x = spot[i] % Side + dx, y = spot[i] / Side + dy, at = y * Side + x;
                        if (x < 0 || y < 0 || x >= Side || y >= Side || !known[at])
                            edge++;
                        else if (skin[at] > 0.5f)
                            beside++;
                        else if (!seen[at])
                        {
                            seen[at] = true;
                            spot.Add(at);
                        }
                    }
                if (spot.Count < 1100 && beside > 1.5 * edge)
                    wrong.AddRange(spot);
            }
            if (wrong.Count == 0)
                return;
            var tone = Blur(raw, 3, skin.Zip(there, (a, b) => a * b).ToArray(), 14);
            foreach (int i in wrong.Where(i => tone[3 * i] > 0))
            {
                skin[i] = 1;
                for (int k = 0; k < 3; k++)
                    raw[3 * i + k] = tone[3 * i + k];
            }
        }

        static Bitmap Finish(float[] raw, bool[] known, float[] game, float[] face)
        {
            int n = Side * Side;
            var there = known.Select(x => x ? 1f : 0f).ToArray();
            // what's skin: of the game's by its colour (its glove is nearly black, its cuffs aren't red); of the character's, what's like its face
            var gameSkin = new float[n];
            for (int i = 0; i < n; i++)
                gameSkin[i] = SkinLike(game[3 * i], game[3 * i + 1], game[3 * i + 2]) && Light(game, i) > 55 ? 1 : 0;
            gameSkin = Blur(gameSkin, 1, there, 1).Select(x => x > 0.5f ? 1f : 0f).ToArray();
            var smooth = Blur(raw, 3, there, 2);
            var skin = new float[n];
            if (face != null)
            {
                float fr = face[0] / (face[0] + face[1] + face[2]), fg = face[1] / (face[0] + face[1] + face[2]), light = 0.3f * face[0] + 0.59f * face[1] + 0.11f * face[2];
                for (int i = 0; i < n; i++)
                {
                    float r = smooth[3 * i], g = smooth[3 * i + 1], b = smooth[3 * i + 2], sum = r + g + b + 1, l = Light(smooth, i);
                    double off = Math.Sqrt((r / sum - fr) * (r / sum - fr) + (g / sum - fg) * (g / sum - fg));
                    skin[i] = known[i] && off < 0.045 && l > light * 0.45 && l < light * 1.7 ? 1 : 0;
                }
                Specks(skin, known, raw, there);
                skin = Blur(skin, 1, there, 4).Select(x => Math.Max(0, Math.Min(1, (x - 0.35f) / 0.3f))).ToArray();
            }
            // how each picture goes, without its small drawing
            smooth = Blur(raw, 3, there, 2);
            float[] toneGame = Blur(game, 3, gameSkin.Zip(there, (a, b) => a * b).ToArray(), 20), tone = Blur(raw, 3, skin.Zip(there, (a, b) => a * b).ToArray(), 14);
            var glove = gameSkin.Zip(there, (a, b) => (1 - a) * b).ToArray();
            var lightGame = Enumerable.Range(0, n).Select(i => Light(game, i)).ToArray();
            float[] around = Blur(lightGame, 1, glove, 6), aroundSkin = Blur(lightGame, 1, gameSkin, 6);

            var o = new float[3 * n];
            for (int i = 0; i < n; i++)
            {
                if (!known[i])
                    continue;
                float has = gameSkin[i] > 0 ? aroundSkin[i] : around[i], drawn = has > 4 ? Math.Max(0.6f, Math.Min(1.5f, lightGame[i] / has)) : 1;
                for (int k = 0; k < 3; k++)
                {
                    float cloth = raw[3 * i + k] * (1 + 0.45f * (drawn - 1));
                    float bare = gameSkin[i] > 0 && toneGame[3 * i + k] > 8 ? game[3 * i + k] * Math.Max(0.25f, Math.Min(3, tone[3 * i + k] / toneGame[3 * i + k])) : smooth[3 * i + k];
                    o[3 * i + k] = cloth + (bare - cloth) * skin[i];
                }
            }
            Spread(o, there);
            var bitmap = new Bitmap(Side, Side, PixelFormat.Format32bppArgb);
            Set(bitmap, o);
            return bitmap;
        }

        // past the edges of each piece, its own colour (the picture is seen smoothed)
        static void Spread(float[] o, float[] there)
        {
            int n = Side * Side;
            for (int pass = 1; pass <= 64; pass *= 2)
            {
                var wide = Blur(o, 3, there, pass);
                var reach = Blur(there, 1, there.Select(x => 1f).ToArray(), pass);
                for (int i = 0; i < n; i++)
                    if (there[i] == 0 && reach[i] > 1e-3)
                    {
                        for (int k = 0; k < 3; k++)
                            o[3 * i + k] = wide[3 * i + k];
                        there[i] = 1;
                    }
            }
        }

        static void Set(Bitmap b, float[] o)
        {
            int n = Side * Side;
            var b8 = new byte[4 * n];
            for (int i = 0; i < n; i++)
            {
                for (int k = 0; k < 3; k++)
                    b8[4 * i + 2 - k] = (byte)Math.Max(0, Math.Min(255, o[3 * i + k] + 0.5f));
                b8[4 * i + 3] = 255;
            }
            var d = b.LockBits(new Rectangle(0, 0, Side, Side), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
            Marshal.Copy(b8, 0, d.Scan0, b8.Length);
            b.UnlockBits(d);
        }

        // the empty part of a picture of hands (512 x 512), with the colour next to it
        public static void Around(Bitmap b)
        {
            var d = b.LockBits(new Rectangle(0, 0, Side, Side), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
            var px = new byte[Side * Side * 4];
            Marshal.Copy(d.Scan0, px, 0, px.Length);
            b.UnlockBits(d);
            var o = new float[Side * Side * 3];
            var there = new float[Side * Side];
            for (int i = 0; i < Side * Side; i++)
            {
                there[i] = px[4 * i + 3] > 200 ? 1 : 0;
                for (int k = 0; k < 3; k++)
                    o[3 * i + k] = px[4 * i + 2 - k] * there[i];
            }
            Spread(o, there);
            Set(b, o);
        }

        // for the tests: the character, the picture made and two weapons of the game with it on. The arguments: game folder, out.png, "", "",
        // characters: "file or name in the game" or "w:..." for a woman
        public static void Preview(string[] a)
        {
            var guns = new[] { HandSwap.From, "models/v_m4a1.mdl", "models/v_knife.mdl" };
            ModModelFiles.Fetch(a[0], null, guns.Concat(a.Skip(4).Select(x => x.StartsWith("w:") ? x.Substring(2) : x).Where(x => !x.Contains("\\"))).Concat(new[] { Mods.HandsOf(false), Mods.HandsOf(true) }));
            var donor = new HandSwap.Donor(ModModelFiles.Load(a[0], null, HandSwap.From));
            var who = a.Skip(4).ToList();
            using (var sheet = new Bitmap(230 + 260 + 3 * 400, who.Count * 260))
            using (var g = Graphics.FromImage(sheet))
            {
                for (int i = 0; i < who.Count; i++)
                {
                    bool woman = who[i].StartsWith("w:");
                    var name = woman ? who[i].Substring(2) : who[i];
                    var m = name.Contains("\\") ? ModModelFiles.Whole(a[0], null, new StudioModel(System.IO.File.ReadAllBytes(name), x => { var f = name.Substring(0, name.Length - 4) + x + ".mdl"; return System.IO.File.Exists(f) ? System.IO.File.ReadAllBytes(f) : null; })) : ModModelFiles.Load(a[0], null, name);
                    if (m == null) { Console.WriteLine(name + ": isn't there"); continue; }
                    var watch = System.Diagnostics.Stopwatch.StartNew();
                    Bitmap made;
                    using (var game = new Bitmap(new System.IO.MemoryStream(ModModelFiles.Bytes(null, Mods.HandsOf(woman)))))
                        made = Make(m, donor, woman, game);
                    var face = HandRig.Of(m, true) == null ? null : Face(m, HandRig.Of(m, true));
                    Console.WriteLine(name + ": " + (made == null ? "no" : watch.ElapsedMilliseconds + " ms") + " face " + (face == null ? "-" : string.Join(" ", face.Select(x => (int)x))));
                    int idle = Math.Max(0, m.Sequences.FindIndex(x => x.Name.IndexOf("idle", StringComparison.OrdinalIgnoreCase) >= 0));
                    var scene = new GlScene { Eye = new double[] { 88, -30, 10 }, Look = new double[] { 0, 0, 2 }, Fov = 45 };
                    scene.Models.Add((m, m.World(m.Pose(Math.Max(0, m.Sequences.FindIndex(x => x.Name == "ref_aim_ak47")), 0), StudioModel.At(0, 0, 0)), 1));
                    using (var b = GlView.Picture(scene, 230, 260)) g.DrawImage(b, 0, i * 260);
                    if (made == null) continue;
                    g.DrawImage(made, 230, i * 260, 260, 260);
                    for (int k = 0; k < 3; k++)
                    {
                        var v = new StudioModel(ModModelFiles.Bytes(null, guns[k]), x => ModModelFiles.Bytes(null, guns[k].Replace(".mdl", x + ".mdl")), woman ? 1 : 0);
                        PutOn(v, made, woman);
                        ModModelFiles.Whole(a[0], null, v);
                        int q = Math.Max(0, v.Sequences.FindIndex(x => x.Name.IndexOf(k == 0 ? "reload" : "idle", StringComparison.OrdinalIgnoreCase) >= 0));
                        var s = new GlScene { Eye = new double[] { 0, 0, 0 }, Look = new[] { 1, k == 1 ? 0 : -0.12, -0.38 }, Fov = 48, Mirror = true };
                        s.Models.Add((v, v.World(v.Pose(q, k == 0 ? 30 : 0), StudioModel.At(0, 0, 0)), 1));
                        using (var b = GlView.Picture(s, 400, 260)) g.DrawImage(b, 490 + 400 * k, i * 260);
                    }
                    made.Dispose();
                }
                sheet.Save(a[1]);
            }
        }
    }
}
