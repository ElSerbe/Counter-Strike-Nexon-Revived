// Play data (More > Share my play data to improve the bots): botassist records how the player on this PC plays
// (movement, aim, shots, cover, whom he fights; no names, chat or account data) into Bin\botassist_playdata, to teach
// the bots. Off by default; turning it on asks for consent once. After a session with new recordings the launcher
// offers to share them and opens the GitHub thread where players post them (issue 200, pinned): a short recording is
// copied as text to paste into a comment (up to 60,000 characters; GitHub takes 65,536), a longer one is zipped into
// the mod's logs\playdata folder, shown there to drag into a comment (GitHub takes files only from the browser).
// botassist reads botassist.ini [PlayData] Enabled, written before every Play.
using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace CsnzLauncher
{
    static class PlayData
    {
        // the GitHub issue that collects the players' recordings (0: not made yet, the issues page opens instead)
        public const int IssueNumber = 200;
        public static string IssueUrl => IssueNumber > 0 ? GitHub.PageUrl + "/issues/" + IssueNumber : GitHub.PageUrl + "/issues?q=label%3Aplay-data";

        public const string ConsentText =
            "Share my play data to improve the bots\n\n" +
            "While you play, the game will record how you play: where you go on the map, where you aim, when you shoot, " +
            "crouch or jump, how you take cover, your health and weapon, and the bots around you (where they are, whether " +
            "you see each other, whom you hit and who hits you), and the weapons you and the bots carry, their shots and the damage they do.\n\n" +
            "It does NOT record your name (you are \"me\", other people \"player2\"...), chat, your account, your IP or " +
            "anything outside the game. Other people in your online rooms are never recorded.\n\n" +
            "The recordings stay on this PC (Bin\\botassist_playdata). Nothing is sent by itself: after each session the " +
            "launcher asks whether you'd like to share them, and if you say yes you post them yourself in a public GitHub " +
            "thread, where anyone can see them. They are used to train and improve the bots.\n\n" +
            "You can turn this off at any time (More menu), and delete the recordings from the folder.\n\n" +
            "Do you agree to record your play data?";

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
        static extern bool WritePrivateProfileString(string section, string key, string value, string file);

        public static string Folder(string game) => Path.Combine(game, "Bin", "botassist_playdata");
        static string ZipFolder => Path.Combine(Paths.LogDir, "playdata");
        const long TextLimit = 60000; // characters (the recordings are ASCII): under GitHub's 65,536 for a comment, with room for the fences

        // the recordings as one comment's text on the clipboard (a copy kept in logs\playdata); false: zip them instead
        static bool ShareAsText(IWin32Window owner, string[] files, Logger log)
        {
            try
            {
                var sb = new System.Text.StringBuilder();
                foreach (var f in files)
                    sb.Append("`").Append(Path.GetFileName(f)).Append("`\n```jsonl\n").Append(File.ReadAllText(f).TrimEnd()).Append("\n```\n");
                var text = sb.ToString();
                if (text.Length > 65000)
                    return false;
                Clipboard.SetText(text);
                Directory.CreateDirectory(ZipFolder);
                File.WriteAllText(Path.Combine(ZipFolder, $"playdata-{DateTime.Now:yyyyMMdd-HHmmss}.txt"), text);
                foreach (var f in files)
                    try { File.Delete(f); } catch { }
                Process.Start(IssueUrl);
                log($"Play data: copied as text ({text.Length:N0} characters); GitHub's thread opened: paste it (Ctrl+V) in a comment.");
                return true;
            }
            catch (Exception ex)
            {
                log("Play data: couldn't copy it as text (" + ex.Message + "), zipping it instead.");
                return false;
            }
        }

        // before Play: botassist records only with Enabled=1
        public static void Write(string game, Settings settings, Logger log)
        {
            try
            {
                WritePrivateProfileString("PlayData", "Enabled", settings.PlayDataOn && settings.PlayDataConsent ? "1" : "0",
                    Path.Combine(game, "Bin", "botassist.ini"));
                if (settings.PlayDataOn && settings.PlayDataConsent)
                    log("Play data: your play is recorded to improve the bots (More menu turns it off).");
            }
            catch { }
        }

        public static string[] Recordings(string game)
        {
            try
            {
                var dir = Folder(game);
                return Directory.Exists(dir) ? Directory.GetFiles(dir, "play_*.jsonl") : new string[0];
            }
            catch { return new string[0]; }
        }

        // after a session: recordings made since it started are offered; yes zips them (the originals go into the zip)
        // and opens the thread and the folder
        public static void OfferShare(IWin32Window owner, string game, DateTime since, Logger log)
        {
            var files = Recordings(game).Where(f => new FileInfo(f).LastWriteTime >= since && new FileInfo(f).Length > 200).ToArray();
            if (files.Length == 0)
                return;
            long bytes = files.Sum(f => new FileInfo(f).Length), kb = bytes / 1024;
            // short enough for a comment (GitHub takes up to 65,536 characters): copied as text, pasted into the comment
            // box; longer: a zip dragged into it
            bool asText = bytes < TextLimit;
            var answer = DarkBox.Show(owner,
                $"This session recorded {files.Length} play data file{(files.Length == 1 ? "" : "s")} ({kb:N0} KB).\n\n" +
                "Would you like to share them to help improve the bots? The launcher opens the GitHub thread (a free GitHub " +
                "account is needed) and " + (asText ?
                    "copies the recording as text: paste it (Ctrl+V) in the comment box and post it." :
                    "the folder with the recording zipped (too long to paste as text): drag the zip into a comment and post it.") +
                " The thread is public.",
                "Share your play data?", MessageBoxButtons.YesNo, MessageBoxIcon.Question, new[] { "Share", "Not now" });
            if (answer != DialogResult.Yes)
            {
                log("Play data: kept on this PC (" + Folder(game) + ").");
                return;
            }
            if (asText && ShareAsText(owner, files, log))
                return;
            try
            {
                Directory.CreateDirectory(ZipFolder);
                var zip = Path.Combine(ZipFolder, $"playdata-{DateTime.Now:yyyyMMdd-HHmmss}.zip");
                using (var archive = ZipFile.Open(zip, ZipArchiveMode.Create))
                    foreach (var f in files)
                        archive.CreateEntryFromFile(f, Path.GetFileName(f), CompressionLevel.Optimal);
                foreach (var f in files)
                    try { File.Delete(f); } catch { }
                var size = new FileInfo(zip).Length;
                Process.Start("explorer.exe", "/select,\"" + zip + "\"");
                Process.Start(IssueUrl);
                log($"Play data: zipped to {zip} ({size / 1024:N0} KB); GitHub's thread opened: drag the zip into a comment.");
                if (size > 24 * 1024 * 1024)
                    DarkBox.Show(owner, "The zip is over 25 MB, GitHub's limit for a file: post part of it, or a shorter session.", "Share your play data");
            }
            catch (Exception ex)
            {
                DarkBox.Show(owner, "The play data couldn't be zipped (" + ex.Message + "). The files are in " + Folder(game), "Share your play data");
            }
        }
    }
}
