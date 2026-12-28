// The 3D view of the mod editor (ModEditor.cs): how a weapon looks in one's own hands, in somebody else's and on the ground, a
// character, and an accessory or a pet on an ordinary counter-terrorist, with their animations; and where the accessory goes, moved
// with the mouse. The mod's models come from its folder, the game's (the counter-terrorist's too) from the player's own game.
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace CsnzLauncher
{
    // the models by their name in the game (models/v_ak47.mdl), the mod's own first
    static class ModModelFiles
    {
        static readonly ConcurrentDictionary<string, byte[]> game = new ConcurrentDictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase); // null: it doesn't have it
        static readonly object one = new object();
        static readonly string[] Parts = { "", "T", "01", "02", "03" };
        static string With(string name, string part) => Regex.Replace(name, @"\.mdl$", part + ".mdl", RegexOptions.IgnoreCase);

        public static string Own(Mods.Mod mod, string name)
        {
            if (mod == null || name.Length == 0 || name.IndexOfAny(Path.GetInvalidPathChars()) >= 0 || name.Contains("..") || name.Contains(":"))
                return null;
            var file = Path.Combine(mod.Folder, name.Replace('/', '\\').TrimStart('\\'));
            return File.Exists(file) ? file : null;
        }

        // the game's, all of them at once: each time the archives are opened takes about a second
        public static void Fetch(string folder, Mods.Mod mod, IEnumerable<string> names)
        {
            lock (one)
            {
                var ask = names.Where(n => Regex.IsMatch(n, @"\A[\w \-./()+&'#]{1,150}\.(mdl|csv|bmp)\z", RegexOptions.IgnoreCase) && !n.Contains("..") && Own(mod, n) == null && mod?.Bodies.ContainsKey(n) != true)
                    .SelectMany(n => n.EndsWith(".mdl", StringComparison.OrdinalIgnoreCase) ? Parts.Select(p => With(n, p)) : new[] { n }).Distinct(StringComparer.OrdinalIgnoreCase).Where(n => !game.ContainsKey(n)).ToList();
                if (ask.Count == 0)
                    return;
                var temp = Path.Combine(Path.GetTempPath(), "csnz_view_" + Guid.NewGuid().ToString("N").Substring(0, 8));
                try
                {
                    StudioSamples.Extract(folder, temp, ask);
                    foreach (var n in ask)
                    {
                        var file = Path.Combine(temp, n);
                        game[n] = File.Exists(file) ? File.ReadAllBytes(file) : null;
                    }
                }
                finally { try { Directory.Delete(temp, true); } catch { } }
            }
        }

        public static byte[] Bytes(Mods.Mod mod, string name)
        {
            if (mod != null && mod.Bodies.TryGetValue(name, out var made))
                return (byte[])made.Clone();
            var own = Own(mod, name);
            return own != null ? File.ReadAllBytes(own) : game.TryGetValue(name, out var b) ? b : null;
        }

        public static StudioModel Load(string folder, Mods.Mod mod, string name, int body = 0)
        {
            var b = Bytes(mod, name);
            return b == null ? null : Whole(folder, mod, new StudioModel(b, part => Bytes(mod, With(name, part)), body));
        }

        public static StudioModel Whole(string folder, Mods.Mod mod, StudioModel m)
        {
            Fetch(folder, mod, m.Textures.Where(t => t.Apart).Select(t => "models/texture/" + t.Name));
            m.Fill(n => Bytes(mod, n));
            return m;
        }

        public static byte[] Textures(Mods.Mod mod, string name) => Bytes(mod, With(name, "T"));
    }

    // what's seen of a weapon, a character, an accessory or a pet: which models, how they're posed and from where
    sealed partial class ModScene
    {
        public const string Ct = "models/player/gign/gign.mdl", Costumes = "models/costume/costume.csv", Places = "models/costume/costume_class.csv";
        const int CtModel = 6; // (its row in Places)

        public string Group = "", Name = "";
        public int View;           // weapons: 0 one's own hands, 1 somebody's, 2 the ground
        public string Carrier = "ak47", Place = "head", Idle = "";
        public string[] Files = { "", "", "" }; // a weapon's in first person, in others' hands, on the ground; the others' only the first
        public double[] Offset;    // null: none of its own
        public double Yaw, Scale = 1;
        public bool Native = true; // an accessory of the game's: the game puts it on

        public StudioModel Main, Player, Gun;
        public bool Follows, ByGame; // an accessory made on the player's bones; one the game places
        public bool Made;            // the model was made from the first person's
        double byGameTurn, byGameScale = 1;
        double[] byGameMove = new double[3];
        string byGameBone;

        public static readonly string[] Moves = { "Standing", "Walking", "Running", "Crouching", "Shooting", "Reloading" };
        // how each is held: the end of the names of the player's animations
        static readonly Dictionary<string, string> Holds = new Dictionary<string, string>
        {
            { "ak47", "ak47" }, { "galil", "ak47" }, { "m4a1", "rifle" }, { "awp", "rifle" }, { "scout", "rifle" }, { "sg550", "rifle" }, { "aug", "carbine" }, { "famas", "carbine" }, { "ump45", "carbine" }, { "p90", "carbine" },
            { "mp5", "mp5" }, { "mp5navy", "mp5" }, { "sg552", "mp5" }, { "g3sg1", "mp5" }, { "m3", "shotgun" }, { "xm1014", "m249" }, { "m249", "m249" }, { "elite", "dualpistols_1" }, { "knife", "knife" }, { "", "knife" },
            { "hegrenade", "grenade" }, { "grenade", "grenade" }, { "c4", "c4" },
        };
        string Hold => Holds.TryGetValue(Carrier, out var h) ? h : Mods.GunCarriers.Contains(Carrier) ? "onehanded" : "rifle";

        public bool OnPlayer => Group == "weapons" && View == 1 || Group == "characters" && !InHands || Group == "accessories";
        
        public string Paint = ""; // a paint's picture
        public bool CanMove => Group == "accessories" || Group == "pets" || Worn != null && SpotBone >= 0;
        static string OfCarrier(string kind, string carrier) => "models/" + kind + "_" + (carrier == "mp5navy" ? "mp5" : carrier == "grenade" ? "hegrenade" : carrier == "" ? "knife" : carrier) + ".mdl";

        string File => Group == "weapons" ? Files[View].Length > 0 ? Files[View] : View == 0 ? OfCarrier("v", Carrier) : OfCarrier(View == 1 ? "p" : "w", Carrier) : Files[0];

        public IEnumerable<string> Needed(Mods.Mod mod)
        {
            var r = new List<string> { File };
            if (InHands)
                r.AddRange(new[] { HandSwap.From, HandGun, Mods.HandsOf(Woman) });
            else if (Swaps(mod))
                r.Add(HandSwap.From);
            if (Group == "weapons" && Files[0].Length > 0)
                r.Add(Files[0]);
            if (OnPlayer || Group == "pets")
                r.AddRange(new[] { Ct, OfCarrier("p", "ak47") });
            if (Group == "accessories" || OnSpot)
                r.AddRange(new[] { Costumes, Places });
            if (OnSpot)
                r.Add(TryFile);
            return r.Where(n => n.Length > 0);
        }

        // reads them. Not on the window's thread: it takes its time
        public void Load(string game, Mods.Mod mod)
        {
            ModModelFiles.Fetch(game, mod, Needed(mod));
            var file = File;
            if (file.Length == 0)
                throw new Exception(Lang.T("It has no model yet."));
            if (file.EndsWith(".spr", StringComparison.OrdinalIgnoreCase))
                throw new Exception(Lang.T("A sprite (.spr) can't be seen here, only models."));
            // a weapon of the mod's without the other models: the ones the game will use, made from the first person's (ModModels.cs)
            if (Group == "weapons" && View > 0 && Files[View].Length == 0 && Files[0].Length > 0 && ModModelFiles.Own(mod, Files[0]) != null)
            {
                bool gun = Carrier != "" && Carrier != "knife" && Carrier != "hegrenade" && Carrier != "grenade";
                try
                {
                    var g = new GunModel(ModModelFiles.Bytes(mod, Files[0]), ModModelFiles.Textures(mod, Files[0]), Mods.CarrierLength(Carrier));
                    var made = View == 1 ? g.Player(gun) : g.World(gun);
                    if (made != null)
                    {
                        Main = ModModelFiles.Whole(game, mod, new StudioModel(made, null));
                        Made = true;
                    }
                }
                catch { } // (then the carrier's, as the game does)
            }
            if (Swaps(mod))
                LoadHeld(game, mod);
            if (Main == null)
                Main = ModModelFiles.Load(game, mod, file) ?? throw new Exception(Lang.F("{0} isn't in the mod nor in the game.", file));
            if (Paint.Length > 0 && ModModelFiles.Own(mod, Paint) is string picture)
                Main.Paint(Mods.PaintPicture(picture));
            if (InHands)
            {
                LoadHands(game, mod);
                return;
            }
            if (OnPlayer || Group == "pets")
            {
                Player = Group == "characters" ? Main : ModModelFiles.Load(game, null, Ct);
                Gun = Group == "weapons" ? Main : ModModelFiles.Load(game, null, OfCarrier("p", "ak47"));
                if (Player == null)
                    throw new Exception(Lang.F("{0} isn't in the mod nor in the game.", Ct));
            }
            if (OnSpot)
                LoadSpot(game);
            if (Group != "accessories")
                return;
            Follows = Offset == null && Main.Bones.Any(b => b.Name.StartsWith("Bip01", StringComparison.OrdinalIgnoreCase));
            if (Native && file.StartsWith("models/costume/", StringComparison.OrdinalIgnoreCase))
                OfGame(Path.GetFileNameWithoutExtension(file));
        }

        // ---- the hands in first person: a mod's weapon in those of whoever carries it (HandSwap.cs), and a character's own (HandBake.cs)
        const string HandGun = "models/v_m4a1.mdl";
        public bool Woman, OwnHands;
        public string HandPicture = "", Note = "";
        public bool InHands => Group == "characters" && Spot == "hands";
        public bool FirstPerson => Group == "weapons" && View == 0 || InHands;
        bool Swaps(Mods.Mod mod) => Group == "weapons" && View == 0 && !OwnHands && ModModelFiles.Own(mod, File) != null;
        public string HandsKey(Mods.Mod mod) => FirstPerson ? Woman + "|" + OwnHands + "|" + HandPicture + (ModModelFiles.Own(mod, HandPicture) is string f ? System.IO.File.GetLastWriteTimeUtc(f).Ticks.ToString() : "") + "|" : "";

        void LoadHeld(string game, Mods.Mod mod)
        {
            try
            {
                var own = ModModelFiles.Load(game, mod, File);
                var r = HandSwap.Make(own, new HandSwap.Donor(ModModelFiles.Load(game, null, HandSwap.From)));
                if (r.Model == null)
                {
                    Main = own;
                    return;
                }
                Main = ModModelFiles.Whole(game, mod, new StudioModel(r.Model, part => part == "T" && r.Textures != null ? r.Textures : ModModelFiles.Bytes(mod, Regex.Replace(File, @"\.mdl$", part + ".mdl", RegexOptions.IgnoreCase))));
                Note = "With the hands of whoever carries it.";
            }
            catch { } // (as its file is)
        }

        void LoadHands(string game, Mods.Mod mod)
        {
            Bitmap picture = null;
            Note = "The game's hands: chosen so.";
            if (!Mods.GameHands(HandPicture))
            {
                var own = ModModelFiles.Own(mod, HandPicture);
                picture = own != null ? Mods.PaintPicture(own) : Mods.MadeHands(game, Main, new HandSwap.Donor(ModModelFiles.Load(game, null, HandSwap.From)), Woman);
                Note = own != null ? "Its hands with a weapon, with the picture of the mod." : picture != null ? "Its hands with a weapon, made from its model." : "The game's hands: the arms of its model can't be told apart.";
            }
            Main = ModModelFiles.Load(game, null, HandGun, Woman ? 1 : 0) ?? throw new Exception(Lang.F("{0} isn't in the mod nor in the game.", HandGun));
            if (picture == null)
                return;
            using (picture)
                HandBake.PutOn(Main, picture, Woman);
        }

        // where the game wears one of its own: costume.csv says which of the places of the character, costume_class.csv has them:
        // a bone, and from it forward, up, side, turn and size
        void OfGame(string costume)
        {
            string[] Lines(string name) => Encoding.GetEncoding(28591).GetString(ModModelFiles.Bytes(null, name) ?? new byte[0]).Split('\n').Select(l => l.Trim()).ToArray();
            var row = Lines(Costumes).Select(l => l.Split(',')).FirstOrDefault(l => l.Length >= 7 && l[1].Equals(costume, StringComparison.OrdinalIgnoreCase));
            var place = Lines(Places).Select(l => l.Split(',')).FirstOrDefault(l => l[0] == CtModel.ToString());
            if (row == null || place == null || !int.TryParse(row[4], out int n) || n < 0 || place.Length < 2 + 6 * n + 6)
                return;
            double V(int k) => double.TryParse(place[2 + 6 * n + k], NumberStyles.Float, CultureInfo.InvariantCulture, out double v) ? v : 0;
            byGameBone = place[2 + 6 * n];
            byGameMove = new[] { V(1), V(2), V(3) };
            byGameTurn = V(4);
            byGameScale = V(5) > 0 ? V(5) : 1;
            ByGame = Player.BoneAt(byGameBone) >= 0;
            if (!ByGame)
                return;
            // the same place in the mod's own way, for when it's moved: their first bone may be
            // away from their middle
            var bone = Player.World(Standing(), StudioModel.At(0, 0, 0))[Player.BoneAt(byGameBone)];
            var there = StudioModel.Join(bone, FromBone());
            var rest = StudioModel.Join(StudioModel.At(0, 0, 0, 0, byGameScale), Main.Pose(0, 0)[0]);
            Offset = new[] { Math.Round(there[3] - rest[3], 1), Math.Round(-(there[7] - rest[7]), 1), Math.Round(there[11] - rest[11], 1) };
            Yaw = 0;
            Scale = byGameScale;
        }

        float[][] Standing()
        {
            var a = Animations()[0];
            return Pose(a, 0, false);
        }

        // (the bone's axes: x along it, y ahead, z to the side)
        float[] FromBone()
        {
            float c = (float)Math.Cos(byGameTurn), s = (float)Math.Sin(byGameTurn), k = (float)byGameScale;
            return new[] { c * k, -s * k, 0, (float)byGameMove[1], s * k, c * k, 0, (float)byGameMove[0], 0, 0, k, (float)byGameMove[2] };
        }

        public double[] Where => Offset ?? (Group == "pets" ? new double[3] : Place == "back" ? new double[] { -8, 0, 10 } : Place == "body" ? new double[3] : new double[] { 0, 0, 26 });

        // the animations there are to choose from: the player's moves, then all of the model's
        public List<(string Name, int Sequence, int Move)> Animations()
        {
            var r = new List<(string, int, int)>();
            var of = OnPlayer ? Player : Main;
            if (OnPlayer)
                for (int i = 0; i < Moves.Length; i++)
                    r.Add((Lang.T(Moves[i]), -1, i));
            if (Group != "weapons" || View != 1)
                for (int i = 0; i < of.Sequences.Count; i++)
                    r.Add((of.Sequences[i].Name.Any(c => c < ' ' || c > '~') ? "#" + i : of.Sequences[i].Name, i, -1));
            return r;
        }

        public int FirstAnimation(List<(string Name, int Sequence, int Move)> all)
        {
            if (OnPlayer)
                return 0;
            int at = Idle.Length > 0 ? all.FindIndex(a => a.Name.Equals(Idle, StringComparison.OrdinalIgnoreCase)) : -1;
            return Math.Max(0, at >= 0 ? at : all.FindIndex(a => a.Name.IndexOf("idle", StringComparison.OrdinalIgnoreCase) >= 0));
        }

        int Body(int move)
        {
            string hold = Hold, how = move == 3 ? "crouch_aim_" : move == 4 ? "ref_shoot_" : move == 5 ? "ref_reload_" : "ref_aim_";
            foreach (var name in new[] { how + hold, "ref_aim_" + hold, how + "ak47", "ref_aim_ak47" })
                if (Player.Find(name) >= 0)
                    return Player.Find(name);
            return 0;
        }
        int Legs(int move)
        {
            int s = Player.Find(move == 1 ? "walk" : move == 2 ? "run" : move == 3 ? "crouch_idle" : "idle1");
            return s >= 0 ? s : 0;
        }

        public StudioModel.Sequence Playing((string Name, int Sequence, int Move) a)
        {
            var of = OnPlayer ? Player : Main;
            int s = a.Move < 0 ? a.Sequence : a.Move == 1 || a.Move == 2 ? Legs(a.Move) : Body(a.Move);
            return s >= 0 && s < of.Sequences.Count ? of.Sequences[s] : null;
        }

        static float FrameOf(StudioModel m, int s, double seconds)
        {
            if (s < 0 || s >= m.Sequences.Count)
                return 0;
            var q = m.Sequences[s];
            double length = Math.Max(1, q.Frames - 1);
            return (float)(q.Loops ? seconds * q.Fps % length : Math.Min(seconds * q.Fps, length));
        }

        // the player's
        float[][] Pose((string Name, int Sequence, int Move) a, double seconds, bool still)
        {
            // (the ones that aim, shoot and reload are only from the waist up)
            bool own = a.Move < 0 && !still, half = own && Regex.IsMatch(a.Name, @"\A(ref|crouch)_(aim|shoot|reload)", RegexOptions.IgnoreCase);
            if (own && !half)
                return Player.Pose(a.Sequence, FrameOf(Player, a.Sequence, seconds));
            int move = half ? a.Name[0] == 'c' || a.Name[0] == 'C' ? 3 : 0 : Math.Max(0, a.Move), body = half ? a.Sequence : Body(move), legs = Legs(move);
            var pose = Player.Pose(body, FrameOf(Player, body, seconds));
            // below the waist, the legs' animation, as the game does
            var lower = Player.Pose(legs, FrameOf(Player, legs, seconds));
            int spine = Player.BoneAt("Bip01 Spine");
            var above = new bool[pose.Length];
            for (int i = 0; i < pose.Length; i++)
            {
                int p = Player.Bones[i].Parent;
                above[i] = i == spine || p >= 0 && above[p];
                if (!above[i] && spine >= 0)
                    pose[i] = lower[i];
            }
            return pose;
        }

        // the models where they go, at this moment (seconds) of the animation
        public List<(StudioModel Model, float[][] World, float Alpha)> Put((string Name, int Sequence, int Move) a, double seconds)
        {
            var r = new List<(StudioModel, float[][], float)>();
            float Frame(StudioModel m, int s) => FrameOf(m, s, seconds);
            var middle = StudioModel.At(0, 0, 0);
            float[][] person = null;
            if (Player != null)
            {
                person = Player.World(Pose(a, seconds, Group == "pets"), middle);
                r.Add((Player, person, 1));
                PutSpot(r, person, seconds);
                if (Gun != null && (a.Move >= 0 || Group == "pets"))
                    r.Add((Gun, Gun.World(Gun.Pose(0, Frame(Gun, 0)), middle, Player, person), 1));
            }
            if (Group == "weapons" && View != 1 || InHands)
                r.Add((Main, Main.World(Main.Pose(a.Sequence, Frame(Main, a.Sequence)), middle), 1));
            else if (Group == "pets")
            {
                var w = Where; // (at its owner's side, its feet on the ground)
                r.Add((Main, Main.World(Main.Pose(a.Sequence, Frame(Main, a.Sequence)), StudioModel.At(w[0], -45 - w[1], -36 + w[2], Yaw, Scale)), 1));
            }
            else if (Group == "accessories")
            {
                var pose = Main.Pose(0, Frame(Main, 0));
                float[][] world;
                if (ByGame)
                {
                    // its first bone is the player's
                    for (int i = 0; i < pose.Length; i++)
                        if (Main.Bones[i].Parent < 0)
                            pose[i] = StudioModel.At(0, 0, 0);
                    world = Main.World(pose, StudioModel.Join(person[Player.BoneAt(byGameBone)], FromBone()));
                }
                else if (Follows)
                    world = Main.World(pose, middle, Player, person);
                else
                {
                    var w = Where;
                    world = Main.World(pose, StudioModel.At(w[0], -w[1], w[2] - (a.Move == 3 && w[2] > 15 ? 10 : 0), Yaw, Scale));
                }
                r.Add((Main, world, 1));
            }
            return r;
        }
    }

    sealed partial class ModView : Form
    {
        readonly string game;
        readonly Mods.Mod mod;
        readonly Func<object[], object> value;      // a setting of the mod
        readonly Action<string, object[]> set;      // changes it (null: takes it out)
        readonly Action settled;                    // the editor's boxes can show it now
        readonly GlView view = new GlView { Dock = DockStyle.Fill };
        readonly Panel bar = new Panel { Dock = DockStyle.Top, Height = 48, BackColor = Theme.Panel }, moves = new Panel { Dock = DockStyle.Bottom, Height = 200, BackColor = Theme.Panel, Visible = false };
        readonly Label note = new Label { Dock = DockStyle.Bottom, Height = 46, ForeColor = Theme.Muted, BackColor = Theme.Panel, Padding = new Padding(12, 4, 12, 4), TextAlign = ContentAlignment.MiddleLeft, UseMnemonic = false };
        readonly ComboBox where = Choice(), animation = Choice();
        readonly FlatButton play = new FlatButton { Font = Theme.Display(15) };
        readonly Slider ahead, right, up, turn, size;
        readonly Timer timer = new Timer { Interval = 16 };
        readonly Stopwatch clock = Stopwatch.StartNew();
        object[] path = new object[0];
        string group = "", asked;
        int token, chosenView;
        ModScene scene;
        List<(string Name, int Sequence, int Move)> all = new List<(string, int, int)>();
        double at, last, yaw = 200, pitch = 8, distance = 130;
        double[] centre = new double[3];
        bool playing = true, filling;
        Point from;

        static ComboBox Choice() => new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, BackColor = Theme.Field, ForeColor = Theme.Text, MaxDropDownItems = 24 };
        static readonly string[] Views = { "In first person", "In others' hands", "On the ground" };

        public ModView(string game, Mods.Mod mod, Func<object[], object> value, Action<string, object[]> set, Action settled)
        {
            this.game = game;
            this.mod = mod;
            this.value = value;
            this.set = set;
            this.settled = settled;
            Text = Lang.T("3D view") + ": " + mod.Name;
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            ClientSize = new Size(760, 720);
            MinimumSize = new Size(560, 480);
            StartPosition = FormStartPosition.Manual;
            ShowInTaskbar = false;
            KeyPreview = true;
            where.AccessibleName = Lang.T("3D view");
            animation.AccessibleName = Lang.T("Animation");
            where.SelectedIndexChanged += (s, e) =>
            {
                if (filling)
                    return;
                chosenView = where.SelectedIndex;
                Changed(true);
            };
            animation.SelectedIndexChanged += (s, e) => { at = 0; if (!filling) Tick(); };
            play.Click += (s, e) =>
            {
                playing = !playing;
                Buttons();
            };
            bar.Controls.AddRange(new Control[] { where, animation, play });
            bar.Resize += (s, e) => Arrange();

            Slider One(string name, double min, double max, double step, double normal, int row)
            {
                var one = new Slider { NameWidth = 240, Text = Lang.T(name), Min = min, Max = max, Step = step, Default = normal, Bounds = new Rectangle(12, 8 + 30 * row, 736, 28), Anchor = AnchorStyles.Left | AnchorStyles.Right | AnchorStyles.Top, BackColor = Theme.Panel, AccessibleName = Lang.T(name) };
                one.Moved += done => Write(done);
                moves.Controls.Add(one);
                return one;
            }
            moves.Width = 760;
            ahead = One("Forward", -60, 60, 0.5, 0, 0);
            right = One("To the right", -60, 60, 0.5, 0, 1);
            up = One("Up", -60, 80, 0.5, 0, 2);
            turn = One("Turned (degrees)", -180, 180, 1, 0, 3);
            size = One("Size", 0.1, 5, 0.05, 1, 4);
            back = One("Leaning back (degrees)", -180, 180, 1, 0, 5);
            side = One("Leaning to the right (degrees)", -180, 180, 1, 0, 6);
            back.Visible = side.Visible = false;
            Fits();
            int x = 12;
            foreach (var (text, y, p) in new[] { ("Front", 180.0, 5.0), ("Behind", 0.0, 5.0), ("Side", 90.0, 5.0), ("Above", 0.0, 80.0) })
            {
                var b = new FlatButton { Text = Lang.T(text), Font = Theme.Display(15), Bounds = new Rectangle(x, 160, 120, 32) };
                b.Click += (s, e) => { yaw = y; pitch = p; Tick(); };
                moves.Controls.Add(b);
                x += 128;
            }
            Controls.AddRange(new Control[] { view, moves, note, fit, bar });

            view.MouseDown += (s, e) => { from = e.Location; view.Focus(); };
            view.MouseMove += Drag;
            view.MouseUp += (s, e) => { if (e.Button == MouseButtons.Right && scene?.CanMove == true) settled(); };
            view.MouseWheel += (s, e) => { distance = Math.Max(8, Math.Min(600, distance * Math.Pow(0.88, e.Delta / 120.0))); Tick(); };
            timer.Tick += (s, e) => Tick();
            VisibleChanged += (s, e) => timer.Enabled = Visible;
            FormClosed += (s, e) => timer.Dispose();
            KeyDown += (s, e) => { if (e.KeyCode == Keys.Escape) Close(); };
            Buttons();
            Arrange();
        }

        void Buttons() => play.Text = Lang.T(playing ? "Pause" : "Play it");

        void Arrange()
        {
            int x = 12, w = bar.Width - 24 - 118;
            if (where.Visible || group == "weapons" || group == "characters")
            {
                where.Bounds = new Rectangle(x, 10, w * 2 / 5, 28);
                x += w * 2 / 5 + 8;
            }
            animation.Bounds = new Rectangle(x, 10, Math.Max(60, 12 + w - x), 28);
            play.Bounds = new Rectangle(bar.Width - 12 - 110, 8, 110, 32);
        }

        // ---- what's looked at: one thing of the mod
        public void Look(string group, object[] path)
        {
            if (!new[] { "weapons", "characters", "accessories", "pets", "paints" }.Contains(group))
            {
                group = "";
                path = new object[0];
            }
            if (group == "paints") // (the game's weapon, with the paint on)
                group = "weapons";
            bool other = group != this.group || !path.SequenceEqual(this.path);
            this.group = group;
            this.path = path;
            if (other)
            {
                asked = null;
                if (group != "weapons")
                    chosenView = 0;
            }
            Changed(other);
        }

        object Of(params object[] more) => value(path.Concat(more).ToArray());
        string Str(string key) => (Of(key) as string ?? "").Trim().Replace('\\', '/');
        double? Num(string key) => Of(key) is object o && !(o is string) && !(o is bool) ? Number(o) : (double?)null;
        static double? Number(object o) { try { return Convert.ToDouble(o, CultureInfo.InvariantCulture); } catch { return null; } }

        ModScene Read()
        {
            var s = new ModScene { Group = group, View = chosenView, Carrier = (Str("carrier").Length > 0 ? Str("carrier") : Str("weapon")).ToLowerInvariant(), Place = Str("place").ToLowerInvariant(), Idle = Str("idle"), Yaw = Num("yaw") ?? 0, Scale = Num("scale") ?? 1 };
            s.Files = group == "weapons" ? new[] { Str("viewModel"), Str("playerModel"), Str("worldModel") } : new[] { Str("model"), "", "" };
            if (s.Scale <= 0)
                s.Scale = 1;
            s.Paint = Str(chosenView == 0 ? "viewTexture" : "playerTexture");
            s.Native = !(Of("native") is bool n) || n;
            if (Of("offset") is List<object> o && o.Count == 3 && o.All(v => Number(v) != null))
                s.Offset = o.Select(v => Number(v).Value).ToArray();
            ReadSpot(s);
            var hands = Str("hands").ToLowerInvariant();
            s.Woman = hands == "female";
            s.OwnHands = hands == "own";
            s.HandPicture = Str("handTexture");
            return s;
        }

        // a setting may have changed. Only other models mean reading again
        public void Changed(bool other = false)
        {
            filling = true;
            where.Visible = group == "weapons" || group == "characters";
            var views = group == "characters" ? ModScene.Spots.Select(v => Lang.T(v.Text)).ToArray() : Views.Select(v => Lang.T(v)).ToArray();
            if (!where.Items.Cast<string>().SequenceEqual(views))
            {
                where.Items.Clear();
                where.Items.AddRange(views);
            }
            where.SelectedIndex = chosenView;
            animation.Enabled = group != "";
            Arrange();
            filling = false;
            if (group == "")
            {
                token++;
                scene = null;
                Say(Lang.T("Choose a weapon, a character, an accessory or a pet in the list."));
                moves.Visible = false;
                Lay();
                view.Scene = new GlScene();
                view.Invalidate();
                return;
            }
            var fresh = Read();
            string key = fresh.HandsKey(mod) + string.Join("|", fresh.Needed(mod).Select(n => n + ":" + (ModModelFiles.Own(mod, n) is string f ? File.GetLastWriteTimeUtc(f).Ticks.ToString() : ""))) + "|" + fresh.View + fresh.Carrier + fresh.Spot + fresh.Class + fresh.Paint + fresh.Native + (fresh.Offset == null);
            if (key == asked)
            {
                if (scene != null)
                {
                    if (!scene.ByGame)
                    {
                        scene.Offset = fresh.Offset;
                        scene.Yaw = fresh.Yaw;
                        scene.Scale = fresh.Scale;
                    }
                    scene.Place = fresh.Place;
                    scene.Move = fresh.Move;
                    scene.Lean = fresh.Lean;
                    scene.Size = fresh.Size;
                    scene.Bone = fresh.Bone;
                    Lay();
                    Sliders();
                    Tick();
                }
                return;
            }
            asked = key;
            int mine = ++token;
            if (other || scene == null)
                Say(Lang.T("Loading..."));
            Task.Run(() =>
            {
                string wrong = null;
                try { fresh.Load(game, mod); }
                catch (Exception ex) { wrong = ex is IndexOutOfRangeException || ex is ArgumentException || ex is OverflowException ? Lang.T("The model is damaged.") : ex.Message; }
                try { BeginInvoke(new Action(() => Loaded(mine, fresh, wrong, other))); }
                catch (InvalidOperationException) { } // (closed meanwhile)
            });
        }

        void Loaded(int mine, ModScene fresh, string wrong, bool other)
        {
            if (mine != token || IsDisposed)
                return;
            foreach (var m in new[] { scene?.Main, scene?.Player, scene?.Gun, scene?.Worn })
                view.Forget(m);
            var before = animation.SelectedItem as string;
            scene = wrong == null ? fresh : null;
            moves.Visible = scene?.CanMove == true;
            Lay();
            filling = true;
            animation.Items.Clear();
            all = scene?.Animations() ?? new List<(string, int, int)>();
            animation.Items.AddRange(all.Select(a => (object)a.Name).ToArray());
            if (all.Count > 0)
                animation.SelectedIndex = !other && animation.Items.IndexOf(before ?? "") >= 0 ? animation.Items.IndexOf(before) : scene.FirstAnimation(all);
            filling = false;
            if (scene == null)
            {
                Say(wrong, true);
                view.Scene = new GlScene();
                view.Invalidate();
                return;
            }
            Sliders();
            if (other)
                Aim();
            Tell();
            Tick();
        }

        void Say(string text, bool bad = false)
        {
            note.ForeColor = bad ? Theme.Warn : Theme.Muted;
            note.Text = text;
        }

        void Tell() => Say(scene.OnSpot && !view.Failed ? SpotNote() : view.Failed ? Lang.T("This PC can't draw in 3D (OpenGL is missing).") :
            scene.InHands ? Lang.T(scene.Note) :
            scene.FirstPerson ? (scene.Note.Length > 0 ? Lang.T(scene.Note) + " " : "") + Lang.T("As you see it in the game, at 90 degrees.") :
            scene.ByGame ? Lang.T("The game wears this one where it always does. Move it and it goes where you leave it.") :
            scene.Follows ? Lang.T("Made on the player's bones: it moves with them. Move it and it stays where you leave it.") :
            scene.CanMove ? Lang.T("Drag: look around. Right button: move it. Wheel: nearer or farther.") :
            (scene.Made ? Lang.T("The mod has no model for this: it's made from the first person's.") + " " : "") + Lang.T("Drag: look around. Wheel: nearer or farther."));

        // the camera in front of what there is
        void Aim()
        {
            yaw = 200;
            pitch = 8;
            if (scene.Group == "weapons" && scene.View == 2)
            {
                scene.Main.Box(scene.Main.World(scene.Main.Pose(0, 0), StudioModel.At(0, 0, 0)), out var lo, out var hi);
                centre = new[] { (lo[0] + hi[0]) / 2.0, (lo[1] + hi[1]) / 2.0, (lo[2] + hi[2]) / 2.0 };
                distance = Math.Max(12, 1.9 * Math.Sqrt(Enumerable.Range(0, 3).Sum(k => (hi[k] - lo[k]) * (hi[k] - lo[k]))));
                pitch = 40;
                yaw = 270;
                return;
            }
            centre = new double[] { 0, 0, 0 };
            distance = 105;
            if (scene.OnSpot)
            {
                yaw = scene.Spot == "back" || scene.Spot == "hips" ? 30 : scene.Spot == "arm" ? 235 : 205;
                centre = new double[] { 0, 0, scene.Spot == "hips" ? 0 : scene.Spot == "back" || scene.Spot == "arm" ? 12 : 22 };
                distance = scene.Spot == "back" ? 90 : 60;
            }
            if (scene.Group == "accessories")
            {
                yaw = scene.Place == "back" ? 30 : 205;
                centre = new double[] { 0, 0, scene.Place == "body" ? 0 : 12 };
                distance = 80;
            }
            else if (scene.Group == "pets")
            {
                centre = new double[] { 0, -22, -8 };
                distance = 130;
            }
        }

        void Sliders()
        {
            if (scene.OnSpot)
            {
                SpotSliders();
                return;
            }
            var w = scene.Where;
            ahead.Value = w[0];
            right.Value = w[1];
            up.Value = w[2];
            turn.Value = scene.Yaw;
            size.Value = scene.Scale;
        }

        static string Json(double v) => Math.Round(v, 2).ToString("0.##", CultureInfo.InvariantCulture);

        void Write(bool done)
        {
            if (scene?.CanMove != true)
                return;
            if (scene.OnSpot)
            {
                WriteSpot(done);
                return;
            }
            object[] P(string key) => path.Concat(new object[] { key }).ToArray();
            scene.Offset = new[] { ahead.Value, right.Value, up.Value };
            scene.Yaw = turn.Value;
            scene.Scale = size.Value;
            if (scene.ByGame) // from now on it's placed by the mod
                set("false", P("native"));
            set("[" + string.Join(", ", scene.Offset.Select(Json)) + "]", P("offset"));
            if (scene.Yaw != 0 || Of("yaw") != null)
                set(Json(scene.Yaw), P("yaw"));
            if (scene.Scale != 1 || Of("scale") != null)
                set(Json(scene.Scale), P("scale"));
            scene.ByGame = scene.Follows = false;
            Tell();
            Tick();
            if (done)
                settled();
        }

        void Drag(object sender, MouseEventArgs e)
        {
            int dx = e.X - from.X, dy = e.Y - from.Y;
            from = e.Location;
            if (scene == null || scene.FirstPerson || dx == 0 && dy == 0)
                return;
            if (e.Button == MouseButtons.Left)
            {
                yaw -= dx * 0.5;
                pitch = Math.Max(-85, Math.Min(85, pitch + dy * 0.4));
                Tick();
            }
            else if (e.Button == MouseButtons.Right && scene.CanMove)
            {
                // along the plane that's looked at
                double[] look = GlView.Unit(GlView.Less(view.Scene.Look, view.Scene.Eye)), side = GlView.Unit(GlView.Cross(look, new double[] { 0, 0, 1 })), above = GlView.Cross(side, look);
                double k = 2 * distance * Math.Tan(view.Scene.Fov * Math.PI / 360) / Math.Max(1, view.Height);
                var move = GlView.More(GlView.More(new double[3], side, dx * k), above, -dy * k);
                var w = scene.OnSpot ? scene.Move : scene.Where;
                if (scene.OnSpot)
                {
                    move = scene.Along(move, all[animation.SelectedIndex], at);
                    move[1] = -move[1];
                }
                ahead.Value = Math.Max(ahead.Min, Math.Min(ahead.Max, w[0] + move[0]));
                right.Value = Math.Max(right.Min, Math.Min(right.Max, w[1] - move[1]));
                up.Value = Math.Max(up.Min, Math.Min(up.Max, w[2] + move[2]));
                Write(false);
            }
        }

        void Tick()
        {
            double now = clock.Elapsed.TotalSeconds, gone = Math.Min(0.1, now - last);
            last = now;
            if (scene == null || animation.SelectedIndex < 0 || animation.SelectedIndex >= all.Count)
                return;
            var a = all[animation.SelectedIndex];
            var s = scene.Playing(a);
            if (playing)
                at += gone;
            // one that doesn't repeat by itself stops a moment at its end
            if (s != null && !s.Loops && at > (s.Frames - 1) / s.Fps + 0.7)
                at = 0;
            view.Scene = See(scene, a, at, yaw, pitch, distance, centre);
            view.Invalidate();
        }

        public static GlScene See(ModScene scene, (string Name, int Sequence, int Move) a, double at, double yaw, double pitch, double distance, double[] centre)
        {
            var r = new GlScene();
            r.Models.AddRange(scene.Put(a, at));
            if (scene.FirstPerson)
            {
                r.Eye = new double[] { 0, 0, 0 };
                r.Look = new double[] { 1, 0, 0 };
                r.Fov = 73.74; // (90 across on a screen of 4:3)
                r.Mirror = true;
                return r;
            }
            double p = pitch * Math.PI / 180, y = yaw * Math.PI / 180;
            r.Fov = 45;
            r.Look = centre;
            r.Eye = GlView.More(centre, new[] { -Math.Cos(p) * Math.Cos(y), -Math.Cos(p) * Math.Sin(y), Math.Sin(p) }, distance);
            double floor = scene.Group == "weapons" && scene.View == 2 ? 0 : a.Move == 3 || a.Name.StartsWith("crouch", StringComparison.OrdinalIgnoreCase) ? -18 : -36, wide = floor == 0 ? 32 : 64;
            var grey = Color.FromArgb(50, 60, 62);
            for (double k = -wide; k <= wide; k += wide / 8)
            {
                r.Lines.Add((new[] { k, -wide, floor }, new[] { k, wide, floor }, grey, 1));
                r.Lines.Add((new[] { -wide, k, floor }, new[] { wide, k, floor }, grey, 1));
            }
            if (floor != 0) // which way they look
                r.Lines.Add((new[] { 0, 0, floor + 0.1 }, new[] { wide, 0, floor + 0.1 }, Theme.Accent, 2));
            return r;
        }

        internal Bitmap Seen(int w, int h, double far)
        {
            if (far > 0)
                distance = far;
            Tick();
            return view.Scene == null ? null : GlView.Picture(view.Scene, w, h);
        } // (for the tests: a window's picture hasn't got it)

        // for the tests: what each view shows, into a picture, with no window. The arguments: game folder, mod folder ("-": none), out.png,
        // group, view, carrier, place, offset "x,y,z" ("-": none), animation, yaw, models...
        public static void Preview(string[] a)
        {
            var mod = a[1] == "-" ? null : Mods.All(a[0]).First(m => Path.GetFileName(m.Folder).TrimStart('_').Equals(a[1], StringComparison.OrdinalIgnoreCase));
            var s = new ModScene { Group = a[3], View = int.Parse(a[4]), Carrier = a[5], Place = a[6], Offset = a[7] == "-" ? null : a[7].Split(',').Select(v => double.Parse(v, CultureInfo.InvariantCulture)).ToArray() };
            s.Files = a.Skip(10).Concat(new[] { "", "", "" }).Take(3).Select(f => f == "-" ? "" : f).ToArray();
            s.Paint = a.Length > 13 ? a[13] : "";
            if (s.Group == "characters" && a[6] != "-") // place:accessory:bone:leaning back, right, turned:size; the offset is its own
            {
                var spot = (a[6] + "::::").Split(':');
                s.Spot = spot[0];
                s.Try = spot[1];
                s.Bone = spot[2];
                s.Class = s.Carrier;
                s.Woman = s.Carrier == "female";
                s.Lean = spot[3].Length > 0 ? spot[3].Split(',').Select(v => double.Parse(v, CultureInfo.InvariantCulture)).ToArray() : new double[3];
                s.Size = spot[4].Length > 0 ? double.Parse(spot[4], CultureInfo.InvariantCulture) : 1;
                s.Move = s.Offset ?? new double[3];
            }
            var watch = Stopwatch.StartNew();
            s.Load(a[0], mod);
            if (a[4] == "9") // placed by the mod where the game has it: it should look the same
            {
                s.ByGame = false;
                Console.WriteLine(string.Join(" ", s.Offset));
            }
            var all = s.Animations();
            int n = a[8] == "-" ? s.FirstAnimation(all) : all.FindIndex(x => x.Name == a[8]);
            Console.WriteLine(a[2] + ": " + all.Count + " animations, " + all[n].Name + (s.Note.Length > 0 ? " (" + s.Note + ")" : "") + ", read in " + watch.ElapsedMilliseconds + " ms, follows " + s.Follows + ", by game " + s.ByGame + ", made " + s.Made);
            var centre = new double[3];
            double far = 105;
            if (s.Group == "weapons" && s.View == 2)
                far = 60;
            using (var b = GlView.Picture(See(s, all[n], 0.35, double.Parse(a[9]), s.View == 2 ? 40 : 8, far, centre), 480, 440))
                b.Save(a[2]);
        }
    }
}
