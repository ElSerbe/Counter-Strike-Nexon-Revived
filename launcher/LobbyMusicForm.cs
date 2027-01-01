// More > Lobby music (#383): the player's own songs for the game's lobby, picked with a button. They're an ordinary mod's, the folder
// "Lobby music" of Mods with its songs in music\Lobby, and botassist plays one of them at random each time the lobby's theme
// starts (custom_files.inl): turning it off or sharing it is done in the Mods window, as with any other.
using System;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace CsnzLauncher
{
    class LobbyMusicForm : Form
    {
        const string Name_ = "Lobby music";
        readonly string game;
        readonly Logger log;
        readonly Action quiet; // the launcher's own music off
        readonly ListBox songs = new ListBox
        {
            Location = new Point(16, 84), Size = new Size(528, 236), BackColor = Theme.Field, ForeColor = Theme.Text, BorderStyle = BorderStyle.None,
            SelectionMode = SelectionMode.MultiExtended, IntegralHeight = false, HorizontalScrollbar = true,
        };
        readonly Label note = new Label { Location = new Point(16, 328), Size = new Size(528, 40), ForeColor = Theme.Muted };
        readonly FlatButton remove = new FlatButton { Text = "Remove", Bounds = new Rectangle(200, 376, 160, 34) };

        public LobbyMusicForm(string game, Logger log, Action quiet)
        {
            this.quiet = quiet;
            this.game = game;
            this.log = log;
            Text = Lang.T("Lobby music");
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = MinimizeBox = false;
            StartPosition = FormStartPosition.CenterParent;
            ClientSize = new Size(560, 424);
            var about = new Label
            {
                Location = new Point(16, 14), Size = new Size(528, 62), ForeColor = Theme.Muted,
                Text = "Your own songs for the game's lobby, instead of its theme. With several, one is picked at random each time. Add MP3 files with the button or drop them here.",
            };
            var add = new FlatButton { Text = "Add songs...", Primary = true, Bounds = new Rectangle(16, 376, 176, 34) };
            var close = new FlatButton { Text = "Close", Bounds = new Rectangle(384, 376, 160, 34) };
            add.Click += (s, e) => Pick();
            remove.Click += (s, e) => Remove();
            close.Click += (s, e) => Close();
            Controls.AddRange(new Control[] { about, songs, note, add, remove, close });
            ModsForm.Dark(songs);
            songs.SelectedIndexChanged += (s, e) => remove.Enabled = songs.SelectedItems.Count > 0;
            songs.DoubleClick += (s, e) => Listen(songs.SelectedItem?.ToString());
            FormClosed += (s, e) => Music.Listen(null);
            songs.KeyDown += (s, e) => { if (e.KeyCode == Keys.Delete) Remove(); };
            AllowDrop = true;
            DragEnter += (s, e) => e.Effect = Dropped(e).Length > 0 ? DragDropEffects.Copy : DragDropEffects.None;
            DragDrop += (s, e) => { var files = Dropped(e); BeginInvoke(new Action(() => Add(files))); };
            Load += (s, e) => { Lang.Apply(this); Fill(); };
        }

        // the mod's folder, also when it's turned off ("_Lobby music")
        string Mod()
        {
            var on = Path.Combine(Mods.Folder(game), Name_);
            var off = Path.Combine(Mods.Folder(game), "_" + Name_);
            return Directory.Exists(off) && !Directory.Exists(on) ? off : on;
        }
        string Folder() => Path.Combine(Mod(), "music", "Lobby");

        static string[] Dropped(DragEventArgs e) => (e.Data.GetData(DataFormats.FileDrop) as string[] ?? new string[0]).Where(IsSong).ToArray();
        static bool IsSong(string file) => file.EndsWith(".mp3", StringComparison.OrdinalIgnoreCase) && File.Exists(file);

        string heard; // the song that plays; a double click on it stops it
        void Listen(string name)
        {
            bool stop = name == null || name == heard;
            heard = stop ? null : name;
            if (!stop)
                quiet();
            if (stop)
                Music.Listen(null);
            else if (!Music.Listen(Path.Combine(Folder(), name)))
            {
                heard = null;
                log("Lobby music: " + name + " can't be played here: " + Music.LastError);
                DarkBox.Show(this, Lang.T("This song can't be played here. The game may still play it."), Lang.T("Lobby music"), MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
        }

        void Try(Action a)
        {
            try { a(); }
            catch (Exception ex) { log(ex.Message); DarkBox.Show(this, ex.Message, Lang.T("Lobby music"), MessageBoxButtons.OK, MessageBoxIcon.Warning); }
        }

        void Fill()
        {
            songs.Items.Clear();
            if (Directory.Exists(Folder()))
                songs.Items.AddRange(Directory.GetFiles(Folder(), "*.mp3").Select(Path.GetFileName).OrderBy(n => n, StringComparer.CurrentCultureIgnoreCase).ToArray<object>());
            remove.Enabled = false;
            // (a mod with the theme's own name, music\CSOnline, goes first in the game)
            var playing = Mods.LobbySongs(game);
            var mine = Folder() + Path.DirectorySeparatorChar;
            var other = songs.Items.Count > 0 ? playing.FirstOrDefault(p => !p.StartsWith(mine, StringComparison.OrdinalIgnoreCase)) : null;
            note.Text = songs.Items.Count == 0 ? Lang.T("No songs yet: the lobby has its own theme.") :
                Path.GetFileName(Mod())[0] == '_' ? Lang.T("They're turned off in the Mods window.") :
                playing.Count > 0 && !playing.Any(p => p.StartsWith(mine, StringComparison.OrdinalIgnoreCase)) ? Lang.F("Another mod has the lobby's theme, and it goes first: {0}", other.Substring(Mods.Folder(game).Length + 1).Split('\\')[0]) :
                Lang.T("They're heard the next time the lobby's music starts. Double click a song to listen to it.");
        }

        void Pick()
        {
            using (var d = new OpenFileDialog { Filter = "MP3 (*.mp3)|*.mp3", Multiselect = true, Title = Lang.T("Lobby music") })
                if (d.ShowDialog(this) == DialogResult.OK)
                    Add(d.FileNames);
        }

        void Add(string[] files)
        {
            Try(() =>
            {
                Mods.EnsureFolder(game);
                Directory.CreateDirectory(Folder());
                var info = Path.Combine(Mod(), "mod.json");
                if (!File.Exists(info))
                    Mods.WriteInfo(info, Name_);
                foreach (var f in files.Where(IsSong))
                {
                    // (the game takes only plain letters in a file's name: the accents are left out)
                    var name = new string(Path.GetFileNameWithoutExtension(f).Normalize(System.Text.NormalizationForm.FormD)
                        .Where(c => System.Globalization.CharUnicodeInfo.GetUnicodeCategory(c) != System.Globalization.UnicodeCategory.NonSpacingMark).Select(c => c >= ' ' && c < 127 && "\"%;".IndexOf(c) < 0 ? c : '_').ToArray()).Trim(' ', '.');
                    if (name.Trim('_', ' ').Length == 0)
                        name = "song";
                    if (name.Length > 80)
                        name = name.Substring(0, 80).Trim();
                    var to = Path.Combine(Folder(), name + ".mp3");
                    if (Path.GetFullPath(f).Equals(Path.GetFullPath(to), StringComparison.OrdinalIgnoreCase))
                        continue;
                    for (int i = 2; File.Exists(to) && new FileInfo(to).Length != new FileInfo(f).Length; i++)
                        to = Path.Combine(Folder(), name + " " + i + ".mp3");
                    File.Copy(f, to, true);
                    log("Lobby music: " + Path.GetFileName(to));
                }
            });
            Fill();
        }

        void Remove()
        {
            var chosen = songs.SelectedItems.Cast<object>().Select(o => o.ToString()).ToArray();
            Listen(null); // (the one that plays can't be removed)
            Try(() =>
            {
                foreach (var n in chosen)
                    Microsoft.VisualBasic.FileIO.FileSystem.DeleteFile(Path.Combine(Folder(), n), Microsoft.VisualBasic.FileIO.UIOption.OnlyErrorDialogs, Microsoft.VisualBasic.FileIO.RecycleOption.SendToRecycleBin);
            });
            Fill();
        }
    }
}
