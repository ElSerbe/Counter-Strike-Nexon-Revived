using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace CsnzLauncher
{
    public static partial class Mods
    {
        public static IEnumerable<string> GunCarriers => CarrierItems.Keys.Where(k => k != "mp5navy" && k != "grenade");

        // a file for the mod, from wherever it is: its place inside the mod, copied there when it was somewhere else
        public static string Bring(Mod m, string file, string kind)
        {
            var root = Path.GetFullPath(m.Folder) + "\\";
            file = Path.GetFullPath(file);
            string own = Regex.Replace(m.Name.ToLowerInvariant(), "[^a-z0-9]+", "").PadRight(1, 'x'), name = Path.GetFileName(file), rel;
            if (file.StartsWith(root, StringComparison.OrdinalIgnoreCase))
                rel = file.Substring(root.Length).Replace('\\', '/');
            else
            {
                var bare = Path.GetFileNameWithoutExtension(name);
                rel = kind == "plugin" ? "plugins/" + name : kind == "icon" ? "icons/" + name : kind == "paint" ? "paints/" + name : kind == "sound" ? "sound/mods/" + own + "/" + name :
                    kind == "player" ? "models/player/" + bare + "/" + name : name.EndsWith(".spr", StringComparison.OrdinalIgnoreCase) ? "sprites/mods/" + own + "/" + name : "models/mods/" + own + "/" + name;
                var to = Path.Combine(m.Folder, rel);
                if (File.Exists(to) && !File.ReadAllBytes(to).SequenceEqual(File.ReadAllBytes(file)))
                    throw new Exception(Lang.F("The mod already has another file with that name: {0}", rel));
                Directory.CreateDirectory(Path.GetDirectoryName(to));
                File.Copy(file, to, true);
                foreach (var with in new[] { "T", "01", "02", "03" }) // a model's textures and animations, when they're apart
                {
                    var more = Path.Combine(Path.GetDirectoryName(file), bare + with + ".mdl");
                    if (name.EndsWith(".mdl", StringComparison.OrdinalIgnoreCase) && File.Exists(more) && !File.Exists(Path.Combine(Path.GetDirectoryName(to), bare + with + ".mdl")))
                        File.Copy(more, Path.Combine(Path.GetDirectoryName(to), bare + with + ".mdl"));
                }
            }
            return kind == "sound" && rel.StartsWith("sound/", StringComparison.OrdinalIgnoreCase) ? rel.Substring(6) : rel; // (written without it)
        }

        public static string NewId(string name, IEnumerable<string> taken)
        {
            var bare = Regex.Replace(name.ToLowerInvariant(), "[^a-z0-9]+", "_").Trim('_');
            if (bare.Length == 0)
                bare = "item";
            var have = new HashSet<string>(taken.Select(ModId));
            var id = ModId(bare);
            for (int i = 2; have.Contains(id); i++)
                id = ModId(BareId(bare) + i);
            return id;
        }
    }

    // ------------------------------------------------------------ mod.json in a window (#286)
    // The mod's details, weapons, characters, accessories, pets and maps, each setting in its box. It changes only what's touched
    // (JsonText.cs): comments and the settings that have no box here stay. What each does: mod\tools\botassist\mods\README.md.
    class ModEditor : Form
    {
        enum Kind { Plugin, Text, Lines, Number, Yes, Choice, List, Numbers, Model, Player, Sprite, Sound, Icon, Picture, Json, Modes, Range }

        class Entry
        {
            public string Group;  // "" the mod itself
            public object[] Path;
            public string Name;   // null: the group's name
        }

        static readonly (string Key, string Title)[] Groups =
            { ("weapons", "Weapons"), ("paints", "Paints"), ("characters", "Characters"), ("accessories", "Accessories"), ("pets", "Pets"), ("musicKits", "Music kits"), ("zombies", "Zombies"), ("enemies", "Enemies"), ("plugins", "Plugins"), ("maps", "Maps") };
        // (their names in the game's menus)
        static readonly (int Id, string Name)[] ModeNames =
        {
            (0, "Original"), (1, "Deathmatch"), (2, "Team Deathmatch"), (3, "Original (bots)"), (4, "Deathmatch (bots)"), (5, "Team Deathmatch (bots)"), (8, "Zombie"),
            (9, "Zombie 2: Mutation"), (14, "Zombie 3: Hero"), (45, "Zombie Z"), (54, "Zombie Evolution"), (58, "Zombie 3 Classic"), (22, "Gun Deathmatch"), (31, "Fight Yard"),
            (57, "Super Soldier"), (15, "Zombie Scenario"), (17, "Human Scenario"), (12, "Challenge"), (16, "Soccer"), (20, "Zombie Escape"), (37, "Hide and Seek"),
        };

        // what a new one starts as: made with files the game has, so it works at once
        static readonly (string Text, string Group, string Json)[] News =
        {
            ("Gun", "weapons", "{\n  \"id\": ID,\n  \"name\": NAME,\n  \"carrier\": \"ak47\",\n  \"viewModel\": \"models/v_ak47.mdl\",\n  \"gun\": { \"damage\": 1, \"rate\": 1, \"recoil\": 1, \"magazine\": 30 }\n}"),
            ("Gun with the functions of one of the game's", "weapons", "{\n  \"id\": ID,\n  \"name\": NAME,\n  \"carrier\": \"janus7\",\n  \"viewModel\": \"models/v_janus7.mdl\",\n  \"gun\": { \"damage\": 1, \"magazine\": 0 }\n}"),
            ("Rifle with a grenade launcher", "weapons", "{\n  \"id\": ID,\n  \"name\": NAME,\n  \"carrier\": \"m4a1\",\n  \"viewModel\": \"models/v_m4a1.mdl\",\n  \"altShot\": { \"type\": \"projectile\", \"model\": \"models/w_hegrenade.mdl\", \"damage\": 150, \"radius\": 170, \"speed\": 1100, \"lift\": 120, \"gravity\": 0.8, \"spin\": 500, \"rate\": 1, \"automatic\": false, \"rounds\": 5, \"ammoName\": \"Grenades\", \"sounds\": [\"weapons/m79-1.wav\"] }\n}"),
            ("Pistol or shotgun with a bayonet", "weapons", "{\n  \"id\": ID,\n  \"name\": NAME,\n  \"carrier\": \"deagle\",\n  \"viewModel\": \"models/v_deagle.mdl\",\n  \"gun\": { \"damage\": 1, \"magazine\": 7, \"magazines\": 5 },\n  \"altShot\": { \"type\": \"slash\", \"damage\": 65, \"zombieDamage\": 400, \"range\": 80, \"rate\": 0.9 }\n}"),
            ("Melee weapon with the functions of one of the game's", "weapons", "{\n  \"id\": ID,\n  \"name\": NAME,\n  \"carrier\": \"balrog9\",\n  \"viewModel\": \"models/v_balrog9.mdl\",\n  \"gun\": { \"damage\": 1 }\n}"),
            ("Laser gun", "weapons", "{\n  \"id\": ID,\n  \"name\": NAME,\n  \"carrier\": \"deagle\",\n  \"viewModel\": \"models/v_deagle.mdl\",\n  \"gun\": { \"magazine\": 20 },\n  \"shot\": { \"type\": \"beam\", \"damage\": 45, \"rate\": 0.22, \"color\": [60, 220, 255], \"sounds\": [\"weapons/sflaser-1.wav\"] }\n}"),
            ("Rocket launcher", "weapons", "{\n  \"id\": ID,\n  \"name\": NAME,\n  \"carrier\": \"m249\",\n  \"viewModel\": \"models/v_rpg7.mdl\",\n  \"playerModel\": \"models/p_rpg7.mdl\",\n  \"gun\": { \"magazine\": 1, \"reloadTime\": 2.2 },\n  \"shot\": { \"type\": \"projectile\", \"model\": \"models/rpg7_rocket.mdl\", \"damage\": 320, \"radius\": 220, \"speed\": 1400, \"trail\": true, \"sounds\": [\"weapons/rpg7-1.wav\"] }\n}"),
            ("Flamethrower", "weapons", "{\n  \"id\": ID,\n  \"name\": NAME,\n  \"carrier\": \"p90\",\n  \"viewModel\": \"models/v_flamethrower.mdl\",\n  \"playerModel\": \"models/p_flamethrower.mdl\",\n  \"gun\": { \"magazine\": 100 },\n  \"shot\": { \"type\": \"flame\", \"damage\": 9, \"rate\": 0.09, \"range\": 380, \"spread\": 14, \"sounds\": [\"weapons/flamegun-1.wav\"], \"endSounds\": [\"weapons/flamegun-2.wav\"] }\n}"),
            ("Grenade", "weapons", "{\n  \"id\": ID,\n  \"name\": NAME,\n  \"carrier\": \"hegrenade\",\n  \"viewModel\": \"models/v_hegrenade.mdl\",\n  \"shot\": { \"type\": \"projectile\", \"model\": \"models/w_hegrenade.mdl\", \"damage\": 100, \"radius\": 200, \"gravity\": 0.8, \"bounce\": 0.45, \"fuse\": 1.6 }\n}"),
            ("Knife", "weapons", "{\n  \"id\": ID,\n  \"name\": NAME,\n  \"carrier\": \"knife\",\n  \"carrierItem\": 161,\n  \"viewModel\": \"models/v_knife.mdl\",\n  \"playerModel\": \"models/p_knife.mdl\",\n  \"primary\": {\n    \"type\": \"melee\",\n    \"damage\": 50,\n    \"range\": 80,\n    \"moves\": [ { \"animation\": 1, \"duration\": 0.5, \"hits\": [0.15] }, { \"animation\": 2, \"duration\": 0.5, \"hits\": [0.15] } ]\n  }\n}"),
            ("Paint for a weapon", "paints", "{ \"id\": ID, \"name\": NAME, \"weapon\": \"ak47\", \"viewModel\": \"models/v_ak47.mdl\" }"),
            ("Character", "characters", "{ \"id\": ID, \"name\": NAME, \"model\": \"models/player/joker/joker.mdl\" }"),
            ("Accessory", "accessories", "{ \"id\": ID, \"name\": NAME, \"place\": \"head\", \"model\": \"models/costume/pumpkin_head.mdl\", \"offset\": [0, 0, 12] }"),
            ("Pet", "pets", "{ \"id\": ID, \"name\": NAME, \"model\": \"models/allstar/allstarchicken/allstarchicken.mdl\", \"offset\": [0, 0, 18], \"speed\": 320 }"),
            ("Music kit", "musicKits", "{ \"id\": ID, \"name\": NAME }"),
            ("Look for the zombies people play", "zombies", "{ \"id\": ID, \"name\": NAME, \"class\": \"normal\" }"),
            ("Enemy", "enemies", "{\n  \"id\": ID,\n  \"name\": NAME,\n  \"base\": \"heavy_zombi_origin\",\n  \"healthTimes\": 2,\n  \"glow\": [255, 60, 0],\n  \"appears\": { \"chance\": 10 }\n}"),
            ("Enemy that shoots", "enemies", "{\n  \"id\": ID,\n  \"name\": NAME,\n  \"base\": \"zombi_origin\",\n  \"model\": \"models/player/joker/joker.mdl\",\n  \"shot\": { \"type\": \"projectile\", \"model\": \"sprites/flame_puff01.spr\", \"speed\": 700, \"damage\": 15, \"radius\": 60 },\n  \"shotEvery\": 4,\n  \"appears\": { \"chance\": 10 }\n}"),
            ("Plugin for every match", "plugins", "{ \"name\": NAME, \"file\": FILE }"),
            ("Mode for the \"Other\" section (a plugin)", "plugins", "{ \"name\": NAME, \"description\": \"\", \"file\": FILE, \"base\": 2 }"),
            ("Enemy that explodes", "enemies", "{\n  \"id\": ID,\n  \"name\": NAME,\n  \"base\": \"speed_zombi_origin\",\n  \"glow\": [120, 255, 0],\n  \"explode\": { \"damage\": 40, \"radius\": 150 },\n  \"appears\": { \"chance\": 10 }\n}"),
        };

        readonly Mods.Mod mod;
        readonly Logger log;
        string file => Mods.InfoFile(mod); // (turned on or off meanwhile, its folder has another name)
        readonly JsonText doc;
        string saved;
        readonly ListBox list = new ListBox { Bounds = new Rectangle(16, 16, 250, 520), BorderStyle = BorderStyle.None, IntegralHeight = false, DrawMode = DrawMode.OwnerDrawFixed, ItemHeight = 26 };
        readonly Panel page = new Panel { AutoScroll = true, Bounds = new Rectangle(276, 16, 668, 602), BackColor = Theme.Field };
        readonly Dictionary<string, string> wrong = new Dictionary<string, string>(); // the boxes that can't be read, and whose they are
        readonly FlatButton copy, remove;
        readonly ToolTip tips = new ToolTip { AutoPopDelay = 30000, InitialDelay = 300 };
        bool filling;
        int top;
        Panel body; // what the page has in it

        readonly string game;
        ModView seen; // the 3D view, while it's open

        // the game's ways of holding a weapon (the soldiers' poses "ref_aim_<name>"), with a weapon of the game's for each
        static readonly (string, string)[] Holds = { ("rifle", "rifle (AWP)"), ("carbine", "carbine (QBZ-95)"), ("ak47", "ak47 (AK-47)"), ("mp5", "mp5 (MP5)"),
            ("shotgun", "shotgun (Double Barrel)"), ("onehanded", "onehanded (Deagle)"), ("dualpistols", "dualpistols (Dual Infinity)"), ("m249", "m249 (M249)"),
            ("m134", "m134 (M134 Minigun)"), ("sfmg", "sfmg (Coil Machine Gun)"), ("chainsaw", "chainsaw"), ("at4", "at4 (AT4)"), ("rpg7", "rpg7 (RPG-7)"),
            ("pianogun", "pianogun (Piano Gun)"), ("violingun", "violingun (Violin Gun)"), ("slingshot", "slingshot (bow)"), ("grenade", "grenade"),
            ("dragontail", "dragontail (Divine Titan)"), ("knife", "knife"), ("katana", "katana"), ("katanad", "katanad (Dual Katana)"), ("skullaxe", "skullaxe"), ("tomahawk", "tomahawk") };

        ModEditor(string game, Mods.Mod mod, Logger log)
        {
            this.game = game;
            this.mod = mod;
            this.log = log;
            saved = File.ReadAllText(file, Encoding.UTF8);
            doc = new JsonText(saved);
            if (doc.Root.Kind != '{')
                throw new FormatException(Lang.F("There's a mistake in the text, in line {0}.", 1));

            Text = Lang.T("Edit the mod") + ": " + mod.Name;
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterParent;
            ClientSize = new Size(960, 674);
            Theme.Dark(list);
            list.DrawItem += DrawEntry;
            list.SelectedIndexChanged += (s, e) => { if (!filling) Open(); };
            foreach (var c in new Control[] { list, page })
                ModsForm.Dark(c);
            Controls.AddRange(new Control[] { list, page });

            FlatButton Button(string text, Rectangle at, Action click, bool primary = false)
            {
                var b = new FlatButton { Text = Lang.T(text), Primary = primary, Font = Theme.Display(15), Bounds = at };
                b.Click += (s, e) => click();
                Controls.Add(b);
                return b;
            }
            var add = new ContextMenuStrip { Renderer = new DarkMenuRenderer(), Font = Font };
            foreach (var n in News)
                add.Items.Add(Lang.T(n.Text), null, (s, e) => New(n.Group, n.Text, n.Json));
            FlatButton plus = null;
            plus = Button("Add...", new Rectangle(16, 544, 250, 34), () => add.Show(plus, new Point(0, plus.Height)), true);
            copy = Button("Duplicate", new Rectangle(16, 584, 121, 34), Duplicate);
            remove = Button("Delete", new Rectangle(145, 584, 121, 34), Delete);
            Button("Guide", new Rectangle(16, 628, 121, 34), () => Try(() => Process.Start("notepad.exe", "\"" + Path.Combine(Paths.Mod, "tools", "botassist", "mods", "README.md") + "\"")));
            Button("Open as text", new Rectangle(145, 628, 162, 34), AsText);
            Button("3D view", new Rectangle(315, 628, 162, 34), See);
            Button("Save", new Rectangle(652, 628, 142, 34), () => { if (Save()) Close(); }, true);
            Button("Cancel", new Rectangle(802, 628, 142, 34), Close);
            FormClosing += (s, e) =>
            {
                if (doc.Text == saved && wrong.Count == 0)
                    return;
                var how = DarkBox.Show(this, Lang.T("Save the changes?"), mod.Name, MessageBoxButtons.YesNoCancel, MessageBoxIcon.Question,
                    new[] { Lang.T("Save"), Lang.T("Don't save") });
                e.Cancel = how == DialogResult.Cancel || how == DialogResult.Yes && !Save();
            };
            FillList(null);
        }

        // false: its mod.json can't be read, and it was opened as text
        // done: when it's closed. The list of mods and the rest can be used meanwhile
        public static void Edit(Form owner, string game, Mods.Mod mod, Logger log, Action done)
        {
            bool fresh = Windows.Find(Key(mod)) == null;
            ModEditor f;
            try { f = Windows.Open(Key(mod), owner, () => new ModEditor(game, mod, log)); }
            catch (FormatException ex)
            {
                DarkBox.Show(owner, "mod.json: " + ex.Message + "\n\n" + Lang.T("It opens as text to put it right."), mod.Name, MessageBoxButtons.OK, MessageBoxIcon.Warning);
                Process.Start("notepad.exe", "\"" + Mods.InfoFile(mod) + "\"");
                return;
            }
            if (fresh)
                f.FormClosed += (s, e) => done();
        }

        public static string Key(Mods.Mod m) => "edit:" + Path.GetFileName(m.Folder).TrimStart('_') + "|";
        string Mine(string what) => what + ":" + Key(mod);

        public static void Moved(Mods.Mod m)
        {
            if (Windows.Find(Key(m)) is ModEditor f)
                f.mod.Folder = m.Folder;
        }

        // how it looks (ModView.cs), beside this window and following what's chosen and written here
        void See()
        {
            if (seen != null)
            {
                seen.Activate();
                return;
            }
            Try(() =>
            {
                seen = new ModView(game, mod, p => doc.Value(p), (json, p) => { doc.Set(json, p); }, Again);
                seen.FormClosed += (s, e) => seen = null;
                var room = Screen.FromControl(this).WorkingArea;
                // both side by side, when they fit
                int left = Math.Max(room.Left, Math.Min(Location.X, room.Right - Width - seen.Width - 8));
                Location = new Point(left, Top);
                seen.Location = new Point(Math.Min(Right + 8, room.Right - seen.Width), Math.Max(room.Top, Math.Min(Top, room.Bottom - seen.Height)));
                seen.Show(this);
                Follow();
            });
        }

        void Follow() => seen?.Look(Chosen?.Group ?? "", Chosen?.Path ?? new object[0]);

        void Try(Action a)
        {
            try { a(); }
            catch (Exception ex) { log(ex.Message); DarkBox.Show(this, ex.Message, mod.Name, MessageBoxButtons.OK, MessageBoxIcon.Warning); }
        }

        bool Save()
        {
            page.Focus(); // (the box being written in)
            if (wrong.Count > 0)
            {
                DarkBox.Show(this, Lang.T("These boxes have something that can't be used:") + "\n\n" + string.Join("\n", wrong.Values.Distinct()), mod.Name, MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return false;
            }
            bool done = false;
            Try(() =>
            {
                if (File.Exists(file) && File.ReadAllText(file, Encoding.UTF8) != saved &&
                    DarkBox.Show(this, Lang.T("mod.json was changed by another program meanwhile. Replace it with what's here?"), mod.Name, MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes)
                    return;
                var fresh = file + ".new";
                File.WriteAllText(fresh, doc.Text, new UTF8Encoding(false));
                if (File.Exists(file))
                    File.Replace(fresh, file, null);
                else
                    File.Move(fresh, file);
                saved = doc.Text;
                done = true;
            });
            return done;
        }

        void AsText()
        {
            if ((doc.Text != saved || wrong.Count > 0) && !Save())
                return;
            Try(() => Process.Start("notepad.exe", "\"" + file + "\""));
            Close();
        }

        // ---- the list
        void FillList(object[] choose)
        {
            filling = true;
            list.BeginUpdate();
            list.Items.Clear();
            list.Items.Add(new Entry { Group = "", Path = new object[0], Name = Lang.T("The mod") });
            foreach (var (key, title) in Groups)
            {
                var all = new List<Entry>();
                if (key == "maps")
                {
                    var have = doc.Find("maps")?.Kind == '{' ? doc.Find("maps").Items.Select(i => i.Key).ToList() : new List<string>();
                    all.AddRange(have.Concat(mod.MapNames.Where(n => !have.Contains(n, StringComparer.OrdinalIgnoreCase))).Select(n => new Entry { Group = key, Path = new object[] { key, n }, Name = n }));
                }
                else if (doc.Find(key)?.Kind == '[')
                    for (int i = 0; i < doc.Count(key); i++)
                        all.Add(new Entry { Group = key, Path = new object[] { key, i }, Name = NameOf(key, i) });
                if (all.Count == 0)
                    continue;
                list.Items.Add(new Entry { Group = key, Name = null });
                list.Items.AddRange(all.ToArray());
            }
            list.EndUpdate();
            list.SelectedIndex = Math.Max(0, list.Items.Cast<Entry>().ToList().FindIndex(e => e.Path != null && choose != null && e.Path.SequenceEqual(choose)));
            filling = false;
            Open();
        }

        string NameOf(string group, int i) =>
            doc.Value(group, i, "name") is string n && n.Trim().Length > 0 ? n : doc.Value(group, i, "id") as string ?? "?";

        void DrawEntry(object sender, DrawItemEventArgs e)
        {
            if (e.Index < 0)
                return;
            var i = (Entry)list.Items[e.Index];
            bool head = i.Name == null, on = (e.State & DrawItemState.Selected) != 0 && !head;
            using (var b = new SolidBrush(on ? Theme.AccentDark : Theme.Field))
                e.Graphics.FillRectangle(b, e.Bounds);
            var at = new Rectangle(e.Bounds.X + (head || i.Group == "" ? 8 : 20), e.Bounds.Y, e.Bounds.Width - 24, e.Bounds.Height);
            TextRenderer.DrawText(e.Graphics, head ? Lang.T(Groups.First(g => g.Key == i.Group).Title) : i.Name, Font, at, head ? Theme.Muted : Theme.Text,
                TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
        }

        Entry Chosen => list.SelectedItem as Entry;

        void New(string group, string what, string json)
        {
            var name = DarkBox.Prompt(this, "Its name in the game:", what, "");
            if (string.IsNullOrWhiteSpace(name))
                return;
            Try(() =>
            {
                if (group == "plugins") // (its text starts as one of the tutorial's; without them, the player's own can be chosen)
                {
                    var from = Path.Combine(Plugins.SourceFolder(game), json.Contains("\"base\"") ? "my_first_mode.sma" : "my_first_plugin.sma");
                    Plugins.Prepare(game, false, log);
                    var bare = Regex.Replace(name.ToLowerInvariant(), "[^a-z0-9]+", "_").Trim('_').PadRight(1, 'x');
                    Directory.CreateDirectory(Path.Combine(mod.Folder, "plugins"));
                    var to = Path.Combine(mod.Folder, "plugins", bare + ".sma");
                    for (int i = 2; File.Exists(to); i++)
                        to = Path.Combine(mod.Folder, "plugins", bare + i + ".sma");
                    if (File.Exists(from))
                        File.WriteAllText(to, File.ReadAllText(from));
                    json = json.Replace("FILE", MiniJson.Serialize("plugins/" + Path.GetFileName(to)));
                }
                var id = Mods.NewId(name.Trim(), Ids());
                doc.Add(json.Replace("ID", MiniJson.Serialize(id)).Replace("NAME", MiniJson.Serialize(name.Trim())), group);
                FillList(new object[] { group, doc.Count(group) - 1 });
            });
        }

        List<string> Ids() => Groups.Where(g => g.Key != "maps" && doc.Find(g.Key)?.Kind == '[')
            .SelectMany(g => Enumerable.Range(0, doc.Count(g.Key)).Select(i => doc.Value(g.Key, i, "id") as string ?? "")).ToList();

        void Duplicate()
        {
            var e = Chosen;
            if (e?.Path == null || e.Path.Length != 2 || e.Group == "maps")
                return;
            Try(() =>
            {
                doc.Add(doc.Copy(e.Path), e.Group);
                int at = doc.Count(e.Group) - 1;
                var name = e.Name + " 2";
                doc.Set(MiniJson.Serialize(Mods.NewId(name, Ids())), e.Group, at, "id");
                doc.Set(MiniJson.Serialize(name), e.Group, at, "name");
                FillList(new object[] { e.Group, at });
            });
        }

        void Delete()
        {
            var e = Chosen;
            if (e?.Path == null || e.Path.Length != 2 ||
                DarkBox.Show(this, Lang.F("Take {0} out of the mod? Its models and sounds stay in the folder.", e.Name), mod.Name, MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes)
                return;
            Try(() =>
            {
                Windows.Close(Mine("pictures")); // (they're of one by its place in the list)
                Windows.Close(Mine("models"));
                doc.Remove(e.Path);
                wrong.Clear();
                FillList(null);
            });
        }

        // ---- the settings of the chosen one
        void Open()
        {
            var e = Chosen;
            if (e != null && e.Name == null) // a group's name
            {
                list.SelectedIndex++;
                return;
            }
            copy.Enabled = e != null && e.Group != "" && e.Group != "maps";
            remove.Enabled = e != null && e.Group != "" && (e.Group != "maps" || doc.Find(e.Path) != null);
            page.SuspendLayout();
            var at = page.Tag == e ? page.AutoScrollPosition : Point.Empty;
            page.Tag = e;
            page.AutoScrollPosition = Point.Empty;
            // (made apart and put in at once: box by box, a page took most of a second)
            tips.RemoveAll();
            var old = body;
            body = new Panel { Width = Left + Wide + 4, BackColor = page.BackColor };
            top = 12;
            half = false;
            if (e != null)
                Fields(e);
            Flush();
            body.Height = top + 12;
            page.Controls.Add(body);
            old?.Dispose();
            page.ResumeLayout();
            page.AutoScrollPosition = new Point(0, -at.Y);
            Follow();
        }

        void Fields(Entry e)
        {
            object[] P(params object[] more) => e.Path.Concat(more).ToArray();
            string S(params object[] more) => doc.Value(P(more)) as string ?? "";
            if (e.Group == "")
            {
                Field(Kind.Text, "Name", P("name"), then: null);
                Field(Kind.Text, "Author", P("author"));
                Field(Kind.Text, "Version", P("version"));
                Field(Kind.Text, "Made (year-month-day)", P("created"));
                Field(Kind.List, "Labels (comma between)", P("tags"));
                Field(Kind.Lines, "Description", P("description"));
                return;
            }
            if (e.Group == "maps")
            {
                Field(Kind.Text, "Name", P("name"));
                Field(Kind.Lines, "Description", P("description"));
                Field(Kind.Number, "Players", P("players"));
                Field(Kind.Modes, "Game modes (none: chosen from the map)", P("modes"));
                return;
            }
            Field(Kind.Text, "Name", P("name"), then: () =>
            {
                e.Name = NameOf(e.Group, (int)e.Path[1]);
                list.Invalidate();
            });
            if (e.Group == "plugins")
            {
                Plugin(P);
                return;
            }
            Field(Kind.Text, "Id (don't change it later)", P("id"));
            Field(Kind.Lines, "Description", P("description"));
            if (e.Group == "weapons")
                Field(Kind.Text, "What its buttons do", P("help"));
            if (e.Group == "enemies")
            {
                Enemy(P);
                return;
            }
            if (e.Group == "zombies")
            {
                ZombieLook(P);
                return;
            }
            Field(Kind.Icon, "Picture", P("icon"));
            if (e.Group != "paints")
            {
                Field(Kind.Choice, "How the player gets it", P("get"), Mods.ItemWays.Select(w => (w.Way, w.Text)).ToArray(), then: Again, none: Mods.ItemWays[0].Text);
                if (S("get") == "shop" || S("get") == "both")
                    Field(Kind.Number, "Price, in medals", P("price"));
            }
            if (e.Group == "musicKits")
            {
                MusicKit(P);
                return;
            }
            if (e.Group == "characters")
            {
                Field(Kind.Icon, "Picture choosing a class", P("classPicture"));
                Field(Kind.Icon, "Its face in the match", P("portrait"));
            }
            if (e.Group == "weapons")
            {
                Field(Kind.Icon, "Picture in the match", P("hudIcon"));
                Field(Kind.Icon, "Picture when it kills", P("killIcon"));
                Field(Kind.Text, "Written under it in the match", P("hudText"));
            }
            Camera(e, P);
            if (e.Group == "weapons")
            {
                var carrier = S("carrier").ToLowerInvariant();
                bool knife = carrier == "" || carrier == "knife", grenade = carrier == "hegrenade" || carrier == "grenade";
                Field(Kind.Choice, "Works like (carrier)", P("carrier"), Mods.GunCarriers.Select(c => (c, c)).Concat(Guns()).ToArray(), then: Again);
                Field(Kind.List, "Only on these maps", P("maps"));
                Head("Models");
                Field(Kind.Model, "In first person", P("viewModel"));
                HandsOf(P);
                Field(Kind.Model, "In others' hands", P("playerModel"));
                Field(Kind.Choice, "How a soldier holds it", P("hold"), Holds, none: "Like the carrier");
                if (knife)
                {
                    Head("Attacks");
                    Field(Kind.Number, "Seconds to take it out", P("drawTime"));
                    Field(Kind.Json, "Left button", P("primary"));
                    Field(Kind.Json, "Right button", P("secondary"));
                    Field(Kind.Json, "Reload key", P("special"));
                    Field(Kind.Json, "Power with each hit", P("power"));
                    return;
                }
                var kind = Mods.CarrierKind(carrier);
                if (kind == "melee") // (one of the game's: it hits as that one does)
                {
                    Head("The gun");
                    Field(Kind.Number, "Damage, times", P("gun", "damage"));
                    Field(Kind.Number, "Damage to zombies, times", P("gun", "zombieDamage"));
                    Field(Kind.Number, "With weapon balance, times", P("gun", "balancedDamage"));
                    Shot("Right button", P("altShot"), false, true);
                    Shot("Reload key or both buttons", P("special"), false, true);
                    Head("Script");
                    Field(Kind.Json, "When something happens, do this", P("script"));
                    return;
                }
                if (kind == "grenade" && !grenade)
                    return;
                bool held = carrier == "hegrenade" && doc.Value(P("gun", "held")) is bool inHand && inHand; // (it fires from the hand, like a gun)
                if (!held)
                    Field(Kind.Model, "On the ground", P("worldModel"));
                if (carrier == "hegrenade")
                    Field(Kind.Yes, "It isn't thrown: it fires from the hand", P("gun", "held"), then: Again);
                grenade &= !held;
                if (!grenade)
                {
                    Field(Kind.Sound, "Sounds of its bullets", P("fireSounds"));
                    bool own = doc.Find(P("shot")) != null;
                    Head("The gun");
                    Field(Kind.Number, "Magazine", P("gun", "magazine"));
                    Field(Kind.Number, "Magazines carried besides", P("gun", "magazines"));
                    Field(Kind.Picture, "Icon of its bullets", P("gun", "ammoIcon"));
                    Field(Kind.Number, "Damage, times", P("gun", "damage"));
                    Field(Kind.Number, "Damage to zombies, times", P("gun", "zombieDamage"));
                    Field(Kind.Number, "With weapon balance, times", P("gun", "balancedDamage"));
                    if (own)
                        Field(Kind.Number, "Seconds to reload", P("gun", "reloadTime"));
                    else
                    {
                        Field(Kind.Number, "Speed of fire, times", P("gun", "rate"));
                        Field(Kind.Number, "Recoil, times", P("gun", "recoil"));
                        Field(Kind.Yes, "A sniper rifle: crosshair without the scope", P("gun", "crosshair"));
                    }
                }
                if (carrier.StartsWith("weapon_"))
                    carrier = carrier.Substring(7);
                if (carrier == "mp5navy" || grenade || Mods.GunCarriers.Contains(carrier)) // (the others fire as the game's weapon does)
                    Shot("Left button", P("shot"), grenade, false);
                if (!grenade)
                {
                    Shot("Right button", P("altShot"), false, true);
                    Shot("Reload key or both buttons", P("special"), false, true);
                    Head("Script");
                    Field(Kind.Json, "When something happens, do this", P("script"));
                }
                return;
            }
            if (e.Group == "paints")
            {
                Field(Kind.Choice, "The game's weapon", P("weapon"), Mods.GunCarriers.Select(c => (c, c)).Concat(Guns(false)).ToArray());
                Field(Kind.Choice, "How the player gets it", P("get"), Mods.PaintWays.Select(w => (w.Way, w.Text)).ToArray(), then: Again, none: Mods.PaintWays[0].Text);
                if (S("get") == "shop")
                    Field(Kind.Number, "Price, in medals", P("price"));
                Head("Another picture on the game's models");
                Field(Kind.Picture, "In first person", P("viewTexture"));
                Field(Kind.Picture, "For everybody else", P("playerTexture"));
                Head("Or models of its own");
                Field(Kind.Model, "In first person", P("viewModel"));
                HandsOf(P);
                Field(Kind.Model, "In others' hands", P("playerModel"));
                Field(Kind.Model, "On the ground", P("worldModel"));
                return;
            }
            Field(e.Group == "characters" ? Kind.Player : Kind.Model, "Model", P("model"));
            if (e.Group == "characters")
            {
                Field(Kind.Model, "Or made of the game's", P("from"));
                Field(Kind.List, "Without its parts", P("fromHide"));
                Field(Kind.Number, "Times as big", P("fromScale"));
                Field(Kind.Choice, "Team", P("team"), new[] { ("ct", "Counter-Terrorists"), ("t", "Terrorists") });
                Field(Kind.Choice, "Plays as", P("class"), Classes(), none: "An ordinary soldier");
                Field(Kind.Choice, "Hands", P("hands"), new[] { ("male", "A man's"), ("female", "A woman's") });
                Field(Kind.Picture, "Gloves and skin", P("handTexture"));
                body.Controls.Add(new Label { Text = Lang.T("Empty: they're made from its model."), ForeColor = Theme.Muted, Bounds = new Rectangle(Left + 210, top - 6, 406, 22), UseMnemonic = false });
                top += 20;
                bool Woman() => (doc.Value(P("hands")) as string ?? "").Equals("female", StringComparison.OrdinalIgnoreCase);
                foreach (var (text, does) in new (string, Action)[] { ("Save the ones of its model, to retouch...", () => SaveHands(Woman(), doc.Value(P("model")) as string ?? "")), ("Save the game's, to paint over...", () => SaveHands(Woman(), null)) })
                {
                    var save = new FlatButton { Text = Lang.T(text), Font = Theme.Display(15), Bounds = new Rectangle(Left + 210, top, 406, 28) };
                    save.Click += (s, a) => does();
                    body.Controls.Add(save);
                    top += 34;
                }
                top += 4;
            }
            else
            {
                if (e.Group == "accessories")
                    Field(Kind.Choice, "Place", P("place"), new[] { ("head", "Head"), ("back", "Back"), ("body", "Body") });
                Field(Kind.Numbers, "Forward, right, up", P("offset"));
                Field(Kind.Number, "Turned (degrees)", P("yaw"));
                Field(Kind.Number, "Size", P("scale"));
            }
            if (e.Group == "characters")
                Field(Kind.Yes, "Bots can choose it too", P("bots"), yes: true);
            else
                Field(Kind.Number, "Bots that wear it, of each 100", P("bots"));
            if (e.Group == "characters")
                Character(P);
            if (e.Group == "pets")
            {
                Field(Kind.Number, "Speed", P("speed"));
                Field(Kind.Number, "Distance to its owner", P("distance"));
                Field(Kind.Yes, "It flies", P("fly"));
                Field(Kind.Text, "Animation standing", P("idle"));
                Field(Kind.Text, "Animation walking", P("walk"));
                Shot("What it fires", P("shot"), false, false);
                if (doc.Find(P("shot")) != null)
                    Field(Kind.Number, "Fires at enemies this near", P("range"));
            }
        }

        // a music kit's songs, each moment's in its folder (ModMusic.cs), and how long they last
        static readonly (string Key, string Text, int Usual)[] Moments =
        {
            ("start", "The round begins", 15), ("win", "Your side wins it", 12), ("lose", "Your side loses it", 12), ("draw", "Nobody wins it", 12), ("mvp", "You are the best of it", 12),
            ("bomb", "The bomb is planted", 0), ("defused", "The bomb is defused", 10), ("death", "You die", 6), ("lobby", "In the lobby", 0),
        };

        void MusicKit(Func<object[], object[]> P)
        {
            object[] K(params object[] k) => P(k);
            string folder = Mods.KitFolder(mod, doc.Value(K("id")) as string ?? "", doc.Value(K("folder")) as string ?? "");
            if (folder == null)
                return;
            Flush();
            foreach (var (key, text, usual) in Moments)
            {
                var songs = Mods.KitSongs(folder, key);
                int at = top;
                body.Controls.Add(new Label { Text = Lang.T(text), ForeColor = Theme.Text, AutoSize = false, Bounds = new Rectangle(Left, at, 200, 28), TextAlign = ContentAlignment.MiddleLeft });
                body.Controls.Add(new Label
                {
                    Text = songs.Count == 0 ? Lang.T("The game's own") : string.Join(", ", songs.Select(Path.GetFileName)), ForeColor = Theme.Muted, AutoSize = false,
                    AutoEllipsis = true, Bounds = new Rectangle(Left + 210, at, 190, 28), TextAlign = ContentAlignment.MiddleLeft,
                });
                var add = new FlatButton { Text = Lang.T("Songs..."), Font = Theme.Display(15), Bounds = new Rectangle(Left + 406, at, 96, 28), AccessibleName = Lang.T(text) };
                add.Click += (s, a) =>
                {
                    using (var d = new OpenFileDialog { Filter = "MP3 (*.mp3)|*.mp3", Multiselect = true, Title = Lang.T(text) })
                        if (d.ShowDialog(this) == DialogResult.OK)
                            Try(() =>
                            {
                                Directory.CreateDirectory(Path.Combine(folder, key));
                                foreach (var f in d.FileNames)
                                    File.Copy(f, Path.Combine(folder, key, Path.GetFileName(f)), true);
                                Again();
                            });
                };
                body.Controls.Add(add);
                if (songs.Count > 0)
                {
                    var none = new FlatButton { Text = Lang.T("Remove"), Font = Theme.Display(15), Bounds = new Rectangle(Left + 508, at, 108, 28), AccessibleName = Lang.T(text) };
                    tips.SetToolTip(none, Lang.T("Its songs go to the Recycle Bin."));
                    none.Click += (s, a) => Try(() =>
                    {
                        foreach (var f in songs)
                            Microsoft.VisualBasic.FileIO.FileSystem.DeleteFile(f, Microsoft.VisualBasic.FileIO.UIOption.OnlyErrorDialogs, Microsoft.VisualBasic.FileIO.RecycleOption.SendToRecycleBin);
                        Again();
                    });
                    body.Controls.Add(none);
                }
                top += 34;
            }
            top += 6;
            body.Controls.Add(new Label { Text = Lang.T("How many seconds each one lasts before it fades away. 0: to its end."), ForeColor = Theme.Muted, AutoSize = false, Bounds = new Rectangle(Left, top, 620, 22) });
            top += 26;
            foreach (var (key, text, usual) in Moments)
                if (key != "lobby")
                    Field(Kind.Number, text, K("seconds", key), fallback: usual.ToString());
        }

        // the pictures of it, taken of its model (ModPhotoForm.cs)
        void Camera(Entry e, Func<object[], object[]> P)
        {
            Flush();
            var b = new FlatButton { Text = Lang.T("Take pictures..."), Font = Theme.Display(16), Bounds = new Rectangle(Left + 210, top, 200, 32) };
            tips.SetToolTip(b, Lang.T("Its pictures, of its own model. Those it doesn't have are taken by the launcher."));
            b.Click += (s, a) =>
            {
                string S(string key) => (doc.Value(P(new object[] { key })) as string ?? "").Trim().Replace('\\', '/');
                ModScene Scene()
                {
                    var carrier = (e.Group == "paints" ? S("weapon") : S("carrier")).ToLowerInvariant();
                    return new ModScene
                    {
                        Group = e.Group, Carrier = e.Group == "characters" ? "ak47" : carrier.StartsWith("weapon_") ? carrier.Substring(7) : carrier, Place = S("place").ToLowerInvariant(),
                        Paint = S("viewTexture"), Files = new[] { e.Group == "weapons" || e.Group == "paints" ? S("viewModel") : S("model"), "", "" },
                    };
                }
                var c = Scene().Carrier;
                bool small = e.Group == "weapons" ? c == "hegrenade" || c == "grenade" : e.Group == "pets" && (S("item").Equals("equipment", StringComparison.OrdinalIgnoreCase) || S("item") == "" && doc.Find(P(new object[] { "shot" })) != null);
                bool terrorist = S("team") != "" ? S("team").StartsWith("t", StringComparison.OrdinalIgnoreCase) : e.Group == "characters" && Classes().Any(k => k.Item1.Equals(S("class"), StringComparison.OrdinalIgnoreCase) && k.Item2.EndsWith("(T)"));
                Windows.Open(Mine("pictures"), this, () => new ModPhotoForm(game, mod, e.Group, Scene, small, terrorist, key => doc.Value(P(new object[] { key })), (key, now) => { if (now == null) doc.Remove(P(new object[] { key })); else doc.Set(MiniJson.Serialize(now), P(new object[] { key })); Again(); }), this, true);
            };
            body.Controls.Add(b);
            top += 42;
        }

        // a character's ability, scenario levels and voice (mod_characters.inl)
        static readonly (string Value, string Text)[] Abilities =
            { ("none", "None"), ("heal", "Heals"), ("damage", "More damage"), ("armor", "Armor back"), ("speed", "More speed"), ("ammo", "Endless magazine"), ("shield", "Shield"),
              ("explosion", "Blast around"), ("anthem", "Heals and more damage around"), ("invincible", "Nothing hurts for a while") };
        static readonly (string Key, string Text)[] Phrases =
        {
            ("spawn", "Appears"), ("roundstart", "The round starts"), ("win", "The round is won"), ("lose", "The round is lost"), ("hurt", "Hurt"), ("hurthead", "Hurt in the head"),
            ("death", "Dies"), ("kill", "Kills"), ("multikill", "Several kills in a row"), ("killzombie", "Kills a zombie"), ("headshot", "Kills with a headshot"), ("knifekill", "Kills with a knife"), ("revenge", "Revenge"), ("ability", "Uses the ability"),
            ("sprint", "Sprints"), ("sprintend", "Stops sprinting"), ("deadlyshot", "Deadly Shot"), ("infected", "Infected"), ("grenade", "Throws a grenade"),
        }, Orders =
        {
            ("go", "Go go go"), ("followme", "Follow me"), ("coverme", "Cover me"), ("takepoint", "You take the point"), ("holdposition", "Hold this position"), ("regroup", "Regroup team"),
            ("takingfire", "Taking fire, need assistance"), ("fallback", "Team, fall back"), ("sticktogether", "Stick together, team"), ("getinposition", "Get in position and wait for my go"),
            ("stormthefront", "Storm the front"), ("reportin", "Report in, team"), ("affirmative", "Affirmative"), ("negative", "Negative"), ("enemyspotted", "Enemy spotted"),
            ("enemydown", "Enemy down"), ("backup", "Need backup"), ("sectorclear", "Sector clear"), ("inposition", "I'm in position"), ("reportingin", "Reporting in"),
            ("getout", "Get out of there, it's gonna blow"), ("niceshot", "Nice shot"), ("thanks", "Thanks"), ("help", "Asks for help"), ("asite", "Go to A"), ("bsite", "Go to B"),
        };

        void Character(Func<object[], object[]> P)
        {
            Head("Where it wears hats, bags and other accessories");
            var fit = new FlatButton { Text = Lang.T("Place them in the 3D view..."), Font = Theme.Display(15), Bounds = new Rectangle(Left + 210, top, 300, 28) };
            fit.Click += (s, a) => { See(); seen?.ShowPlaces(); };
            body.Controls.Add(fit);
            top += 38;
            Head("Ability");
            var able = Classes().Where(c => Regex.IsMatch(c.Item1, @"^buffclass(19s\d|2[0-5]s\d|26s[12])(tr|ct)$")).ToList();
            var game = able.Where(c => !Regex.IsMatch(c.Item1, "^buffclass(19s|20s[23])")); // (those have the ones with a name)
            Field(Kind.Choice, "Its ability", P(new object[] { "ability" }), Abilities.Concat(game).ToArray(), none: "The one of who it plays as");
            Field(Kind.Number, "Seconds until the next", P(new object[] { "abilityCooldown" }));
            Field(Kind.Number, "Seconds it lasts", P(new object[] { "abilitySeconds" }));
            Shot("What its ability does besides", P(new object[] { "abilityShot" }), false, false);
            Head("Levels in the scenario modes (first, most)");
            foreach (var (key, text) in new[] { ("health", "Health"), ("damage", "Damage"), ("speed", "Speed"), ("armor", "Armor"), ("ammo", "Ammunition") })
                Field(Kind.Range, text, P(new object[] { "scenario", key }));
            Head("Its voice");
            Field(Kind.Choice, "The rest, said by", P(new object[] { "voicesOf" }), new[] { ("man", "A man's"), ("woman", "A woman's") }.Concat(able).ToArray(), none: "Who it plays as");
            Field(Kind.Number, "Times it speaks per 100 kills", P(new object[] { "voices", "killChance" }));
            foreach (var (key, text) in Phrases)
                Field(Kind.Sound, text, P(new object[] { "voices", key }));
            Head("Its voice on the radio");
            foreach (var (key, text) in Orders)
                Field(Kind.Sound, text, P(new object[] { "voices", key }));
        }

        // a plugin of AMX Mod X, or a mode of the "Other" section made with one (ModPlugins.cs)
        void Plugin(Func<object[], object[]> P)
        {
            string Sma()
            {
                var f = Path.GetFileName((doc.Value(P(new object[] { "file" })) as string ?? "").Replace('/', '\\'));
                return f.Length == 0 ? null : Path.Combine(mod.Folder, "plugins", f);
            }
            Field(Kind.Lines, "Description", P(new object[] { "description" }));
            Field(Kind.Plugin, "Its text (.sma)", P(new object[] { "file" }));
            var modes = ModeNames.Where(m => m.Id != 12 && m.Id != 16 && m.Id != 20).Select(m => (m.Id.ToString(), m.Name)).ToArray();
            Field(Kind.Choice, "It's a mode, played over", P(new object[] { "base" }), modes, then: Again, none: "Not a mode: it runs in every match");
            if (doc.Find(P(new object[] { "base" })) != null)
            {
                Field(Kind.Choice, "Its picture, the one of", P(new object[] { "picture" }), modes, none: "The mode it's played over");
                Field(Kind.Text, "Only on these maps", P(new object[] { "maps" }));
            }
            Flush();
            int x = Left + 210;
            foreach (var (text, does) in new (string, Action)[]
            {
                ("Open its text", () => { if (Sma() is string f && File.Exists(f)) Process.Start("notepad.exe", "\"" + f + "\""); }),
                ("Try to compile it", () => Try(() =>
                {
                    if (!(Sma() is string f && File.Exists(f)))
                        return;
                    var to = Path.Combine(Path.GetTempPath(), "csnz_try_" + Guid.NewGuid().ToString("N") + ".amxx");
                    bool done = Plugins.Compile(game, f, log, out var says, to, Path.GetDirectoryName(f));
                    File.Delete(to);
                    DarkBox.Show(this, (done ? Lang.T("It's right: the launcher can compile it.") : Lang.T("It couldn't be compiled. What the compiler says, with the line's number in brackets:")) +
                        (says.Length > 0 ? "\n\n" + (says.Length > 1500 ? says.Substring(0, 1500) + "..." : says) : ""), mod.Name, MessageBoxButtons.OK, done ? MessageBoxIcon.Information : MessageBoxIcon.Warning);
                })),
                ("How to make one", () => Process.Start(Plugins.Tutorial)),
            })
            {
                var b = new FlatButton { Text = Lang.T(text), Font = Theme.Display(15), Bounds = new Rectangle(x, top + 6, 200, 30) };
                b.Click += (s, a) => does();
                body.Controls.Add(b);
                x += 206;
                if (x + 200 > Left + Wide)
                {
                    x = Left + 210;
                    top += 36;
                }
            }
            top += 44;
        }

        // one of the scenario modes' enemies (custom_enemies.inl)
        void Enemy(Func<object[], object[]> P)
        {
            object[] At(params object[] more) => P(more);
            Field(Kind.Choice, "Made from", At("base"), Scenario.Monsters.Select(m => (m, m)).ToArray(), fallback: "zombi_origin");
            Field(Kind.Model, "Model", At("model"));
            Field(Kind.Number, "Size", At("scale"));
            Field(Kind.Numbers, "Width and height", At("hull"));
            Field(Kind.Numbers, "Which of its model's colours", At("skin"));
            Field(Kind.Numbers, "Glow: red, green, blue", At("glow"));
            Field(Kind.Sound, "Sound when it dies", At("dieSound"));
            Head("In the game's maps");
            Field(Kind.Number, "Of each 100 monsters", At("appears", "chance"));
            Field(Kind.Number, "The most at once", At("appears", "most"));
            Field(Kind.List, "Instead of (none: common)", At("appears", "replaces"));
            Field(Kind.List, "Only on these maps", At("appears", "maps"));
            Head("How strong it is");
            Field(Kind.Number, "Health", At("health"));
            Field(Kind.Number, "Health, times", At("healthTimes"));
            Field(Kind.Number, "Damage", At("damage"));
            Field(Kind.Number, "Damage, times", At("damageTimes"));
            Field(Kind.Number, "Speed", At("speed"));
            Field(Kind.Number, "Speed, times", At("speedTimes"));
            Field(Kind.Number, "Reach of its attack", At("range"));
            Field(Kind.Number, "Seconds between attacks", At("interval"));
            Field(Kind.Number, "Armor", At("armor"));
            Field(Kind.Number, "Money for killing it", At("money"));
            Shot("What it fires", At("shot"), false, false);
            if (doc.Find(At("shot")) != null)
            {
                Field(Kind.Number, "Seconds between shots", At("shotEvery"));
                Field(Kind.Number, "Fires at players this near", At("shotRange"));
                Field(Kind.Number, "Leaves after (seconds)", At("shotDelay"));
            }
            Head("Explodes when it dies");
            Field(Kind.Number, "Damage", At("explode", "damage"));
            Field(Kind.Number, "Radius of the blast", At("explode", "radius"));
            Head("Its model's animations");
            Field(Kind.List, "Animation standing", At("animations", "idle"));
            Field(Kind.List, "Animation walking", At("animations", "walk"));
            Field(Kind.List, "Animation running", At("animations", "run"));
            Field(Kind.List, "Animation attacking", At("animations", "attack"));
            Field(Kind.List, "Animation dying", At("animations", "die"));
        }

        // what a button fires. "": the game's own bullets, or nothing
        void Shot(string title, object[] path, bool grenade, bool alt)
        {
            object[] P(params object[] more) => path.Concat(more).ToArray();
            Head(title);
            var type = (doc.Value(P("type")) as string ?? (doc.Find(path)?.Kind == '{' ? "projectile" : "")).ToLowerInvariant(); // (the game's reader takes it so too)
            var kinds = grenade ? new[] { ("projectile", "Something that flies and explodes") } :
                new[] { ("projectile", "Something that flies and explodes"), ("beam", "A beam or pellets"), ("flame", "Flames"), ("burst", "A blast around you"), ("slash", "A knife's blow") };
            Field(Kind.Choice, "It fires", P("type"), kinds, then: () =>
            {
                if (doc.Find(P("type")) == null) // nothing of its own any more
                    doc.Remove(path);
                Again();
            }, fallback: type, none: path[0] as string == "pets" || path[0] as string == "enemies" || path[0] as string == "characters" ? "Nothing" : "The weapon's own");
            if (type == "")
                return;
            Field(Kind.Number, "Damage", P("damage"));
            var who = path[0] as string;
            bool held = who != "pets" && who != "enemies" && who != "characters"; // nobody's hands: no kick, bullets nor button
            if (who != "enemies")
            {
                Field(Kind.Number, "Damage to zombies", P("zombieDamage"));
                Field(Kind.Number, "With weapon balance", P("balancedDamage"));
            }
            if (!grenade)
            {
                if (who != "enemies" && who != "characters") // (theirs are "shotEvery" and "abilityCooldown")
                    Field(Kind.Number, "Seconds between shots", P("rate"));
                Field(Kind.Number, "How many at once", P("count"));
                Field(Kind.Number, "Spread (degrees)", P("spread"));
                if (held)
                {
                    Field(Kind.Number, "Kick of the view", P("kick"));
                    Field(Kind.Number, "Bullets it takes", P("ammo"));
                }
                if (alt)
                {
                    Field(Kind.Number, "Rounds of its own", P("rounds"));
                    Field(Kind.Number, "The most it can carry", P("maxRounds"));
                    Field(Kind.Number, "Seconds until there's one more", P("roundEvery"));
                    Field(Kind.Number, "Rounds each shot takes", P("cost"));
                    Field(Kind.Text, "Name of this ammunition", P("ammoName"));
                    Field(Kind.Picture, "Icon of this ammunition", P("ammoIcon"));
                }
                if (held)
                    Field(Kind.Yes, "Goes on while the button is held", P("automatic"), yes: true);
            }
            if (type == "projectile")
            {
                Field(Kind.Number, "Radius of the blast", P("radius"));
                Field(Kind.Number, "Size of the fireball", P("explosion"));
                Field(Kind.Text, "Sprite of the blast (.spr)", P("explosionSprite"));
                Field(Kind.Number, "Size of that sprite", P("explosionSize"));
                Field(Kind.Number, "Seconds until it explodes", P("fuse"));
                if (!grenade)
                {
                    Field(Kind.Number, "Speed", P("speed"));
                    Field(Kind.Number, "Speed upwards", P("lift"));
                    Field(Kind.Number, "Rains around you, this far", P("rain"));
                }
                Field(Kind.Number, "Gravity (0 to 1)", P("gravity"));
                Field(Kind.Number, "Bounce (0 to 1)", P("bounce"));
                Field(Kind.Number, "Follows enemies (0 to 10)", P("homing"));
                Field(Kind.Number, "Goes off near an enemy", P("proximity"));
                Field(Kind.Number, "Size", P("scale"));
                Field(Kind.Number, "Spin", P("spin"));
                Field(Kind.Yes, "Stays where it lands", P("stick"));
                Field(Kind.Yes, "Leaves a trail", P("trail"));
                if (held && !grenade)
                {
                    Field(Kind.Number, "Guardian: seconds between attacks", P("guard"));
                    Field(Kind.Yes, "Goes through everyone", P("through"));
                }
            }
            else
            {
                Field(Kind.Number, "Range", P("range"));
                if (type == "beam")
                {
                    Field(Kind.Number, "Enemies it goes through", P("pierce"));
                    Field(Kind.Number, "Radius of the blast", P("radius"));
                    Field(Kind.Yes, "It's seen", P("visible"), yes: true);
                }
                if (type == "flame")
                    Field(Kind.Number, "Barrel it comes from (1 to 4)", P("muzzle"));
            }
            if (held && !grenade)
                Field(Kind.Json, "What it does to you", P("self"));
            Field(Kind.Number, "Pushes enemies", P("push"));
            Field(Kind.Number, "Pushes them up", P("up"));
            Field(Kind.Number, "Burns: damage", P("burn", "damage"));
            Field(Kind.Number, "Burns: seconds", P("burn", "seconds"));
            Field(Kind.Number, "Slows: to this speed", P("slow", "speed"));
            Field(Kind.Number, "Slows: seconds", P("slow", "seconds"));
            if (type != "flame" && type != "slash")
                Field(Kind.Numbers, "Colour: red, green, blue", P("color"));
            if (type == "projectile")
                Field(Kind.Model, "Model", P("model"));
            if (!grenade)
                Field(Kind.Sound, "Sounds", P("sounds"));
            if (type == "slash")
            {
                Field(Kind.Sound, "Sounds when it hits", P("hitSounds"));
                Field(Kind.Sound, "Sounds on a wall", P("wallSounds"));
            }
            if (type == "flame")
                Field(Kind.Sound, "Sounds when it ends", P("endSounds"));
            if (type == "projectile")
            {
                Field(Kind.Sound, "Sounds of the blast", P("explodeSounds"));
                Field(Kind.Sound, "Sounds of its bounces", P("bounceSounds"));
                Field(Kind.Json, "Bursts into", P("split"));
            }
        }

        // the page again, once the box that asked is done
        void Again() => BeginInvoke(new Action(() => { if (!IsDisposed) Open(); }));

        // ---- the boxes
        new const int Left = 16;
        const int Wide = 616, Half = 300;
        bool half; // the next short one goes on the right

        void Flush()
        {
            if (half)
                top += 36;
            half = false;
        }

        void Head(string text)
        {
            Flush();
            body.Controls.Add(new Label { Text = Lang.T(text), Font = Theme.Display(18), ForeColor = Theme.Accent, Bounds = new Rectangle(Left, top + 10, Wide, 26), UseMnemonic = false });
            top += 42;
        }

        static string Number(object v) => v is string s ? s : Convert.ToString(v, CultureInfo.InvariantCulture);

        static bool Numbers(string text, out string json)
        {
            var all = Regex.Split(text.Trim(), @"[\s;,]+");
            json = "[" + string.Join(", ", all) + "]";
            return all.Length == 3 && all.All(n => Regex.IsMatch(n, @"\A-?\d{1,6}(\.\d{1,4})?\z"));
        }

        void Field(Kind kind, string label, object[] path, (string Value, string Text)[] choices = null, Action then = null, bool yes = false, string none = "", string fallback = "")
        {
            var now = doc.Value(path);
            var key = string.Join("/", path);
            label = Lang.T(label);
            bool small = kind == Kind.Number || kind == Kind.Yes || kind == Kind.Range;
            if (!small)
                Flush();
            int x = small && half ? Left + Wide - Half : Left, height = kind == Kind.Lines ? 66 : kind == Kind.Json ? 130 : kind == Kind.Modes ? 200 : 28;
            bool under = kind == Kind.Json || kind == Kind.Modes; // its name above it

            void Put(string json) // null: not set, the game's own
            {
                if (json == null)
                    doc.Remove(path);
                else
                    doc.Set(json, path);
                wrong.Remove(key);
                then?.Invoke();
                seen?.Changed();
            }

            if (kind == Kind.Yes)
            {
                var t = new Toggle { Text = label, Checked = now is bool b ? b : yes, Bounds = new Rectangle(x, top + 2, Half, 28) };
                t.CheckedChanged += (s, e) => Try(() => Put(t.Checked ? "true" : "false"));
                body.Controls.Add(t);
                Next();
                return;
            }

            int name = small ? 206 : under ? Wide : 206;
            var l = new Label { Text = label, ForeColor = Theme.Muted, Bounds = new Rectangle(x, top + 4, name, 24), UseMnemonic = false };
            body.Controls.Add(l);
            if (TextRenderer.MeasureText(label, l.Font).Width > name)
            {
                l.AutoEllipsis = true;
                tips.SetToolTip(l, label);
            }
            var at = under ? new Rectangle(Left, top + 28, Wide, height) : new Rectangle(x + name + 4, top, small ? Half - name - 4 : Wide - name - 4, height);

            if (kind == Kind.Choice)
            {
                var c = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, BackColor = Theme.Panel, ForeColor = Theme.Text, Bounds = at, AccessibleName = label };
                var values = new List<string> { "" };
                c.Items.Add(none.Length > 0 ? Lang.T(none) : "-");
                foreach (var (value, text) in choices)
                {
                    values.Add(value);
                    c.Items.Add(Lang.T(text));
                }
                bool digits = choices.Length > 0 && choices.All(o => o.Value.All(char.IsDigit)); // (a mode's number is written as one)
                var have = now == null ? fallback : Number(now);
                if (!values.Contains(have, StringComparer.OrdinalIgnoreCase))
                {
                    values.Add(have);
                    c.Items.Add(have);
                }
                c.SelectedIndex = values.FindIndex(v => v.Equals(have, StringComparison.OrdinalIgnoreCase));
                c.SelectedIndexChanged += (s, e) => Try(() => Put(c.SelectedIndex == 0 ? null : digits ? values[c.SelectedIndex] : MiniJson.Serialize(values[c.SelectedIndex])));
                c.MouseWheel += (s, e) => ((HandledMouseEventArgs)e).Handled = !c.DroppedDown; // (the page rolls, the choice stays)
                body.Controls.Add(c);
                Next();
                return;
            }

            if (kind == Kind.Modes)
            {
                var c = new CheckedListBox { Bounds = at, CheckOnClick = true, MultiColumn = true, ColumnWidth = 196, IntegralHeight = false, BorderStyle = BorderStyle.None, BackColor = Theme.Panel, ForeColor = Theme.Text, AccessibleName = label };
                var on = (now as List<object> ?? new List<object>()).Select(v => { try { return Convert.ToInt32(v); } catch { return -1; } }).ToList();
                foreach (var m in ModeNames)
                    c.Items.Add(m.Name, on.Contains(m.Id));
                var others = on.Where(i => i >= 0 && ModeNames.All(m => m.Id != i)).ToList(); // (one that's not here stays)
                c.ItemCheck += (s, e) => BeginInvoke(new Action(() => Try(() =>
                {
                    var ids = c.CheckedIndices.Cast<int>().Select(i => ModeNames[i].Id).Concat(others).ToList();
                    Put(ids.Count == 0 ? null : "[" + string.Join(", ", ids) + "]");
                })));
                body.Controls.Add(c);
                Next();
                return;
            }

            bool pick = kind == Kind.Model || kind == Kind.Player || kind == Kind.Sound || kind == Kind.Icon || kind == Kind.Picture || kind == Kind.Plugin, listed = kind == Kind.List || kind == Kind.Sound;
            var box = new TextBox { Bounds = at, BackColor = Theme.Panel, ForeColor = Theme.Text, BorderStyle = BorderStyle.FixedSingle, AccessibleName = label };
            if (pick)
                box.Width -= 40;
            if (kind == Kind.Lines || kind == Kind.Json)
            {
                box.Multiline = true;
                box.Height = height;
                box.ScrollBars = ScrollBars.Vertical;
            }
            if (kind == Kind.Json)
            {
                box.Font = new Font("Consolas", 9.5f);
                box.AcceptsReturn = box.AcceptsTab = true;
                box.WordWrap = false;
                box.ScrollBars = ScrollBars.Both;
                ModsForm.Dark(box);
            }
            box.Text = kind == Kind.Json ? (doc.Copy(path) ?? "").Replace("\n", "\r\n") : now is List<object> items ? string.Join(", ", items.Select(Number)) :
                now == null || now is Dictionary<string, object> ? "" : Number(now).Replace("\r\n", "\n").Replace("\n", "\r\n");
            box.TextChanged += (s, e) =>
            {
                var text = box.Text.Trim();
                string json = null;
                bool ok = true;
                if (text.Length == 0)
                    ok = !(path.Last() as string == "id");
                else if (kind == Kind.Number)
                {
                    json = text.Replace(',', '.');
                    ok = Regex.IsMatch(json, @"\A-?\d{1,7}(\.\d{1,4})?\z");
                }
                else if (kind == Kind.Numbers)
                    ok = Numbers(text, out json);
                else if (kind == Kind.Range) // 25, or 5, 25
                {
                    var two = Regex.Match(text, @"\A(\d{1,2})(?:[\s,;-]+(\d{1,2}))?\z");
                    json = two.Groups[2].Success ? "[" + two.Groups[1].Value + ", " + two.Groups[2].Value + "]" : two.Groups[1].Value;
                    ok = two.Success;
                }
                else if (kind == Kind.Json)
                    json = text.Replace("\r\n", "\n");
                else if (listed)
                    json = "[" + string.Join(", ", text.Split(',').Select(t => t.Trim()).Where(t => t.Length > 0).Select(t => MiniJson.Serialize(t))) + "]";
                else
                    json = MiniJson.Serialize(text.Replace("\r\n", "\n"));
                try
                {
                    if (ok)
                        Put(json);
                }
                catch (FormatException) { ok = false; }
                if (!ok)
                    wrong[key] = (Chosen?.Name ?? "") + ": " + label;
                box.ForeColor = ok ? Theme.Text : Theme.Bad;
            };
            body.Controls.Add(box);
            if (pick)
            {
                var b = new FlatButton { Text = "...", Font = Theme.Display(15), Bounds = new Rectangle(at.Right - 34, top, 34, 28), AccessibleName = label };
                b.Click += (s, e) =>
                {
                    if (kind != Kind.Model && kind != Kind.Player)
                    {
                        Pick(kind, box);
                        return;
                    }
                    var menu = new ContextMenuStrip { ShowImageMargin = false };
                    menu.Items.Add(Lang.T("A file of this PC..."), null, (x, y) => Pick(kind, box));
                    menu.Items.Add(Lang.T("One of the game's..."), null, (x, y) => PickOfGame(kind, path, box));
                    menu.Closed += (x, y) => BeginInvoke(new Action(menu.Dispose));
                    menu.Show(b, new Point(0, b.Height));
                };
                body.Controls.Add(b);
            }
            Next();

            void Next()
            {
                if (small && !half)
                {
                    half = true;
                    return;
                }
                half = false;
                top += under ? height + 38 : height + 8;
            }
        }

        (string, string)[] classes;
        (string, string)[] Classes()
        {
            if (classes == null)
                try { classes = Mods.Classes(game).ToArray(); }
                catch (Exception) { return new (string, string)[0]; }
            return classes;
        }

        readonly (string, string)[][] guns = new (string, string)[2][];
        (string, string)[] Guns(bool all = true)
        {
            int k = all ? 1 : 0;
            if (guns[k] == null)
                try { guns[k] = Mods.Guns(game, all).ToArray(); }
                catch (Exception) { return new (string, string)[0]; }
            return guns[k];
        }

        // the game's own hands as a picture, for "handTexture"
        void HandsOf(Func<object[], object[]> P) => Field(Kind.Choice, "Hands", P(new object[] { "hands" }), new[] { ("own", "The ones of the model") }, none: "Those of whoever carries it");

        // model: a character's, for the ones made from it; null: the game's
        // (ModZombies.cs)
        void ZombieLook(Func<object[], object[]> P)
        {
            object[] At(string key) => P(new object[] { key });
            Field(Kind.Choice, "Zombie", At("class"), Mods.ZombieClasses.Select(c => (c.Class, c.Title)).ToArray(), none: "Any");
            Head("Another picture on the game's models");
            Field(Kind.Picture, "On its body", At("texture"));
            Field(Kind.Picture, "On its claws", At("handTexture"));
            var save = new FlatButton { Text = Lang.T("Save the game's, to paint over them..."), Font = Theme.Display(15), Bounds = new Rectangle(Left + 210, top, 406, 28) };
            save.Click += (s, a) =>
            {
                var cls = (doc.Value(At("class")) as string ?? "normal").Trim().ToLowerInvariant();
                if (!Mods.ZombieClasses.Any(c => c.Class == cls))
                    cls = "normal";
                using (var d = new FolderBrowserDialog { SelectedPath = mod.Folder })
                    if (d.ShowDialog(this) == DialogResult.OK)
                        Try(() => Mods.SaveZombiePictures(game, cls, d.SelectedPath));
            };
            body.Controls.Add(save);
            top += 38;
            Head("Or models of its own");
            Field(Kind.Player, "Model", At("model"));
            Field(Kind.Model, "Claws", At("hands"));
            Field(Kind.Number, "Bots that wear it, of each 100", At("bots"));
        }

        void SaveHands(bool woman, string model)
        {
            using (var d = new SaveFileDialog { Filter = "PNG|*.png", FileName = woman ? "hands_woman.png" : "hands_man.png", InitialDirectory = mod.Folder })
                if (d.ShowDialog(this) == DialogResult.OK)
                    Try(() =>
                    {
                        if (model != null)
                            Mods.SaveMadeHands(game, mod, model.Trim().Replace('\\', '/'), woman, d.FileName);
                        else if (!Mods.SaveGameHands(game, woman, d.FileName))
                            throw new Exception(Lang.T("The game's hands couldn't be read."));
                    });
        }

        void PickOfGame(Kind kind, object[] path, TextBox box)
        {
            var last = path.Last() as string ?? "";
            int which = kind == Kind.Player ? 3 : last == "viewModel" ? 0 : last == "playerModel" ? 1 : last == "worldModel" ? 2 : path[0] as string == "accessories" ? 4 : -1;
            var f = Windows.Open(Mine("models"), this, () => new GameModelsForm(game, which < 0 ? null : GameModels.Kinds[which], true), this, true);
            f.FormClosed += (s, e) =>
            {
                if (f.Chosen == null || IsDisposed)
                    return;
                if (!box.IsDisposed)
                    box.Text = f.Chosen;
                else // (another thing of the mod is on the page now)
                    Try(() => { doc.Set(MiniJson.Serialize(f.Chosen), path); Again(); });
                Activate();
            };
        }

        void Pick(Kind kind, TextBox box)
        {
            var filter = kind == Kind.Plugin ? "AMX Mod X (*.sma)|*.sma" : kind == Kind.Picture ? "PNG, JPG, BMP, TGA|*.png;*.jpg;*.jpeg;*.bmp;*.tga" : kind == Kind.Icon ? "PNG, JPG|*.png;*.jpg;*.jpeg" : kind == Kind.Sound ? "WAV|*.wav" : kind == Kind.Player ? "MDL|*.mdl" : "MDL, SPR|*.mdl;*.spr";
            using (var d = new OpenFileDialog { Filter = filter, InitialDirectory = mod.Folder, Multiselect = kind == Kind.Sound })
                if (d.ShowDialog(this) == DialogResult.OK)
                    Try(() =>
                    {
                        var all = d.FileNames.Select(f => Mods.Bring(mod, f, kind == Kind.Plugin ? "plugin" : kind == Kind.Picture ? "paint" : kind == Kind.Icon ? "icon" : kind == Kind.Sound ? "sound" : kind == Kind.Player ? "player" : "model")).ToList();
                        box.Text = string.Join(", ", all);
                    });
        }
    }
}
