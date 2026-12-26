// Shown when the game isn't on this PC: how to get it from Steam (free), with a watch that finds it once Steam has it,
// and, when Steam doesn't offer it any more, a download of the same version from archive.org (ArchiveGame).
using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows.Forms;

namespace CsnzLauncher
{
    public class GetGameForm : Form
    {
        public string FoundPath { get; private set; }

        readonly Label status = new Label { AutoSize = false, ForeColor = Theme.Muted };
        readonly System.Windows.Forms.Timer watch = new System.Windows.Forms.Timer { Interval = 3000 };
        readonly TextBox folderBox = new TextBox();
        readonly FlatButton download = new FlatButton { Text = "Download the game", Primary = true };
        readonly FlatButton folderButton = new FlatButton { Text = "Browse" };
        readonly FlatButton haveZip = new FlatButton { Text = "I have the zip...", Location = new Point(176, 548), Size = new Size(150, 32) };
        readonly Bar bar = new Bar();
        readonly Label progressText = new Label { AutoSize = false, ForeColor = Theme.Muted };
        readonly Logger log;
        CancellationTokenSource cancel;
        ArchiveGame.ZipInfo zipInfo;

        readonly bool manual;

        // preview: the window as a player without the game sees it (no watch, which would find the game here).
        // manual: opened from More while the game is there (another copy, or the game again): no watch either, which
        // would find the game at once and close the window.
        public GetGameForm(bool preview = false, Logger log = null, string current = null)
        {
            Load += (s, e) => Lang.Apply(this); // (Lang.cs: the texts in the launcher's language)
            this.log = log ?? (l => { });
            manual = current != null;
            Text = "Get Counter-Strike Nexon";
            ClientSize = new Size(560, 592);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            StartPosition = FormStartPosition.CenterParent;
            MinimizeBox = MaximizeBox = false;
            Font = Theme.UiFont(13);
            BackColor = Theme.Back;
            ForeColor = Theme.Text;

            bool steam = GameLocator.SteamDir() != null;
            var head = new Label { Text = manual ? "GET COUNTER-STRIKE NEXON" : "COUNTER-STRIKE NEXON ISN'T INSTALLED ON THIS PC", Font = Theme.Display(22), ForeColor = Theme.Accent, AutoSize = true, Location = new Point(14, 10) };
            var info = new Label
            {
                Location = new Point(16, 44),
                Size = new Size(528, 52),
                Text = steam
                    ? "The mod plays on your own copy of the game. It's free on Steam: install its latest version, and the launcher finds it by itself as soon as Steam has finished."
                    : "The mod plays on your own copy of the game, which is free on Steam. Steam isn't installed on this PC: get Steam first, then install the game.",
            };
            var cmdLabel = new Label { Text = "Or press Win+R and run one of these commands:", AutoSize = true, ForeColor = Theme.Muted, Location = new Point(16, 146) };
            var cmds = new TextBox
            {
                Multiline = true,
                ReadOnly = true,
                Font = new Font("Consolas", 10),
                BackColor = Theme.Field,
                ForeColor = Theme.Text,
                BorderStyle = BorderStyle.FixedSingle,
                Location = new Point(16, 166),
                Size = new Size(528, 48),
                Text = $"{GameLocator.InstallCommand}      (install the game){Environment.NewLine}{GameLocator.RunCommand}          (start it with Steam)",
            };

            var getSteam = new FlatButton { Text = "Get Steam", Location = new Point(16, 104), Size = new Size(120, 32), Visible = !steam };
            var install = new FlatButton { Text = "Install with Steam", Location = new Point(steam ? 16 : 146, 104), Size = new Size(150, 32), Enabled = steam };
            var store = new FlatButton { Text = "Steam store page", Location = new Point(install.Right + 10, 104), Size = new Size(130, 32) };
            var copy = new FlatButton { Text = "Copy", Location = new Point(store.Right + 10, 104), Size = new Size(70, 32) };
            status.SetBounds(16, 222, 528, 36);

            // archive.org
            var line = new Label { BackColor = Theme.PanelLine, Location = new Point(16, 264), Size = new Size(528, 1) };
            var archiveHead = new Label { Text = "STEAM DOESN'T GIVE YOU THE GAME? GET IT FROM ARCHIVE.ORG", Font = Theme.Display(18), ForeColor = Theme.Accent, AutoSize = true, Location = new Point(14, 274) };
            var archiveInfo = new Label
            {
                Location = new Point(16, 302),
                Size = new Size(528, 88),
                Text = "The Internet Archive keeps a copy of the same Steam version the mod is made for. The download is 12.9 GB " +
                       "(it can be stopped and goes on later from where it was) and installing needs about 27 GB free on the drive. " +
                       "If it doesn't work, get the zip with your browser from any of these places and choose it with \"I have the zip\".",
            };
            var folderLabel = new Label { Text = "Install the game in this folder:", AutoSize = true, ForeColor = Theme.Muted, Location = new Point(16, 394) };
            folderBox.SetBounds(16, 414, 430, 26);
            Theme.Dark(folderBox);
            folderBox.Text = Path.Combine(Paths.Root, "Counter-Strike Nexon");
            folderButton.SetBounds(456, 412, 88, 30);
            download.SetBounds(16, 450, 200, 36);
            download.Font = Theme.Display(17);
            var page = new FlatButton { Text = "archive.org page", Location = new Point(226, 450), Size = new Size(124, 36) };
            var torrent = new FlatButton { Text = "Torrent", Location = new Point(360, 450), Size = new Size(76, 36) };
            var drive = new FlatButton { Text = "Google Drive", Location = new Point(446, 450), Size = new Size(98, 36) };
            bar.SetBounds(16, 496, 528, 10);
            progressText.SetBounds(16, 510, 528, 34);
            progressText.Text = DownloadedSoFar();

            var browse = new FlatButton { Text = "It's somewhere else...", Location = new Point(16, 548), Size = new Size(150, 32) };
            var close = new FlatButton { Text = "Close", DialogResult = DialogResult.Cancel, Location = new Point(464, 548), Size = new Size(80, 32) };
            CancelButton = close;
            Controls.AddRange(new Control[] { head, info, getSteam, install, store, copy, cmdLabel, cmds, status, line, archiveHead, archiveInfo,
                                              folderLabel, folderBox, folderButton, download, page, torrent, drive, bar, progressText, browse, haveZip, close });

            getSteam.Click += (s, e) => Open(GameLocator.SteamDownload);
            install.Click += (s, e) => Open(GameLocator.InstallCommand);
            store.Click += (s, e) => Open(GameLocator.StorePage);
            copy.Click += (s, e) => { Clipboard.SetText(GameLocator.InstallCommand); status.Text = GameLocator.InstallCommand + " copied: paste it in Win+R (or a browser's address bar)."; };
            page.Click += (s, e) => Open(ArchiveGame.PageUrl);
            torrent.Click += (s, e) => Open(ArchiveGame.TorrentUrl);
            drive.Click += (s, e) => Open(ArchiveGame.DrivePageUrl);
            haveZip.Click += (s, e) =>
            {
                using (var dlg = new OpenFileDialog { Filter = "CSNZ *.zip|*.zip", Title = Lang.T("The game's zip you downloaded") })
                    if (dlg.ShowDialog(this) == DialogResult.OK)
                        DownloadClicked(dlg.FileName);
            };
            folderButton.Click += (s, e) =>
            {
                using (var dlg = new FolderBrowserDialog { Description = "A folder for the game (an empty one, or a new one inside it is made)", ShowNewFolderButton = true })
                {
                    if (dlg.ShowDialog(this) != DialogResult.OK)
                        return;
                    var dir = dlg.SelectedPath;
                    // a folder with other things in it gets a folder of its own
                    if (!GameLocator.IsGame(dir) && ArchiveGame.Started(dir) == 0 && Directory.EnumerateFileSystemEntries(dir).Any())
                        dir = Path.Combine(dir, "Counter-Strike Nexon");
                    folderBox.Text = dir;
                    progressText.Text = DownloadedSoFar();
                }
            };
            download.Click += (s, e) => DownloadClicked();
            browse.Click += (s, e) =>
            {
                using (var dlg = new FolderBrowserDialog { Description = "The game's folder (it has Bin\\cstrike-online.exe)" })
                {
                    if (dlg.ShowDialog(this) != DialogResult.OK)
                        return;
                    var dir = dlg.SelectedPath;
                    if (!GameLocator.IsGame(dir) && GameLocator.IsGame(Path.GetDirectoryName(dir)))
                        dir = Path.GetDirectoryName(dir);
                    if (!GameLocator.IsGame(dir))
                    {
                        DarkBox.Show(this, "That folder has no Bin\\cstrike-online.exe.", Text);
                        return;
                    }
                    Done(dir);
                }
            };

            watch.Tick += (s, e) => Look();
            if (manual)
                status.Text = Lang.F("You have the game in {0}. Here you can install it again or get another copy.", current);
            else if (preview)
                status.Text = Lang.T("Waiting for the game: this window closes by itself once Steam has installed it.");
            else
                Shown += (s, e) => { Look(); watch.Start(); };
            FormClosing += (s, e) =>
            {
                if (cancel == null)
                    return;
                if (DarkBox.Show(this, "Stop the download? What's downloaded is kept: next time it goes on from there.", Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes)
                {
                    e.Cancel = true;
                    return;
                }
                cancel.Cancel();
            };
            FormClosed += (s, e) => watch.Dispose();
        }

        string DownloadedSoFar()
        {
            try
            {
                long have = ArchiveGame.Started(folderBox.Text);
                return have < 0 ? Lang.T("The download is complete in this folder: Download unpacks it.")
                     : have > 0 ? Lang.F("{0} of 12.9 GB already downloaded in this folder: Download goes on from there.", Gb(have))
                     : "";
            }
            catch { return ""; }
        }

        static string Gb(long b) => (b / 1073741824.0).ToString("0.0") + " GB";

        // own: the zip the player already has, instead of a download
        async void DownloadClicked(string own = null)
        {
            if (cancel != null)
            {
                cancel.Cancel(); // the button says Stop while downloading
                return;
            }
            string folder;
            try { folder = Path.GetFullPath(folderBox.Text.Trim()); }
            catch
            {
                DarkBox.Show(this, "That isn't a folder path.", Text);
                return;
            }
            if (GameLocator.IsGame(folder))
            {
                Done(folder);
                return;
            }
            watch.Stop();
            download.Enabled = false;
            progressText.Text = Lang.T("Asking archive.org about the download...");
            zipInfo = zipInfo ?? await ArchiveGame.Info();
            download.Enabled = true;
            long need = own != null ? ArchiveGame.UnpackedSize : ArchiveGame.SpaceNeeded(folder, zipInfo), free = ArchiveGame.FreeSpace(folder);
            if (free >= 0 && free < need)
            {
                DarkBox.Show(this, $"The drive of {folder} has {Gb(free)} free, and installing needs {Gb(need)}. Choose a folder on another drive, or make room.", Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
                progressText.Text = DownloadedSoFar();
                if (!manual)
                    watch.Start();
                return;
            }
            cancel = new CancellationTokenSource();
            download.Text = Lang.T("Stop");
            folderBox.Enabled = folderButton.Enabled = haveZip.Enabled = false;
            log(own != null ? $"Installing the game from {own} into {folder}" : $"Getting the game from archive.org ({ArchiveGame.Item}) into {folder}");
            try
            {
                ArchiveGame.Progress show = (stage, done, total, speed) => Ui(() => ShowProgress(stage, done, total, speed));
                Logger say = l => { log(l); Ui(() => progressText.Text = l); };
                var dir = await (own != null ? ArchiveGame.InstallZip(own, folder, zipInfo, show, say, cancel.Token)
                                             : ArchiveGame.Install(folder, zipInfo, show, say, cancel.Token));
                cancel = null;
                Done(dir);
            }
            catch (OperationCanceledException)
            {
                if (IsDisposed)
                    return;
                log(own != null ? "Installing from the zip stopped." : "The game's download stopped (it goes on from there next time).");
                progressText.Text = Lang.T("Stopped.") + " " + DownloadedSoFar();
            }
            catch (Exception ex)
            {
                log("The game's download: " + ex.Message);
                if (IsDisposed)
                    return;
                progressText.Text = ex.Message;
                DarkBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
            finally
            {
                cancel = null;
                if (!IsDisposed && DialogResult != DialogResult.OK)
                {
                    download.Text = Lang.T("Download the game");
                    folderBox.Enabled = folderButton.Enabled = haveZip.Enabled = true;
                    if (!manual)
                        watch.Start();
                }
            }
        }

        // runs on the window's thread, and not at all once the window is gone
        void Ui(Action a)
        {
            try
            {
                if (!IsDisposed && IsHandleCreated)
                    BeginInvoke(a);
            }
            catch { }
        }

        void ShowProgress(string stage, long done, long total, double speed)
        {
            if (IsDisposed)
                return;
            bar.Value = total > 0 ? (float)done / total : 0;
            var text = $"{stage}: {Gb(done)} of {Gb(total)} ({(total > 0 ? done * 100 / total : 0)}%)";
            if (speed > 0)
            {
                var left = TimeSpan.FromSeconds((total - done) / speed);
                text += $", {speed / 1048576:0.0} MB/s, about " + (left.TotalHours >= 1 ? $"{(int)left.TotalHours} h {left.Minutes} min" : $"{Math.Max(1, (int)left.TotalMinutes)} min") + " left";
            }
            progressText.Text = text;
        }

        void Look()
        {
            var found = GameLocator.Find();
            if (found != null)
            {
                Done(found);
                return;
            }
            var downloading = GameLocator.Downloading();
            status.Text = downloading != null
                ? "Steam is installing it (" + downloading + "). This window closes by itself when it's done."
                : "Waiting for the game: this window closes by itself once Steam has installed it.";
        }

        void Done(string dir)
        {
            watch.Stop();
            FoundPath = dir;
            DialogResult = DialogResult.OK;
            Close();
        }

        void Open(string target)
        {
            try { Process.Start(target); }
            catch (Exception ex) { DarkBox.Show(this, "Couldn't open " + target + ": " + ex.Message, Text); }
        }

        // a thin teal progress bar
        class Bar : Control
        {
            float value;
            public float Value { get => value; set { this.value = Math.Max(0, Math.Min(1, value)); Invalidate(); } }
            public Bar() { SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer, true); }
            protected override void OnPaint(PaintEventArgs e)
            {
                e.Graphics.Clear(Theme.Field);
                using (var b = new SolidBrush(Theme.Accent))
                    e.Graphics.FillRectangle(b, 0, 0, Width * value, Height);
                using (var p = new Pen(Theme.PanelLine))
                    e.Graphics.DrawRectangle(p, 0, 0, Width - 1, Height - 1);
            }
        }
    }
}
