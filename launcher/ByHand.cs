using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace CsnzLauncher
{
    // Updating by hand (More > Update by hand, and offered when a download of the launcher's fails: a firewall, a provider or an
    // antivirus that lets the browser through and not the launcher). A window with what this PC lacks, each with a button that
    // opens its download in the player's own browser and another to choose the file that came. What's chosen goes through the same
    // installation as a download of the launcher's own, after these checks:
    //   the mod's zip   it's one, whole (every file against its own list), not older than what's here, and the release's own: its
    //                   SHA-256 is the one GitHub gives. When GitHub can't be asked, the player is told so and decides
    //   the launcher    a launcher, by its version information, and the same two checks
    //   extra content   the lists the mod has of it, as always (LostContent.cs, NewContent.cs)
    static class ByHand
    {
        public enum What { Mod, Launcher, Lost, New }
        public class Item
        {
            public What Is;
            public string Name, Here, Url, Filter;
            public bool Missing;
        }

        static string PageUrl => GitHub.PageUrl + "/releases/latest";
        static string Asset(ReleaseInfo r, string name) => r?.Tag == null ? PageUrl : $"{GitHub.PageUrl}/releases/download/{r.Tag}/{name}";

        public static List<Item> Items(ReleaseInfo latest, string game, string voice)
        {
            Version mod = Paths.InstalledVersion(), launcher = Paths.LauncherVersion, last = latest?.Version;
            string Now(Version v) => (v == null ? Lang.T("Not installed yet") : Lang.F("You have {0}", "v" + v.ToString(3))) +
                                     (last != null ? Lang.F(", the latest is {0}", "v" + last.ToString(3)) : Lang.T(", and GitHub couldn't be asked for the latest"));
            var r = new List<Item>
            {
                new Item { Is = What.Mod, Name = "The mod", Here = Now(mod), Missing = mod == null || last == null || last > mod, Filter = "CSNZ-Revived-*.zip|*.zip",
                           Url = Asset(latest, "CSNZ-Revived-" + last?.ToString(3) + ".zip") },
                new Item { Is = What.Launcher, Name = "The launcher", Here = Now(launcher), Missing = last == null || latest.LauncherNewer, Filter = "CSNZ-Revived-Launcher.exe|*.exe",
                           Url = Asset(latest, "CSNZ-Revived-Launcher.exe") },
            };
            if (GameLocator.IsGame(game) && LostContent.Url != null)
            {
                bool lost = LostContent.Ready(game), news = NewContent.Ready(game) && (voice == "" || NewContent.HasVoice(game, voice));
                r.Add(new Item { Is = What.Lost, Name = "Attack on Titan (archive.org, 4 MB)", Here = Lang.T(lost ? "It's here" : "Missing"), Missing = !lost, Url = LostContent.Url, Filter = "Lost_CSO_Content.zip|*.zip" });
                if (NewContent.Url != null)
                    r.Add(new Item { Is = What.New, Name = "Nexon's last updates (a large file)", Here = Lang.T(news ? "They're here" : "Missing"), Missing = !news, Url = NewContent.Url, Filter = "test-*.zip|*.zip" });
            }
            return r;
        }

        static string Sum(string file)
        {
            using (var sha = SHA256.Create())
            using (var f = File.OpenRead(file))
                return Hex(sha.ComputeHash(f));
        }
        static string Hex(byte[] b) => BitConverter.ToString(b).Replace("-", "").ToLowerInvariant();

        // where Windows says the browser got it from ("" when it doesn't say)
        static string From(string file)
        {
            try
            {
                var m = Regex.Match(File.ReadAllText(@"\\?\" + Path.GetFullPath(file) + ":Zone.Identifier"), @"HostUrl=https?://([^/\s]+)");
                return m.Success ? m.Groups[1].Value.ToLowerInvariant() : "";
            }
            catch { return ""; }
        }

        // the mod's zip: its version. Throws what's wrong with it, in the player's words
        public static Version CheckZip(string file)
        {
            ZipArchive zip;
            try { zip = ZipFile.OpenRead(file); }
            catch (InvalidDataException) { throw new Exception(Lang.T("That file isn't a whole .zip: the download may have been cut. Download it again.")); }
            using (zip)
            {
                string Text(string name)
                {
                    var e = zip.GetEntry(name);
                    if (e == null)
                        throw new Exception(Lang.T("That .zip isn't the mod's: it's called CSNZ-Revived-<version>.zip."));
                    using (var r = new StreamReader(e.Open()))
                        return r.ReadToEnd();
                }
                var version = Paths.ParseVersion(Text("mod/VERSION").Trim());
                if (version == null)
                    throw new Exception(Lang.T("That .zip isn't the mod's: it's called CSNZ-Revived-<version>.zip."));
                var files = MiniJson.Deserialize<Dictionary<string, object>>(Text("mod/files.json"))["files"] as Dictionary<string, object> ?? new Dictionary<string, object>();
                using (var sha = SHA256.Create())
                    foreach (var f in files)
                    {
                        var e = zip.GetEntry(f.Key);
                        bool right = e != null;
                        try
                        {
                            if (right)
                                using (var s = e.Open())
                                    right = string.Equals(Hex(sha.ComputeHash(s)), f.Value as string, StringComparison.OrdinalIgnoreCase);
                        }
                        catch (InvalidDataException) { right = false; }
                        if (!right)
                            throw new Exception(Lang.F("That .zip is damaged ({0} isn't right). Download it again.", f.Key));
                    }
                return version;
            }
        }

        public static Version CheckLauncher(string file)
        {
            var v = FileVersionInfo.GetVersionInfo(file);
            if (!string.Equals(v.OriginalFilename, "CSNZ-Revived-Launcher.exe", StringComparison.OrdinalIgnoreCase))
                throw new Exception(Lang.T("That program isn't the launcher: it's called CSNZ-Revived-Launcher.exe."));
            return new Version(v.FileMajorPart, v.FileMinorPart, v.FileBuildPart);
        }

        // the release's own file? null: yes. Else what to tell the player, who can go on; throws when it surely isn't
        public static string Doubt(string file, Version version, string asset, ReleaseInfo latest)
        {
            var known = latest?.Version != null && latest.Version == version ? latest.Find(n => string.Equals(n, asset, StringComparison.OrdinalIgnoreCase))?.Sha256 : null;
            if (!string.IsNullOrEmpty(known))
            {
                if (!string.Equals(known, Sum(file), StringComparison.OrdinalIgnoreCase))
                    throw new Exception(Lang.F("That file says it's v{0}, but it isn't the one the project published. Don't use it: download it again from the project's page on GitHub.", version.ToString(3)));
                return null;
            }
            var from = From(file);
            bool github = from == "github.com" || from.EndsWith(".githubusercontent.com");
            return Lang.T(github ? "GitHub couldn't be asked whether this file is the one the project published. Windows says your browser got it from GitHub, as it should be." :
                                   "GitHub couldn't be asked whether this file is the one the project published, and nothing says where it came from. Only go on if you downloaded it yourself from the project's page on GitHub.");
        }
    }

    class ByHandForm : Form
    {
        public ByHand.Item Item { get; private set; }
        public string File { get; private set; }

        public ByHandForm(List<ByHand.Item> items, string note)
        {
            Load += (s, e) => Lang.Apply(this);
            Text = "Update by hand";
            Font = Theme.UiFont(13);
            BackColor = Theme.Back;
            ForeColor = Theme.Text;
            FormBorderStyle = FormBorderStyle.FixedDialog;
            StartPosition = FormStartPosition.CenterParent;
            MinimizeBox = MaximizeBox = ShowInTaskbar = false;
            Controls.Add(new Label { Text = "UPDATE BY HAND", Font = Theme.Display(22), ForeColor = Theme.Accent, AutoSize = true, Location = new Point(16, 12) });
            int y = 46;
            if (!string.IsNullOrEmpty(note))
            {
                var said = new Label { Text = note, ForeColor = Theme.Accent, Location = new Point(16, y) };
                said.Size = new Size(608, TextRenderer.MeasureText(note, Font, new Size(608, 0), TextFormatFlags.WordBreak).Height + 4);
                Controls.Add(said);
                y = said.Bottom + 6;
            }
            Controls.Add(new Label
            {
                Location = new Point(16, y),
                Size = new Size(608, 54),
                Text = "When the launcher can't download something, your browser often can. Download it with the first button, and when it has finished, choose the file with the second one. The launcher checks it and puts it in its place.",
            });
            y += 60;
            foreach (var i in items)
            {
                var item = i;
                Controls.Add(new Label { BackColor = Theme.PanelLine, Location = new Point(16, y), Size = new Size(608, 1) });
                Controls.Add(new Label { Text = item.Name, AutoSize = false, AutoEllipsis = true, Location = new Point(16, y + 9), Size = new Size(250, 20) });
                Controls.Add(new Label { Text = item.Here, AutoSize = false, ForeColor = item.Missing ? Theme.Accent : Theme.Muted, Location = new Point(16, y + 30), Size = new Size(250, 34) });
                var get = new FlatButton { Text = "Download in the browser", Primary = item.Missing, Location = new Point(272, y + 15), Size = new Size(212, 34) };
                var choose = new FlatButton { Text = "Choose the file...", Location = new Point(492, y + 15), Size = new Size(132, 34) };
                get.Click += (s, e) =>
                {
                    try { Process.Start(new ProcessStartInfo(item.Url) { UseShellExecute = true }); }
                    catch (Exception ex) { DarkBox.Show(this, ex.Message + "\n\n" + item.Url, Text); }
                };
                choose.Click += (s, e) =>
                {
                    using (var d = new OpenFileDialog { Filter = item.Filter.Split('|')[0] + "|" + item.Filter.Split('|')[0] + "|" + item.Filter.Split('|')[1] + "|" + item.Filter.Split('|')[1], InitialDirectory = Downloads() })
                        if (d.ShowDialog(this) == DialogResult.OK)
                        {
                            Item = item;
                            File = d.FileName;
                            DialogResult = DialogResult.OK;
                        }
                };
                Controls.Add(get);
                Controls.Add(choose);
                y += 68;
            }
            var close = new FlatButton { Text = "Close", DialogResult = DialogResult.Cancel, Location = new Point(544, y + 6), Size = new Size(80, 32) };
            Controls.Add(close);
            CancelButton = close;
            ClientSize = new Size(640, y + 50);
        }

        static string Downloads()
        {
            var d = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Downloads");
            return Directory.Exists(d) ? d : "";
        }
    }
}
