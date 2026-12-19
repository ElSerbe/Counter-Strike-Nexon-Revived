// More > Mods: the mods in <game>\Mods (Mods.cs), one line each with its switch. Install one from a file (or drop the file on
// the window), make a new one, pack one to share. What's on here is what the next Play takes.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace CsnzLauncher
{
    class ModsForm : Form
    {
        readonly string game;
        readonly Logger log;
        readonly Panel list = new Panel { AutoScroll = true, Location = new Point(16, 62), Size = new Size(688, 352), BackColor = Theme.Field };
        readonly Label about = new Label { Location = new Point(16, 14), Size = new Size(688, 44), ForeColor = Theme.Muted };

        public ModsForm(string game, Logger log)
        {
            this.game = game;
            this.log = log;
            Text = "Mods";
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = MinimizeBox = false;
            StartPosition = FormStartPosition.CenterParent;
            ClientSize = new Size(720, 476);
            about.Text = "Each mod is a folder with all it needs: maps, music, weapons, models, sounds. Drop a mod's file here to install it. Changes are taken the next time you press Play.";
            Controls.Add(about);
            Controls.Add(list);
            var buttons = new[]
            {
                new FlatButton { Text = "Install from a file...", Primary = !Catalog.Open }, new FlatButton { Text = "New mod..." }, new FlatButton { Text = "Open the folder" },
                new FlatButton { Text = "Map editor..." },
            };
            int x = 16;
            for (int i = 0; i < buttons.Length; i++)
            {
                buttons[i].SetBounds(x, 426, 166, 36);
                x += 174;
                Controls.Add(buttons[i]);
            }
            buttons[0].Click += (s, e) =>
            {
                using (var d = new OpenFileDialog { Filter = "Mods (*" + Mods.Extension + ", *.zip)|*" + Mods.Extension + ";*.zip", Multiselect = true })
                    if (d.ShowDialog(this) == DialogResult.OK)
                        InstallAll(d.FileNames);
            };
            buttons[1].Click += (s, e) =>
            {
                var name = DarkBox.Prompt(this, "The new mod's name. Its folder opens with the places for its files.", "New mod", "");
                if (string.IsNullOrWhiteSpace(name))
                    return;
                Try(() => Process.Start("explorer.exe", "\"" + Mods.Create(game, name.Trim()) + "\""));
                Fill();
            };
            buttons[2].Click += (s, e) => Try(() => Process.Start("explorer.exe", "\"" + Mods.Folder(game) + "\""));
            buttons[3].Click += (s, e) =>
            {
                using (var f = new MapToolsForm(game, log))
                    f.ShowDialog(this);
                Fill();
            };
            if (Catalog.Open)
            {
                var get = new FlatButton { Text = "Get more mods...", Primary = true, Bounds = new Rectangle(16, 470, 688, 36) };
                get.Click += (s, e) =>
                {
                    using (var f = new CatalogForm(game, log))
                        f.ShowDialog(this);
                    Fill();
                };
                Controls.Add(get);
                ClientSize = new Size(720, 520);
            }
            AllowDrop = true;
            DragEnter += (s, e) => e.Effect = Dropped(e).Length > 0 ? DragDropEffects.Copy : DragDropEffects.None;
            DragDrop += (s, e) => { var files = Dropped(e); BeginInvoke(new Action(() => InstallAll(files))); };
            Activated += (s, e) => Fill(); // (files put in by hand meanwhile)
            Load += (s, e) => { Mods.EnsureFolder(game); Lang.Apply(this); Fill(); };
        }

        static string[] Dropped(DragEventArgs e) =>
            (e.Data.GetData(DataFormats.FileDrop) as string[] ?? new string[0])
                .Where(f => f.EndsWith(Mods.Extension, StringComparison.OrdinalIgnoreCase) || f.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)).ToArray();

        void Try(Action a)
        {
            try { a(); }
            catch (Exception ex) { log(ex.Message); DarkBox.Show(this, ex.Message, "Mods", MessageBoxButtons.OK, MessageBoxIcon.Warning); }
        }

        void InstallAll(IEnumerable<string> files)
        {
            Cursor = Cursors.WaitCursor;
            foreach (var f in files)
                Try(() => Mods.Install(game, f, log));
            Cursor = Cursors.Default;
            Fill();
        }

        string shown = "";
        void Fill()
        {
            List<Mods.Mod> mods;
            try { mods = Mods.All(game); }
            catch (Exception ex) { log(ex.Message); return; }
            var now = string.Join("\n", mods.Select(m => m.Folder + m.Name + m.Files + m.Maps + m.Songs + m.Weapons + m.Problem));
            if (now == shown && list.Controls.Count > 0)
                return;
            shown = now;
            list.SuspendLayout();
            while (list.Controls.Count > 0)
                list.Controls[0].Dispose();
            int y = 4;
            foreach (var m in mods)
            {
                var row = new Panel { BackColor = Theme.Panel, Bounds = new Rectangle(4, y, 660, 58) };
                var on = new Toggle { Checked = m.On, Text = m.Name, Bounds = new Rectangle(10, 4, 430, 26) };
                var holds = new List<string>();
                if (m.Maps > 0) holds.Add(Lang.F("maps: {0}", m.Maps));
                if (m.Weapons > 0) holds.Add(Lang.F("weapons: {0}", m.Weapons));
                if (m.Songs > 0) holds.Add(Lang.F("songs: {0}", m.Songs));
                holds.Add(Lang.F("files: {0}", m.Files));
                var what = string.Join(" · ", holds);
                if (m.Author.Length > 0)
                    what = m.Author + " · " + what;
                var info = new Label
                {
                    Text = m.Problem ?? what, ForeColor = m.Problem != null ? Theme.Bad : Theme.Muted, AutoEllipsis = true, UseMnemonic = false,
                    Bounds = new Rectangle(60, 32, 380, 20), Font = Theme.UiFont(12),
                };
                var open = new FlatButton { Text = Lang.T("Open"), Bounds = new Rectangle(448, 13, 90, 32) };
                var share = new FlatButton { Text = Lang.T("Share..."), Bounds = new Rectangle(546, 13, 104, 32) };
                var mod = m;
                on.CheckedChanged += (s, e) =>
                {
                    Try(() => Mods.Turn(game, mod, on.Checked));
                    if (mod.On != on.Checked)
                        on.Checked = mod.On; // (a file of it is open somewhere)
                };
                open.Click += (s, e) => Try(() => Process.Start("explorer.exe", "\"" + mod.Folder + "\""));
                share.Click += (s, e) => Share(mod);
                row.Controls.AddRange(new Control[] { on, info, open, share });
                list.Controls.Add(row);
                y += 62;
            }
            list.ResumeLayout();
        }

        void Share(Mods.Mod m)
        {
            using (var d = new SaveFileDialog { Filter = "Mod (*" + Mods.Extension + ")|*" + Mods.Extension, FileName = Path.GetFileName(m.Folder).TrimStart('_') + Mods.Extension })
                if (d.ShowDialog(this) == DialogResult.OK)
                    Try(() =>
                    {
                        Cursor = Cursors.WaitCursor;
                        try { Mods.Export(m, d.FileName); }
                        finally { Cursor = Cursors.Default; }
                        log("Mod packed: " + d.FileName);
                        Process.Start("explorer.exe", "/select,\"" + d.FileName + "\"");
                    });
        }
    }
}
