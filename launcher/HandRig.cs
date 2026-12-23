// The arms of a model, whoever made it: which bone is each joint of the fingers, the hand and the forearm, and how each one is turned.
// With that, what hangs from the arms of one model can go on another's: the game's hands on a mod's weapon (HandSwap.cs) and the
// gloves of a mod's character on the game's hands (HandBake.cs). Every skeleton has its own names, its own size and its own axes, so
// nothing is taken for granted but the names: along a finger is towards its next joint, and it bends round the axis it bends round
// in the model's animations.
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    sealed class HandRig
    {
        // the axes of a bone, as the bone has them: along it, across (the one it bends round; for the hand, from the little finger to the index) and the third
        public sealed class Axes
        {
            public double[] Along, Across, Third;
            public double Length; // to its next joint; 0: it has none
            public double[] In(double[] p) => new[] { Dot(p, Along), Dot(p, Third), Dot(p, Across) };
            public double[] Out(double[] q) => new[] { Along[0] * q[0] + Third[0] * q[1] + Across[0] * q[2], Along[1] * q[0] + Third[1] * q[1] + Across[1] * q[2], Along[2] * q[0] + Third[2] * q[1] + Across[2] * q[2] };
        }

        public sealed class Arm
        {
            public int Hand = -1, Fore = -1;
            public int[][] Fingers = Enumerable.Range(0, 5).Select(i => new int[0]).ToArray(); // thumb, index... each one's joints
            public Axes OfHand;
            public Axes[][] OfFingers;
            public double[][] Knuckles = new double[5][]; // where each finger starts, from the hand's axes
            public bool Turns; // which of the two hands it is, whatever its name says
            public int Count => Fingers.Count(f => f.Length > 0);
        }

        public readonly StudioModel Model;
        public readonly Arm[] Arms = { new Arm(), new Arm() }; // left, right
        public readonly float[][] Rest;
        // for each bone: arm * 100 + what it is (0 forearm, 1 hand, 10 * finger + joint + 10), or -1. A bone in between belongs with its parent
        public readonly int[] Part;

        const string Names = @"upper_?arm|fore_?arm|elbow|arm|hand|wrist|thumb|index|mid(?:dle)?|ring|pinky|pinkie|little";
        static readonly Regex Side = new Regex(@"(?<![a-z])(?:(left|le|l)|(right|ri|r))(?![a-z])|(?<![a-z])(?:(left|l)|(right|r))_?(?=" + Names + "|finger)", RegexOptions.IgnoreCase);
        static readonly Regex What = new Regex(@"(?:(" + Names + @")(?:[ _.]?(?:le|ri|l|r))?[ _.]?\d{0,2}|finger[ _.]?(\d)\d?)(?:_\w*\d\w*)?$", RegexOptions.IgnoreCase);
        // (the ones of Counter-Strike's own weapons, that only have numbers)
        static readonly string[][] Numbers = { new[] { "Bone05 Bone06 Bone07", "Bone21 Bone22 Bone23", "Bone17 Bone18 Bone19", "Bone13 Bone14 Bone15", "Bone09 Bone10 Bone11" },
            new[] { "Bone27 Bone28 Bone29", "Bone31 Bone32 Bone33", "Bone35 Bone36 Bone37", "Bone39 Bone40 Bone41", "Bone43 Bone44 Bone45" } };

        HandRig(StudioModel m)
        {
            Model = m;
            Rest = m.World(m.Pose(-1, 0), StudioModel.At(0, 0, 0));
            Part = Enumerable.Repeat(-1, m.Bones.Count).ToArray();
        }

        // null: no hands that can be told apart. bare: a player's model may have hands without bones for the fingers (half of the game's
        // women do), and then how they're turned is known by their shape
        public static HandRig Of(StudioModel m, bool bare = false)
        {
            var r = new HandRig(m);
            r.FindBones();
            bool Fingers(Arm a) => a.Fingers[0].Length > 0 && a.Fingers.Skip(1).Any(f => f.Length > 0);
            foreach (var a in r.Arms.Where(a => bare && a.Hand >= 0 && a.Fore >= 0 && !Fingers(a)))
            {
                a.Fingers = Enumerable.Range(0, 5).Select(i => new int[0]).ToArray();
                bool right = a == r.Arms[1];
                a.Turns = right;
                if (Regex.IsMatch(m.Bones[a.Hand].Name, "^bip01 [lr] hand$", RegexOptions.IgnoreCase)) // (the 53 of the game's are turned alike)
                    a.OfHand = Straight(new[] { 1, 0.06, right ? 0.07 : -0.07 }, new[] { -0.05, 0.65, right ? 0.76 : -0.76 }, 0.3 * Size(Less(At(r.Rest[a.Fore]), At(r.Rest[a.Hand]))));
                else
                    r.ByForm(a);
            }
            var good = r.Arms.Where(a => a.Hand >= 0 && a.Fore >= 0 && (Fingers(a) || a.OfHand != null)).ToList();
            if (good.Count == 0)
                return null;
            for (int i = 0; i < 2; i++)
                if (!good.Contains(r.Arms[i]))
                    r.Arms[i] = new Arm();
            r.FindAxes();
            r.FindParts();
            return r;
        }

        // a hand is wider than thick, and its fingers bend towards the palm
        void ByForm(Arm a)
        {
            double fore = Size(Less(At(Rest[a.Fore]), At(Rest[a.Hand])));
            var from = Unit(Back(Rest[a.Hand], Less(At(Rest[a.Hand]), Less(At(Rest[a.Fore]), At(Rest[a.Hand]))))); // (straight on from the forearm)
            var points = new List<double[]>();
            foreach (var p in Model.Skin)
                for (int i = 0; i < p.Vb.Length; i++)
                    if (p.Vb[i] == a.Hand || Model.Bones[p.Vb[i]].Parent == a.Hand)
                        points.Add(Back(Rest[a.Hand], Put(Rest[p.Vb[i]], new double[] { p.V[3 * i], p.V[3 * i + 1], p.V[3 * i + 2] })));
            points = points.Where(p => Dot(p, from) > 0.1 * fore && Size(p) < fore).ToList(); // (no bracelets)
            if (points.Count < 8)
                return;
            double[] Middle(IEnumerable<double[]> of) { var m = new double[3]; int n = 0; foreach (var p in of) { Add(m, p); n++; } return Times(m, 1.0 / Math.Max(1, n)); }
            var along = Unit(Middle(points));
            double far = points.Max(p => Dot(p, along));
            var palm = points.Where(p => Dot(p, along) < 0.6 * far).ToList();
            if (palm.Count < 4)
                return;
            // the widest way across it
            var o = Straight(along, from[0] * from[0] < 0.5 ? new double[] { 1, 0, 0 } : new double[] { 0, 0, 1 }, 0);
            var c = Middle(points);
            double yy = 0, zz = 0, yz = 0;
            foreach (var p in points)
            {
                var q = o.In(Less(p, c));
                yy += q[1] * q[1]; zz += q[2] * q[2]; yz += q[1] * q[2];
            }
            double turn = 0.5 * Math.Atan2(2 * yz, zz - yy);
            var wide = o.Out(new[] { 0, Math.Sin(turn), Math.Cos(turn) });
            var inwards = Cross(wide, along);
            if (Dot(Less(Middle(points.Where(p => Dot(p, along) > 0.7 * far)), Middle(palm)), inwards) < 0)
                inwards = Times(inwards, -1);
            a.OfHand = Straight(along, Cross(along, Times(inwards, a.Turns ? 1 : -1)), 0.3 * fore);
        }

        void FindBones()
        {
            var bones = Model.Bones;
            bool Under(int i, int top) { for (; i >= 0; i = bones[i].Parent) if (i == top) return true; return false; }
            int Deep(int i) { int n = 0; for (; i >= 0; i = bones[i].Parent) n++; return n; }
            for (int s = 0; s < 2; s++)
            {
                var a = Arms[s];
                int classic = Model.BoneAt(s == 0 ? "Bone_Lefthand" : "Bone_Righthand");
                if (classic >= 0 && Under(Model.BoneAt(Numbers[s][0].Split(' ')[0]), classic))
                {
                    a.Hand = classic;
                    a.Fore = bones[classic].Parent;
                    for (int f = 0; f < 5; f++)
                        a.Fingers[f] = Numbers[s][f].Split(' ').Select(n => Model.BoneAt(n)).Where(i => i >= 0 && Under(i, classic)).ToArray();
                    if (a.Count == 5)
                        continue;
                    var known = a.Fingers;
                    if (!ByShape(a))
                        a.Fingers = known;
                    continue;
                }
                var fingers = Enumerable.Range(0, 5).Select(i => new List<int>()).ToArray();
                for (int i = 0; i < bones.Count; i++)
                {
                    var name = Regex.Replace(bones[i].Name.Trim(), @"^.*[.:](?=.)", "").Trim();
                    var side = Side.Match(name);
                    if (!side.Success || (side.Groups[1].Success || side.Groups[3].Success ? 0 : 1) != s)
                        continue;
                    var what = What.Match(name);
                    if (!what.Success)
                        continue;
                    if (what.Groups[2].Success)
                    {
                        int f = what.Groups[2].Value[0] - '0';
                        if (f < 5)
                            fingers[f].Add(i);
                        continue;
                    }
                    switch (what.Groups[1].Value.ToLowerInvariant().Replace("_", ""))
                    {
                        case "hand": case "wrist": if (a.Hand < 0) a.Hand = i; break;
                        case "forearm": a.Fore = i; break;
                        case "elbow": if (a.Fore < 0) a.Fore = i; break;
                        case "thumb": fingers[0].Add(i); break;
                        case "index": fingers[1].Add(i); break;
                        case "mid": case "middle": fingers[2].Add(i); break;
                        case "ring": fingers[3].Add(i); break;
                        case "pinky": case "pinkie": case "little": fingers[4].Add(i); break;
                    }
                }
                if (a.Hand < 0)
                    a.Hand = classic;
                if (a.Hand < 0)
                    continue;
                if (a.Fore < 0 || !Under(a.Hand, a.Fore))
                    a.Fore = bones[a.Hand].Parent;
                for (int f = 0; f < 5; f++) // from the knuckle to the tip
                    a.Fingers[f] = fingers[f].Where(i => Under(i, a.Hand)).OrderBy(Deep).Take(3).ToArray();
                if (a.Count < 4)
                {
                    var known = a.Fingers;
                    if (!ByShape(a))
                        a.Fingers = known;
                }
            }
        }

        // fingers whose names say nothing: five lines of bones that start at the hand. The thumb's is the one that starts nearest the
        // wrist, and the others go from it to the little one's
        bool ByShape(Arm a)
        {
            double Far(int i, int j) => Size(Less(At(Rest[i]), At(Rest[j])));
            var lines = new List<int[]>();
            for (int i = 0; i < Model.Bones.Count; i++)
                if (Model.Bones[i].Parent == a.Hand)
                {
                    var line = new List<int> { i };
                    for (int next; line.Count < 4 && (next = Enumerable.Range(0, Model.Bones.Count).Where(b => Model.Bones[b].Parent == line[line.Count - 1]).OrderBy(b => Far(b, line[line.Count - 1])).DefaultIfEmpty(-1).First()) >= 0;)
                        line.Add(next);
                    if (line.Count > 1)
                        lines.Add(line.Take(3).ToArray());
                }
            if (lines.Count != 5)
                return false; // (a bone of the weapon may hang from a finger: the next joint is nearer)
            var thumb = lines.OrderBy(l => Far(l[0], a.Hand)).First();
            a.Fingers = new[] { thumb }.Concat(lines.Where(l => l != thumb).OrderBy(l => Far(l[0], thumb[0]))).ToArray();
            return true;
        }

        // a few moments of its animations, for how it moves
        IEnumerable<float[][]> Moments()
        {
            int all = Model.Sequences.Sum(s => s.Frames), step = Math.Max(1, all / 150), at = 0;
            for (int s = 0; s < Model.Sequences.Count; s++)
                for (int f = 0; f < Model.Sequences[s].Frames; f++)
                    if (at++ % step == 0)
                        yield return Model.World(Model.Pose(s, f), StudioModel.At(0, 0, 0));
        }

        void FindAxes()
        {
            var bends = new Dictionary<int, double[]>(); // each joint's, as its bone has it
            var along = new Dictionary<int, double[]>();
            var length = new Dictionary<int, double>();
            foreach (var a in Arms.Where(x => x.Hand >= 0))
                foreach (var f in a.Fingers)
                    for (int k = 0; k < f.Length; k++)
                    {
                        bends[f[k]] = new double[3];
                        var d = k + 1 < f.Length ? Back(Rest[f[k]], At(Rest[f[k + 1]])) : k > 0 ? along[f[k - 1]] : Back(Rest[f[k]], At(Rest[f[k]]), At(Rest[a.Hand]));
                        length[f[k]] = k + 1 < f.Length ? Size(d) : 0;
                        along[f[k]] = Unit(d);
                    }
            foreach (var w in Moments().Concat(new[] { Rest }))
                foreach (var f in Arms.Where(x => x.Hand >= 0).SelectMany(x => x.Fingers))
                    for (int k = 0; k + 1 < f.Length; k++)
                    {
                        var bend = Cross(Turn(w[f[k]], along[f[k]]), Turn(w[f[k + 1]], along[f[k + 1]]));
                        Add(bends[f[k]], TurnBack(w[f[k]], bend));
                        if (k + 2 == f.Length)
                            Add(bends[f[k + 1]], TurnBack(w[f[k + 1]], bend));
                    }
            foreach (var a in Arms.Where(x => x.Hand >= 0 && x.OfHand == null))
            {
                var hand = Rest[a.Hand];
                var knuckles = a.Fingers.Select(f => f.Length > 0 ? Back(hand, At(Rest[f[0]])) : null).ToArray();
                var far = knuckles.Skip(1).Where(k => k != null).ToList();
                var middle = new double[3];
                foreach (var k in far)
                    Add(middle, k, 1.0 / far.Count);
                var bend = new double[3]; // the fingers', as the hand has it
                foreach (var f in a.Fingers.Skip(1).Where(f => f.Length > 1))
                    Add(bend, TurnBack(hand, Turn(Rest[f[0]], bends[f[0]])));
                var across = far.Count > 1 ? Less(far[0], far[far.Count - 1]) : Dot(bend, knuckles[0]) < 0 ? Times(bend, -1) : bend; // (one finger for all: the thumb is on the index's side)
                a.OfHand = Straight(middle, across, Size(middle));
                a.Turns = Dot(bend, a.OfHand.Across) > 0;
                a.OfFingers = a.Fingers.Select(f => f.Select(i =>
                    Straight(along[i], Size(bends[i]) > 1e-3 ? bends[i] : Times(TurnBack(Rest[i], Turn(hand, a.OfHand.Across)), a.Turns ? 1 : -1), length[i])).ToArray()).ToArray();
                for (int f = 0; f < 5; f++)
                    a.Knuckles[f] = knuckles[f] == null ? null : a.OfHand.In(knuckles[f]);
            }
        }

        static Axes Straight(double[] along, double[] across, double length)
        {
            var x = Unit(along);
            var z = Less(across, Times(x, Dot(across, x)));
            if (Size(z) < 1e-6)
                z = Cross(x, Math.Abs(x[0]) < 0.8 ? new double[] { 1, 0, 0 } : new double[] { 0, 1, 0 });
            z = Unit(z);
            return new Axes { Along = x, Across = z, Third = Cross(z, x), Length = length };
        }

        void FindParts()
        {
            for (int s = 0; s < 2; s++)
            {
                var a = Arms[s];
                if (a.Hand < 0)
                    continue;
                Part[a.Fore] = s * 100;
                Part[a.Hand] = s * 100 + 1;
                for (int f = 0; f < 5; f++)
                    for (int k = 0; k < a.Fingers[f].Length; k++)
                        Part[a.Fingers[f][k]] = s * 100 + 10 * (f + 1) + k;
            }
            var own = Part.ToArray();
            for (int i = 0; i < Part.Length; i++)
                for (int p = Model.Bones[i].Parent; Part[i] < 0 && p >= 0; p = Model.Bones[p].Parent)
                    Part[i] = own[p];
            // (the bones the forearm twists with may hang from the arm above it)
            for (int i = 0; i < Part.Length; i++)
                if (Part[i] < 0)
                {
                    var side = Side.Match(Model.Bones[i].Name);
                    if (side.Success && Regex.IsMatch(Model.Bones[i].Name, @"twist|elbow|upper_?arm|forearm", RegexOptions.IgnoreCase))
                    {
                        int s = side.Groups[1].Success || side.Groups[3].Success ? 0 : 1;
                        if (Arms[s].Hand >= 0)
                            Part[i] = s * 100;
                    }
                }
        }

        // the forearm's axes in a moment: from the wrist, away from the hand; across, as the hand is
        public (double[] Wrist, Axes Axes) Forearm(int arm, float[][] world)
        {
            var a = Arms[arm];
            var wrist = At(world[a.Hand]);
            return (wrist, Straight(Less(At(world[a.Fore]), wrist), Turn(world[a.Hand], a.OfHand.Across), 0));
        }

        // how big this one's hand is, for another's
        public static double Bigger(Arm to, Arm from)
        {
            var r = new List<double> { to.OfHand.Length / from.OfHand.Length };
            for (int f = 0; f < 5; f++)
                for (int k = 0; k < Math.Min(to.Fingers[f].Length, from.Fingers[f].Length); k++)
                    if (to.OfFingers[f][k].Length > 0 && from.OfFingers[f][k].Length > 0)
                        r.Add(to.OfFingers[f][k].Length / from.OfFingers[f][k].Length);
            r.Sort();
            return r[r.Count / 2];
        }

        // ---- the sums
        public static double Dot(double[] a, double[] b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        public static double[] Cross(double[] a, double[] b) => new[] { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
        public static double Size(double[] a) => Math.Sqrt(Dot(a, a));
        public static double[] Unit(double[] a) { double n = Size(a); return n < 1e-9 ? new double[] { 1, 0, 0 } : new[] { a[0] / n, a[1] / n, a[2] / n }; }
        public static double[] Times(double[] a, double k) => new[] { a[0] * k, a[1] * k, a[2] * k };
        public static double[] Less(double[] a, double[] b) => new[] { a[0] - b[0], a[1] - b[1], a[2] - b[2] };
        public static double[] More(double[] a, double[] b) => new[] { a[0] + b[0], a[1] + b[1], a[2] + b[2] };
        static void Add(double[] to, double[] a, double k = 1) { for (int i = 0; i < 3; i++) to[i] += a[i] * k; }
        public static double[] At(float[] m) => new double[] { m[3], m[7], m[11] };
        public static double[] Turn(float[] m, double[] v) => new[] { m[0] * v[0] + m[1] * v[1] + m[2] * v[2], m[4] * v[0] + m[5] * v[1] + m[6] * v[2], m[8] * v[0] + m[9] * v[1] + m[10] * v[2] };
        public static double[] TurnBack(float[] m, double[] v) => new[] { m[0] * v[0] + m[4] * v[1] + m[8] * v[2], m[1] * v[0] + m[5] * v[1] + m[9] * v[2], m[2] * v[0] + m[6] * v[1] + m[10] * v[2] };
        public static double[] Put(float[] m, double[] v) => More(Turn(m, v), At(m));
        public static double[] Back(float[] m, double[] p) => TurnBack(m, Less(p, At(m)));
        static double[] Back(float[] m, double[] p, double[] from) => TurnBack(m, Less(p, from));
    }
}
