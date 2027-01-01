// More > Lobby music (#383): the player's own songs for the game's lobby, picked with a button. They're an ordinary mod's, the folder
// "Lobby music" of Mods with its songs in music\Lobby, and botassist plays one of them at random each time the lobby's theme
// starts (custom_files.inl): turning it off or sharing it is done in the Mods window, as with any other.
// And for the moments of a round, as CS:GO's music kits (music_kit.inl): each has a folder of its own in music, match_win and so on.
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
            Location = new Point(16, 114), Size = new Size(528, 206), BackColor = Theme.Field, ForeColor = Theme.Text, BorderStyle = BorderStyle.None,
            SelectionMode = SelectionMode.MultiExtended, IntegralHeight = false, HorizontalScrollbar = true,
        };
        static readonly (string folder, string text)[] Moments =
        {
            ("Lobby", "In the lobby"), ("match_start", "A round begins"), ("match_win", "Your side wins the round"), ("match_mvp", "...and you killed the most in it"),
            ("match_lose", "Your side loses the round"), ("match_draw", "Nobody wins the round"), ("match_bomb", "The bomb is planted"), ("match_defused", "The bomb is defused"),
            ("match_death", "You die"),
        };
        readonly ComboBox when = new ComboBox { Location = new Point(16, 78), Size = new Size(528, 28), DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, BackColor = Theme.Field, ForeColor = Theme.Text };
        string Moment => Moments[Math.Max(0, when.SelectedIndex)].folder;
        readonly Label note = new Label { Location = new Point(16, 328), Size = new Size(528, 40), ForeColor = Theme.Muted };
        readonly FlatButton remove = new FlatButton { Text = "Remove", Bounds = new Rectangle(292, 376, 122, 34) };
        readonly FlatButton silence = new FlatButton { Text = "No music", Bounds = new Rectangle(162, 376, 122, 34) };
        const string Silence = "No music.mp3"; // five minutes without a sound, and a song as any other for the game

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
                Text = "Your own songs for the game's lobby and for the moments of a round. With several, one is picked at random each time. Add MP3 files with the button or drop them here.",
            };
            var add = new FlatButton { Text = "Add songs...", Primary = true, Bounds = new Rectangle(16, 376, 138, 34) };
            var close = new FlatButton { Text = "Close", Bounds = new Rectangle(422, 376, 122, 34) };
            add.Click += (s, e) => Pick();
            remove.Click += (s, e) => Remove();
            silence.Click += (s, e) => AddSilence();
            close.Click += (s, e) => Close();
            foreach (var m in Moments)
                when.Items.Add(Lang.T(m.text));
            when.SelectedIndex = 0;
            when.SelectedIndexChanged += (s, e) => { Listen(null); Fill(); };
            Controls.AddRange(new Control[] { about, when, songs, note, add, silence, remove, close });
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
        string Folder() => Path.Combine(Mod(), "music", Moment);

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
            silence.Visible = Moment == "Lobby";
            if (Moment != "Lobby")
            {
                note.Text = songs.Items.Count == 0 ? Lang.T("No songs yet: the game's own sounds only.") :
                    Path.GetFileName(Mod())[0] == '_' ? Lang.T("They're turned off in the Mods window.") :
                    Lang.T("Only you hear them, in any room. Short ones are best. Double click a song to listen to it.");
                return;
            }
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

        void Prepare()
        {
            Mods.EnsureFolder(game);
            Directory.CreateDirectory(Folder());
            var info = Path.Combine(Mod(), "mod.json");
            if (!File.Exists(info))
                Mods.WriteInfo(info, Name_);
        }

        // the lobby without its theme (#450): MPEG-1 layer 3, 32 kbit/s at 44.1 kHz, its frames with nothing in them
        void AddSilence()
        {
            Try(() =>
            {
                Prepare();
                var mp3 = new byte[104 * 11485];
                for (int i = 0; i < mp3.Length; i += 104)
                {
                    mp3[i] = 0xff;
                    mp3[i + 1] = 0xfb;
                    mp3[i + 2] = 0x10;
                    mp3[i + 3] = 0xc4;
                }
                File.WriteAllBytes(Path.Combine(Folder(), Silence), mp3);
            });
            Fill();
        }

        // On the same drive the song isn't copied: the folder gets another name for the same file, which takes no more room (#450)
        [System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode, SetLastError = true)]
        static extern bool CreateHardLink(string name, string file, IntPtr security);
        static bool Link(string to, string file)
        {
            try { return CreateHardLink(to, file, IntPtr.Zero) && File.Exists(to); }
            catch { return false; }
        }

        void Add(string[] files)
        {
            Try(() =>
            {
                Prepare();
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
                    bool linked = !File.Exists(to) && Link(to, f);
                    if (!linked && !File.Exists(to)) // (the same length: it's there already)
                        File.Copy(f, to);
                    log("Lobby music: " + Path.GetFileName(to) + (linked ? " (linked, not copied)" : ""));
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
