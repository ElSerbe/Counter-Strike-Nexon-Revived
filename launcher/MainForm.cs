// The launcher's window: the game's folder, the installed and the latest version, Update, Play and a few tools.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace CsnzLauncher
{
    public class MainForm : Form
    {
        readonly Settings settings = Settings.Load();
        readonly Header header = new Header { Dock = DockStyle.Top, Height = 214 };
        readonly Card gameCard = new Card { Title = "Game" };
        readonly Card logCard = new Card(); // its title is the two tabs: News (the default) and Activity
        readonly CardTab newsTab = new CardTab { Text = "News", Selected = true };
        readonly CardTab logTab = new CardTab { Text = "Activity" };
        readonly NewsList newsList = new NewsList();
        readonly RichTextBox newsBox = new RichTextBox { ReadOnly = true, BorderStyle = BorderStyle.None, ScrollBars = RichTextBoxScrollBars.Vertical, DetectUrls = false, TabStop = false };
        readonly LinkLabel newsLink = new LinkLabel { Text = "Full notes on GitHub ›", AutoSize = true };
        readonly TextBox gameBox = new TextBox { ReadOnly = true };
        readonly Label versionLabel = new Label { AutoSize = true };
        // its right end is the automatic updates switch (green ON / red OFF)
        readonly FlatButton updateButton = new FlatButton { Text = "Check updates", SegmentWidth = 46 };
        readonly FlatButton playButton = new FlatButton { Text = "Play", Primary = true, Sub = "Starts the local server and the game" };
        readonly FlatButton moreButton = new FlatButton { Text = "More  \u25BE" };
        internal readonly MorePanel more = new MorePanel();
        // under More: the launcher's language, shown in itself; its menu also has the game's
        readonly FlatButton langButton = new FlatButton();
        readonly ContextMenuStrip langMenu = new ContextMenuStrip { Renderer = new DarkMenuRenderer(), BackColor = Theme.Panel, ForeColor = Theme.Text, ShowImageMargin = false, Font = Theme.UiFont(13) };
        readonly FlatButton logsButton = new FlatButton { Text = "Logs  \u25BE" };
        readonly FlatButton modsButton = new FlatButton { Text = "Mods" };
        readonly FlatButton mapButton = new FlatButton { Text = "Map Editor" };
        readonly FlatButton picturesButton = new FlatButton { Text = "Store assets" };
        readonly ToolTip tips = new ToolTip();
        readonly Toggle detailBox = new Toggle { Text = "Detailed logs: every packet, for bug reports" };
        readonly FlatButton patchButton = new FlatButton { Text = "Patch game" };
        readonly FlatButton browseButton = new FlatButton { Text = "Browse" };
        readonly Toggle onlineBox = new Toggle { Text = "Online play: other players' rooms, with or without Steam" };
        readonly Toggle lanBox = new Toggle { Text = "LAN play: PCs on your local network or VPN" };
        readonly Label gameState = new Label { AutoSize = true };
        readonly LinkLabel getGame = new LinkLabel { Text = "Not installed? Get it free on Steam", AutoSize = true, Visible = false };
        readonly TextBox logBox = new TextBox { Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.None, Font = new Font("Consolas", 9) };
        const string DiscordUrl = "https://discord.gg/fjxubwyhYv";
        const string PatreonUrl = "https://patreon.com/ltsYuri";
        readonly Music music = new Music();
        readonly bool autoPlay;
        readonly bool preview; // --preview-main: drawn only, Startup doesn't run
        ReleaseInfo latest;
        bool busy;

        // autoPlay (--play, the desktop shortcut): plays as soon as the checks are done and closes with the game
        public MainForm(bool autoPlay = false, bool preview = false)
        {
            this.autoPlay = autoPlay;
            this.preview = preview;
            Text = "Counter-Strike Nexon: Revived";
            FormBorderStyle = FormBorderStyle.None;
            ClientSize = new Size(980, 668);
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Theme.Back;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(13);
            DoubleBuffered = true;
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }
            header.Credits = "Offline port and rework by ItsYuri  \u00B7  Local server: CSNZ_Server by Jusic, Hardee, NekoMeow, Smilex_Gamer and xRiseless";
            header.LogoClicked += (s, e) => Process.Start(DiscordUrl);
            header.DiscordClicked += (s, e) => Process.Start(DiscordUrl);
            header.PatreonClicked += (s, e) => Process.Start(PatreonUrl);
            // the speaker stops the music for now (or starts it again); More turns it off for good
            header.MusicClicked += (s, e) =>
            {
                if (music.Playing)
                    music.Stop();
                else if (!music.Play(settings.GamePath))
                    Log("No music: the game's Bin\\CSOnline.mp3 wasn't found or Windows can't play it (" + Music.LastError + ").");
            };
            music.Changed += (s, e) => header.MusicOn = music.Playing;
            FormClosed += (s, e) => music.Dispose();

            // the game card
            gameCard.SetBounds(24, 222, 600, 234);
            var folderLabel = new Label { Text = "Steam's Counter-Strike Nexon folder", AutoSize = true, ForeColor = Theme.Muted, Location = new Point(18, 42) };
            gameBox.SetBounds(18, 62, 466, 26);
            Theme.Dark(gameBox);
            gameBox.Font = Theme.UiFont(13);
            browseButton.SetBounds(494, 60, 88, 30);
            browseButton.Font = Theme.Display(15);
            gameState.Location = new Point(18, 100);
            gameState.Font = Theme.UiFont(13, FontStyle.Bold);
            getGame.Location = new Point(360, 100);
            getGame.LinkColor = getGame.ActiveLinkColor = Theme.Accent;
            getGame.VisitedLinkColor = Theme.Accent;
            versionLabel.Location = new Point(18, 122);
            versionLabel.ForeColor = Theme.Muted;
            onlineBox.SetBounds(16, 144, 570, 26);
            onlineBox.BackColor = Theme.Panel;
            lanBox.SetBounds(16, 172, 570, 26);
            lanBox.BackColor = Theme.Panel;
            detailBox.SetBounds(16, 200, 570, 26);
            detailBox.BackColor = Theme.Panel;
            tips.SetToolTip(onlineBox, "Shows other players' rooms in the Game lobby, and yours in theirs. Works with or without Steam.");
            tips.SetToolTip(lanBox, "Finds and connects to PCs on your local network or VPN. Works offline, without Steam or the internet.");
            tips.SetToolTip(detailBox, "The server and the Steam bridge log every packet. Turn it on when you report a bug.");
            foreach (Control c in new Control[] { folderLabel, gameState, getGame, versionLabel })
                c.BackColor = Theme.Panel;
            gameCard.Controls.AddRange(new Control[] { folderLabel, gameBox, browseButton, gameState, getGame, versionLabel, onlineBox, lanBox, detailBox });

            // the actions
            playButton.SetBounds(648, 222, 308, 100);
            playButton.Font = Theme.Display(34);
            updateButton.SetBounds(648, 330, 150, 44);
            tips.SetToolTip(updateButton, "Left: checks GitHub for a new version, or installs it when there is one.\n" +
                                          "AUTO ON / OFF: automatic updates. The launcher checks GitHub on start and every hour and installs\n" +
                                          "a new version by itself (after you close the game). Click it to turn them on or off.");
            patchButton.SetBounds(806, 330, 150, 44);
            moreButton.SetBounds(648, 384, 98, 44);
            logsButton.SetBounds(753, 384, 98, 44);
            picturesButton.SetBounds(858, 384, 98, 44);
            langButton.SetBounds(648, 434, 98, 26);
            modsButton.SetBounds(753, 434, 98, 26); // (right under Logs)
            modsButton.Font = Theme.Display(15);
            modsButton.Click += (s, e) => OpenMods();
            mapButton.SetBounds(858, 434, 98, 26);
            mapButton.Font = Theme.Display(15);
            mapButton.Click += (s, e) => OpenMapEditor();
            tips.SetToolTip(mapButton, "Make maps with J.A.C.K. or Hammer: a new map for any mode, compile it, and the guide that explains everything.");
            tips.SetToolTip(modsButton, "Your mods: what each one is and adds, on and off, and more to get.");
            tips.SetToolTip(picturesButton, "Exports the shop's item pictures and 3D previews, the medal icons and the mission pictures from your game\n" +
                                            "for the in-game web pages. Installs Python for your Windows user first if it isn't there.");
            foreach (var bt in new[] { updateButton, patchButton, moreButton, logsButton, picturesButton })
                bt.Font = Theme.Display(16);
            updateButton.Font = Theme.Display(15);
            langButton.Font = Theme.Display(13);
            langButton.Text = Array.Find(Lang.LauncherLanguages, l => l.Code == Lang.Code).Name + "  \u25BE";
            RefreshAutoButton();

            // the log
            logCard.SetBounds(24, 468, 932, 178);
            Theme.Dark(logBox);
            logBox.BorderStyle = BorderStyle.None;
            logBox.BackColor = Theme.Panel;
            logBox.ForeColor = Color.FromArgb(170, 184, 184);
            logBox.SetBounds(16, 52, 900, 114);
            logCard.Controls.Add(logBox);
            // the tabs: News shows the last releases' notes, Activity the log (Play, Update and Patch go to it)
            newsTab.SetBounds(16, 10, newsTab.PreferredWidth(), 30);
            logTab.SetBounds(newsTab.Right + 4, 10, logTab.PreferredWidth(), 30);
            newsTab.Click += (s, e) => ShowNews(true);
            logTab.Click += (s, e) => ShowNews(false);
            newsList.SetBounds(16, 52, 196, 114);
            newsBox.SetBounds(228, 52, 688, 114);
            newsBox.BackColor = Theme.Panel;
            newsBox.ForeColor = Color.FromArgb(170, 184, 184);
            newsBox.HandleCreated += (s, e) => { try { SetWindowTheme(newsBox.Handle, "DarkMode_Explorer", null); } catch { } };
            newsList.SelectedChanged += (s, e) => ShowNewsItem();
            newsLink.LinkColor = newsLink.ActiveLinkColor = newsLink.VisitedLinkColor = Theme.Accent;
            newsLink.BackColor = Theme.Panel;
            newsLink.Font = Theme.UiFont(12);
            newsLink.LinkClicked += (s, e) =>
            {
                var n = newsList.SelectedIndex >= 0 && newsList.SelectedIndex < newsList.Items.Count ? newsList.Items[newsList.SelectedIndex] : null;
                try { Process.Start(n?.Url ?? GitHub.PageUrl + "/releases"); } catch { }
            };
            logCard.Controls.AddRange(new Control[] { newsTab, logTab, newsList, newsBox, newsLink });
            newsLink.Location = new Point(916 - newsLink.PreferredWidth, 18);
            ShowNews(true);

            Controls.AddRange(new Control[] { gameCard, playButton, updateButton, patchButton, moreButton, logsButton, picturesButton, langButton, modsButton, mapButton, logCard, header });
            picturesButton.Click += (s, e) => PicturesClicked();
            onlineBox.Checked = settings.OnlinePlay;
            onlineBox.CheckedChanged += (s, e) => { settings.OnlinePlay = onlineBox.Checked; settings.Save(); onlineBox.Invalidate(); };
            lanBox.Checked = settings.LanPlay;
            lanBox.CheckedChanged += (s, e) => { settings.LanPlay = lanBox.Checked; settings.Save(); lanBox.Invalidate(); };
            detailBox.Checked = settings.DetailedLogs;
            detailBox.CheckedChanged += (s, e) =>
            {
                settings.DetailedLogs = detailBox.Checked;
                settings.Save();
                detailBox.Invalidate();
                Log(detailBox.Checked ? "Detailed logs on: the next Play logs every packet (bigger log files)." : "Detailed logs off.");
            };

            // the last session's logs: launcher, Steam bridge, server and game in one text
            var logsMenu = new ContextMenuStrip { Renderer = new DarkMenuRenderer(), BackColor = Theme.Panel, ForeColor = Theme.Text, ShowImageMargin = false, Font = Theme.UiFont(13) };
            logsMenu.Items.Add("Copy the last session's logs", null, (s, e) => CopyLogs());
            logsMenu.Items.Add("Open the last session's logs", null, (s, e) => OpenLogs());
            logsMenu.Items.Add("Open the logs folder", null, (s, e) => { Directory.CreateDirectory(Paths.LogDir); Process.Start("explorer.exe", "\"" + Paths.LogDir + "\""); });
            var cleanItem = logsMenu.Items.Add("Clean up logs...", null, (s, e) => CleanLogs());
            // the game, the server and the bridge keep their logs open
            logsMenu.Opening += (s, e) => cleanItem.Enabled = Runner.OursRunning().Length == 0;
            logsMenu.Items.Add(new ToolStripSeparator());
            logsMenu.Items.Add("Report a problem on GitHub...", null, (s, e) => ReportProblem());
            logsButton.Click += (s, e) => logsMenu.Show(logsButton, new Point(0, logsButton.Height));

            // More: a panel from the left with every option, each with a line saying what it does (MorePanel.cs)
            more.SetBounds(0, 0, 560, ClientSize.Height);
            more.Owner = moreButton;
            more.Heading("Game and mod");
            more.Add("Create a desktop shortcut that starts the game", "A shortcut on your desktop that opens the launcher and goes straight into the game.", CreateShortcut);
            more.Add("Verify the game's files with Steam", "Steam checks the game's files and downloads again the ones that are broken or missing.",
                     () => OpenSteam(GameLocator.VerifyCommand));
            more.Add("Verify the mod's files", "Checks the mod's files against this version's list and repairs the missing or changed ones.", async () => await VerifyMod());
            more.Add("Download the game (Steam or archive.org)...", "Get Counter-Strike Nexon from Steam, or the same build from archive.org if Steam doesn't offer it.", GetGame);
            // what Play downloads by itself (LostContent.cs, NewContent.cs, StudioNexon.cs)
            more.Add("Download the extra content again...", "Attack on Titan's map, and the maps, weapons, characters and accessories Nexon made later, and the community's maps for the modes in Other. They download by themselves when you press Play. Use this if they couldn't, or if something is missing in the game.",
                     async () => await GetExtraContent(), () => Runner.OursRunning().Length == 0);
            more.Add("Update by hand...", "When the launcher can't download an update: get it with your browser and choose the file here.", async () => await UpdateByHand());
            more.Add("Antivirus warnings: is this safe?", "Why some antivirus programs warn about the mod, and what to do when one removes its files.", ShowAntivirusInfo);
            more.Add("Open the mod's folder", "The folder with the mod, its local server and its logs.", () => Process.Start("explorer.exe", "\"" + Paths.Mod + "\""));
            more.Add("Clean up old database backups...", "Deletes old copies of your accounts' database to free space. Close the game first.", CleanDatabaseBackups,
                     () => Runner.OursRunning().Length == 0);

            more.Add("Save my profile to a file...", "Your accounts, inventory, progress, settings and Studio maps in one file, to keep safe or take to another PC. Close the game first.",
                     SaveProfile, () => Runner.OursRunning().Length == 0);
            more.Add("Load a profile from a file...", "Puts a saved profile in place of this PC's. What was here is kept in the mod's backup folder. Close the game first.",
                     LoadProfile, () => Runner.OursRunning().Length == 0);

            more.Heading("Game settings");
            more.Add(() => "Launch options: " + (string.IsNullOrWhiteSpace(settings.LaunchArgs) ? "none" : settings.LaunchArgs),
                     "Extra parameters for the game's command line, for example -debug or -nomutex. From the next Play.", () =>
            {
                var value = DarkBox.Prompt(this,
                    "Extra parameters added to the game's command line when you press Play, separated by spaces (for example: -debug -nomutex). Leave empty for none.",
                    "Launch options", settings.LaunchArgs);
                if (value == null)
                    return;
                settings.LaunchArgs = Runner.CleanArgs(value);
                settings.Save();
                Log(settings.LaunchArgs.Length == 0 ? "Launch options cleared." : "Launch options saved, from the next Play: " + settings.LaunchArgs);
            });
            // Nexon's own voices in other languages (NewContent.cs): downloaded when chosen, used from the next Play
            string[] voiceNames = { "the game's", "Chinese", "Korean" }, voiceCodes = { "", "zh", "ko" };
            more.Add(() => "Character voices: " + voiceNames[Math.Max(0, Array.IndexOf(voiceCodes, settings.Voice))],
                     "The characters' and announcer's voices in Chinese or Korean, where Nexon made them. Click to change it. Each language is a download of about 160 MB, once. From the next Play.", async () =>
            {
                var g = Game();
                if (!GameLocator.IsGame(g))
                {
                    DarkBox.Show(this, Lang.T("Choose the game's folder first (the one with Bin\\cstrike-online.exe)."), "Character voices");
                    return;
                }
                // the next one; a language whose download is declined is passed over
                int v = Math.Max(0, Array.IndexOf(voiceCodes, settings.Voice));
                do
                    v = (v + 1) % voiceCodes.Length;
                while (v > 0 && !NewContent.HasVoice(g, voiceCodes[v]) &&
                       DarkBox.Show(this, Lang.T(v == 1 ? "Download the Chinese voices now? It's about 160 MB, and they take 300 MB in the game's folder." : "Download the Korean voices now? It's about 160 MB, and they take 300 MB in the game's folder."),
                           "Character voices", MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes);
                var code = voiceCodes[v];
                settings.Voice = code;
                settings.Save();
                if (code != "" && !NewContent.HasVoice(g, code))
                    await Run("Voices", () => NewContent.GetVoice(g, code, Log));
                Log("Character voices: " + voiceNames[Array.IndexOf(voiceCodes, code)] + ", from the next Play.");
            }, () => Runner.OursRunning().Length == 0);
            // field of view and frame rate: botassist puts them in the game (botassist.ini [Display]) when it starts
            more.Add(() => "Field of view: " + (settings.Fov == 0 ? "90 (the game's)" : settings.Fov.ToString()),
                     "How wide the view is in the game. Click to change it: 90, 100, 110 or 120. From the next Play.", () =>
            {
                int[] fovs = { 0, 100, 110, 120 };
                int f = fovs[(Array.IndexOf(fovs, settings.Fov) + 1) % fovs.Length];
                settings.Fov = f;
                settings.Save();
                Log("Field of view: " + (f == 0 ? "the game's own (90)" : f.ToString()) + ", from the next Play (in game: default_fov in the console).");
            });
            more.Add(() => "Uncapped frame rate: " + (settings.FpsUncapped ? "on" : "off"),
                     "Off: the game's own limit (101 FPS). On: up to 1000 FPS. From the next Play.", () =>
            {
                settings.FpsUncapped = !settings.FpsUncapped;
                settings.Save();
                Log(settings.FpsUncapped ? "Frame rate uncapped (fps_max 1000) from the next Play." : "Frame rate capped as the game does (fps_max 101) from the next Play.");
            });

            more.Add("Crosshair and camera...", "Make your own crosshair or paste a code of one, and make the camera shake less.", () =>
            {
                var g = Game();
                if (!GameLocator.IsGame(g))
                {
                    DarkBox.Show(this, Lang.T("Choose the game's folder first (the one with Bin\\cstrike-online.exe)."), "Crosshair and camera");
                    return;
                }
                using (var f = new CrosshairForm(g, Log))
                    f.ShowDialog(this);
            });
            more.Add("HUD...", "Make your own HUD, or choose one of a mod's: the health, the ammunition, the money... where and as you like them.", () =>
            {
                var g = Game();
                if (!GameLocator.IsGame(g))
                {
                    DarkBox.Show(this, Lang.T("Choose the game's folder first (the one with Bin\\cstrike-online.exe)."), "HUD");
                    return;
                }
                using (var f = new HudForm(g, Log))
                    f.ShowDialog(this);
            });

            more.Heading("Network");
            more.Add("Add the hosts block", "Points the game's Nexon addresses at this PC in Windows' hosts file, so it uses the local server. Windows asks for administrator rights.",
                     () => _ = Run("hosts", () => Hosts.Run("add", Log)));
            more.Add("Remove the hosts block", "Takes those lines out of Windows' hosts file again.", () => _ = Run("hosts", () => Hosts.Run("remove", Log)));
            more.Add("LAN direct IP hosts...", "Addresses of PCs to connect to when LAN play doesn't find them by itself (another subnet or a VPN).", () =>
            {
                var value = DarkBox.Prompt(this,
                    "Optional comma-separated IP addresses for LAN/VPN hosts when UDP broadcast doesn't cross subnets (e.g. 192.168.1.50, 100.64.0.5:30201). Leave empty for automatic LAN discovery only.",
                    "LAN direct IP hosts", settings.LanPeers);
                if (value == null)
                    return;
                settings.LanPeers = value.Trim();
                settings.Save();
                int count = Runner.CountPeers(settings.LanPeers);
                Log(count == 0 ? "LAN direct IP hosts cleared (automatic LAN discovery only)." :
                                 $"LAN direct IP hosts saved ({count} host{(count == 1 ? "" : "s")}); takes effect on the next Play.");
            });
            more.Add("Allow LAN play in Windows Firewall", "Lets the other PCs on your network reach this one for LAN play. Windows asks for administrator rights.",
                     () => _ = Run("firewall", () => Firewall.Run("add", Log)));
            more.Add("Remove LAN firewall rules", "Takes those firewall rules out again.", () => _ = Run("firewall", () => Firewall.Run("remove", Log)));

            more.Heading("Bots and play data");
            // play data: the player's play recorded to improve the bots, with consent asked once (PlayData.cs)
            more.Add(() => "Share my play data to improve the bots: " + (settings.PlayDataOn ? "on" : "off"),
                     "Records how you play so the bots can learn from it. You're asked before anything is shared.",
                     () => SetPlayData(!settings.PlayDataOn));
            more.Add(() => "Record the people in my rooms too: " + (settings.PlayDataOthers ? "on" : "off"),
                     "In the matches you host, how the others play is recorded as well, without names: only you have to share it. They're told in the match and can say no.",
                     () => SetPlayDataOthers(!settings.PlayDataOthers));
            more.Add("Open the play data folder", "The folder with your recordings.", () =>
            {
                var dir = PlayData.Folder(Game());
                Directory.CreateDirectory(dir);
                Process.Start("explorer.exe", "\"" + dir + "\"");
            });

            more.Add("Navigation mesh editor...", "Draw and fix the bots' way around any map, in 3D: fill the holes, add jumps, share your meshes. Opens in your browser.", () =>
            {
                try
                {
                    var g = Game();
                    if (!GameLocator.IsGame(g))
                        throw new Exception(Lang.T("Choose the game's folder first (the one with Bin\\cstrike-online.exe)."));
                    if (!NavEditor.Available)
                        throw new Exception(Lang.T("The editor's files are missing: use Verify the mod's files, or update the mod."));
                    Process.Start(NavEditor.Start(g, Log));
                    Log("Navigation mesh editor opened in your browser. Keep the launcher open while you use it.");
                }
                catch (Exception ex) { Log(ex.Message); DarkBox.Show(this, ex.Message, "Navigation mesh editor"); }
            });

            more.Heading("Mods");
            more.Add("Mods...", "Your own maps, music, weapons, models and sounds: install, turn on and off, make and share them.", OpenMods);
            more.Add("Lobby music...", "Your own songs (MP3) for the game's lobby, and for winning a round, losing it, the bomb... With several, one is picked at random each time.", () =>
            {
                if (!GameLocator.IsGame(settings.GamePath))
                    return;
                bool was = music.Playing;
                using (var f = new LobbyMusicForm(settings.GamePath, Log, music.Stop)) // (the theme stops for the song one tries)
                    f.ShowDialog(this);
                if (was && !music.Playing)
                    music.Play(settings.GamePath);
            });
            more.Add(() => "Server plugins (AMX Mod X): " + (settings.PluginsOn ? "on" : "off"),
                     "Plugins like the ones of Counter-Strike 1.6 servers, in the rooms you create. From the next Play.", TogglePlugins);
            more.Add("Open the plugins folder", "Where the plugins (.amxx) go. The list of the ones that run is configs\\plugins.ini, next to it.", () =>
            {
                if (GameLocator.IsGame(settings.GamePath))
                    Plugins.Open(settings.GamePath);
            });
            more.Add("Compile a plugin (.sma)...", "Turns the text of a plugin into the file the game loads, and puts it in the plugins folder. Two to start with: my_first_plugin.sma and my_first_mode.sma.", CompilePlugin);
            more.Add("How to make a plugin or a mode", "The tutorial, from the first plugin to a mode of the \"Other\" section, and how to send us yours.", () => Process.Start(Plugins.Tutorial));

            more.Heading("Launcher");
            more.Add(() => settings.MusicOff ? "Turn the launcher music on" : "Turn the launcher music off",
                     "The music the launcher plays from the game's files. The speaker at the top only stops it for now.", () =>
            {
                settings.MusicOff = !settings.MusicOff;
                settings.Save();
                if (settings.MusicOff)
                {
                    music.Stop();
                    Log("Launcher music turned off: it won't play any more (More turns it back on).");
                }
                else
                {
                    Log("Launcher music turned on.");
                    StartMusic();
                }
            });
            more.Add(() => "Check for updates automatically: " + (settings.AutoCheckUpdates ? "on" : "off"),
                     "Asks GitHub for a new version when the launcher starts and every hour.", () =>
            {
                settings.AutoCheckUpdates = !settings.AutoCheckUpdates;
                settings.Save();
                Log(settings.AutoCheckUpdates ? "Updates: checked automatically (on start and every hour)." :
                                                "Updates: not checked automatically any more (Check for updates does it).");
                RefreshAutoButton();
                if (settings.AutoCheckUpdates)
                    _ = AutoUpdateTick();
            });
            more.Add(() => "Install updates automatically: " + (settings.AutoUpdate ? "on" : "off"),
                     "Installs a new version by itself once the game is closed. Needs the automatic check.", () => SetAutoUpdates(!settings.AutoUpdate),
                     () => settings.AutoCheckUpdates);

            more.Heading("Community");
            more.Add("Open the project on GitHub", "The project's page: its code, the releases and the reported problems.", () => Process.Start(GitHub.PageUrl));
            more.Add("Report a problem on GitHub...", "Collects your logs and opens a bug report on GitHub.", ReportProblem);
            more.Add("Join the Discord", "Talk with other players and the developers.", () => Process.Start(DiscordUrl));
            more.Add("Support the project on Patreon", "Helps keep the development going.", () => Process.Start(PatreonUrl));
            Controls.Add(more);

            // the language button under More: the launcher's languages (Lang.cs; a new one restarts the launcher), each
            // in its own words, and the game's (-lang at Play)
            langMenu.Items.Add(new ToolStripMenuItem("Launcher language") { Enabled = false });
            foreach (var (code, name) in Lang.LauncherLanguages)
            {
                var c = code;
                langMenu.Items.Add(new ToolStripMenuItem(name, null, (s, e) => SetLauncherLanguage(c)) { Tag = c, Checked = c == Lang.Code });
            }
            langMenu.Items.Add(new ToolStripSeparator());
            var gameLangItem = new ToolStripMenuItem("Game language");
            foreach (var (code, name) in Lang.GameLanguages)
            {
                var c = code;
                gameLangItem.DropDownItems.Add(new ToolStripMenuItem(name, null, (s, e) =>
                {
                    settings.GameLanguage = c;
                    settings.Save();
                    Log("Game language: " + (c == "" ? "Steam's language" : name) + ", from the next Play.");
                }) { Tag = c });
            }
            gameLangItem.DropDownOpening += (s, e) =>
            {
                foreach (ToolStripMenuItem i in gameLangItem.DropDownItems)
                    i.Checked = (string)i.Tag == (settings.GameLanguage ?? "");
            };
            langMenu.Items.Add(gameLangItem);
            var ownLangItem = new ToolStripMenuItem("Translation of the new content") { ToolTipText = "What this mod adds comes in English: here you can put it in your language, with a file of yours or someone else's." };
            langMenu.Items.Add(ownLangItem);
            langMenu.Opening += (s, e) => Translations.Fill(ownLangItem, this, settings, Log);
            langMenu.Opening += (s, e) => Lang.Apply(langMenu.Items);
            langButton.Click += (s, e) => langMenu.Show(langButton, new Point(0, langButton.Height));
            logsMenu.Opening += (s, e) => Lang.Apply(logsMenu.Items);
            // a new release while the launcher stays open (the game isn't running: Play keeps the launcher busy)
            var updateTimer = new System.Windows.Forms.Timer { Interval = 60 * 60 * 1000 };
            updateTimer.Tick += async (s, e) => await AutoUpdateTick();
            updateTimer.Start();
            moreButton.Click += (s, e) => more.Toggle();

            browseButton.Click += (s, e) => BrowseGame();
            updateButton.Click += (s, e) => UpdateClicked();
            updateButton.SegmentClick += (s, e) => SetAutoUpdates(!(settings.AutoCheckUpdates && settings.AutoUpdate));
            playButton.Click += (s, e) => PlayClicked();
            patchButton.Click += (s, e) => PatchClicked();
            getGame.LinkClicked += (s, e) => GetGame();
            Load += (s, e) =>
            {
                Lang.Apply(this, tips);
                // the translated tabs and link take their own widths
                newsTab.SetBounds(16, 10, newsTab.PreferredWidth(), 30);
                logTab.SetBounds(newsTab.Right + 4, 10, logTab.PreferredWidth(), 30);
                newsLink.Location = new Point(916 - newsLink.PreferredWidth, 18);
            };
            if (preview)
                header.SetOnline(Lang.F("Players online: {0}", 17), false);
            Shown += async (s, e) => { if (!preview) { OnlineCount.Start(this, header); await Startup(); } };
            FormClosing += (s, e) => { if (!Windows.Close()) { e.Cancel = true; Activate(); return; } if ((busy || Windows.Getting) && e.CloseReason == CloseReason.UserClosing && DarkBox.Show(this, "Something is still running. Close anyway?", Text, MessageBoxButtons.YesNo) == DialogResult.No) e.Cancel = true; };
        }

        // a new launcher language: saved, and the launcher starts again in it (its windows are built in the old one)
        void SetLauncherLanguage(string code)
        {
            if (code == Lang.Code)
                return;
            settings.LauncherLanguage = code;
            settings.Save();
            if (busy || Runner.GameRunning())
            {
                Log("Launcher language saved: it shows the next time the launcher starts.");
                return;
            }
            if (!Windows.Close())
            {
                Log("Launcher language saved: it shows the next time the launcher starts.");
                return;
            }
            Application.Restart();
        }

        // a thin frame around the borderless window
        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            using (var p = new Pen(Theme.PanelLine))
                e.Graphics.DrawRectangle(p, 0, 0, ClientSize.Width - 1, ClientSize.Height - 1);
        }

        // a shortcut on the desktop to this launcher in --play mode, with its icon
        void CreateShortcut()
        {
            try
            {
                var desktop = Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
                var link = Path.Combine(desktop, "Counter-Strike Nexon Revived.lnk");
                var shell = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
                dynamic sc = shell.GetType().InvokeMember("CreateShortcut", System.Reflection.BindingFlags.InvokeMethod, null, shell, new object[] { link });
                sc.TargetPath = Application.ExecutablePath;
                sc.Arguments = "--play";
                sc.WorkingDirectory = Paths.Root;
                sc.IconLocation = Application.ExecutablePath + ",0";
                sc.Description = "Counter-Strike Nexon: Revived";
                sc.Save();
                // the one made under the project's old name (up to v1.1.30) goes
                var old = Path.Combine(desktop, "Counter-Strike Nexon Offline Revived.lnk");
                if (File.Exists(old))
                    File.Delete(old);
                Log("Desktop shortcut created: it opens the launcher and starts the game.");
                DarkBox.Show(this, "\"Counter-Strike Nexon Revived\" is on your desktop: it starts the game directly.", Text);
            }
            catch (Exception ex)
            {
                DarkBox.Show(this, "Couldn't create the shortcut: " + ex.Message, Text);
            }
        }

        // the game's lobby theme from its own folder, unless More turned it off (or the shortcut goes straight to the game)
        void StartMusic()
        {
            if (settings.MusicOff || autoPlay || busy || Runner.GameRunning() || music.Playing)
                return;
            if (GameLocator.IsGame(settings.GamePath) && !music.Play(settings.GamePath))
                Log("No music: the game's Bin\\CSOnline.mp3 wasn't found or Windows can't play it (" + Music.LastError + ").");
        }

        // ------------------------------------------------------------ news (the bottom card's News tab)
        [System.Runtime.InteropServices.DllImport("uxtheme.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
        static extern int SetWindowTheme(IntPtr hwnd, string app, string idList);

        void ShowNews(bool news)
        {
            if (InvokeRequired)
            {
                BeginInvoke(new Action(() => ShowNews(news)));
                return;
            }
            newsTab.Selected = news;
            logTab.Selected = !news;
            newsTab.Invalidate();
            logTab.Invalidate();
            logBox.Visible = !news;
            newsList.Visible = newsBox.Visible = newsLink.Visible = news;
            if (!news)
            {
                logBox.SelectionStart = logBox.TextLength;
                logBox.ScrollToCaret();
            }
        }

        void ShowNewsItem()
        {
            int i = newsList.SelectedIndex;
            News.Render(newsBox, i >= 0 && i < newsList.Items.Count ? newsList.Items[i] : null);
        }

        void SetNews(List<NewsItem> items)
        {
            if (items == null)
                return;
            newsList.SetItems(items, Paths.InstalledVersion());
            RefreshNewsBadge();
            ShowNewsItem();
        }

        void RefreshNewsBadge()
        {
            newsList.Installed = Paths.InstalledVersion();
            newsList.Invalidate();
            newsTab.Badge = newsList.Items.Count(n => newsList.IsNew(n));
            newsTab.Width = newsTab.PreferredWidth();
            logTab.Left = newsTab.Right + 4;
            newsTab.Invalidate();
        }

        // the saved notes at once, then GitHub's (quietly: offline, the saved ones stay)
        async Task LoadNews()
        {
            SetNews(News.Cached());
            try
            {
                SetNews(await News.Fetch());
            }
            catch (Exception ex)
            {
                if (newsList.Items.Count == 0)
                    Log("News: GitHub can't be reached right now (" + ex.Message + ").");
            }
        }

        // ------------------------------------------------------------ helpers
        void Log(string line)
        {
            if (InvokeRequired)
            {
                BeginInvoke(new Action(() => Log(line)));
                return;
            }
            logBox.AppendText(Lang.T(line) + Environment.NewLine); // (launcher.log keeps the English, for bug reports)
            try
            {
                Directory.CreateDirectory(Paths.LogDir);
                File.AppendAllText(Path.Combine(Paths.LogDir, "launcher.log"), $"{DateTime.Now:yyyy-MM-dd HH:mm:ss} {line}{Environment.NewLine}");
            }
            catch { }
        }

        string Game()
        {
            if (!GameLocator.IsGame(settings.GamePath))
                throw new Exception("Choose the game's folder first (the one with Bin\\cstrike-online.exe).");
            return settings.GamePath;
        }

        void OpenMods()
        {
            var g = settings.GamePath;
            if (!GameLocator.IsGame(g))
            {
                DarkBox.Show(this, Lang.T("Choose the game's folder first (the one with Bin\\cstrike-online.exe)."), "Mods");
                return;
            }
            Windows.Open("mods:" + g, this, () => new ModsForm(g, settings, Log));
        }

        void OpenMapEditor()
        {
            var g = settings.GamePath;
            if (!GameLocator.IsGame(g))
            {
                DarkBox.Show(this, Lang.T("Choose the game's folder first (the one with Bin\\cstrike-online.exe)."), "Map Editor");
                return;
            }
            Windows.Open("maps:" + g, this, () => new MapToolsForm(g, Log));
        }

        void SetBusy(bool on)
        {
            busy = on;
            if (on)
                ShowNews(false);
            updateButton.Enabled = playButton.Enabled = moreButton.Enabled = patchButton.Enabled = picturesButton.Enabled = modsButton.Enabled = mapButton.Enabled = !on;
            playButton.Enabled = !on || Runner.SeveralGames(settings.LaunchArgs); // (-nomutex: another game while one is open)
            UseWaitCursor = on;
        }

        // byHand: a download that failed can also be done in the browser (ByHand.cs), and it says so
        async Task<bool> Run(string what, Action work, bool byHand = false)
        {
            string failed = null;
            if (busy)
                return false;
            SetBusy(true);
            try
            {
                await Task.Run(work);
                return true;
            }
            catch (Exception ex)
            {
                Log($"{what}: {ex.Message}");
                failed = ex.Message;
                if (!byHand)
                    DarkBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
            finally
            {
                SetBusy(false);
                RefreshVersion();
            }
            if (byHand)
                await OfferByHand(failed);
            return false;
        }

        // something couldn't be downloaded: the browser may be able to
        async Task OfferByHand(string why)
        {
            if (DarkBox.Show(this, Lang.T(why) + "\n\n" + Lang.T("You can also download it in your browser and give the file to the launcher."), Text,
                    MessageBoxButtons.YesNo, MessageBoxIcon.Warning, new[] { "Update by hand", "Close" }) == DialogResult.Yes)
                await UpdateByHand();
        }

        // More > Update by hand (ByHand.cs): until the player closes the window
        async Task UpdateByHand()
        {
            if (busy)
                return;
            string note = null;
            while (true)
            {
                ByHand.Item item;
                string file;
                using (var f = new ByHandForm(ByHand.Items(latest, settings.GamePath, settings.Voice), note))
                {
                    if (f.ShowDialog(this) != DialogResult.OK)
                        return;
                    item = f.Item;
                    file = f.File;
                }
                note = null;
                bool mod = item.Is == ByHand.What.Mod, launcher = item.Is == ByHand.What.Launcher;
                if ((mod || launcher) && Paths.IsDevCheckout)
                {
                    DarkBox.Show(this, "This launcher sits in a Git checkout of the project: updating would overwrite the sources. Copy it to its own folder.", Text);
                    continue;
                }
                Log($"By hand: {item.Name}, from {Path.GetFileName(file)}");
                Version version = null;
                string doubt = null;
                if (mod || launcher)
                {
                    if (!await Run("Check", () =>
                        {
                            Log("Checking the file...");
                            version = mod ? ByHand.CheckZip(file) : ByHand.CheckLauncher(file);
                            var have = mod ? Paths.InstalledVersion() : Paths.LauncherVersion;
                            if (have != null && version < have)
                                throw new Exception(Lang.F("That file is v{0}, older than what you have (v{1}).", version.ToString(3), have.ToString(3)));
                            doubt = ByHand.Doubt(file, version, mod ? "CSNZ-Revived-" + version.ToString(3) + ".zip" : "CSNZ-Revived-Launcher.exe", latest);
                        }))
                        continue;
                    if (doubt != null && DarkBox.Show(this, doubt, Text, MessageBoxButtons.YesNo, MessageBoxIcon.Warning, new[] { "Install", "Cancel" }) != DialogResult.Yes)
                        continue;
                    if (!CloseRunning("Updating"))
                        continue;
                }
                else if (Runner.OursRunning().Length > 0)
                {
                    DarkBox.Show(this, "Close the game first.", Text);
                    continue;
                }
                if (launcher)
                {
                    var next = Application.ExecutablePath + ".new";
                    if (await Run("Update", () => File.Copy(file, next, true)) && SwapLauncher(next))
                        return;
                    continue;
                }
                if (!await Run("Update", () =>
                    {
                        if (mod)
                        {
                            Log("Installing...");
                            Installer.InstallZip(file, Log);
                            Log($"Mod installed: v{version.ToString(3)}.");
                        }
                        else if (item.Is == ByHand.What.Lost)
                            LostContent.FromZip(settings.GamePath, file, Log);
                        else
                            NewContent.FromZip(settings.GamePath, settings.Voice, file, Log);
                    }))
                    continue;
                if (mod)
                    await FinishPatching();
                bool there = mod || !ByHand.Items(latest, settings.GamePath, settings.Voice).First(i => i.Is == item.Is).Missing;
                note = Lang.T(there ? "Done: it's in its place. The file you downloaded can be deleted." : "It couldn't be put in its place: the launcher's log says why.");
            }
        }

        void RefreshVersion()
        {
            var installed = Paths.InstalledVersion();
            var text = Lang.T("Installed:") + " " + (installed != null ? "v" + installed.ToString(3) : Lang.T("nothing yet"));
            if (latest?.Version != null)
                text += "    " + Lang.T("Latest on GitHub:") + " v" + latest.Version.ToString(3) + "  " + Lang.T(installed == null || latest.Version > installed ? "(update available)" : "(up to date)");
            versionLabel.Text = text + "    " + Lang.T("Launcher") + " v" + Paths.LauncherVersion.ToString(3);
            RefreshNewsBadge();
            updateButton.Text = Lang.T(latest != null && (installed == null || latest.Version > installed || latest.LauncherNewer) ?
                (installed == null ? "Install" : "Update") : "Check updates");
            RefreshGameState();
        }

        // the game's line under its folder, and the Patch / Unpatch button
        Patcher.GameState RefreshGameState()
        {
            bool has = GameLocator.IsGame(settings.GamePath);
            getGame.Visible = !has;
            if (!has)
            {
                gameState.Text = Lang.T("Game: not found");
                gameState.ForeColor = Theme.Bad;
                patchButton.Text = Lang.T("Patch game");
                patchButton.Enabled = false;
                return Patcher.GameState.NoMod;
            }
            Patcher.GameState st;
            try { st = Patcher.Check(settings.GamePath); }
            catch { st = Patcher.GameState.NoMod; }
            switch (st)
            {
                case Patcher.GameState.NoMod:
                    gameState.Text = Lang.T("Game: found (install the mod to patch it)");
                    gameState.ForeColor = Theme.Text;
                    break;
                case Patcher.GameState.Original:
                    gameState.Text = Lang.T("Game: original (Steam's files, not patched)");
                    gameState.ForeColor = Theme.Text;
                    break;
                case Patcher.GameState.Patched:
                    gameState.Text = Lang.T("Game: patched for offline play");
                    gameState.ForeColor = Theme.Good;
                    break;
                case Patcher.GameState.Outdated:
                    gameState.Text = Lang.T("Game: patched by an older release (Patch or Play updates it)");
                    gameState.ForeColor = Theme.Warn;
                    break;
                case Patcher.GameState.Partly:
                    gameState.Text = Lang.T("Game: partially patched (Patch or Play finishes it)");
                    gameState.ForeColor = Theme.Warn;
                    break;
                case Patcher.GameState.Mismatch when Patcher.Gone(settings.GamePath).Count > 0:
                    gameState.Text = Lang.T("Game: some of its files are gone (an antivirus?)");
                    gameState.ForeColor = Theme.Bad;
                    break;
                default:
                    gameState.Text = Lang.T("Game: doesn't match this mod (Steam updated it?)");
                    gameState.ForeColor = Theme.Bad;
                    break;
            }
            bool unpatch = st == Patcher.GameState.Patched || st == Patcher.GameState.Mismatch;
            patchButton.Text = Lang.T(unpatch ? "Unpatch game" : "Patch game");
            patchButton.Enabled = !busy && st != Patcher.GameState.NoMod;
            return st;
        }

        // ------------------------------------------------------------ start
        async Task Startup()
        {
            Log($"Launcher v{Paths.LauncherVersion.ToString(3)} in {Paths.Root}");
            _ = LoadNews();
            try { SafeInstall.Undo(Log); } catch (Exception ex) { Log("The last update: " + ex.Message); } // one that was cut half way
            // the previous launcher, renamed by an update (SwapLauncher)
            try { File.Delete(Application.ExecutablePath + ".old"); } catch { }
            // ... and the copy under the old name that moved to this one (MoveToCurrentName)
            try { File.Delete(Path.Combine(Path.GetDirectoryName(Application.ExecutablePath), Program.OldExeName + ".old")); } catch { }
            // an old-named launcher left beside this one: its desktop shortcuts open this one, and it goes
            var oldExe = Path.Combine(Path.GetDirectoryName(Application.ExecutablePath), Program.OldExeName);
            if (!Path.GetFileName(Application.ExecutablePath).Equals(Program.OldExeName, StringComparison.OrdinalIgnoreCase) && File.Exists(oldExe))
            {
                Program.RetargetShortcuts(oldExe, Application.ExecutablePath);
                try { File.Delete(oldExe); Log("The launcher's copy under its old name (" + Program.OldExeName + ") was removed: this one replaces it."); } catch { }
            }
            AutoRotateDatabases();
            if (!GameLocator.IsGame(settings.GamePath))
            {
                var found = GameLocator.Find();
                if (found != null)
                {
                    settings.GamePath = found;
                    settings.Save();
                    Log("Found the game: " + found);
                }
                else
                    Log("The game wasn't found in Steam's libraries.");
            }
            gameBox.Text = settings.GamePath;
            if (GameLocator.IsGame(settings.GamePath))
                Log("Game: " + settings.GamePath + (GameLocator.BuildId(settings.GamePath) is string b ? $" (Steam build {b})" : ""));
            RefreshVersion();
            StartMusic();
            if (!GameLocator.IsGame(settings.GamePath))
                GetGame();
            if (Catalog.Open && GameLocator.IsGame(settings.GamePath))
                _ = Catalog.UpdateAll(settings.GamePath, Log); // the mods the player got from the list
            if (settings.AutoCheckUpdates)
            {
                await CheckLatest(false);
                // a new release goes in before anything else (the shortcut's Play too): the new launcher restarts with --play
                if (settings.AutoUpdate && UpdateAvailable() && await UpdateAsync(true))
                    return;
            }
            else
                Log("Updates aren't checked automatically (More turns it on; Check for updates asks GitHub now).");
            if (!autoPlay)
                await FinishPatching(); // (Play does it itself)
            if (!autoPlay && !settings.AntivirusInfoShown)
                ShowAntivirusInfo();
            else if (!autoPlay)
                await CheckRemoved();
            if (autoPlay)
            {
                // the desktop shortcut: straight into the game, the launcher closes with it
                if (await PlayAsync())
                    Close();
            }
        }

        // the game isn't on this PC: how to get it from Steam, and a watch that picks it up once installed. From More while
        // the game is there: the same window, to install it again or get another copy (no watch)
        void GetGame()
        {
            using (var f = new GetGameForm(false, Log, GameLocator.IsGame(settings.GamePath) ? settings.GamePath : null))
            {
                if (f.ShowDialog(this) != DialogResult.OK)
                    return;
                settings.GamePath = f.FoundPath;
                settings.Save();
                gameBox.Text = f.FoundPath;
                Log("Found the game: " + f.FoundPath);
                RefreshVersion();
                StartMusic();
            }
        }

        void OpenSteam(string command)
        {
            try { Process.Start(command); }
            catch (Exception ex) { DarkBox.Show(this, "Steam didn't open: " + ex.Message, Text); }
        }

        void BrowseGame()
        {
            using (var dlg = new FolderBrowserDialog { Description = "The CSNZ folder (it has Bin\\cstrike-online.exe)", SelectedPath = settings.GamePath })
            {
                if (dlg.ShowDialog(this) != DialogResult.OK)
                    return;
                var dir = dlg.SelectedPath;
                if (!GameLocator.IsGame(dir) && GameLocator.IsGame(Path.GetDirectoryName(dir)))
                    dir = Path.GetDirectoryName(dir); // they picked Bin
                if (!GameLocator.IsGame(dir))
                {
                    DarkBox.Show(this, "That folder has no Bin\\cstrike-online.exe.", Text);
                    return;
                }
                settings.GamePath = dir;
                settings.Save();
                gameBox.Text = dir;
                Log("Game folder: " + dir);
                RefreshVersion();
                StartMusic();
            }
        }

        // ------------------------------------------------------------ pictures
        // the in-game web pages' pictures and 3D previews, made from the player's own game by the mod's Python scripts.
        // No Python: python.org's newest installer, for this Windows user (asked first)
        async void PicturesClicked()
        {
            if (busy)
                return;
            if (Paths.InstalledVersion() == null)
            {
                DarkBox.Show(this, "The mod isn't installed yet: press Install first.", Text);
                return;
            }
            if (!GameLocator.IsGame(settings.GamePath))
            {
                GetGame();
                return;
            }
            if (Assets.Present && DarkBox.Show(this, "The pictures are already exported. Export them again (a few minutes)?", Text,
                    MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes)
                return;
            bool install = false;
            SetBusy(true);
            bool hasPython = await Task.Run(() => Assets.HasPython());
            SetBusy(false);
            if (!hasPython)
            {
                if (DarkBox.Show(this,
                        "The pictures are made by Python scripts, and Python isn't installed on this PC.\n\n" +
                        "Download the latest Python from python.org (about 30 MB) and install it for your Windows user? " +
                        "No administrator rights are needed; it shows up in Windows' Installed apps like any program.",
                        Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes)
                    return;
                install = true;
            }
            settings.PicturesAsked = true;
            settings.Save();
            if (await ExportPictures(install))
                DarkBox.Show(this, "The pictures are ready: the in-game shop, profile and missions pages show them now.", Text);
        }

        // Python first when `install`, then the mod's scripts; true when the pictures are ready
        Task<bool> ExportPictures(bool install)
        {
            var game = settings.GamePath;
            return Run("Store assets", () =>
            {
                if (install)
                    Assets.InstallPython(Log);
                Assets.Export(game, Log);
            });
        }

        public static string PicturesQuestion(bool hasPython) =>
            "Extract the item pictures and 3D models from your game?\n\n" +
            "The in-game shop, the rewards, the profile's medals and the missions show every item with its picture and 3D preview. " +
            "They're made from your own game's files (a few minutes) and stay through updates.\n\n" +
            (hasPython ? "" : "Python isn't on this PC: the launcher first downloads the latest one from python.org (about 30 MB) and installs it " +
                              "for your Windows user, without administrator rights.\n\n") +
            "Not now: the game works without them, and the Store assets button extracts them any time. This question won't come back.";

        public static string[] PicturesButtons(bool beforePlay) => new[] { beforePlay ? "Extract, then play" : "Extract now", "Not now" };

        // Asked once, after the mod is installed or before the first Play: the pictures from the player's game, or not now.
        // Not again after that answer (the Pictures button stays), nor when they're already there (updates keep them).
        async Task OfferPictures(bool beforePlay)
        {
            if (busy || settings.PicturesAsked || Assets.Present || Paths.InstalledVersion() == null || !GameLocator.IsGame(settings.GamePath))
                return;
            SetBusy(true);
            bool hasPython = await Task.Run(() => Assets.HasPython());
            SetBusy(false);
            var answer = DarkBox.Show(this, PicturesQuestion(hasPython), "Item pictures", MessageBoxButtons.YesNo, MessageBoxIcon.Question,
                                      PicturesButtons(beforePlay));
            settings.PicturesAsked = true;
            settings.Save();
            if (answer != DialogResult.Yes)
            {
                Log("Item pictures: not now (the Store assets button extracts them any time).");
                return;
            }
            if (await ExportPictures(!hasPython))
                Log("The item pictures are ready: the in-game shop, profile and missions pages show them.");
            else
                Log("The item pictures weren't extracted: press Store assets to try again.");
        }

        // After an update (or before Play): the shop has items the exported pictures don't (new battle passes). Asked once
        // per mod version, only when there are such items; the Pictures button does it any time.
        async Task OfferPicturesRefresh(bool beforePlay)
        {
            var version = Paths.InstalledVersion();
            if (busy || version == null || !Assets.Present || !GameLocator.IsGame(settings.GamePath) ||
                settings.PicturesRefreshAsked == version.ToString(3))
                return;
            int fresh = await Task.Run(() => Assets.NewItemsSinceExport());
            if (fresh == 0)
                return;
            settings.PicturesRefreshAsked = version.ToString(3);
            settings.Save();
            SetBusy(true);
            bool hasPython = await Task.Run(() => Assets.HasPython());
            SetBusy(false);
            var answer = DarkBox.Show(this,
                $"There {(fresh == 1 ? "is 1 item or medal" : $"are {fresh} items or medals")} your pictures don't have yet (they came with an update).\n\n" +
                "Extract their pictures and 3D models from your game now (a few minutes)?\n\n" +
                "Not now: the game works without them, and the Store assets button extracts them any time.",
                "Item pictures", MessageBoxButtons.YesNo, MessageBoxIcon.Question, PicturesButtons(beforePlay));
            if (answer != DialogResult.Yes)
            {
                Log("New items' pictures: not now (the Store assets button extracts them any time).");
                return;
            }
            if (await ExportPictures(!hasPython))
                Log("The new items' pictures are ready.");
            else
                Log("The pictures weren't extracted: press Store assets to try again.");
        }

        // ------------------------------------------------------------ logs
        string BuildLogs()
        {
            try { return LogBundle.Build(settings); }
            catch (Exception ex)
            {
                DarkBox.Show(this, "Couldn't gather the logs: " + ex.Message, Text);
                return null;
            }
        }

        void CopyLogs()
        {
            var text = BuildLogs();
            if (text == null)
                return;
            try
            {
                Clipboard.SetText(text);
                Log($"The last session's logs are copied ({text.Length / 1024} KB): paste them in a message, or send {LogBundle.FilePath}.");
            }
            catch (Exception ex)
            {
                DarkBox.Show(this, "Couldn't copy them (" + ex.Message + "). They are in " + LogBundle.FilePath, Text);
            }
        }

        // a GitHub issue from the "Problem report" form (.github/ISSUE_TEMPLATE/bug_report.yml) with the versions and
        // Windows filled in; the last session's logs are gathered into one file, shown in Explorer to drag into the
        // issue (too big for the address; GitHub takes files dropped on a text box). Needs a GitHub account.
        void ReportProblem()
        {
            BuildLogs(); // last-session.txt, which the report's folder takes too
            using (var f = new ReportForm(settings.GamePath, false))
                f.ShowDialog(this);
        }

        // (the form before v1.1.45: the browser and the logs on the clipboard)
        void ReportProblemOld()
        {
            var text = BuildLogs();
            bool copied = false;
            if (text != null && text.Length < 60000) // (an issue's text box takes up to 65536 characters)
                try { Clipboard.SetText(text); copied = true; } catch { }
            var url = GitHub.PageUrl + "/issues/new?template=bug_report.yml" +
                "&version=" + Uri.EscapeDataString("Launcher v" + Paths.LauncherVersion.ToString(3) + ", mod " +
                    (Paths.InstalledVersion()?.ToString(3) ?? "not installed")) +
                "&windows=" + Uri.EscapeDataString(Environment.OSVersion.VersionString + (Environment.Is64BitOperatingSystem ? " (64-bit)" : ""));
            var how = text == null ? "" :
                copied ? "\n\nThe last session's logs are copied: paste them (Ctrl+V) in the Logs box, or drag the file from the folder that opens." :
                         "\n\nThe last session's logs are in the folder that opens: drag last-session.txt into the Logs box.";
            if (DarkBox.Show(this, "Your browser opens GitHub's problem form (you need a free GitHub account). Describe what happened and " +
                    "how to make it happen again." + how, Text, MessageBoxButtons.OKCancel) != DialogResult.OK)
                return;
            try
            {
                if (text != null && File.Exists(LogBundle.FilePath))
                    Process.Start("explorer.exe", "/select,\"" + LogBundle.FilePath + "\"");
                Process.Start(url);
                Log("Problem report: GitHub's form opened" + (text == null ? "." : copied ? ", the logs are copied." : ", the logs file is shown."));
            }
            catch (Exception ex)
            {
                DarkBox.Show(this, "Couldn't open the browser (" + ex.Message + "). The form is at " + GitHub.PageUrl + "/issues/new/choose", Text);
            }
        }

        // the mod's logs and crash dumps deleted (they only grow); each one is written again from the next Play
        void CleanLogs()
        {
            var files = LogCleaner.Files(settings.GamePath);
            var dirs = LogCleaner.CrashReportDirs(settings.GamePath);
            if (files.Count == 0 && dirs.Count == 0)
            {
                Log("No logs to clean up.");
                return;
            }
            string dirNote = dirs.Count > 0 ? $" and {dirs.Count} crash report folder(s)" : "";
            if (DarkBox.Show(this, $"Delete {files.Count} log files and crash dumps{dirNote} ({LogCleaner.Size(LogCleaner.Bytes(files))})?\n\n" +
                    "The game, the server and the launcher start new ones on the next Play. A problem report sent before " +
                    "then has no logs to attach.", "Clean up logs?", MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes)
                return;
            if (Runner.OursRunning().Length > 0)
            {
                Log("The logs weren't cleaned up: the game, the server or the Steam bridge started meanwhile.");
                return;
            }
            var (deleted, dirsDeleted, bytes, failed) = LogCleaner.Clean(files, dirs);
            string dirDone = dirsDeleted > 0 ? $", {dirsDeleted} folder(s)" : "";
            Log($"Cleaned up logs: {deleted} files{dirDone}, {LogCleaner.Size(bytes)} freed." +
                (failed.Count > 0 ? " Still in use, kept: " + string.Join(", ", failed) + "." : ""));
        }

        void AutoRotateDatabases()
        {
            if (Runner.OursRunning().Length > 0)
                return;
            var (deleted, bytes, _, _) = DatabaseCleaner.Rotate(DatabaseCleaner.AutoKeepCount);
            if (deleted > 0)
                Log($"Cleaned up {deleted} old database backup(s) ({LogCleaner.Size(bytes)} freed, kept the {DatabaseCleaner.AutoKeepCount} newest).");
        }

        // More > Save my profile to a file / Load a profile from a file (SaveFile.cs)
        void SaveProfile()
        {
            if (Runner.OursRunning().Length > 0)
            {
                Log("Close the game and the local server before saving your profile.");
                return;
            }
            using (var d = new SaveFileDialog { Title = Lang.T("Save my profile to a file..."), FileName = SaveFile.DefaultName(),
                                                Filter = "CSNZ Revived profile (*.csnzsave)|*.csnzsave", OverwritePrompt = true })
            {
                if (d.ShowDialog(this) != DialogResult.OK)
                    return;
                try
                {
                    var bin = GameLocator.IsGame(settings.GamePath) ? Path.Combine(settings.GamePath, "Bin") : null;
                    Log("Profile saved to " + d.FileName + " (" + SaveFile.Export(d.FileName, bin) + "). Load it on another PC with More > Load a profile from a file.");
                }
                catch (Exception e)
                {
                    Log("The profile wasn't saved: " + e.Message);
                    DarkBox.Show(this, e.Message, "Save my profile to a file...", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
            }
        }

        void LoadProfile()
        {
            if (Runner.OursRunning().Length > 0)
            {
                Log("Close the game and the local server before loading a profile.");
                return;
            }
            using (var d = new OpenFileDialog { Title = Lang.T("Load a profile from a file..."), Filter = "CSNZ Revived profile (*.csnzsave)|*.csnzsave" })
            {
                if (d.ShowDialog(this) != DialogResult.OK)
                    return;
                try
                {
                    var what = SaveFile.Describe(d.FileName);
                    if (DarkBox.Show(this,
                            Lang.T("This replaces this PC's profile (accounts, inventory, progress, settings and Studio maps) with the one in the file. What is here now is kept in the mod's backup folder.") +
                            "\n\n" + Path.GetFileName(d.FileName) + ": " + what,
                            "Load a profile from a file...", MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes)
                        return;
                    var bin = GameLocator.IsGame(settings.GamePath) ? Path.Combine(settings.GamePath, "Bin") : null;
                    var kept = SaveFile.Import(d.FileName, bin);
                    Log("Profile loaded from " + d.FileName + " (" + what + "). This PC's previous profile is in " + kept);
                }
                catch (Exception e)
                {
                    Log("The profile wasn't loaded: " + e.Message);
                    DarkBox.Show(this, e.Message, "Load a profile from a file...", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
            }
        }

        void CleanDatabaseBackups()
        {
            if (Runner.OursRunning().Length > 0)
            {
                Log("Close the game and the local server before cleaning database backups.");
                return;
            }
            var (toDelete, kept, refuse) = DatabaseCleaner.Plan(DatabaseCleaner.ManualKeepCount);
            if (refuse != null)
            {
                Log(refuse);
                DarkBox.Show(this, refuse, "Clean up old database backups?", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }
            if (toDelete.Count == 0)
            {
                Log(kept.Count > 0
                    ? $"No old database backups to clean up (keeping the {kept.Count} newest valid backup(s))."
                    : "No old database backups to clean up.");
                return;
            }
            if (DarkBox.Show(this,
                    $"Delete {toDelete.Count} old database backup(s) ({LogCleaner.Size(LogCleaner.Bytes(toDelete))})?\n\n" +
                    $"Your active save (UserDatabase.db3) and the {kept.Count} newest valid backup(s) will be kept.",
                    "Clean up old database backups?", MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes)
                return;
            if (Runner.OursRunning().Length > 0)
            {
                Log("The database backups weren't cleaned up: the game or the local server started meanwhile.");
                return;
            }
            var (deleted, bytes, failed) = DatabaseCleaner.Clean(toDelete);
            Log($"Cleaned up database backups: {deleted} files, {LogCleaner.Size(bytes)} freed." +
                (failed.Count > 0 ? " Still in use, kept: " + string.Join(", ", failed) + "." : ""));
        }

        void OpenLogs()
        {
            if (BuildLogs() == null)
                return;
            try { Process.Start("notepad.exe", "\"" + LogBundle.FilePath + "\""); }
            catch (Exception ex) { DarkBox.Show(this, "Couldn't open " + LogBundle.FilePath + ": " + ex.Message, Text); }
        }

        // ------------------------------------------------------------ updates
        async Task CheckLatest(bool loud)
        {
            string failed = null;
            try
            {
                var token = GitHub.FindToken(settings, out _);
                Log("Checking GitHub for updates...");
                latest = await GitHub.Latest(token);
                var installed = Paths.InstalledVersion();
                Log($"Latest release: {latest.Tag}" + (installed != null && latest.Version != null && latest.Version <= installed ? " (installed)" : ""));
            }
            catch (Exception ex)
            {
                latest = null;
                Log("Update check: " + ex.Message);
                if (loud)
                    failed = ex.Message;
            }
            RefreshVersion();
            if (failed != null)
            {
                bool was = busy;
                busy = false; // (Update keeps the buttons off while it asks GitHub)
                await OfferByHand(failed);
                busy = was;
            }
        }

        async void UpdateClicked()
        {
            if (busy)
                return;
            if (latest == null)
            {
                SetBusy(true);
                await CheckLatest(true);
                SetBusy(false);
                if (latest == null)
                    return;
            }
            // (Install: the mod isn't there yet, which UpdateAvailable leaves to this button; v1.1.33-1.1.35 said "up to date")
            if (Paths.InstalledVersion() != null && !UpdateAvailable())
            {
                Log("Everything is up to date.");
                SetBusy(true);
                await CheckLatest(true);
                SetBusy(false);
                return;
            }
            await UpdateAsync(false);
        }

        // what the launcher downloads by itself with Play, again: what couldn't be downloaded, or doesn't load
        async Task GetExtraContent()
        {
            var game = Game();
            const string title = "Extra content";
            if (!GameLocator.IsGame(game))
            {
                DarkBox.Show(this, Lang.T("Choose the game's folder first (the one with Bin\\cstrike-online.exe)."), title);
                return;
            }
            bool Ready() => LostContent.Ready(game) && NewContent.Ready(game) && (settings.Voice == "" || NewContent.HasVoice(game, settings.Voice)) && CommunityMaps.Ready(game);
            bool again = Ready();
            if (again && DarkBox.Show(this, Lang.T("All the extra content is here. Check its files, and download again the damaged ones?"), title,
                    MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes)
                return;
            if (!await Run(title, () =>
                {
                    LostContent.Ensure(game, Log, again);
                    NewContent.Ensure(game, settings.Voice, Log, again);
                    CommunityMaps.Ensure(game, Log, true);
                    try { StudioNexon.Get(Log); }
                    catch (Exception e) { Log("Nexon's Studio maps: not downloaded this time (" + e.Message + ")."); }
                }))
                return;
            if (Ready())
                DarkBox.Show(this, Lang.T("All the extra content is here. It's in the game from the next Play."), title, MessageBoxButtons.OK, MessageBoxIcon.Information);
            else
                await OfferByHand("Some of the extra content couldn't be downloaded; the launcher's log says why. The game works without it, and what did come is kept: try again later.");
        }

        // the Auto button and More: automatic updates on (the check and the install) or off (the install; More can also
        // turn the check off)
        void SetPlayData(bool on)
        {
            if (on && !settings.PlayDataConsent)
            {
                if (DarkBox.Show(this, PlayData.ConsentText, "Share my play data", MessageBoxButtons.YesNo, MessageBoxIcon.Question,
                        new[] { "I agree", "No" }) != DialogResult.Yes)
                {
                    Log("Play data: not turned on (no consent).");
                    return;
                }
                settings.PlayDataConsent = true;
            }
            if (on)
                AskPlayDataOthers();
            settings.PlayDataOn = on;
            settings.Save();
            Log(on ? "Play data: on from the next Play. After each session you're asked whether to share it." :
                     "Play data: off from the next Play. Recordings already made stay in the play data folder (More).");
        }

        // whether the other people of the rooms hosted here are recorded too: asked once, before the next Play to who agreed long ago
        void AskPlayDataOthers()
        {
            if (settings.PlayDataOthersAsked)
                return;
            settings.PlayDataOthers = DarkBox.Show(this, PlayData.OthersText, "Share my play data", MessageBoxButtons.YesNo, MessageBoxIcon.Question,
                new[] { "Record them too", "Only me" }) == DialogResult.Yes;
            settings.PlayDataOthersAsked = true;
            settings.Save();
        }

        void SetPlayDataOthers(bool on)
        {
            if (on)
            {
                settings.PlayDataOthersAsked = false;
                AskPlayDataOthers();
            }
            else
                settings.PlayDataOthers = false;
            settings.Save();
            Log(settings.PlayDataOthers ? "Play data: the people in the rooms you host are recorded too, from the next Play. They're told in the match." :
                                          "Play data: only your own play is recorded, from the next Play.");
        }

        void SetAutoUpdates(bool on)
        {
            settings.AutoUpdate = on;
            if (on)
                settings.AutoCheckUpdates = true;
            settings.Save();
            RefreshAutoButton();
            Log(on ? "Automatic updates on: the launcher checks GitHub on start and every hour and installs a new version by itself." :
                     "Automatic updates off: a new version is shown, and Update installs it.");
            if (on)
                _ = AutoUpdateTick();
        }

        void RefreshAutoButton()
        {
            updateButton.SegmentOn = settings.AutoCheckUpdates && settings.AutoUpdate;
            updateButton.Invalidate();
        }

        // an installed mod or launcher older than the latest release (a mod not installed yet is Install, not an update)
        bool UpdateAvailable()
        {
            var installed = Paths.InstalledVersion();
            return latest?.Version != null && installed != null && (latest.Version > installed || latest.LauncherNewer);
        }

        // every hour (and when More turns it on): asks GitHub, then installs a new release by itself when allowed
        async Task AutoUpdateTick()
        {
            if (!settings.AutoCheckUpdates || busy || Runner.GameRunning())
                return;
            await CheckLatest(false);
            if (settings.AutoUpdate && UpdateAvailable() && !busy)
                await UpdateAsync(true);
        }

        // automatic: no questions; skipped (and logged) while the game, the server or the bridge runs or in a Git checkout.
        // True when the launcher closes itself for its new version.
        async Task<bool> UpdateAsync(bool automatic)
        {
            var installed = Paths.InstalledVersion();
            bool modOld = installed == null || latest.Version > installed, launcherOld = latest.LauncherNewer;
            if (Paths.IsDevCheckout)
            {
                if (automatic)
                    Log("Automatic update skipped: this launcher sits in a Git checkout of the project.");
                else
                    DarkBox.Show(this, "This launcher sits in a Git checkout of the project: updating would overwrite the sources. Copy it to its own folder.", Text);
                return false;
            }
            if (automatic)
            {
                if (Runner.OursRunning().Length > 0)
                {
                    Log($"{latest.Tag} is out: it installs by itself once the game is closed (or press Update).");
                    return false;
                }
                Log($"Installing {latest.Tag} automatically (More turns automatic updates off)...");
            }
            else if (!CloseRunning("Updating"))
                return false;
            var token = GitHub.FindToken(settings, out _);
            string newLauncher = null;
            var ok = await Run("Update", () =>
            {
                if (modOld)
                    DownloadMod(token);
                if (launcherOld)
                {
                    var exe = latest.Find(n => n.EndsWith(".exe", StringComparison.OrdinalIgnoreCase));
                    if (exe != null)
                    {
                        newLauncher = Application.ExecutablePath + ".new";
                        Log("Downloading the new launcher...");
                        GitHub.Download(exe, token, newLauncher, Log).GetAwaiter().GetResult();
                        var says = ByHand.CheckLauncher(newLauncher);
                        if (says <= new Version(Paths.LauncherVersion.ToString(3)))
                        {
                            Log($"{latest.Tag}'s launcher says it's v{says.ToString(3)}, no newer than this one: this one stays.");
                            ReleaseInfo.NotNewer = latest.Tag;
                            File.Delete(newLauncher);
                            newLauncher = null;
                        }
                    }
                }
            }, true);
            if (ok && newLauncher != null && File.Exists(newLauncher))
                return SwapLauncher(newLauncher);
            if (ok)
            {
                Log($"Updated to {latest.Tag}.");
                await FinishPatching();
            }
            // (automatic: Play asks about the pictures before the game starts, nothing pops up on its own)
            if (ok && !automatic && await CheckRemoved())
            {
                await OfferPictures(false); // the new launcher asks before its first Play instead
                await OfferPicturesRefresh(false);
            }
            return false;
        }

        // the game was patched by an older release: what the new one adds goes in now. (It waited for the next Play, "partly patched" in
        // yellow meanwhile, and the button beside it took the whole patch out instead of finishing it, #368.) A game the player
        // unpatched stays so: that one is found as the original, not as partly patched. No version noted (""): a launcher from
        // before 2.3.1 patched it.
        async Task FinishPatching()
        {
            var version = Paths.InstalledVersion()?.ToString(3);
            if (busy || version == null || settings.PatchedWith == version || Paths.IsDevCheckout ||
                !GameLocator.IsGame(settings.GamePath) || Runner.OursRunning().Length > 0)
                return;
            Patcher.GameState st;
            try { st = Patcher.Check(settings.GamePath); }
            catch { return; }
            if (st == Patcher.GameState.Outdated || st == Patcher.GameState.Partly)
                await Run("Patching", PatchGame);
        }

        void PatchGame()
        {
            Patcher.Apply(Game(), Log);
            var version = Paths.InstalledVersion()?.ToString(3) ?? "";
            if (settings.PatchedWith == version)
                return;
            settings.PatchedWith = version;
            settings.Save();
        }

        // the latest release's mod package, downloaded and installed over the mod (the player's own files are kept)
        void DownloadMod(string token)
        {
            // CSNZ-Revived-<version>.zip; up to v1.1.30 the project was "Offline Revived", and releases still carry a
            // copy under that name for older launchers
            var zip = latest.Find(n => n.StartsWith("CSNZ-Revived-", StringComparison.OrdinalIgnoreCase) && n.EndsWith(".zip", StringComparison.OrdinalIgnoreCase))
                      ?? latest.Find(n => n.StartsWith("CSNZ-Offline-Revived-", StringComparison.OrdinalIgnoreCase) && n.EndsWith(".zip", StringComparison.OrdinalIgnoreCase));
            if (zip == null)
                throw new Exception("The release has no mod package (.zip).");
            var tmp = Path.Combine(Path.GetTempPath(), zip.Name);
            Log($"Downloading {zip.Name}" + (zip.Size > 0 ? $" ({zip.Size / 1048576} MB)..." : "..."));
            GitHub.Download(zip, token, tmp, Log).GetAwaiter().GetResult();
            Log("Installing...");
            Installer.InstallZip(tmp, Log);
            File.Delete(tmp);
            Log($"Mod installed: {latest.Tag}.");
        }

        // More > Verify the mod's files (#161): the installed files against the release's list (Verify.cs); Repair takes the
        // missing and changed ones out of the release's zip again
        async Task VerifyMod()
        {
            if (busy)
                return;
            ModVerifier.Result r = null;
            Log("Verifying the mod's files...");
            if (!await Run("Verify", () => r = ModVerifier.Check(Log)))
                return;
            if (r == null)
            {
                Log("This install has no list of the mod's files (releases have one from v1.1.79). Update the mod first.");
                return;
            }
            if (r.Count == 0)
            {
                Log($"The mod's files are all right ({r.Checked} checked).");
                return;
            }
            Log($"{r.Missing.Count} files missing and {r.Changed.Count} changed out of {r.Checked}:");
            foreach (var n in r.Missing.Take(40))
                Log("   missing: " + n);
            foreach (var n in r.Changed.Take(40))
                Log("   changed: " + n);
            if (r.Count > 80)
                Log($"   ... and {r.Count - 80} more.");
            if (latest == null)
                await CheckLatest(false);
            var installed = Paths.InstalledVersion();
            if (latest?.Version == null || installed == null || latest.Version != installed)
            {
                Log(latest?.Version != null && installed != null && latest.Version > installed
                    ? $"{latest.Tag} is out: Update installs all of the mod's files again."
                    : "The release of this version can't be found on GitHub to repair them.");
                return;
            }
            if (DarkBox.Show(this, $"{r.Missing.Count} of the mod's files are missing and {r.Changed.Count} are changed (the list is in the log).\n\n" +
                                   "Repair downloads the mod's package again and puts back only those files. Your accounts, settings and progress stay.",
                             Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question, new[] { "Repair", "Not now" }) != DialogResult.Yes)
                return;
            if (!CloseRunning("Repairing the mod"))
                return;
            var token = GitHub.FindToken(settings, out _);
            var broken = r.Broken.ToList();
            await Run("Repair", () =>
            {
                var zip = latest.Find(n => n.StartsWith("CSNZ-Revived-", StringComparison.OrdinalIgnoreCase) && n.EndsWith(".zip", StringComparison.OrdinalIgnoreCase));
                if (zip == null)
                    throw new Exception("The release has no mod package (.zip).");
                var tmp = Path.Combine(Path.GetTempPath(), zip.Name);
                Log($"Downloading {zip.Name} ({zip.Size / 1048576} MB)...");
                GitHub.Download(zip, token, tmp, Log).GetAwaiter().GetResult();
                ModVerifier.Restore(tmp, broken, Log);
                File.Delete(tmp);
                var again = ModVerifier.Check(Log);
                Log(again != null && again.Count == 0 ? "The mod's files are all right now." : $"Still wrong after the repair: {again?.Count} files (an antivirus?).");
            });
        }

        // ------------------------------------------------------------ antivirus
        // The explanation (first start, More), or, when an antivirus took some of the mod's programs away, the same
        // window with them listed and a "Download the mod again". True when nothing is missing (any more).
        async Task<bool> CheckRemoved() => await CheckRemovedMod() && await CheckRemovedGame();

        // the same with the game's own files that the mod changes: back from the launcher's copies
        async Task<bool> CheckRemovedGame()
        {
            var game = settings.GamePath;
            if (!GameLocator.IsGame(game) || Runner.GameRunning())
                return true;
            var gone = Patcher.Gone(game);
            if (gone.Count == 0)
                return true;
            Log("Missing from the game (an antivirus removed them?): " + string.Join(", ", gone));
            DialogResult answer;
            using (var f = new AntivirusForm(gone.Select(g => "Bin\\" + g).ToArray(), game, gone.All(Patcher.HasCopy), true))
                answer = f.ShowDialog(this);
            if (answer != DialogResult.Retry)
                return false;
            if (!await Run("Putting the game's files back", () => { Patcher.PutBack(game, gone, Log); System.Threading.Thread.Sleep(1500); }))
                return false;
            gone = Patcher.Gone(game);
            if (gone.Count == 0)
                return true;
            Log("Still missing after putting them back: " + string.Join(", ", gone));
            DarkBox.Show(this, Lang.T("The antivirus removed them again. Add the game's Bin folder as an exception in your antivirus (the window before shows it), then press Play."),
                         Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
            return false;
        }

        async Task<bool> CheckRemovedMod()
        {
            var missing = Antivirus.Missing();
            if (missing.Length == 0)
                return true;
            Log("Missing from the mod (an antivirus removed them?): " + string.Join(", ", missing));
            var installed = Paths.InstalledVersion();
            bool offer = latest?.Version != null && installed != null && latest.Version >= installed;
            DialogResult answer;
            using (var f = new AntivirusForm(missing, settings.GamePath, offer))
                answer = f.ShowDialog(this);
            if (answer != DialogResult.Retry || !CloseRunning("Downloading the mod again"))
                return false;
            var token = GitHub.FindToken(settings, out _);
            if (!await Run("Download", () => DownloadMod(token), true))
                return false;
            missing = Antivirus.Missing();
            if (missing.Length == 0)
                return true;
            Log("Still missing after downloading them again: " + string.Join(", ", missing));
            DarkBox.Show(this, "The antivirus removed them again:\n   " + string.Join("\n   ", missing) +
                               "\n\nAdd the mod's folder as an exception in your antivirus (the window before shows it), then download them again.",
                         Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
            return false;
        }

        void ShowAntivirusInfo()
        {
            using (var f = new AntivirusForm(null, settings.GamePath, false))
                f.ShowDialog(this);
            settings.AntivirusInfoShown = true;
            settings.Save();
        }

        // The running exe can't be overwritten, but it can be renamed: it becomes .old (deleted by the new launcher when it
        // starts), the new one takes its name and is started. No script and no hidden console.
        bool SwapLauncher(string newExe)
        {
            var exe = Application.ExecutablePath;
            var old = exe + ".old";
            try
            {
                if (File.Exists(old))
                    File.Delete(old);
                File.Move(exe, old);
                try { File.Move(newExe, exe); }
                catch { File.Move(old, exe); throw; }
            }
            catch (Exception ex)
            {
                Log("The new launcher couldn't replace this one (" + ex.Message + "): it's in " + newExe);
                DarkBox.Show(this, "The mod is updated, but the new launcher couldn't replace this one (" + ex.Message + ").\n\n" +
                                   "It was downloaded to:\n" + newExe + "\n\nClose this launcher and rename it to " + Path.GetFileName(exe) + ".", Text);
                return false;
            }
            if (!Windows.Close()) // (a mod being edited)
            {
                Log("The new version is ready: it starts the next time the launcher is opened.");
                busy = false;
                return true;
            }
            Log("Restarting the launcher with its new version...");
            // the desktop shortcut's --play carries over, so the new launcher goes on into the game
            Process.Start(new ProcessStartInfo(exe, autoPlay ? "--play" : "") { WorkingDirectory = Paths.Root, UseShellExecute = false });
            busy = false;
            Close();
            return true;
        }

        // ------------------------------------------------------------ play
        async void PlayClicked() => await PlayAsync();

        // a room's mods asked for in the game (SessionMods.cs): it starts again with them
        async Task<bool> PlayAsync()
        {
            if (Runner.SeveralGames(settings.LaunchArgs) && Runner.GameRunning() && Runner.Listening(Runner.ServerPort))
            {
                PlayAnother();
                return false;
            }
            if (busy)
                return false;
            SessionMods.Clear();
            bool played = await PlayOnce();
            while (played && SessionMods.Again)
            {
                SessionMods.Again = false;
                played = await PlayOnce();
            }
            SessionMods.Clear();
            return played;
        }

        // -nomutex in the launch options and a game already open: one more, on the server that's running (each with its own
        // character). Nothing else is touched: the game's files are in use. The server closes with the last game.
        void PlayAnother()
        {
            try
            {
                Log("Opening another game (-nomutex): choose a different character in it.");
                Runner.StartGame(settings.GamePath, Log, settings.GameLanguage, settings.LaunchArgs, settings.PluginsOn && Plugins.Present ? " -amxx" : "");
                if (GameConsole.Wanted(settings.LaunchArgs))
                    GameConsole.Show(this, settings.GamePath);
            }
            catch (Exception ex)
            {
                Log(ex.Message);
                DarkBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
        }

        async Task<bool> PlayOnce()
        {
            if (busy)
                return false;
            ShowNews(false); // the log shows what Play does
            if (Paths.InstalledVersion() == null || !File.Exists(Paths.PatchList))
            {
                DarkBox.Show(this, "The mod isn't installed yet: press Install first.", Text);
                return false;
            }
            if (Runner.GameRunning())
            {
                DarkBox.Show(this, "The game is already open.", Text);
                return false;
            }
            if (!GameLocator.IsGame(settings.GamePath))
            {
                GetGame();
                return false;
            }
            if (!await CheckRemoved())
                return false;
            var game = settings.GamePath;

            // under Wine/Proton the prefix's hosts file isn't read: nothing to ask (Wine.cs)
            if (Wine.Running)
                Log("Wine/Proton (" + Wine.Describe() + "): the hosts file, administrator rights and Windows display scaling aren't used.");
            else if (!Hosts.HasBlock() && !settings.HostsSkipped)
            {
                var answer = DarkBox.Show(this,
                    "The game still points at Nexon's servers. The launcher adds a block to the Windows hosts file that sends those addresses to this PC (127.0.0.1); Windows will ask for administrator rights.\n\nAdd it now?",
                    Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question);
                if (answer != DialogResult.Yes || !await Run("hosts", () => { if (!Hosts.Run("add", Log) && !Hosts.Refused) throw new Exception("The hosts block wasn't added."); }))
                    return false;
                if (Hosts.Refused)
                {
                    if (DarkBox.Show(this, "Windows didn't let the launcher write the hosts file, not even with administrator rights. An antivirus that protects that file, or the file's own permissions, is the usual reason.\n\nThe game can be played without it: the mod's patches already send the game to this PC, and the block only keeps it from calling Nexon's other addresses (statistics and the like).\n\nPlay without it from now on?", Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes)
                        return false;
                    settings.HostsSkipped = true;
                    settings.Save();
                    Log("The game starts without the hosts block. More > Add the hosts block tries again.");
                }
            }
            await OfferPictures(true);
            await OfferPicturesRefresh(true);
            // what Nexon made after this version, and the voices chosen (downloaded with the window still there, which says how it goes)
            if (NewContent.Missing(game, settings.Voice))
            {
                Log("Getting what Nexon made after this version, only this once. The game starts when it's done; if you close the launcher, the next Play goes on from there.");
                await Run("Nexon's last updates", () => NewContent.Ensure(game, settings.Voice, Log));
            }
            else if (!NewContent.Ready(game))
                Log("Nexon's last updates couldn't be downloaded a while ago: the game starts without them. The launcher tries again in an hour, or now with More > Download the extra content again.");
            if (CommunityMaps.Missing(game))
                await Run("Community maps", () => CommunityMaps.Ensure(game, Log));
            if (!Assets.Present)
                Log("Note: the shop and profile pictures aren't exported yet (the Store assets button). The game works without them.");

            ModPlugins.AskAll(this, game, settings, Log); // (a mod put there by hand, or updated by itself, with plugins)

            // the music fades out while the game starts (the window minimizes; the fade keeps running)
            music.FadeOut();
            Process server = null, bridge = null;
            bool crashed = false;
            string driver = null; // the graphics driver, if the crash was inside it
            string vfxMap = null; // and the map, if it was drawn with VFX (Vfx.cs)
            string fatal = null; // the engine's own error, if it stopped with one
            bool online = settings.OnlinePlay, lan = settings.LanPlay, verbose = settings.DetailedLogs;
            // where the Logs button's "last session" starts
            var playStart = DateTime.Now;
            Log($"{LogBundle.PlayMark} {DateTime.Now:yyyy-MM-dd HH:mm:ss}: mod v{Paths.InstalledVersion()?.ToString(3)}, online play {(online ? "on" : "off")}, LAN play {(lan ? "on" : "off")}, detailed logs {(verbose ? "on" : "off")} ===");
            WindowState = FormWindowState.Minimized;
            bool played = await Run("Play", () =>
            {
                Certificates.Ensure(Log);
                PatchGame();
                SteamApi.UseEmulatorIfNotSteam(game, Log); // the archive.org copy: starts without the game on the Steam account
                // online play off, or Steam closed: the game plays without Steam (the bridge then uses LAN and/or the online lobby)
                bool steamOpen = Runner.SteamOpen();
                if (online && !steamOpen)
                    Log((Wine.Running ? "Wine/Proton: Steam isn't used yet" : "Steam isn't open") +
                        ": the game starts without Steam, and online play goes through the online lobby" + (lan ? " and LAN." : "."));
                bool ownGame = !(online && steamOpen) || SteamApi.AccountHasGame(game, Log);
                SteamApi.ForPlayMode(game, online && steamOpen && ownGame, Log, ownGame);
                Display.Write(game, settings, Log);        // field of view and frame rate for botassist
                if (settings.PlayDataOn && settings.PlayDataConsent)
                    AskPlayDataOthers();                   // (once)
                PlayData.Write(game, settings, Log);       // the player's play recorded only when he agreed
                Display.DpiAware(game, Log);               // Windows display scaling over 100% doesn't zoom the game in
                if (verbose)
                    Log("Game state after patching: " + Patcher.Check(game) + ", Steam build " + GameLocator.BuildId(game) + ", hosts block " + (Hosts.HasBlock() ? "yes" : "no"));
                if (Runner.Listening(Runner.ServerPort) && Runner.ServerRunning() && !Runner.ServerAnswers())
                {
                    Log("A local server from before is still open but doesn't answer: closing it and starting a new one.");
                    Runner.CloseServers(Log);
                }
                Mods.ShareOwn = settings.ShareOwnMods && (online || lan);
                NewContent.Tell(game, settings.Voice, Log); // Nexon's last updates and the chosen voices
                Mods.Pack(game, Log);                      // the player's mods (<game>\\Mods) for the game and the server
                if (Runner.Listening(Runner.ServerPort))
                    Log("A local server is already running: using it" + (verbose ? " (its detailed logs depend on how it was started)." : "."));
                else
                    server = Runner.StartServer(Log, verbose, game);
                Translations.Give(settings.Translation, settings.TranslationRecord, Log); // (the server reads it when asked)
                StudioSamples.MakeInBackground(game, Log); // (once: the game's classic maps as samples for new Studio maps)
                StudioNexon.GetInBackground(Log);          // (once: Nexon's own Studio maps, from archive.org)
                if (online || lan)
                    bridge = Runner.StartBridge(game, Log, online, lan, settings.LanPeers, verbose);
                try
                {
                    var withPlugins = Plugins.Prepare(game, settings.PluginsOn, Log);
                    ModPlugins.Give(game, settings, Log);
                    Runner.StartGame(game, Log, settings.GameLanguage, settings.LaunchArgs, withPlugins);
                    if (GameConsole.Wanted(settings.LaunchArgs))
                        BeginInvoke((Action)(() => GameConsole.Show(this, game))); // (GameConsole.cs)
                    Runner.WaitForGame(() => SessionMods.Look(game, Log));
                    fatal = SessionMods.Again ? null : ReportForm.FatalError(game, playStart);
                    crashed = !SessionMods.Again && (fatal != null || ReportForm.GameCrashed(game));
                    if (fatal != null)
                        Log("The game stopped with an error: " + fatal);
                    else Log(crashed ? "The game closed unexpectedly (its log doesn't say it closed): a crash." : "The game was closed.");
                    if (crashed)
                        Log("Windows says: " + (Runner.WindowsCrash(playStart) ?? "nothing about it") + "; the game's exit code: " + (Runner.ExitCode is int code ? "0x" + code.ToString("X8") : "unknown") + ".");
                    if (crashed)
                    {
                        driver = Graphics3D.CrashedDriver(game, playStart);
                        vfxMap = driver != null ? Vfx.MapOfCrash(game, playStart) : null;
                        var restart = Graphics3D.Restarted(playStart);
                        Log("Graphics: " + (Graphics3D.Cards() ?? "unknown") + "; the crash was " + (driver != null ? "inside its driver (" + driver + ")" + (vfxMap != null ? ", with VFX on " + vfxMap : "") : "not inside the driver") +
                            "; Windows " + (restart is DateTime rt ? "restarted the driver at " + rt.ToString("HH:mm:ss") : "didn't restart the driver") +
                            (Graphics3D.Hang(playStart) is string hang ? "; the graphics card stopped answering (" + hang + ")" : "") + ".");
                    }
                    Leftovers.CloseAfterGame(game, Log); // (a helper left over keeps Steam showing the game as running)
                }
                finally
                {
                    if (bridge != null && !bridge.HasExited)
                        Runner.WaitForGuests(Log);
                    Runner.StopBridge(bridge, Log);
                    if (server != null && !server.HasExited)
                    {
                        System.Threading.Thread.Sleep(5000); // the server saves the account after the client leaves
                        try { server.Kill(); } catch { }
                        Log("Local server stopped.");
                    }
                }
            });
            if (SessionMods.Again)
                return played;
            WindowState = FormWindowState.Normal;
            Activate();
            if (!crashed)
                AutoRotateDatabases();
            if (settings.PlayDataOn && settings.PlayDataConsent)
                PlayData.OfferShare(this, game, playStart.AddMinutes(-1), Log);
            // a crash: offered as a problem report on GitHub, with the logs ready
            if (crashed)
            {
                BuildLogs();
                if (vfxMap != null && Vfx.On) // (Vfx.cs: AMD's driver can't always compile them, #339)
                {
                    bool off = DarkBox.Show(this, Lang.F("The game closed inside the graphics driver, on a map drawn with VFX (the game's advanced light and shadows): {0}. With some drivers every match on the maps that have them ends like this, and the other maps work.\n\nWould you like to turn VFX off? Nothing else changes, and you can turn them on again in the game: Options > Video > VFX.", vfxMap),
                        "Turn VFX off?", MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes;
                    if (off)
                        Vfx.TurnOff();
                    Log(off ? "VFX turned off." : "VFX left on.");
                }
                using (var f = new ReportForm(game, true, fatal, driver, settings.FpsUncapped))
                    f.ShowDialog(this);
            }
            return played;
        }

        // The game, the local server or the Steam bridge still running (the last two have no window, so a left-over
        // one is invisible): name them and offer to close them. True when nothing of ours runs any more.
        bool CloseRunning(string what)
        {
            var running = Runner.OursRunning();
            if (running.Length == 0)
                return true;
            var names = string.Join("\n", running.Select(p => $"   {p.ProcessName}.exe   (PID {p.Id})"));
            if (DarkBox.Show(this, $"{what} needs the game, the local server and the Steam bridge closed. These are still running (the server and the bridge have no window):\n\n{names}\n\nWould you like to close them now?",
                    "Close the processes?", MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes)
                return false;
            Runner.CloseOurs(Log);
            if (Runner.OursRunning().Length == 0)
                return true;
            DarkBox.Show(this, "Some of them couldn't be closed. Close them from the Task Manager (Ctrl+Shift+Esc), then try again.", Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
            return false;
        }

        // Server plugins (Plugins.cs): the first time they're turned on it says what they are
        void TogglePlugins()
        {
            if (!settings.PluginsOn && DarkBox.Show(this, "AMX Mod X runs plugins in the rooms you create: the players who join don't need anything.\n\nIt's new and it can make a match less stable. Only use plugins made for this version of the game: the ones from Counter-Strike 1.6 sites can close it. A plugin is a program, so only add the ones you trust.\n\nTurn it on?",
                    "Server plugins", MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes)
                return;
            settings.PluginsOn = !settings.PluginsOn;
            settings.Save();
            Log(settings.PluginsOn ? "Server plugins: on, from the next Play." : "Server plugins: off, from the next Play.");
        }

        void CompilePlugin()
        {
            var game = settings.GamePath;
            if (!GameLocator.IsGame(game) || !Plugins.Present)
                return;
            const string title = "Compile a plugin";
            try
            {
                Plugins.Prepare(game, false, Log);
                using (var pick = new OpenFileDialog { Title = Lang.T(title), Filter = "AMX Mod X (*.sma)|*.sma", InitialDirectory = Plugins.SourceFolder(game) })
                {
                    if (pick.ShowDialog(this) != DialogResult.OK)
                        return;
                    var name = Path.GetFileNameWithoutExtension(pick.FileName);
                    bool done = Plugins.Compile(game, pick.FileName, Log, out var says);
                    if (says.Length > 1500)
                        says = says.Substring(0, 1500) + "...";
                    if (!done)
                    {
                        DarkBox.Show(this, Lang.T("It couldn't be compiled. What the compiler says, with the line's number in brackets:") + "\n\n" + says, title, MessageBoxButtons.OK, MessageBoxIcon.Warning);
                        return;
                    }
                    var text = Lang.F("{0} is in the plugins folder.", name + ".amxx") + (says.Length > 0 ? "\n\n" + says : "") + "\n\n";
                    var mode = Plugins.ModeOf(game, name);
                    if (mode != null)
                        DarkBox.Show(this, text + Lang.F("It's the mode \"{0}\" of the \"Other\" section: it runs from its next match.", mode), title);
                    else if (Plugins.InEveryMatch(game, name))
                        DarkBox.Show(this, text + Lang.T("It's in plugins.ini already: it runs from the next match, if Server plugins is on."), title);
                    else if (DarkBox.Show(this, text + Lang.T("Should it run in every match you host? It's added to configs\\plugins.ini. If it's a mode for the \"Other\" section, say no: it needs a line in a file called configs\\modes-<any name>.txt."),
                                          title, MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes)
                    {
                        Plugins.AddToEveryMatch(game, name);
                        if (!settings.PluginsOn)
                            TogglePlugins();
                    }
                }
            }
            catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException || ex is System.ComponentModel.Win32Exception)
            {
                Log(ex.Message);
                DarkBox.Show(this, ex.Message, title, MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
        }

        // Patch the game / Unpatch it back to Steam's files
        async void PatchClicked()
        {
            if (busy)
                return;
            if (!CloseRunning("Patching"))
                return;
            var st = RefreshGameState();
            if (st == Patcher.GameState.Original || st == Patcher.GameState.Outdated || st == Patcher.GameState.Partly)
            {
                await Run("Patching", PatchGame);
                return;
            }
            if (DarkBox.Show(this, "Unpatch the game: put back Steam's original files and take the mod's files out of Bin?\n\n" +
                    "Your mod settings are kept for the next time you patch (or press Play). The hosts block stays: remove it from More if you want to play online.",
                    Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes)
                return;
            bool complete = true;
            settings.PatchedWith = "";
            settings.Save();
            if (await Run("Unpatch", () => complete = Patcher.Restore(Game(), Log)) && !complete &&
                DarkBox.Show(this, "Some patched files had no backup. Let Steam verify the game's files to download them again?",
                    Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes)
                OpenSteam(GameLocator.VerifyCommand);
        }
    }

    static class Program
    {
        // Opened from the browser's download bar, the launcher runs from a new temporary copy each time (Chrome/Edge:
        // Downloads\scoped_dir..., else %TEMP%): the mod got installed there and every start asked to install it again.
        // It offers a folder of its own (Documents\CSNZ Revived by default), copies itself there and starts that copy.
        static bool MoveOutOfTemporaryFolder()
        {
            var root = Paths.Root;
            var temp = Path.GetFullPath(Path.GetTempPath()).TrimEnd('\\');
            bool temporary = Path.GetFileName(root).StartsWith("scoped_dir", StringComparison.OrdinalIgnoreCase) ||
                             root.StartsWith(temp, StringComparison.OrdinalIgnoreCase);
            if (!temporary)
                return false;
            var target = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "CSNZ Revived");
            var answer = DarkBox.Show(
                "The launcher was opened from a temporary folder (the browser's downloads bar):\n" + root + "\n\n" +
                "Everything it installs there is lost, and next time it asks to install again.\n\n" +
                "Yes: move it to " + target + " and open it from there (a desktop shortcut is made too).\n" +
                "No: choose another folder.\nCancel: keep running from here.",
                "Counter-Strike Nexon: Revived", MessageBoxButtons.YesNoCancel, MessageBoxIcon.Warning);
            if (answer == DialogResult.Cancel)
                return false;
            if (answer == DialogResult.No)
            {
                using (var d = new FolderBrowserDialog { Description = "An empty folder for the launcher (the mod is installed next to it)", ShowNewFolderButton = true })
                {
                    if (d.ShowDialog() != DialogResult.OK)
                        return false;
                    target = d.SelectedPath;
                }
            }
            try
            {
                Directory.CreateDirectory(target);
                var exe = Path.Combine(target, "CSNZ-Revived-Launcher.exe");
                File.Copy(Application.ExecutablePath, exe, true);
                foreach (var keep in new[] { "launcher.json" })
                    if (File.Exists(Path.Combine(root, keep)) && !File.Exists(Path.Combine(target, keep)))
                        File.Copy(Path.Combine(root, keep), Path.Combine(target, keep));
                try
                {
                    var desktop = Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
                    var shell = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
                    dynamic sc = shell.GetType().InvokeMember("CreateShortcut", System.Reflection.BindingFlags.InvokeMethod, null, shell,
                        new object[] { Path.Combine(desktop, "Counter-Strike Nexon Revived Launcher.lnk") });
                    sc.TargetPath = exe;
                    sc.WorkingDirectory = target;
                    sc.IconLocation = exe + ",0";
                    sc.Save();
                }
                catch { }
                Process.Start(new ProcessStartInfo(exe) { WorkingDirectory = target });
                return true;
            }
            catch (Exception ex)
            {
                DarkBox.Show("Couldn't move the launcher: " + ex.Message, "Counter-Strike Nexon: Revived");
                return false;
            }
        }

        // The launcher's name until v1.1.30. Its own updates keep the name the .exe has, so players who started with an old
        // launcher still had it under that name: it moves to the current one (the newer copy wins when both are there),
        // the desktop shortcuts that opened it open the new one, and it starts again from there. True: this one ends.
        internal const string OldExeName = "CSNZ-Offline-Revived-Launcher.exe", ExeName = "CSNZ-Revived-Launcher.exe";
        static bool MoveToCurrentName(string[] args)
        {
            var exe = Application.ExecutablePath;
            if (!Path.GetFileName(exe).Equals(OldExeName, StringComparison.OrdinalIgnoreCase))
                return false;
            var dir = Path.GetDirectoryName(exe);
            var target = Path.Combine(dir, ExeName);
            try
            {
                Version VersionOf(string f)
                {
                    try { return Version.Parse(FileVersionInfo.GetVersionInfo(f).FileVersion ?? "0.0"); }
                    catch { return new Version(0, 0); }
                }
                if (File.Exists(target) && VersionOf(target) >= VersionOf(exe))
                {
                    // the current name has this version or a newer one: this copy goes (a running .exe can be renamed;
                    // Startup deletes it)
                    if (File.Exists(exe + ".old"))
                        File.Delete(exe + ".old");
                    File.Move(exe, exe + ".old");
                }
                else
                {
                    if (File.Exists(target))
                    {
                        if (File.Exists(target + ".old"))
                            File.Delete(target + ".old");
                        File.Move(target, target + ".old");
                    }
                    File.Move(exe, target);
                }
            }
            catch
            {
                return false; // it goes on under the old name
            }
            RetargetShortcuts(exe, target);
            var line = string.Join(" ", args.Select(a => "\"" + a.Replace("\"", "") + "\""));
            Process.Start(new ProcessStartInfo(target, line) { WorkingDirectory = dir, UseShellExecute = false });
            return true;
        }

        // the desktop shortcuts (the current one and the old name's) that opened the old .exe open the new one
        internal static void RetargetShortcuts(string oldExe, string newExe)
        {
            try
            {
                var desktop = Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
                var shell = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
                foreach (var name in new[] { "Counter-Strike Nexon Revived.lnk", "Counter-Strike Nexon Offline Revived.lnk" })
                {
                    var link = Path.Combine(desktop, name);
                    if (!File.Exists(link))
                        continue;
                    dynamic sc = shell.GetType().InvokeMember("CreateShortcut", System.Reflection.BindingFlags.InvokeMethod, null, shell, new object[] { link });
                    if (!string.Equals((string)sc.TargetPath, oldExe, StringComparison.OrdinalIgnoreCase))
                        continue;
                    sc.TargetPath = newExe;
                    sc.IconLocation = newExe + ",0";
                    sc.Save();
                }
            }
            catch { }
        }

        [STAThread]
        static void Main(string[] args)
        {
            // the hosts block, run by the launcher itself with administrator rights (Hosts.Run starts it)
            if (args.Length == 2 && args[0] == "--hosts")
                Environment.Exit(Hosts.Edit(args[1]));
            // Windows Firewall rules for LAN play (Firewall.Run starts it)
            if (args.Length == 2 && args[0] == "--firewall")
                Environment.Exit(Firewall.Edit(args[1]));
            // the game's helpers left running after it, closed by the launcher itself with administrator rights
            // (Leftovers.CloseAfterGame starts it)
            if (args.Length == 2 && args[0] == "--close-leftovers")
                Environment.Exit(Leftovers.Close(args[1], null) == 0 ? 0 : 1);
            // the navigation mesh editor alone: --nav-editor <game folder> [key], its address in launcher-nav.txt
            if (args.Length > 1 && args[0] == "--nav-editor")
            {
                File.WriteAllText(Path.Combine(Paths.Root, "launcher-nav.txt"), NavEditor.Start(args[1], null, args.Length > 2 ? args[2] : null));
                System.Threading.Thread.Sleep(System.Threading.Timeout.Infinite);
            }
            // the mods alone: --mods <game folder> [file to install, or a 1.6 skin [name [replace]]], what it said in launcher-mods.txt
            if (args.Length > 1 && args[0] == "--mods")
            {
                var said = new System.Collections.Generic.List<string>();
                try
                {
                    if (args.Length > 2 && !args[2].EndsWith(Mods.StudioExt, StringComparison.OrdinalIgnoreCase) && Mods.IsSkin(args[2]))
                        Mods.ImportSkin(args[1], args[2], args.Length > 3 ? args[3] : Mods.SkinName(args[2]), said.Add, args.Length > 4 && args[4] == "replace" ? Mods.SkinAs.Replacement : args.Length > 4 && args[4] == "paint" ? Mods.SkinAs.Paint : Mods.SkinAs.New, args.Length > 5 ? args[5] : "inventory");
                    else if (args.Length > 2)
                        Mods.Install(args[1], args[2], said.Add);
                    Mods.Pack(args[1], said.Add);
                }
                catch (Exception e) { said.Add(e.ToString()); }
                File.WriteAllLines(Path.Combine(Paths.Root, "launcher-mods.txt"), said);
                return;
            }
            // the Studio sample maps alone: --studio-samples <game folder> <map>..., what it said in launcher-samples.txt
            if (args.Length > 2 && args[0] == "--studio-samples")
            {
                var said = new System.Collections.Generic.List<string>();
                try { StudioSamples.Make(args[1], new System.Collections.Generic.List<string>(args).GetRange(2, args.Length - 2), said.Add); }
                catch (Exception e) { said.Add(e.ToString()); }
                File.WriteAllLines(Path.Combine(Paths.Root, "launcher-samples.txt"), said);
                return;
            }
            // --compile <game folder> <plugin.sma>: what "Compile a plugin" does, in the console
            if (args.Length > 2 && args[0] == "--compile")
            {
                bool done = Plugins.Compile(args[1], args[2], Console.WriteLine, out var says);
                var name = Path.GetFileNameWithoutExtension(args[2]);
                Console.WriteLine(done ? "done; mode: " + (Plugins.ModeOf(args[1], name) ?? "-") + "; in every match: " + Plugins.InEveryMatch(args[1], name) : "not compiled");
                if (says.Length > 0)
                    Console.WriteLine(says);
                return;
            }
            if (args.Length > 0 && args[0] == "--check")
            {
                // a test without the window (written to launcher-check.txt): the game's folder, the patches' state and the latest release
                var lines = new System.Collections.Generic.List<string>();
                // --game <folder> tests on another copy of the game; --patch / --unpatch change it
                int gi = Array.IndexOf(args, "--game");
                var g = gi > 0 && gi + 1 < args.Length ? args[gi + 1] : GameLocator.Find();
                lines.Add("wine: " + (Wine.Describe() ?? "no") + ", Steam folder " + (GameLocator.SteamDir() ?? "not found") +
                    ", libraries " + string.Join("; ", GameLocator.Libraries()));
                lines.Add("game: " + (g ?? "not found"));
                lines.Add("installed: " + (Paths.InstalledVersion()?.ToString(3) ?? "nothing"));
                try
                {
                    if (g != null && File.Exists(Paths.PatchList))
                    {
                        lines.Add("patches: " + Patcher.Status(g) + ", game state " + Patcher.Check(g) + ", Steam build " + GameLocator.BuildId(g));
                        if (args.Contains("--patch"))
                        {
                            Patcher.Apply(g, l => lines.Add(l));
                            lines.Add("after patch: " + Patcher.Check(g));
                        }
                        if (args.Contains("--unpatch"))
                        {
                            lines.Add("restore complete: " + Patcher.Restore(g, l => lines.Add(l)));
                            lines.Add("after unpatch: " + Patcher.Check(g));
                        }
                    }
                }
                catch (Exception ex) { lines.Add("patches: " + ex.Message); }
                try
                {
                    var r = GitHub.Latest(GitHub.FindToken(Settings.Load(), out var src)).GetAwaiter().GetResult();
                    lines.Add($"latest: {r.Tag} ({string.Join(", ", r.Assets.Select(a => a.Name))}), token {src}");
                    if (args.Contains("--download"))
                    {
                        var zip = r.Find(n => n.EndsWith(".zip", StringComparison.OrdinalIgnoreCase));
                        var tmp = Path.Combine(Path.GetTempPath(), "csnz-check-" + zip.Name);
                        GitHub.Download(zip, GitHub.FindToken(Settings.Load(), out _), tmp, l => { }).GetAwaiter().GetResult();
                        lines.Add($"downloaded {zip.Name}: {new FileInfo(tmp).Length} bytes (release says {zip.Size})");
                        File.Delete(tmp);
                    }
                }
                catch (Exception ex) { lines.Add("latest: " + ex.Message); }
                if (args.Length > 1 && args[1] == "--install" && args.Length > 2)
                {
                    try
                    {
                        Installer.InstallZip(args[2], l => lines.Add(l));
                        Certificates.Ensure(l => lines.Add(l));
                    }
                    catch (Exception ex)
                    {
                        lines.Add("install failed: " + ex.Message);
                        Environment.ExitCode = 1;
                    }
                }
                if (args.Contains("--python"))
                    try
                    {
                        lines.Add("python found: " + Assets.HasPython());
                        var (v, url) = Assets.LatestPython();
                        lines.Add($"latest python installer: {v} {url}");
                    }
                    catch (Exception ex) { lines.Add("python: " + ex.Message); }
                if (args.Contains("--archive"))
                    try
                    {
                        // archive.org's answer about the game's zip, and whether its server resumes downloads (HEAD: nothing is downloaded)
                        var z = ArchiveGame.Info().GetAwaiter().GetResult();
                        lines.Add($"archive.org zip: {z.Name}, {z.Size} bytes, md5 {z.Md5}");
                        lines.Add("archive.org head: " + ArchiveGame.Head(z).GetAwaiter().GetResult());
                    }
                    catch (Exception ex) { lines.Add("archive.org: " + ex.Message); }
                int ht = Array.IndexOf(args, "--hosts-test");
                if (ht > 0 && ht + 1 < args.Length)
                {
                    // the hosts editing on a copy: add, add again (one block), remove
                    var f = args[ht + 1];
                    lines.Add("hosts add: " + Hosts.Edit("add", f) + ", blocks " + (File.ReadAllText(f).Split(new[] { "CSNZ offline mod (begin)" }, StringSplitOptions.None).Length - 1));
                    lines.Add("hosts add again: " + Hosts.Edit("add", f) + ", blocks " + (File.ReadAllText(f).Split(new[] { "CSNZ offline mod (begin)" }, StringSplitOptions.None).Length - 1));
                    File.Copy(f, f + ".added", true);
                    lines.Add("hosts remove: " + Hosts.Edit("remove", f) + ", blocks " + (File.ReadAllText(f).Split(new[] { "CSNZ offline mod (begin)" }, StringSplitOptions.None).Length - 1));
                }
                int sa = Array.IndexOf(args, "--steam-api");
                if (sa > 0)
                {
                    // --steam-api <dll>...: is each one Valve's; --bridge-dll <game>: which one the bridge would get
                    for (int i = sa + 1; i < args.Length && !args[i].StartsWith("--"); i++)
                        lines.Add($"steam api {args[i]}: Valve's {SteamApi.IsValves(args[i])}");
                }
                if (args.Contains("--goldberg"))
                {
                    // the Goldberg Steam Emulator's download from GitLab into mod\tools\goldberg
                    bool ok = SteamApi.EnsureEmulator(l => lines.Add(l));
                    lines.Add("goldberg: " + (ok ? "ready" : "failed") + ", " + SteamApi.Emulator + (File.Exists(SteamApi.Emulator) ? $" ({new FileInfo(SteamApi.Emulator).Length} bytes)" : " (missing)"));
                }
                int ue = Array.IndexOf(args, "--use-emulator");
                if (ue > 0 && ue + 1 < args.Length)
                {
                    // --use-emulator <game>: what Play does to a game that isn't a Steam library install
                    SteamApi.UseEmulatorIfNotSteam(args[ue + 1], l => lines.Add(l));
                    lines.Add("game's dll now: Valve's " + SteamApi.IsValves(SteamApi.InGame(args[ue + 1])) + ", kept copy Valve's " + SteamApi.IsValves(SteamApi.Kept));
                }
                int lc = Array.IndexOf(args, "--lost-content");
                if (lc > 0 && lc + 1 < args.Length)
                {
                    // --lost-content <game>: what patching does for the lost maps (download, check, build Data\lostcso.nar)
                    LostContent.Ensure(args[lc + 1], l => lines.Add(l));
                    var nar = LostContent.NarPath(args[lc + 1]);
                    lines.Add("lost content: " + (File.Exists(nar) ? new FileInfo(nar).Length + " bytes" : "missing"));
                }
                int nc = Array.IndexOf(args, "--new-content");
                if (nc > 0 && nc + 1 < args.Length)
                    // --new-content <game> [zh|ko]: what Play does for Nexon's last updates and the voices
                    NewContent.Ensure(args[nc + 1], nc + 2 < args.Length ? args[nc + 2] : "", l => lines.Add(DateTime.Now.ToString("HH:mm:ss ") + l));
                int cm = Array.IndexOf(args, "--community-maps");
                if (cm > 0 && cm + 1 < args.Length)
                    // --community-maps <game>: what Play does for the maps of the "Other" modes
                    CommunityMaps.Ensure(args[cm + 1], l => lines.Add(l), true);
                int pg = Array.IndexOf(args, "--put-back");
                if (pg > 0 && pg + 1 < args.Length)
                {
                    // --put-back <game>: the game's changed files that are gone, and back from the launcher's copies
                    var gone = Patcher.Gone(args[pg + 1]);
                    lines.Add("gone: " + string.Join(", ", gone.Select(g => g + (Patcher.HasCopy(g) ? "" : " (no copy)"))) + "; " + Patcher.Check(args[pg + 1]));
                    try { Patcher.Apply(args[pg + 1], l => lines.Add(l)); } catch (Exception ex) { lines.Add("patching said: " + ex.Message); }
                    Patcher.PutBack(args[pg + 1], gone.Where(Patcher.HasCopy), l => lines.Add(l));
                    lines.Add("gone now: " + string.Join(", ", Patcher.Gone(args[pg + 1])) + "; " + Patcher.Check(args[pg + 1]));
                }
                int ow = Array.IndexOf(args, "--account-has-game");
                if (ow > 0 && ow + 1 < args.Length)
                {
                    // --account-has-game <game> [play]: whether Steam's account can start it; play: the DLL that Play leaves in that game
                    bool has = SteamApi.AccountHasGame(args[ow + 1], l => lines.Add(l));
                    lines.Add("the account has the game: " + has);
                    if (ow + 2 < args.Length && args[ow + 2] == "play")
                    {
                        SteamApi.ForPlayMode(args[ow + 1], has, l => lines.Add(l), has);
                        lines.Add("game's dll now: Valve's " + SteamApi.IsValves(SteamApi.InGame(args[ow + 1])) + ", kept copy Valve's " + SteamApi.IsValves(SteamApi.Kept));
                    }
                }
                int bd = Array.IndexOf(args, "--bridge-dll");
                if (bd > 0 && bd + 1 < args.Length)
                    lines.Add("bridge dll: " + SteamApi.ForBridge(args[bd + 1], l => lines.Add(l)));
                if (args.Contains("--logs"))
                    try { lines.Add($"logs: {LogBundle.Build(Settings.Load()).Length} characters in {LogBundle.FilePath}"); }
                    catch (Exception ex) { lines.Add("logs: " + ex); }
                if (args.Contains("--clean-logs"))
                    try
                    {
                        // the Logs menu's "Clean up logs" without its question (on the --game folder when given)
                        var target = gi > 0 ? g : Settings.Load().GamePath;
                        var (deleted, dirsDeleted, bytes, failed) = LogCleaner.Clean(
                            LogCleaner.Files(target), LogCleaner.CrashReportDirs(target));
                        lines.Add($"clean-logs: deleted {deleted} files, {dirsDeleted} dirs, {bytes} bytes, failed: {(failed.Count == 0 ? "none" : string.Join(", ", failed))}");
                    }
                    catch (Exception ex) { lines.Add("clean-logs: " + ex); }
                File.WriteAllLines(Path.Combine(Paths.Root, "launcher-check.txt"), lines);
                return;
            }
            if (MoveToCurrentName(args))
                return;
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            // the launcher's language (--lang <code> for the previews below)
            int la = Array.IndexOf(args, "--lang");
            var kept = Settings.Load();
            Lang.Load(Lang.Pick(la >= 0 && la + 1 < args.Length ? args[la + 1] : kept.LauncherLanguage), kept.Translation);
            int pm = Array.IndexOf(args, "--preview-main");
            if (pm >= 0 && pm + 1 < args.Length)
            {
                // the main window drawn into a .png, off screen (a language's layout): nothing starts
                using (var f = new MainForm(false, true) { StartPosition = FormStartPosition.Manual, Location = new Point(-5000, -5000) })
                {
                    f.Show();
                    if (args.Contains("--more"))
                        f.more.Open(true); // the More panel open
                    if (args.Contains("--more-end"))
                        f.more.ScrollToEnd();
                    Application.DoEvents();
                    using (var bmp = new Bitmap(f.Width, f.Height))
                    {
                        f.DrawToBitmap(bmp, new Rectangle(Point.Empty, f.Size));
                        if (f.more.Visible) // (DrawToBitmap draws the children in the wrong order: the panel goes on top by itself)
                            f.more.DrawToBitmap(bmp, f.more.Bounds);
                        bmp.Save(args[pm + 1]);
                    }
                }
                return;
            }
            if (args.Length > 2 && args[0] == "--preview-mods")
            {
                // the Mods window of that game folder drawn into a .png, off screen, with its first mod chosen
                using (var f = new ModsForm(args[1], kept, s => { }) { StartPosition = FormStartPosition.Manual, Location = new Point(-5000, -5000) })
                {
                    f.Show();
                    Application.DoEvents();
                    using (var bmp = new Bitmap(f.Width, f.Height))
                    {
                        f.DrawToBitmap(bmp, new Rectangle(Point.Empty, f.Size));
                        bmp.Save(args[2]);
                    }
                }
                return;
            }
            int pd = Array.IndexOf(args, "--preview-dialog");
            if (pd >= 0)
            {
                // the close-the-processes question as a player sees it; with a .png after it, drawn into that file
                var text = "Updating needs the game, the local server and the Steam bridge closed. These are still running (the server and the bridge have no window):\n\n" +
                    "   CSNZ_Server.exe   (PID 37796)\n\nWould you like to close them now?";
                if (pd + 1 < args.Length)
                    DarkBox.Render(args[pd + 1], text, "Close the processes?", MessageBoxButtons.YesNo, MessageBoxIcon.Warning);
                else
                    DarkBox.Show(text, "Close the processes?", MessageBoxButtons.YesNo, MessageBoxIcon.Warning);
                return;
            }
            int pa = Array.IndexOf(args, "--preview-antivirus");
            if (pa >= 0)
            {
                // the antivirus window; "removed" after it: as when files were quarantined
                bool ofGame = args.Contains("game"), noCopy = args.Contains("nocopy");
                var missing = ofGame ? new[] { @"Bin\hw.dll", @"Bin\GameUI.dll" } : args.Contains("removed") ? new[] { "botassist.asi", "nartool.exe" } : null;
                var png = args.FirstOrDefault(a => a.EndsWith(".png", StringComparison.OrdinalIgnoreCase));
                using (var f = new AntivirusForm(missing, Settings.Load().GamePath, missing != null && !noCopy, ofGame) { StartPosition = FormStartPosition.CenterScreen, ShowInTaskbar = true })
                {
                    if (png == null)
                    {
                        f.ShowDialog();
                        return;
                    }
                    // with a .png: drawn into that file, off screen
                    f.StartPosition = FormStartPosition.Manual;
                    f.Location = new Point(-5000, -5000);
                    f.Show();
                    Application.DoEvents();
                    using (var bmp = new Bitmap(f.Width, f.Height))
                    {
                        f.DrawToBitmap(bmp, new Rectangle(Point.Empty, f.Size));
                        bmp.Save(png);
                    }
                }
                return;
            }
            if (args.Length > 2 && args[0] == "--preview-hud")
            {
                // the HUD window of that game folder into a picture, off screen: which HUD, and which of its parts is chosen
                using (var f = new HudForm(args[1], m => { }) { StartPosition = FormStartPosition.Manual, Location = new Point(-5000, -5000) })
                {
                    f.Show();
                    if (args.Length > 3)
                        f.Open(int.Parse(args[3]));
                    if (args.Length > 4)
                        f.See(int.Parse(args[4]));
                    Application.DoEvents();
                    using (var bmp = new Bitmap(f.Width, f.Height))
                    {
                        f.DrawToBitmap(bmp, new Rectangle(Point.Empty, f.Size));
                        bmp.Save(args[2]);
                    }
                }
                return;
            }
            if (args.Length > 2 && args[0] == "--preview-crosshair")
            {
                // the crosshair window of that game folder into a picture, off screen
                using (var f = new CrosshairForm(args[1], m => { }) { StartPosition = FormStartPosition.Manual, Location = new Point(-5000, -5000) })
                {
                    f.Show();
                    if (args.Length > 3) // which page, and the moment of the movement
                        f.Open(int.Parse(args[3]));
                    for (int i = 0; i < 400 && !f.GunReady; i++) // (the gun's model, from the game's files)
                    {
                        Application.DoEvents();
                        System.Threading.Thread.Sleep(50);
                    }
                    if (args.Length > 4)
                        f.Pass(double.Parse(args[4], System.Globalization.CultureInfo.InvariantCulture));
                    Application.DoEvents();
                    using (var bmp = new Bitmap(f.Width, f.Height))
                    {
                        f.DrawToBitmap(bmp, new Rectangle(Point.Empty, f.Size));
                        using (var gun = f.GunSeen)
                            if (gun != null)
                                using (var g = Graphics.FromImage(bmp))
                                    g.DrawImage(gun, 24, 84);
                        bmp.Save(args[2]);
                    }
                }
                return;
            }
            if (args.Length > 2 && args[0] == "--game-models")
            {
                GameModels.Test(args.Skip(1).ToArray());
                return;
            }
            if (args.Length > 4 && args[0] == "--official-places")
            {
                OfficialPlaces.Test(args[1], args[2], int.Parse(args[3]), int.Parse(args[4]), args.Length > 5 ? int.Parse(args[5]) : 0);
                return;
            }
            if (args.Length > 0 && args[0] == "--preview-3d")
            {
                ModView.Preview(args.Skip(1).ToArray()); // the mod editor's 3D view into a picture
                return;
            }
            int pp = Array.IndexOf(args, "--preview-pictures");
            if (pp >= 0)
            {
                // the item pictures question (without Python, before Play); with a .png after it, drawn into that file
                if (pp + 1 < args.Length)
                    DarkBox.Render(args[pp + 1], MainForm.PicturesQuestion(false), "Item pictures", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MainForm.PicturesButtons(true));
                else
                    DarkBox.Show(MainForm.PicturesQuestion(false), "Item pictures", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MainForm.PicturesButtons(true));
                return;
            }
            if (!args.Contains("--play") && MoveOutOfTemporaryFolder())
                return;
            if (args.Contains("--preview-get-game"))
            {
                Application.Run(new GetGameForm(true));
                return;
            }
            Application.Run(new MainForm(args.Contains("--play")));
        }
    }
}
