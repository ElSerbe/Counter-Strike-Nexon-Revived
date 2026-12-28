// Where a mod's character wears the game's accessories ("places" of a character in mod.json, accessory_places.inl): the 3D view of
// the mod editor puts one of the game's on it, a hat, a bag, an armband..., and it's moved until it fits. The game has 25 places in
// models/costume/costume_class.csv, with a row for each of its characters: a bone, how far from it, a tilt and a size; costume.csv
// says which place each accessory uses. Here they go together in five: what's right for one hat is about right for all.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace CsnzLauncher
{
    sealed partial class ModScene
    {
        public static readonly (string Key, string Text, string Try)[] Spots =
        {
            ("", "Only the character", ""), ("head", "On the head", "pumpkin_head"), ("face", "On the face", "idol_face"), ("back", "On the back", "angel_back"), ("hips", "On the hips", "cat_pelvis"),
            ("arm", "On the left arm", "arm_armband"), ("hands", "Its hands in first person", ""),
        };
        static readonly int[] SpotOf = { 1, 3, 4, 2, 1, 1, 1, 5, 2, 4, 2, 2, 1, 2, 2, 2, 4, 1, 2, 2, 1, 1, 3, 1, 2 }; // of each of the 25 (as ApGroup)

        public string Spot = "", Try = "", Bone = "", Class = ""; // the place, the accessory on it, the character's bone, who it plays as
        public double[] Move = new double[3], Lean = new double[3]; // forward, right, up; back, to the right, turned to the left
        public double Size = 1;
        public StudioModel Worn;
        public string UsualBone = "";
        public List<string> Tries = new List<string>();
        double[] spotMove = new double[3];
        double spotTurn, spotScale = 1;
        public bool OnSpot => Group == "characters" && Spot.Length > 0 && !InHands;
        string TryFile => "models/costume/" + (Try.Length > 0 ? Try : Spots.First(s => s.Key == Spot).Try) + ".mdl";

        static string[][] Table(string name) =>
            Encoding.GetEncoding(28591).GetString(ModModelFiles.Bytes(null, name) ?? new byte[0]).Split('\n').Select(l => l.Trim().Split(',')).ToArray();

        void LoadSpot(string game)
        {
            Follows = ByGame = false;
            int spot = Array.FindIndex(Spots, s => s.Key == Spot);
            if (Try.Length == 0)
                Try = Spots[spot].Try;
            int Place(string[] row) => row.Length >= 7 && int.TryParse(row[4], out int n) && n >= 0 && n < SpotOf.Length ? n : -1;
            var worn = Table(Costumes).Where(r => Place(r) >= 0 && SpotOf[Place(r)] == spot).ToList();
            Tries = worn.Select(r => r[1]).Distinct(StringComparer.OrdinalIgnoreCase).OrderBy(r => r, StringComparer.OrdinalIgnoreCase).ToList();
            var one = worn.FirstOrDefault(r => r[1].Equals(Try, StringComparison.OrdinalIgnoreCase));
            var rows = Table(Places);
            var who = rows.FirstOrDefault(r => r.Length > 2 && r[1].Equals(Class, StringComparison.OrdinalIgnoreCase)) ?? rows.FirstOrDefault(r => r[0] == CtModel.ToString());
            int place = one == null ? Array.IndexOf(SpotOf, spot) : Place(one);
            if (who == null || who.Length < 8 + 6 * place)
                return;
            double V(int k) => double.TryParse(who[2 + 6 * place + k], NumberStyles.Float, CultureInfo.InvariantCulture, out double v) ? v : 0;
            UsualBone = who[2 + 6 * place];
            spotMove = new[] { V(1), V(2), V(3) };
            spotTurn = V(4);
            spotScale = V(5) > 0 && V(5) <= 2 ? V(5) : 1; // (the giant ones of six characters aren't for the mods': accessory_places.inl)
            Worn = one == null ? null : ModModelFiles.Load(game, null, TryFile);
        }

        public int SpotBone => Player == null ? -1 : Player.BoneAt(Bone.Length > 0 ? Bone : UsualBone);

        // where the game would put it: from the bone x is up, y forward, z to the left
        float[] Usual(float[][] person)
        {
            float c = (float)Math.Cos(spotTurn), s = (float)Math.Sin(spotTurn), k = (float)spotScale;
            return StudioModel.Join(person[SpotBone], new[] { c * k, -s * k, 0, (float)spotMove[1], s * k, c * k, 0, (float)spotMove[0], 0, 0, k, (float)spotMove[2] });
        }

        // the character's own, in those axes (ApMatrix)
        float[] Moved()
        {
            double a = Lean[2] * Math.PI / 180, b = Lean[0] * Math.PI / 180, c = Lean[1] * Math.PI / 180;
            double[,] Of(double[,] m, double[,] n)
            {
                var r = new double[3, 3];
                for (int i = 0; i < 3; i++)
                    for (int k = 0; k < 3; k++)
                        r[i, k] = m[i, 0] * n[0, k] + m[i, 1] * n[1, k] + m[i, 2] * n[2, k];
                return r;
            }
            var t = Of(Of(new[,] { { Math.Cos(a), -Math.Sin(a), 0 }, { Math.Sin(a), Math.Cos(a), 0 }, { 0, 0, 1 } }, new[,] { { Math.Cos(b), 0, -Math.Sin(b) }, { 0, 1, 0 }, { Math.Sin(b), 0, Math.Cos(b) } }),
                       new[,] { { 1, 0, 0 }, { 0, Math.Cos(c), -Math.Sin(c) }, { 0, Math.Sin(c), Math.Cos(c) } });
            var move = new[] { Move[0], -Move[1], Move[2] };
            int[] axis = { 2, 0, 1 };
            var o = new float[12];
            for (int i = 0; i < 3; i++)
            {
                for (int k = 0; k < 3; k++)
                    o[4 * i + k] = (float)(t[axis[i], axis[k]] * Size);
                o[4 * i + 3] = (float)(move[axis[i]] / spotScale); // (the game's size is only the accessory's)
            }
            return o;
        }

        void PutSpot(List<(StudioModel Model, float[][] World, float Alpha)> r, float[][] person, double seconds)
        {
            if (Worn == null || SpotBone < 0)
                return;
            var pose = Worn.Pose(0, FrameOf(Worn, 0, seconds));
            for (int i = 0; i < pose.Length; i++)
                if (Worn.Bones[i].Parent < 0)
                    pose[i] = StudioModel.At(0, 0, 0);
            r.Add((Worn, Worn.World(pose, StudioModel.Join(Usual(person), Moved())), 1));
        }

        // so far in the world, as forward, right and up of the accessory
        public double[] Along(double[] world, (string Name, int Sequence, int Move) a, double seconds)
        {
            var m = Usual(Player.World(Pose(a, seconds, false), StudioModel.At(0, 0, 0)));
            double By(int k) => (world[0] * m[k] + world[1] * m[4 + k] + world[2] * m[8 + k]) / spotScale;
            return new[] { By(1), -By(2), By(0) };
        }
    }

    sealed partial class ModView
    {
        readonly Panel fit = new Panel { Dock = DockStyle.Top, Height = 40, BackColor = Theme.Panel, Visible = false };
        readonly ComboBox bone = Choice(), worn = Choice();
        readonly Slider back, side;
        readonly Dictionary<string, string> tried = new Dictionary<string, string>(); // the accessory last seen in each place
        static readonly string[] SpotKeys = { "move", "turn", "scale", "bone" };

        string Spot => group == "characters" && chosenView > 0 && chosenView < ModScene.Spots.Length ? ModScene.Spots[chosenView].Key : "";

        void Fits()
        {
            bone.AccessibleName = Lang.T("Bone");
            worn.AccessibleName = Lang.T("Accessory to try");
            fit.Controls.AddRange(new Control[] { bone, worn });
            fit.Resize += (s, e) =>
            {
                int w = (fit.Width - 32) / 2;
                worn.Bounds = new Rectangle(12, 4, w, 28);
                bone.Bounds = new Rectangle(20 + w, 4, w, 28);
            };
            worn.SelectedIndexChanged += (s, e) =>
            {
                if (filling || worn.SelectedIndex < 0)
                    return;
                tried[Spot] = (string)worn.SelectedItem;
                Changed();
            };
            bone.SelectedIndexChanged += (s, e) =>
            {
                if (filling || scene?.OnSpot != true || bone.SelectedIndex < 0)
                    return;
                scene.Bone = bone.SelectedIndex == 0 ? "" : (string)bone.SelectedItem;
                WriteSpot(true);
            };
        }

        // the settings of the place that's seen. The face goes with the head until it has its own
        void ReadSpot(ModScene s)
        {
            s.Spot = Spot;
            if (s.Spot.Length == 0)
                return;
            s.Class = Str("class");
            if (s.Class.Length == 0)
                s.Class = Str("team").StartsWith("t", StringComparison.OrdinalIgnoreCase) ? "terror" : "gign"; // (the first of ModItems' bodies)
            s.Try = tried.TryGetValue(s.Spot, out var t) ? t : "";
            var from = s.Spot == "face" && Of("places", "face") == null ? "head" : s.Spot;
            double[] Three(string key) => Of("places", from, key) is List<object> l && l.Count == 3 && l.All(v => Number(v) != null) ? l.Select(v => Number(v).Value).ToArray() : new double[3];
            s.Move = Three("move");
            s.Lean = Three("turn");
            s.Size = Number(Of("places", from, "scale") ?? 1) is double size && size > 0 ? size : 1;
            s.Bone = from == s.Spot || s.Spot == "face" ? (Of("places", from, "bone") as string ?? "").Trim() : "";
        }

        void Lay()
        {
            bool on = scene?.OnSpot == true;
            fit.Visible = on;
            back.Visible = side.Visible = on;
            moves.Height = on ? 260 : 200;
            foreach (Control c in moves.Controls)
                if (c is FlatButton)
                    c.Top = on ? 220 : 160;
            if (!on)
                return;
            filling = true;
            worn.BeginUpdate();
            worn.Items.Clear();
            worn.Items.AddRange(scene.Tries.ToArray());
            worn.SelectedIndex = scene.Tries.FindIndex(t => t.Equals(scene.Try, StringComparison.OrdinalIgnoreCase));
            worn.EndUpdate();
            bone.BeginUpdate();
            bone.Items.Clear();
            bone.Items.Add(Lang.F("Its usual bone: {0}", scene.UsualBone));
            bone.Items.AddRange(scene.Player.Bones.Select(b => (object)b.Name).ToArray());
            bone.SelectedIndex = scene.Bone.Length == 0 ? 0 : scene.Player.BoneAt(scene.Bone) + 1;
            bone.EndUpdate();
            bone.Enabled = scene.Spot != "face"; // (the head's)
            filling = false;
        }

        string SpotNote() =>
            scene.SpotBone < 0 ? Lang.F("Your character has no bone called {0}: choose another.", scene.Bone.Length > 0 ? scene.Bone : scene.UsualBone) :
            scene.Worn == null ? Lang.F("{0} isn't in your game: choose another accessory.", scene.Try) :
            Lang.T("Here your character wears the game's accessories. Move this one until it fits: all of that place move the same. Right button: move it. Wheel: nearer or farther.");

        void SpotSliders()
        {
            ahead.Value = scene.Move[0];
            right.Value = scene.Move[1];
            up.Value = scene.Move[2];
            back.Value = scene.Lean[0];
            side.Value = scene.Lean[1];
            turn.Value = scene.Lean[2];
            size.Value = scene.Size;
        }

        void WriteSpot(bool done)
        {
            object[] P(string key) => path.Concat(new object[] { "places", scene.Spot, key }).ToArray();
            scene.Move = new[] { ahead.Value, right.Value, up.Value };
            scene.Lean = new[] { back.Value, side.Value, turn.Value };
            scene.Size = size.Value;
            string Three(double[] v) => "[" + string.Join(", ", v.Select(Json)) + "]";
            void Put(string key, bool usual, string json)
            {
                if (!usual || Of("places", scene.Spot, key) != null)
                    set(usual ? null : json, P(key));
            }
            // (the face's own, once it's moved, even where the head has none)
            Put("move", scene.Spot != "face" && scene.Move.All(v => v == 0), Three(scene.Move));
            Put("turn", scene.Lean.All(v => v == 0), Three(scene.Lean));
            Put("scale", scene.Size == 1, Json(scene.Size));
            Put("bone", scene.Bone.Length == 0 || scene.Spot == "face", MiniJson.Serialize(scene.Bone));
            Tell();
            Tick();
            if (done)
                settled();
        }

        // from the editor's button
        public void ShowPlaces(int place = 1, bool other = false)
        {
            if (group == "characters" && (other || chosenView == 0))
                where.SelectedIndex = Math.Max(1, place);
        }
        public int Place => chosenView;
    }
}
