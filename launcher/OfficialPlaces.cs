// Where the characters of the Official Expansion wear the game's hats, bags and the rest, put right by hand in the 3D view (the Mods
// window, "Adjust its accessories..."). What's moved is kept in official-places.json, next to the launcher and apart from the
// expansion's own mod.json, so an update doesn't take it away: { "<the character's id>": { "head": { "move": [...], ... } } }, as "places"
// in a mod.json. "Save as a file..." is for sending it to the project, that puts it in the expansion for everybody (mod/tools/official_places.py).
using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace CsnzLauncher
{
    sealed class OfficialPlaces : Form
    {
        public static string FileName => Path.Combine(Paths.Root, "official-places.json");

        static List<Dictionary<string, object>> Characters(Dictionary<string, object> json) =>
            json.TryGetValue("characters", out var c) && c is System.Collections.IEnumerable l ? l.OfType<Dictionary<string, object>>().ToList() : new List<Dictionary<string, object>>();
        static string Id(Dictionary<string, object> c) => c.TryGetValue("id", out var v) ? v as string ?? "" : "";

        // over the expansion's own, when it's read (Mods.OurCharacters)
        public static void Over(Dictionary<string, object> json, Logger log)
        {
            if (!File.Exists(FileName))
                return;
            try
            {
                var all = MiniJson.Parse(File.ReadAllText(FileName, Encoding.UTF8)) as Dictionary<string, object> ?? throw new FormatException("{ }");
                foreach (var c in Characters(json))
                    if (all.TryGetValue(Id(c), out var p) && p is Dictionary<string, object>)
                        c["places"] = p;
            }
            catch (Exception ex) { log?.Invoke("official-places.json: " + ex.Message); }
        }

        readonly Mods.Mod mod;
        readonly Logger log;
        readonly List<Dictionary<string, object>> people;
        readonly JsonText doc;
        readonly ListBox list = new ListBox { Bounds = new Rectangle(16, 92, 288, 270), BorderStyle = BorderStyle.None, IntegralHeight = false, ItemHeight = 28, DrawMode = DrawMode.OwnerDrawFixed, BackColor = Theme.Field, ForeColor = Theme.Text };
        readonly ModView view;
        string saved;

        OfficialPlaces(string game, Mods.Mod mod, Logger log)
        {
            this.mod = mod;
            this.log = log;
            people = Characters(mod.Json);
            // (only what the 3D view asks about them)
            doc = new JsonText(MiniJson.Serialize(new Dictionary<string, object> { { "characters", people.Select(c => c.Where(k => k.Key != "abilityShot" && k.Key != "description")
                .ToDictionary(k => k.Key, k => k.Value)).ToList() } }));
            saved = Mine();
            Text = Lang.T("Adjust its accessories...").TrimEnd('.');
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            ClientSize = new Size(320, 640);
            Controls.Add(new Label { Text = Lang.T("Choose a character, then a place and an accessory in the 3D view, and move it until it fits. All the accessories of that place move the same."), ForeColor = Theme.Muted, Bounds = new Rectangle(16, 10, 288, 78), UseMnemonic = false });
            Theme.Dark(list);
            ModsForm.Dark(list);
            foreach (var c in people)
                list.Items.Add(c.TryGetValue("name", out var n) ? n as string ?? Id(c) : Id(c));
            list.DrawItem += (s, e) =>
            {
                if (e.Index < 0)
                    return;
                using (var b = new SolidBrush((e.State & DrawItemState.Selected) != 0 ? Theme.AccentDark : Theme.Field))
                    e.Graphics.FillRectangle(b, e.Bounds);
                TextRenderer.DrawText(e.Graphics, (string)list.Items[e.Index] + (doc.Find("characters", e.Index, "places") != null ? "  \u2713" : ""), Font,
                    new Rectangle(e.Bounds.X + 8, e.Bounds.Y, e.Bounds.Width - 12, e.Bounds.Height), Theme.Text, TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
            };
            Controls.Add(list);
            FlatButton Button(string text, int y, Action click, bool primary = false)
            {
                var b = new FlatButton { Text = Lang.T(text), Primary = primary, Font = Theme.Display(15), Bounds = new Rectangle(16, y, 288, 34) };
                b.Click += (s, e) => { try { click(); } catch (Exception ex) { log(ex.Message); DarkBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning); } };
                Controls.Add(b);
                return b;
            }
            Button("Copy this one's to all the others", 376, () =>
            {
                int from = list.SelectedIndex;
                if (from < 0 || DarkBox.Show(this, Lang.T("Every character gets the places of the one that's chosen, over its own. Go on?"), Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes)
                    return;
                var raw = doc.Raw("characters", from, "places");
                for (int i = 0; i < people.Count; i++)
                    if (i != from && (raw != null || doc.Find("characters", i, "places") != null))
                        doc.Set(raw, "characters", i, "places");
                list.Invalidate();
            });
            Button("Start this one again", 418, () =>
            {
                if (list.SelectedIndex < 0 || doc.Find("characters", list.SelectedIndex, "places") == null)
                    return;
                doc.Set(null, "characters", list.SelectedIndex, "places");
                view.Changed();
                list.Invalidate();
            });
            Button("Save as a file...", 460, () =>
            {
                using (var d = new SaveFileDialog { Filter = "JSON|*.json", FileName = "official-places.json" })
                    if (d.ShowDialog(this) == DialogResult.OK)
                        File.WriteAllText(d.FileName, Mine(), new UTF8Encoding(false));
            });
            Controls.Add(new Label { Text = Lang.T("Saved, it's yours in the game from the next time you press Play. The file is for sending it to the project, so everybody gets it."), ForeColor = Theme.Muted, Bounds = new Rectangle(16, 500, 288, 84), UseMnemonic = false });
            Button("Save", 592, () => { Save(); Close(); }, true);

            view = new ModView(game, mod, p => doc.Value(p), (json, p) => doc.Set(json, p), () => list.Invalidate());
            list.SelectedIndexChanged += (s, e) =>
            {
                if (list.SelectedIndex < 0)
                    return;
                int place = view.Place;
                view.Look("characters", new object[] { "characters", list.SelectedIndex });
                view.ShowPlaces(place);
            };
            Shown += (s, e) =>
            {
                var room = Screen.FromControl(this).WorkingArea;
                Location = new Point(Math.Max(room.Left, Math.Min(Left, room.Right - Width - view.Width - 8)), Top);
                view.Location = new Point(Math.Min(Right + 8, room.Right - view.Width), Math.Max(room.Top, Math.Min(Top, room.Bottom - view.Height)));
                view.Show(this);
                list.SelectedIndex = people.Count > 0 ? 0 : -1;
            };
            view.FormClosed += (s, e) => { if (!Disposing && !IsDisposed) Close(); };
            FormClosing += (s, e) =>
            {
                if (Mine() == saved)
                    return;
                var how = DarkBox.Show(this, Lang.T("Save the changes?"), Text, MessageBoxButtons.YesNoCancel, MessageBoxIcon.Question, new[] { Lang.T("Save"), Lang.T("Don't save") });
                e.Cancel = how == DialogResult.Cancel;
                if (how == DialogResult.Yes)
                    try { Save(); }
                    catch (Exception ex) { e.Cancel = true; log(ex.Message); DarkBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning); }
            };
        }

        // the places of all of them, a line for each
        string Mine()
        {
            var lines = new List<string>();
            for (int i = 0; i < people.Count; i++)
                lines.Add("  " + MiniJson.Serialize(Id(people[i])) + ": " + MiniJson.Serialize(doc.Value("characters", i, "places") ?? new Dictionary<string, object>()));
            return "{\r\n" + string.Join(",\r\n", lines) + "\r\n}\r\n";
        }

        void Save()
        {
            var now = Mine();
            if (now == saved && File.Exists(FileName))
                return;
            var fresh = FileName + ".new";
            File.WriteAllText(fresh, now, new UTF8Encoding(false));
            if (File.Exists(FileName))
                File.Replace(fresh, FileName, null);
            else
                File.Move(fresh, FileName);
            saved = now;
            log("The places of the Official Expansion's accessories are kept in " + FileName);
        }

        public static void Edit(Form owner, string game, Mods.Mod mod, Logger log) 
        {
            var was = owner.Cursor;
            owner.Cursor = Cursors.WaitCursor;
            try
            {
                if (mod.Bodies.Count == 0)
                    Mods.MakeBodies(game, mod, log);
                Windows.Open("official-places", owner, () => new OfficialPlaces(game, mod, log));
            }
            catch (Exception ex) { log(ex.Message); DarkBox.Show(owner, ex.Message, mod.Name, MessageBoxButtons.OK, MessageBoxIcon.Warning); }
            finally { owner.Cursor = was; }
        }

        // for the tests: the window with one of them, into a picture
        public static void Test(string game, string file, int who, int place, double far)
        {
            var m = Mods.Officials(game).First();
            Mods.MakeBodies(game, m, Console.WriteLine);
            using (var f = new OfficialPlaces(game, m, Console.WriteLine) { StartPosition = FormStartPosition.Manual, Location = new Point(-3000, 0) })
            {
                f.Show();
                void Wait(int seconds)
                {
                    for (var until = DateTime.Now.AddSeconds(seconds); DateTime.Now < until;)
                        Application.DoEvents();
                }
                Wait(1);
                f.list.SelectedIndex = who;
                f.view.ShowPlaces(place, true);
                Wait(8);
                using (var all = new Bitmap(f.Width + f.view.Width, Math.Max(f.Height, f.view.Height)))
                {
                    f.DrawToBitmap(all, new Rectangle(Point.Empty, f.Size));
                    f.view.DrawToBitmap(all, new Rectangle(new Point(f.Width, 0), f.view.Size));
                    using (var seen = f.view.Seen(480, 300, far))
                    using (var g = Graphics.FromImage(all))
                        if (seen != null)
                            g.DrawImage(seen, f.Width + 40, 110);
                    all.Save(file);
                }
            }
        }
    }
}
