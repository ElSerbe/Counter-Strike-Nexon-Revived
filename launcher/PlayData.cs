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
            "anything outside the game. Whether the other people in the rooms you host are recorded too is asked apart.\n\n" +
            "The recordings stay on this PC (Bin\\botassist_playdata). Nothing is sent by itself: after each session the " +
            "launcher asks whether you'd like to share them, and if you say yes you post them yourself in a public GitHub " +
            "thread, where anyone can see them. They are used to train and improve the bots.\n\n" +
            "You can turn this off at any time (More menu), and delete the recordings from the folder.\n\n" +
            "Do you agree to record your play data?";

        public const string OthersText =
            "Record the people in my rooms too\n\n" +
            "When you host a match, the game can also record how the other people in it play: where they go, aim and shoot, " +
            "with the same rows as yours. That way one person's recordings teach the bots what the whole room did, and only " +
            "the host has to share them.\n\n" +
            "Their names, chat, accounts and IPs are NOT recorded: they're \"player2\", \"player3\"... Each of them is told in the " +
            "match's chat 20 seconds before it starts, and can type /norecord to be left out; what was recorded of how they play is deleted then.\n\n" +
            "You can change it at any time in the More menu.\n\n" +
            "Do you want to record them too?";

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
                WritePrivateProfileString("PlayData", "Others", settings.PlayDataOn && settings.PlayDataConsent && settings.PlayDataOthers ? "1" : "0",
                    Path.Combine(game, "Bin", "botassist.ini"));
                if (settings.PlayDataOn && settings.PlayDataConsent)
                    log(settings.PlayDataOthers ?
                        "Play data: your play and that of the people in the rooms you host is recorded to improve the bots (More menu turns it off)." :
                        "Play data: your play is recorded to improve the bots (More menu turns it off).");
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

        // the recordings in zips of less than GitHub's 25 MB: a new one is begun when the next recording might not fit (a match with
        // many people makes a file for each)
        const long ZipLimit = 23L * 1024 * 1024;
        internal static System.Collections.Generic.List<string> ZipParts(string[] files)
        {
            Directory.CreateDirectory(ZipFolder);
            var zips = new System.Collections.Generic.List<string>();
            string stamp = $"{DateTime.Now:yyyyMMdd-HHmmss}", part = null;
            foreach (var f in files.OrderBy(x => x, StringComparer.OrdinalIgnoreCase))
            {
                // (put in; when that makes the zip too big, taken out again and begun in the next one)
                for (int again = 0; again < 2; again++)
                {
                    if (part == null)
                        zips.Add(part = Path.Combine(ZipFolder, $"playdata-{stamp}{(zips.Count == 0 ? "" : "-" + (zips.Count + 1))}.zip"));
                    int held;
                    using (var archive = ZipFile.Open(part, ZipArchiveMode.Update))
                    {
                        archive.CreateEntryFromFile(f, Path.GetFileName(f), CompressionLevel.Optimal);
                        held = archive.Entries.Count;
                    }
                    if (new FileInfo(part).Length <= ZipLimit || held == 1)
                        break;
                    using (var archive = ZipFile.Open(part, ZipArchiveMode.Update))
                        archive.GetEntry(Path.GetFileName(f)).Delete();
                    part = null;
                }
            }
            return zips;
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
            // the other people of the rooms (play_..._p5.jsonl): how many at most in a match
            int people = files.Select(f => System.Text.RegularExpressions.Regex.Match(Path.GetFileName(f), @"_p(\d+)\.jsonl$"))
                              .Where(m => m.Success).Select(m => m.Groups[1].Value).Distinct().Count();
            var answer = DarkBox.Show(owner,
                $"This session recorded {files.Length} play data file{(files.Length == 1 ? "" : "s")} ({kb:N0} KB).\n\n" +
                "Would you like to share them to help improve the bots? The launcher opens the GitHub thread (a free GitHub " +
                "account is needed) and " + (asText ?
                    "copies the recording as text: paste it (Ctrl+V) in the comment box and post it." :
                    "the folder with the recording zipped (too long to paste as text): drag the zip into a comment and post it.") +
                " The thread is public." +
                (people > 0 ? $"\n\nThey have {people} other {(people == 1 ? "person" : "people")} of your rooms in them, without names: nobody else has to send anything." : ""),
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
                var zips = ZipParts(files);
                foreach (var f in files)
                    try { File.Delete(f); } catch { }
                Process.Start("explorer.exe", "/select,\"" + zips[0] + "\"");
                Process.Start(IssueUrl);
                log($"Play data: zipped to {string.Join(", ", zips)} ({zips.Sum(z => new FileInfo(z).Length) / 1024:N0} KB); GitHub's thread opened: drag " +
                    (zips.Count == 1 ? "the zip" : "the zips") + " into a comment.");
                if (zips.Count > 1)
                    DarkBox.Show(owner, $"The recordings are in {zips.Count} zips, because GitHub takes files of up to 25 MB: drag them all into the comment, one after another.",
                        "Share your play data");
            }
            catch (Exception ex)
            {
                DarkBox.Show(owner, "The play data couldn't be zipped (" + ex.Message + "). The files are in " + Folder(game), "Share your play data");
            }
        }
    }
}
