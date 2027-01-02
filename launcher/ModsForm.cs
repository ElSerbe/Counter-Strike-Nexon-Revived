// The mods window (the Mods button under Logs, or More > Mods...): a list like a workshop's, each mod with its icon, author, what it
// adds and its switch, and the chosen one's details beside it. Two tabs: the mods in <game>\Mods (Mods.cs), and the ones other
// players share on GameBanana (Catalog.cs), both with a search, a filter by what they add and an order. A mod's file dropped on the window is installed. What's on here is what the next Play takes.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace CsnzLauncher
{
    class ModsForm : Form
    {
        // a line of the list: a mod that's here, one of the shared list, or both
        class Item
        {
            public Mods.Mod Mod;
            public Catalog.Entry Entry;
            public Catalog.Got Got;
            public string Key => Mod != null ? "m:" + Path.GetFileName(Mod.Folder).TrimStart('_') : "e:" + Entry.Id;
            public string Name => Mod?.Name ?? Entry.Name;
            public string Author => Mod != null && Mod.Author.Length > 0 ? Mod.Author : Entry?.Author ?? "";
            public string ModVersion => Mod?.ModVersion ?? Entry.ModVersion;
            public string Description => Mod != null && Mod.Description.Length > 0 ? Mod.Description : Entry?.Description ?? "";
            public List<string> Tags => Mod?.Tags ?? Entry.Tags;
            public long Bytes => Mod?.Bytes ?? Entry.Size;
            public bool Newer => Entry != null && Got != null && Entry.Cant == null && Got.Sha256 != Entry.Sum;
            // when its author last changed it
            public DateTime Updated => Entry != null && !Newer && Entry.Updated.Year > 2000 || Mod == null ? Entry.Updated : Mod.Updated;
        }

        readonly string game;
        readonly Logger log;
        readonly Settings settings;
        readonly CardTab mineTab = new CardTab { Text = "Installed", Selected = true }, getTab = new CardTab { Text = "Get more mods" };
        readonly TextBox find = new TextBox { Location = new Point(684, 18), Width = 260, BackColor = Theme.Field, ForeColor = Theme.Text, BorderStyle = BorderStyle.FixedSingle };
        readonly Label about = new Label { Location = new Point(16, 52), Size = new Size(928, 38), ForeColor = Theme.Muted };
        readonly Panel list = new Panel { AutoScroll = true, Location = new Point(16, 130), Size = new Size(570, 454), BackColor = Theme.Field };
        readonly Panel details = new Panel { Location = new Point(594, 94), Size = new Size(350, 490), BackColor = Theme.Field };
        readonly ComboBox kinds = Choice(16, 220), order = Choice(244, 200);
        readonly Label count = new Label { Location = new Point(452, 94), Size = new Size(134, 28), ForeColor = Theme.Muted, TextAlign = ContentAlignment.MiddleRight };
        static readonly string[] MineOrders = { "Name", "Last update" }, GetOrders = { "Last update", "Newest", "Most downloaded", "Most liked", "Name" };
        readonly Dictionary<bool, (string Kind, string Order)> picked = new Dictionary<bool, (string, string)> { { false, ("", "Name") }, { true, ("", "Last update") } };
        List<string> kindKeys = new List<string>();
        bool filling;
        readonly HashSet<string> asked = new HashSet<string>(); // pictures on their way, or that didn't come
        readonly Toggle share = new Toggle { Text = "Players of my rooms can get the mods that are only on this PC", Bounds = new Rectangle(16, 593, 640, 26) };
        readonly FlatButton ways = new FlatButton { Text = "How I get their things...", Font = Theme.Display(15), Bounds = new Rectangle(664, 589, 280, 30) };
        readonly List<FlatButton> mineButtons = new List<FlatButton>(), getButtons = new List<FlatButton>();
        readonly Dictionary<string, Bitmap> icons = new Dictionary<string, Bitmap>();
        List<Catalog.Entry> shared = new List<Catalog.Entry>();
        string state = "Loading...", shown, chosen;
        bool busy;
        public bool Getting => busy;

        public ModsForm(string game, Settings settings, Logger log, bool get = false)
        {
            this.settings = settings;
            this.game = game;
            this.log = log;
            Text = Lang.T("Mods");
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterParent;
            ClientSize = new Size(960, 674);
            Controls.AddRange(new Control[] { mineTab, getTab, find, about, kinds, order, count, list, details, share, ways });
            ways.Click += (s, e) => WayMenu(null);
            share.Checked = settings.ShareOwnMods;
            share.CheckedChanged += (s, e) => { settings.ShareOwnMods = share.Checked; settings.Save(); };
            mineTab.Click += (s, e) => Show(false);
            getTab.Click += (s, e) => Show(true);
            getTab.Visible = Catalog.Open;
            foreach (var p in new[] { list, details })
                Dark(p);

            AddButton(mineButtons, "Install from a file...", Pick, true);
            AddButton(mineButtons, "New mod...", New);
            AddButton(mineButtons, "Open the folder", () => Explore(Mods.Folder(game)));
            AddButton(mineButtons, "Mods folder...", ChangeFolder);
            var models = new FlatButton { Text = Lang.T("The game's models"), Font = Theme.Display(15), Bounds = new Rectangle(find.Left - 16 - 226, 14, 226, 30) };
            models.Click += (s, e) => Windows.Open("models", this, () => new GameModelsForm(game));
            Controls.Add(models);
            AddButton(getButtons, "Publish a mod...", PublishMenu);
            AddButton(getButtons, "Open GameBanana", () => Browse(GameBanana.Page));
            kinds.SelectedIndexChanged += (s, e) => Picked((kindKeys.ElementAtOrDefault(kinds.SelectedIndex) ?? "", picked[getTab.Selected].Order));
            order.SelectedIndexChanged += (s, e) => Picked((picked[getTab.Selected].Kind, Orders.ElementAtOrDefault(order.SelectedIndex) ?? "Name"));

            find.TextChanged += (s, e) => Fill();
            find.HandleCreated += (s, e) => SendMessage(find.Handle, 0x1501, (IntPtr)1, Lang.T("Search")); // EM_SETCUEBANNER: grey, while it's empty
            AllowDrop = true;
            DragEnter += (s, e) => e.Effect = Dropped(e).Length > 0 ? DragDropEffects.Copy : DragDropEffects.None;
            DragDrop += (s, e) => { var files = Dropped(e); BeginInvoke(new Action(() => InstallAll(files))); };
            Activated += (s, e) => Fill(); // (files put in by hand meanwhile)
            FormClosing += (s, e) =>
            {
                if (!busy)
                    return;
                e.Cancel = true; // (a mod is on its way: the window goes, and it ends by itself. Asked for again meanwhile, it's this one)
                Hide();
            };
            FormClosed += (s, e) => { foreach (var i in icons.Values) i.Dispose(); };
            Load += async (s, e) =>
            {
                Try(() => Mods.EnsureFolder(game));
                Lang.Apply(this);
                mineTab.SetBounds(16, 14, mineTab.PreferredWidth(), 30);
                getTab.SetBounds(mineTab.Right + 4, 14, getTab.PreferredWidth(), 30);
                Show(get && Catalog.Open);
                if (!Catalog.Open)
                    return;
                try
                {
                    shared = (await Catalog.Fetch(log)).Mods;
                    state = "There are no mods here yet.";
                }
                catch (Exception ex)
                {
                    log("The list of mods: " + ex.Message);
                    state = "The list of mods can't be read right now. Try again later.";
                }
                if (!IsDisposed)
                    Fill();
            };
        }

        [System.Runtime.InteropServices.DllImport("user32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
        static extern IntPtr SendMessage(IntPtr window, int message, IntPtr w, string l);
        internal static void Hint(TextBox box, string text) => SendMessage(box.Handle, 0x1501, (IntPtr)1, text);
        [System.Runtime.InteropServices.DllImport("uxtheme.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
        static extern int SetWindowTheme(IntPtr window, string app, string ids);
        internal static void Dark(Control c) => c.HandleCreated += (s, e) => { try { SetWindowTheme(c.Handle, "DarkMode_Explorer", null); } catch { } };

        static ComboBox Choice(int x, int width) => new ComboBox
        {
            DropDownStyle = ComboBoxStyle.DropDownList, Bounds = new Rectangle(x, 94, width, 28), FlatStyle = FlatStyle.Flat, BackColor = Theme.Field, ForeColor = Theme.Text, MaxDropDownItems = 20,
        };
        string[] Orders => getTab.Selected ? GetOrders : MineOrders;

        void Picked((string Kind, string Order) now)
        {
            if (filling)
                return;
            picked[getTab.Selected] = now;
            list.AutoScrollPosition = Point.Empty;
            Fill();
        }

        // what the filter offers: the labels of the mods in this tab, with how many have each
        void FillChoices(List<Item> items)
        {
            var (kind, by) = picked[getTab.Selected];
            var tags = items.SelectMany(i => i.Tags.GroupBy(t => t.ToLowerInvariant()).Select(g => (g.Key, Name: g.First())))
                .GroupBy(t => t.Key).Select(g => (g.Key, Text: Lang.T(g.First().Name) + " (" + g.Count() + ")")).OrderBy(t => t.Text, StringComparer.CurrentCultureIgnoreCase).ToList();
            var texts = new[] { Lang.T("Everything") }.Concat(tags.Select(t => t.Text)).ToArray();
            var orders = Orders.Select(Lang.T).ToArray();
            filling = true;
            try
            {
                kindKeys = new[] { "" }.Concat(tags.Select(t => t.Key)).ToList();
                if (!kindKeys.Contains(kind)) // (the last mod with it is gone)
                    picked[getTab.Selected] = (kind = "", by);
                if (!kinds.Items.Cast<string>().SequenceEqual(texts))
                {
                    kinds.Items.Clear();
                    kinds.Items.AddRange(texts);
                }
                if (!order.Items.Cast<string>().SequenceEqual(orders))
                {
                    order.Items.Clear();
                    order.Items.AddRange(orders);
                }
                kinds.SelectedIndex = kindKeys.IndexOf(kind);
                order.SelectedIndex = Math.Max(0, Array.IndexOf(Orders, by));
            }
            finally { filling = false; }
        }

        static IEnumerable<Item> InOrder(IEnumerable<Item> items, string by)
        {
            var named = items.OrderBy(i => i.Name, StringComparer.CurrentCultureIgnoreCase);
            return by == "Last update" ? named.OrderByDescending(i => i.Updated) :
                by == "Newest" ? named.OrderByDescending(i => i.Entry?.Added ?? default) :
                by == "Most downloaded" ? named.OrderByDescending(i => i.Entry?.Downloads ?? 0) :
                by == "Most liked" ? named.OrderByDescending(i => i.Entry?.Likes ?? 0) : named;
        }

        static void Browse(string url) { try { Process.Start(url); } catch { } }
        void Explore(string folder) => Try(() => Process.Start("explorer.exe", "\"" + folder + "\""));

        void ChangeFolder()
        {
            if (busy || !Windows.Close("edit:")) // (the mods may move)
                return;
            using (var f = new ModsFolderForm(game, settings, log))
                f.ShowDialog(this);
            Try(() => Mods.EnsureFolder(game));
            shown = null;
            Fill();
        }

        void AddButton(List<FlatButton> row, string text, Action click, bool primary = false)
        {
            var b = new FlatButton { Text = text, Primary = primary, Bounds = new Rectangle(16 + row.Count * 234, 628, 226, 34) };
            b.Click += (s, e) => click();
            row.Add(b);
            Controls.Add(b);
        }

        void Show(bool get)
        {
            mineTab.Selected = !get;
            getTab.Selected = get;
            mineTab.Invalidate();
            getTab.Invalidate();
            mineButtons.ForEach(b => b.Visible = !get);
            getButtons.ForEach(b => b.Visible = get);
            share.Visible = ways.Visible = !get;
            about.Text = Lang.T(get ?
                "Mods shared by other players on GameBanana. The launcher keeps the ones you get up to date, which replaces any changes you made to them: unsubscribe first to keep yours." :
                "Each mod is a folder with all it needs: maps, music, weapons, models, sounds. Drop a mod's file here to install it, or a weapon or player model made for Counter-Strike 1.6 (a .zip or its folder). Changes are taken the next time you press Play.");
            Fill();
        }

        static string[] Dropped(DragEventArgs e) =>
            (e.Data.GetData(DataFormats.FileDrop) as string[] ?? new string[0])
                .Where(f => f.EndsWith(Mods.Extension, StringComparison.OrdinalIgnoreCase) || f.EndsWith(".zip", StringComparison.OrdinalIgnoreCase) ||
                    f.EndsWith(".mdl", StringComparison.OrdinalIgnoreCase) || f.EndsWith(Mods.StudioExt, StringComparison.OrdinalIgnoreCase) || Mods.IsOtherArchive(f) || Directory.Exists(f)).ToArray();

        void Try(Action a)
        {
            try { a(); }
            catch (Exception ex) { log(ex.Message); DarkBox.Show(this, ex.Message, Lang.T("Mods"), MessageBoxButtons.OK, MessageBoxIcon.Warning); }
        }

        void Pick()
        {
            using (var d = new OpenFileDialog { Filter = "Mods (*" + Mods.Extension + ", *.zip, *" + Mods.StudioExt + ", v_*.mdl)|*" + Mods.Extension + ";*.zip;*" + Mods.StudioExt + ";v_*.mdl;*.rar;*.7z", Multiselect = true })
                if (d.ShowDialog(this) == DialogResult.OK)
                    InstallAll(d.FileNames);
        }

        void InstallAll(IEnumerable<string> files)
        {
            Cursor = Cursors.WaitCursor;
            foreach (var f in files)
                Try(() =>
                {
                    Mods.Mod m;
                    if (!Mods.IsOtherArchive(f) && !f.EndsWith(Mods.StudioExt, StringComparison.OrdinalIgnoreCase) && Mods.IsSkin(f)) // a weapon of Counter-Strike 1.6: made into a mod (GunImport.cs)
                    {
                        var how = DarkBox.Show(this, Lang.T("These were made for Counter-Strike 1.6. What do you want of them?\n\nPaint: a skin for the game's weapon. You put it on in the crafting window, and the weapon keeps its stats.\n\nNew weapon: another weapon, next to the game's.\n\nReplace: they are shown in place of the game's, always."),
                            Lang.T("Made for Counter-Strike 1.6"), MessageBoxButtons.AbortRetryIgnore, MessageBoxIcon.Question, new[] { Lang.T("Paint"), Lang.T("New weapon"), Lang.T("Replace") });
                        if (how == DialogResult.Cancel)
                            return;
                        var name = DarkBox.Prompt(this, "The mod's name:", "Made for Counter-Strike 1.6", Mods.SkinName(f));
                        if (string.IsNullOrWhiteSpace(name))
                            return;
                        var get = "inventory";
                        if (how == DialogResult.Abort)
                        {
                            var way = DarkBox.Show(this, Lang.T("How do you get the paint?\n\nInventory: it's there from the first start. You put it on in the crafting window.\n\nDecoder: it comes out of the Custom Paint Jobs decoder, on sale in the Supply Depot.\n\nOn the weapon: you get the weapon with the paint already on."),
                                Lang.T("Made for Counter-Strike 1.6"), MessageBoxButtons.AbortRetryIgnore, MessageBoxIcon.Question, new[] { Lang.T("Inventory"), Lang.T("Decoder"), Lang.T("On the weapon") });
                            if (way == DialogResult.Cancel)
                                return;
                            get = way == DialogResult.Retry ? "decoder" : way == DialogResult.Ignore ? "weapon" : get;
                        }
                        m = Mods.ImportSkin(game, f, name.Trim(), log, how == DialogResult.Ignore ? Mods.SkinAs.Replacement : how == DialogResult.Abort ? Mods.SkinAs.Paint : Mods.SkinAs.New, get);
                    }
                    else
                        m = Mods.Install(game, f, log);
                    chosen = new Item { Mod = m }.Key;
                    if (m.On)
                        ModPlugins.Ask(this, game, m, settings, log);
                });
            Cursor = Cursors.Default;
            Show(false);
        }

        void New()
        {
            var name = DarkBox.Prompt(this, "The new mod's name. Its folder opens with the places for its files.", "New mod", "");
            if (string.IsNullOrWhiteSpace(name))
                return;
            Try(() =>
            {
                var dir = Mods.Create(game, name.Trim());
                chosen = "m:" + Path.GetFileName(dir);
                Explore(dir);
            });
            Fill();
        }

        // ---- the list
        List<Item> Items()
        {
            var got = Catalog.Load(game);
            var mods = Mods.All(game);
            if (getTab.Selected)
                return shared.Select(e =>
                {
                    var g = got.TryGetValue(e.Id, out var x) ? x : null;
                    return new Item { Entry = e, Got = g, Mod = g == null ? null : mods.FirstOrDefault(m => Path.GetFileName(m.Folder).TrimStart('_') == g.Folder) };
                }).ToList();
            return Mods.Officials(game).Select(m => new Item { Mod = m }).Concat(mods.Select(m =>
            {
                var from = got.FirstOrDefault(kv => kv.Value.Folder == Path.GetFileName(m.Folder).TrimStart('_'));
                return new Item { Mod = m, Got = from.Value, Entry = from.Key == null ? null : shared.FirstOrDefault(e => e.Id == from.Key) };
            })).ToList();
        }

        // (nothing is drawn again when nothing changed: the window asks each time it comes to the front)
        void Fill()
        {
            if (busy || IsDisposed)
                return;
            List<Item> items;
            try { items = Items(); }
            catch (Exception ex) { log(ex.Message); return; }
            var words = find.Text.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
            FillChoices(items);
            var (kind, by) = picked[getTab.Selected];
            var found = InOrder(items.Where(i => kind.Length == 0 || i.Tags.Any(t => t.ToLowerInvariant() == kind)).Where(i => words.All(w => (i.Name + " " + i.Author + " " + i.Description + " " + string.Join(" ", i.Tags.Select(Lang.T)))
                .IndexOf(w, StringComparison.CurrentCultureIgnoreCase) >= 0)), by).ToList();
            found = found.OrderByDescending(i => i.Mod?.Ours == true).ToList(); // (the project's own first, in any order)
            var show = found.Take(200).ToList();
            count.Text = found.Count == 0 ? "" : Lang.F("mods: {0}", found.Count);
            var now = getTab.Selected + state + string.Join("\n", show.Select(i => string.Join("|", i.Key, i.Name, i.Author, i.ModVersion, i.Description, i.Mod?.On, i.Mod?.Problem,
                i.Mod?.Files, i.Bytes, i.Updated.Ticks, i.Mod?.Icon, i.Mod?.IconTime.Ticks, i.Got?.Follow, i.Got?.Sha256, i.Entry?.Sum, string.Join(",", i.Tags))));
            if (now == shown)
                return;
            shown = now;
            var at = list.AutoScrollPosition;
            list.SuspendLayout();
            Empty(list);
            list.AutoScrollPosition = Point.Empty;
            int y = 4;
            foreach (var i in show)
            {
                list.Controls.Add(Card(i, y));
                y += 100;
            }
            if (show.Count == 0)
                list.Controls.Add(new Label { Text = Lang.T(items.Count > 0 ? "No mod matches the search." : getTab.Selected ? state : "There are no mods here yet."), ForeColor = Theme.Muted, Bounds = new Rectangle(14, 14, 520, 60) });
            if (found.Count > show.Count)
                list.Controls.Add(new Label { Text = Lang.F("Only the first {0} are shown: use the search or the filter to find the others.", show.Count), ForeColor = Theme.Muted, Bounds = new Rectangle(14, y + 4, 520, 40) });
            list.ResumeLayout();
            list.AutoScrollPosition = new Point(0, -at.Y);
            Choose(show.FirstOrDefault(i => i.Key == chosen) ?? show.FirstOrDefault());
        }

        static void Empty(Control c)
        {
            while (c.Controls.Count > 0)
                c.Controls[0].Dispose();
        }

        ModCard Card(Item i, int y)
        {
            var card = new ModCard
            {
                Key = i.Key, Title = i.Name, Icon = IconOf(i), Picture = PictureOf(i), Tags = i.Tags.Select(Lang.T).ToList(), Bounds = new Rectangle(4, y, 544, 96),
                Line = string.Join(" · ", new[] { i.Author, i.ModVersion, Date(i.Updated) }.Where(s => s.Length > 0)), About = i.Mod?.Problem ?? i.Description, Bad = i.Mod?.Problem != null,
                Mark = i.Newer ? Lang.T("Update available") : getTab.Selected && i.Mod != null ? Lang.T("You have it") : "", MarkNew = i.Newer, Off = i.Mod != null && !i.Mod.On && !getTab.Selected,
            };
            card.Click += (s, e) => Choose(i);
            if (i.Mod != null && !getTab.Selected && !i.Mod.Ours)
            {
                var on = new Toggle { Checked = i.Mod.On, Bounds = new Rectangle(490, 8, 44, 26), AccessibleName = i.Name };
                on.CheckedChanged += (s, e) =>
                {
                    if (i.Mod.On == on.Checked)
                        return;
                    Try(() => Mods.Turn(game, i.Mod, on.Checked));
                    ModEditor.Moved(i.Mod); // (its folder has another name now)
                    if (i.Mod.On)
                        ModPlugins.Ask(this, game, i.Mod, settings, log);
                    if (i.Mod.On != on.Checked)
                        on.Checked = i.Mod.On; // (a file of it is open somewhere)
                    card.Off = !i.Mod.On;
                    card.Invalidate();
                    Choose(i);
                };
                card.Controls.Add(on);
            }
            return card;
        }

        Bitmap IconOf(Item i)
        {
            var key = i.Mod?.Icon != null ? i.Mod.Icon + i.Mod.IconTime.Ticks : "t:" + i.Name;
            var web = PictureOf(i);
            if (web != null)
            {
                if (icons.TryGetValue(web, out var p))
                    return p;
                _ = Bring(web, 96, 96);
            }
            if (!icons.TryGetValue(key, out var b))
                icons[key] = b = Mods.Picture(i.Mod?.Icon, 96) ?? Tile(i.Name);
            return b;
        }

        static string PictureOf(Item i) => i.Mod?.Icon == null ? i.Entry?.Picture : null;

        // a picture of the list, shown when it comes ("#big" at its end: the one in the details, kept apart)
        async Task Bring(string url, int width, int height)
        {
            if (!asked.Add(url))
                return;
            Bitmap b = null;
            try
            {
                var file = await GameBanana.Image(url.Split('#')[0]);
                b = await Task.Run(() => Mods.Picture(file, width, height));
            }
            catch { } // (the initials stay)
            if (b == null)
                return;
            if (IsDisposed)
            {
                b.Dispose();
                return;
            }
            icons[url] = b;
            foreach (var c in list.Controls.OfType<ModCard>().Where(c => c.Picture == url))
            {
                c.Icon = b;
                c.Invalidate();
            }
            foreach (var h in details.Controls.OfType<ModHead>().Where(h => h.Picture == url))
            {
                h.Icon = b;
                h.Invalidate();
            }
            foreach (var p in details.Controls.OfType<Panel>().SelectMany(p => p.Controls.OfType<PictureBox>()).Where(p => (string)p.Tag == url))
                p.Image = b;
        }

        // a mod with no icon: its initials, on a colour of its own
        static Bitmap Tile(string name)
        {
            int hue = 0;
            foreach (char c in name)
                hue = (hue * 31 + c) % 360;
            Color Of(double l)
            {
                double h = hue / 60.0, c = 0.45 * l * 2, x = c * (1 - Math.Abs(h % 2 - 1)), m = l - c / 2;
                var v = h < 1 ? new[] { c, x, 0 } : h < 2 ? new[] { x, c, 0 } : h < 3 ? new[] { 0, c, x } : h < 4 ? new[] { 0, x, c } : h < 5 ? new[] { x, 0, c } : new[] { c, 0, x };
                return Color.FromArgb((int)((v[0] + m) * 255), (int)((v[1] + m) * 255), (int)((v[2] + m) * 255));
            }
            var letters = string.Concat(name.Split(new[] { ' ', '-', '_' }, StringSplitOptions.RemoveEmptyEntries).Take(2).Select(w => StringInfo.GetNextTextElement(w))).ToUpperInvariant();
            var b = new Bitmap(96, 96);
            using (var g = Graphics.FromImage(b))
            using (var back = new LinearGradientBrush(new Rectangle(0, 0, 96, 96), Of(0.34), Of(0.14), 60f))
            using (var f = Theme.Display(44))
            using (var sf = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center })
            {
                g.TextRenderingHint = TextRenderingHint.AntiAlias;
                g.FillRectangle(back, 0, 0, 96, 96);
                g.DrawString(letters, f, Brushes.White, new RectangleF(0, 2, 96, 96), sf);
            }
            return b;
        }

        static string Date(DateTime d) => d.Year > 2000 ? d.ToShortDateString() : "";

        // ---- the chosen mod
        void Choose(Item i)
        {
            chosen = i?.Key;
            foreach (var c in list.Controls.OfType<ModCard>())
                c.Chosen = c.Key == chosen;
            details.SuspendLayout();
            Empty(details);
            if (i != null)
                Details(i);
            details.ResumeLayout();
        }

        void Details(Item i)
        {
            var head = new ModHead { Title = i.Name, Author = i.Author.Length > 0 ? Lang.F("by {0}", i.Author) : "", Icon = IconOf(i), Picture = PictureOf(i), Tags = i.Tags.Select(Lang.T).ToList(), Location = new Point(0, 0) };
            head.Size = new Size(details.Width, head.Measure(details.Width));

            var lines = new List<string>();
            void Add(string format, string value) { if (!string.IsNullOrEmpty(value)) lines.Add(Lang.F(format, value)); }
            Add("Version: {0}", i.ModVersion);
            Add("Made: {0}", i.Mod == null ? "" : Date(i.Mod.Made));
            Add("Last update: {0}", Date(i.Updated));
            if (i.Mod?.Ours == true)
            {
                lines.Clear();
                lines.Add(Lang.T("Part of Counter-Strike Nexon: Revived: everybody has it, and it's always on."));
                if (Mods.Sells(i.Mod))
                    lines.Add(Lang.T("Some of its characters are earned: the Mod Character Decoder gives them, or the Mod Shop sells them."));
            }
            else
                Add("Installed: {0}", i.Mod == null ? "" : Date(i.Mod.Installed));
            if (i.Mod?.Ours != true)
                Add("Size: {0}", (i.Bytes / 1048576.0).ToString("0.0") + " MB" + (i.Mod == null ? "" : " · " + Lang.F("files: {0}", i.Mod.Files)));
            if (i.Entry != null && i.Entry.Id.StartsWith("gb-"))
            {
                Add("Downloads: {0}", i.Entry.Downloads.ToString("N0"));
                Add("Likes: {0}", i.Entry.Likes.ToString("N0"));
            }
            if (i.Entry?.Cant != null)
                lines.Add("\n" + Lang.T(i.Entry.Cant));
            if (i.Mod?.Problem != null)
                lines.Add("\n" + i.Mod.Problem);
            if (i.Description.Length > 0)
                lines.Add("\n" + i.Description);
            if (i.Mod != null)
                foreach (var (what, names) in new[] { ("Maps", i.Mod.MapNames), ("Studio Maps", i.Mod.StudioNames), ("Weapons", i.Mod.WeaponNames), ("Characters", i.Mod.CharacterNames), ("Accessories", i.Mod.AccessoryNames), ("Pets", i.Mod.PetNames), ("Zombies", i.Mod.ZombieNames), ("Enemies", i.Mod.EnemyNames), ("Paints", i.Mod.PaintNames), ("HUDs", i.Mod.HudNames), ("Music kits", i.Mod.KitNames), ("Music", i.Mod.SongNames) })
                    if (names.Count > 0)
                        lines.Add("\n" + Lang.T(what) + ": " + string.Join(", ", names.Take(40)) + (names.Count > 40 ? "..." : ""));

            if (i.Mod != null && i.Mod.PluginNames.Count > 0)
                lines.Add("\n" + Lang.T("Plugins") + ": " + string.Join(", ", i.Mod.PluginNames) + "\n" + (ModPlugins.Allowed(settings, i.Mod) ? Lang.T("You allowed them: they run in the matches you host.") : Lang.T("They don't run: you haven't allowed them.")));

            var buttons = new List<(string Text, Action Click, bool Primary)>();
            if (i.Entry != null)
            {
                bool same = i.Got != null && !i.Newer;
                if (i.Entry.Cant == null || i.Got != null)
                    buttons.Add((i.Got == null ? "Get" : i.Newer && i.Got.Follow ? "Update" : i.Got.Follow ? "Unsubscribe" : "Subscribe", null, i.Got == null || i.Newer));
                buttons.Add(("Page", () => Browse(i.Entry.Page), i.Entry.Cant != null));
                buttons.Add(("Report", () => Browse(Catalog.ReportUrl(i.Entry)), false));
            }
            if (i.Mod?.Ours == true && !getTab.Selected && i.Mod.CharacterNames.Count > 0)
                buttons.Add(("Adjust its accessories...", () => OfficialPlaces.Edit(this, game, i.Mod, log), false));
            if (i.Mod != null && !getTab.Selected && !i.Mod.Ours)
            {
                buttons.Add(("Open folder", () => Explore(i.Mod.Folder), false));
                if (i.Mod.PluginNames.Count > 0)
                    buttons.Add(("Its plugins...", () => { ModPlugins.Ask(this, game, i.Mod, settings, log, true); Choose(i); }, false));
                if (Mods.HasItems(i.Mod))
                    buttons.Add(("How I get it...", () => WayMenu(i.Mod), false));
                if (i.Mod.PaintNames.Count > 0)
                    buttons.Add(("Its paints...", () => PaintMenu(i.Mod), false));
                if (i.Got == null) // the player's own
                {
                    buttons.Add(("Share...", () => Share(i.Mod), false));
                    buttons.Add(("Edit details", () => Edit(i.Mod), false));
                    buttons.Add(("Choose an icon...", () => PickIcon(i.Mod), false));
                }
                buttons.Add(("Delete", () => Delete(i), false));
            }
            int rows = (buttons.Count + 1) / 2, top = details.Height - 8 - rows * 40;
            for (int k = 0; k < buttons.Count; k++)
            {
                var (text, click, primary) = buttons[k];
                var b = new FlatButton { Text = Lang.T(text), Primary = primary, Font = Theme.Display(15), Bounds = new Rectangle(8 + k % 2 * 170, top + 4 + k / 2 * 40, 164, 34) };
                if (click != null)
                    b.Click += (s, e) => click();
                else
                    b.Click += async (s, e) => await Main(i, b);
                details.Controls.Add(b);
            }
            var scroll = new Panel { AutoScroll = true, Bounds = new Rectangle(0, head.Height, details.Width, top - head.Height), BackColor = Theme.Field };
            Dark(scroll);
            int under = 4;
            if (i.Entry?.BigPicture != null)
            {
                int w = details.Width - 46, h = w * 9 / 16;
                var url = i.Entry.BigPicture + "#big";
                scroll.Controls.Add(new PictureBox { Tag = url, Bounds = new Rectangle(14, 4, w, h), BackColor = Theme.Panel, Image = icons.TryGetValue(url, out var big) ? big : null });
                _ = Bring(url, w, h);
                under += h + 8;
            }
            scroll.Controls.Add(new Label { Text = string.Join("\n", lines), AutoSize = true, MaximumSize = new Size(details.Width - 36, 0), Location = new Point(14, under), Font = Theme.UiFont(13), UseMnemonic = false });
            details.Controls.Add(head);
            details.Controls.Add(scroll);
        }

        // Get, Update, Subscribe or Unsubscribe
        async Task Main(Item i, FlatButton button)
        {
            if (busy)
                return;
            busy = true;
            try
            {
                if (i.Got != null && !i.Newer)
                    await Catalog.Follow(game, i.Entry.Id, !i.Got.Follow);
                else
                    await Catalog.Get(game, i.Entry, log, p => { if (!button.IsDisposed) button.Text = p + "%"; });
                if (Visible && getTab.Selected && Catalog.Load(game).TryGetValue(i.Entry.Id, out var got))
                {
                    chosen = "m:" + got.Folder;
                    if (Mods.All(game).FirstOrDefault(m => m.On && Path.GetFileName(m.Folder) == got.Folder) is Mods.Mod now)
                        ModPlugins.Ask(this, game, now, settings, log);
                }
            }
            catch (Exception ex)
            {
                log(i.Name + ": " + ex.Message);
                if (Visible)
                    DarkBox.Show(this, ex.Message, i.Name, MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
            busy = false;
            if (!Visible) // (closed meanwhile)
            {
                Close();
                return;
            }
            shown = null;
            Fill();
        }

        void Delete(Item i)
        {
            if (DarkBox.Show(this, Lang.F("Delete {0}? Its folder goes to the Recycle Bin.", i.Name), Lang.T("Mods"), MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes)
                return;
            if (!Windows.Close(ModEditor.Key(i.Mod)))
                return;
            Try(() => Mods.Delete(i.Mod));
            Fill();
        }

        void PublishMenu()
        {
            var menu = new ContextMenuStrip { Renderer = new DarkMenuRenderer(), BackColor = Theme.Panel, ForeColor = Theme.Text, Font = Font };
            void Line(string text, string url)
            {
                var line = new ToolStripMenuItem(Lang.T(text)) { ForeColor = Theme.Text };
                line.Click += (s, e) => Browse(url);
                menu.Items.Add(line);
            }
            Line("A mod", Catalog.PublishUrl);
            Line("Only sounds or music", GameBanana.PublishSoundsUrl);
            menu.Closed += (s, e) => BeginInvoke((Action)menu.Dispose);
            menu.Show(Cursor.Position);
        }

        // how the player gets the things of a mod, or of all of them (null): ModItemWays.cs
        void WayMenu(Mods.Mod m)
        {
            var menu = new ContextMenuStrip { Renderer = new DarkMenuRenderer(), BackColor = Theme.Panel, ForeColor = Theme.Text, Font = Font };
            string now = Mods.ItemChoice(game, m), said = m == null ? null : Mods.ItemDefault(m);
            void Line(string text, string way)
            {
                var line = new ToolStripMenuItem(text) { Checked = now == way, ForeColor = Theme.Text };
                line.Click += (s, e) => Try(() => Mods.ChooseItems(game, m, way));
                menu.Items.Add(line);
            }
            Line(m == null ? Lang.T("As each mod says") : Mods.ItemChoice(game, null).Length > 0 ? Lang.T("As for all the mods")
                : Lang.T("As the mod says") + (said == null ? "" : ": " + Lang.T(Mods.ItemWays.First(w => w.Way == said).Text)), "");
            menu.Items.Add(new ToolStripSeparator());
            foreach (var (way, text) in Mods.ItemWays)
                Line((m == null ? Lang.T("All of them:") + " " : "") + Lang.T(text), way);
            menu.Closed += (s, e) => BeginInvoke((Action)menu.Dispose);
            menu.Show(Cursor.Position);
        }

        // how the player gets the mod's paints (ModPaintWays.cs)
        void PaintMenu(Mods.Mod m)
        {
            var menu = new ContextMenuStrip { Renderer = new DarkMenuRenderer(), BackColor = Theme.Panel, ForeColor = Theme.Text, Font = Font };
            string now = Mods.PaintChoice(game, m), said = Mods.PaintDefault(m);
            void Line(string text, string way)
            {
                var line = new ToolStripMenuItem(text) { Checked = now == way, ForeColor = Theme.Text };
                line.Click += (s, e) => Try(() => Mods.ChoosePaints(game, m, way));
                menu.Items.Add(line);
            }
            Line(Lang.T("As the mod says") + (said == null ? "" : ": " + Lang.T(Mods.PaintWays.First(w => w.Way == said).Text)), "");
            menu.Items.Add(new ToolStripSeparator());
            foreach (var (way, text) in Mods.PaintWays)
                Line(Lang.T(text), way);
            menu.Closed += (s, e) => BeginInvoke((Action)menu.Dispose);
            menu.Show(Cursor.Position);
        }

        void Edit(Mods.Mod m)
        {
            Try(() => ModEditor.Edit(this, game, m, log, () =>
            {
                if (IsDisposed)
                    return;
                shown = null;
                Fill();
            }));
        }

        void PickIcon(Mods.Mod m)
        {
            using (var d = new OpenFileDialog { Filter = "PNG, JPG, BMP|*.png;*.jpg;*.jpeg;*.bmp" })
                if (d.ShowDialog(this) == DialogResult.OK)
                    Try(() => Mods.SetIcon(m, d.FileName));
            Fill();
        }

        void Share(Mods.Mod m)
        {
            using (var d = new SaveFileDialog { Filter = "GameBanana (*.zip)|*.zip|Mod (*" + Mods.Extension + ")|*" + Mods.Extension, FileName = Path.GetFileName(m.Folder).TrimStart('_').Replace(' ', '-') })
                if (d.ShowDialog(this) == DialogResult.OK)
                    Try(() =>
                    {
                        Cursor = Cursors.WaitCursor;
                        try { Mods.Export(m, d.FileName); }
                        finally { Cursor = Cursors.Default; }
                        log("Mod packed: " + d.FileName);
                        Process.Start("explorer.exe", "/select,\"" + d.FileName + "\"");
                        if (Mods.OnlySounds(m) && DarkBox.Show(this, Lang.T("This mod only has sounds. On GameBanana it goes in the Sounds section, with a preview to listen to instead of pictures: in Mods, they take it down.\n\nOpen the page to publish it?"), m.Name, MessageBoxButtons.YesNo, MessageBoxIcon.Information) == DialogResult.Yes)
                            Browse(GameBanana.PublishSoundsUrl);
                    });
        }
    }

    // what a mod adds, as small labels one after the other
    static class ModTags
    {
        // draws them (or only measures, with draw off) in that width and at most that many lines; the height they take
        public static int Draw(Graphics g, List<string> tags, int left, int top, int width, int lines, bool draw = true)
        {
            int x = left, y = top, line = 1;
            using (var f = Theme.UiFont(11))
            using (var back = new SolidBrush(Color.FromArgb(24, 62, 54)))
            using (var text = new SolidBrush(Color.FromArgb(120, 226, 190)))
            using (var green = new SolidBrush(Theme.Accent))
            using (var dark = new SolidBrush(Theme.AccentText))
                foreach (var t in tags)
                {
                    bool ours = t == Lang.T(Mods.Official);
                    int w = (int)Math.Ceiling(g.MeasureString(t, f).Width) + 8;
                    if (x > left && x + w > left + width)
                    {
                        if (++line > lines)
                            break;
                        x = left;
                        y += 22;
                    }
                    if (draw)
                    {
                        g.FillRectangle(ours ? green : back, x, y, w, 18);
                        g.DrawString(t, f, ours ? dark : text, x + 4, y + 2);
                    }
                    x += w + 5;
                }
            return tags.Count == 0 ? 0 : y - top + 18;
        }

        public static readonly StringFormat OneLine = new StringFormat(StringFormatFlags.NoWrap) { Trimming = StringTrimming.EllipsisCharacter };
        public static readonly StringFormat Lines = new StringFormat(StringFormatFlags.LineLimit) { Trimming = StringTrimming.EllipsisWord };

        public static void Prepare(Control c, Graphics g)
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
            g.Clear(c.BackColor);
        }
    }

    class ModCard : Control
    {
        public string Key, Title, Line, About, Mark = "", Picture;
        public List<string> Tags = new List<string>();
        public Bitmap Icon;
        public bool Bad, MarkNew, Off;
        bool chosen, hot;
        public bool Chosen { get => chosen; set { chosen = value; Back(); } }

        public ModCard()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer, true);
            Cursor = Cursors.Hand;
            BackColor = Theme.Panel;
        }
        void Back()
        {
            BackColor = chosen ? Color.FromArgb(28, 42, 41) : hot ? Color.FromArgb(24, 31, 33) : Theme.Panel;
            Invalidate(true); // (the switch is drawn on this colour too)
        }
        protected override void OnMouseEnter(EventArgs e) { hot = true; Back(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { hot = false; Back(); base.OnMouseLeave(e); }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            ModTags.Prepare(this, g);
            if (chosen)
                using (var b = new SolidBrush(Theme.Accent))
                    g.FillRectangle(b, 0, 0, 3, Height);
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            g.DrawImage(Icon, new Rectangle(12, 10, 76, 76));
            if (Off)
                using (var b = new SolidBrush(Color.FromArgb(150, BackColor)))
                    g.FillRectangle(b, 12, 10, 76, 76);
            const int X = 100;
            using (var name = Theme.UiFont(15, FontStyle.Bold))
            using (var small = Theme.UiFont(12))
            using (var text = new SolidBrush(Off ? Theme.Muted : Theme.Text))
            using (var muted = new SolidBrush(Theme.Muted))
            using (var bad = new SolidBrush(Theme.Bad))
            using (var mark = new SolidBrush(MarkNew ? Theme.Warn : Theme.Good))
            {
                g.DrawString(Title, name, text, new RectangleF(X, 8, Width - X - 60, 20), ModTags.OneLine);
                g.DrawString(Line, small, muted, new RectangleF(X, 29, Width - X - 60, 17), ModTags.OneLine);
                g.DrawString(About, small, Bad ? bad : text, new RectangleF(X, 48, Width - X - 12, 17), ModTags.OneLine);
                int room = Width - X - 12;
                if (Mark.Length > 0)
                {
                    int w = (int)Math.Ceiling(g.MeasureString(Mark, small).Width);
                    g.DrawString(Mark, small, mark, Width - 12 - w, 71);
                    room -= w + 10;
                }
                ModTags.Draw(g, Tags, X + 2, 70, room, 1);
            }
        }
    }

    // the top of the details: the icon, the whole name, who made it and all its labels
    class ModHead : Control
    {
        public string Title, Author, Picture;
        public List<string> Tags = new List<string>();
        public Bitmap Icon;

        public ModHead()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer, true);
            BackColor = Theme.Field;
        }
        public int Measure(int width)
        {
            using (var b = new Bitmap(1, 1))
            using (var g = Graphics.FromImage(b))
                return 118 + ModTags.Draw(g, Tags, 14, 0, width - 28, 4, false) + 8;
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            ModTags.Prepare(this, g);
            g.DrawImage(Icon, new Rectangle(14, 12, 96, 96));
            using (var name = Theme.UiFont(17, FontStyle.Bold))
            using (var small = Theme.UiFont(13))
            using (var text = new SolidBrush(Theme.Text))
            using (var muted = new SolidBrush(Theme.Muted))
            {
                var room = new SizeF(Width - 130, 66);
                float h = g.MeasureString(Title, name, room, ModTags.Lines).Height;
                g.DrawString(Title, name, text, new RectangleF(118, 12, room.Width, 66), ModTags.Lines);
                g.DrawString(Author, small, muted, new RectangleF(119, 16 + h, room.Width, 18), ModTags.OneLine);
            }
            ModTags.Draw(g, Tags, 14, 118, Width - 28, 4);
        }
    }
}
