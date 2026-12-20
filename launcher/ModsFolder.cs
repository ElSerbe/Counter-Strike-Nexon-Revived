using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;
using VbFiles = Microsoft.VisualBasic.FileIO;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ where the mods are kept
    // Settings.ModsFolder: "" the launcher decides, "launcher" the Mods folder next to it (copied with the rest of the project
    // to another place or PC), "game" <game>\Mods, or the folder the player chose.
    // botassist reads the mods' weapons and music from there too: Bin\botassist_mods_folder.txt tells it (custom_files.inl).
    public static partial class Mods
    {
        public const string ByLauncher = "launcher", ByGame = "game";
        static string place = Settings.Load().ModsFolder ?? "";

        public static string LauncherFolder => Path.Combine(Paths.Root, "Mods");
        public static string GameFolder(string game) => Path.Combine(game, "Mods");

        public static string Folder(string game) => FolderOf(game, place);

        static string FolderOf(string game, string where)
        {
            if (where == ByLauncher)
                return LauncherFolder;
            if (where == ByGame)
                return GameFolder(game);
            if (where.Length > 0)
                return Path.Combine(Paths.Root, where); // (one inside the launcher's folder is kept relative to it)
            // not chosen yet: next to the launcher, unless the mods are in the game's folder already (the launcher until v1.1.87)
            return !Directory.Exists(LauncherFolder) && Directory.Exists(GameFolder(game)) ? GameFolder(game) : LauncherFolder;
        }

        // a full path without the last slash, to compare folders
        static string Full(string dir)
        {
            var full = Path.GetFullPath(dir);
            return full.Length > 3 ? full.TrimEnd('\\') : full;
        }
        static bool Same(string a, string b) => string.Equals(Full(a), Full(b), StringComparison.OrdinalIgnoreCase);
        static bool Inside(string dir, string parent) => (Full(dir).TrimEnd('\\') + "\\").StartsWith(Full(parent).TrimEnd('\\') + "\\", StringComparison.OrdinalIgnoreCase);

        // where the mods go when the player points at that folder: a folder with other things in it gets a Mods folder inside,
        // as every folder next to the mods would be taken for a mod
        public static string Suited(string dir)
        {
            dir = Full(dir);
            bool ours = Path.GetFileName(dir).Equals("Mods", StringComparison.OrdinalIgnoreCase) || File.Exists(Path.Combine(dir, "subscriptions.json"));
            return ours || Directory.Exists(dir) && !Directory.EnumerateFileSystemEntries(dir).Any() ? dir : Path.Combine(dir, "Mods");
        }

        // what there's in a Mods folder to take along: the mods, and the launcher's own notes of them
        static List<string> Content(string dir) => !Directory.Exists(dir) ? new List<string>() :
            Directory.GetDirectories(dir).Where(d => !Path.GetFileName(d).StartsWith("_installing-")).Concat(new[] { "subscriptions.json", ".examples" }.Select(f => Path.Combine(dir, f)).Where(File.Exists)).ToList();

        public static int Count(string dir) => Content(dir).Count(Directory.Exists);

        // changes the folder; move: the mods go along. Nothing is lost if it fails halfway: what was moved is put back
        public static void SetFolder(string game, string where, bool move, Settings settings, Logger log)
        {
            lock (Gate)
            {
                string from = Folder(game), to = FolderOf(game, where);
                if (where != ByLauncher && where != ByGame && !Same(to, Paths.Root) && Inside(to, Paths.Root))
                    where = Full(to).Substring(Full(Paths.Root).TrimEnd('\\').Length + 1);
                if (!Same(from, to))
                {
                    if (Inside(to, from) || Inside(from, to) || Inside(to, Paths.Mod) || Inside(to, Path.Combine(game, "Bin")) || Inside(to, Path.Combine(game, "Data")))
                        throw new Exception(Lang.T("The mods can't be kept in that folder. Choose another one."));
                    Directory.CreateDirectory(to);
                    var probe = Path.Combine(to, ".launcher-test");
                    File.WriteAllText(probe, ""); // (a folder only administrators write to fails here)
                    File.Delete(probe);
                    if (move)
                        Move(Content(from), from, to);
                }
                settings.ModsFolder = where;
                settings.Save();
                place = where;
                log("Mods folder: " + to);
            }
        }

        static void Move(List<string> all, string from, string to)
        {
            var taken = all.Select(Path.GetFileName).FirstOrDefault(n => Directory.Exists(Path.Combine(to, n)) || File.Exists(Path.Combine(to, n)) && n != ".examples");
            if (taken != null)
                throw new Exception(Lang.F("{0} is in both folders. Move or delete one of them first.", taken));
            var done = new List<string>();
            try
            {
                foreach (var f in all)
                {
                    var target = Path.Combine(to, Path.GetFileName(f));
                    if (File.Exists(f))
                    {
                        File.Copy(f, target, true);
                        done.Add(f);
                        File.Delete(f);
                        continue;
                    }
                    if (string.Equals(Path.GetPathRoot(f), Path.GetPathRoot(target), StringComparison.OrdinalIgnoreCase))
                    {
                        Directory.Move(f, target);
                        done.Add(f);
                        continue;
                    }
                    // another drive: the original goes when its copy is whole
                    try { VbFiles.FileSystem.CopyDirectory(f, target); }
                    catch
                    {
                        try { Directory.Delete(target, true); } catch { }
                        throw;
                    }
                    done.Add(f);
                    Directory.Delete(f, true);
                }
            }
            catch
            {
                foreach (var f in done)
                    try
                    {
                        var target = Path.Combine(to, Path.GetFileName(f));
                        if (File.Exists(target))
                            File.Copy(target, f, true);
                        else
                            VbFiles.FileSystem.CopyDirectory(target, f, true);
                        if (File.Exists(target))
                            File.Delete(target);
                        else
                            Directory.Delete(target, true);
                    }
                    catch { } // (then it stays in the new folder)
                throw;
            }
        }

        // tells botassist where they are
        static void TellGame(string game, Logger log)
        {
            var dir = Folder(game);
            if (!Directory.Exists(dir) && place.Length > 0)
                log("The mods' folder isn't there: " + dir + ". The game starts without mods.");
            try { File.WriteAllText(Path.Combine(game, "Bin", "botassist_mods_folder.txt"), Full(dir), new UTF8Encoding(false)); }
            catch (Exception ex) { log("The game couldn't be told where the mods are (" + ex.Message + ")."); }
            // and which of the ones turned off are on for this session
            var session = Path.Combine(game, "Bin", "botassist_mods_session.txt");
            try
            {
                if (Session.Count > 0)
                    File.WriteAllLines(session, Session.Select(n => "_" + n), new UTF8Encoding(false));
                else if (File.Exists(session))
                    File.Delete(session);
            }
            catch (Exception ex) { log("The game couldn't be told of the room's mods (" + ex.Message + ")."); }
        }
    }

    // Mods > Mods folder...
    class ModsFolderForm : Form
    {
        readonly string game;
        readonly Logger log;
        readonly Settings settings; // the main window's: it saves them too
        readonly Label now = new Label { Location = new Point(20, 78), Size = new Size(520, 44), ForeColor = Theme.Text, UseMnemonic = false, AutoEllipsis = true };

        public ModsFolderForm(string game, Settings settings, Logger log)
        {
            this.game = game;
            this.settings = settings;
            this.log = log;
            Text = Lang.T("Mods folder");
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.UiFont(14);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = MinimizeBox = false;
            StartPosition = FormStartPosition.CenterParent;
            ClientSize = new Size(560, 290);
            Controls.Add(new Label { Text = Lang.T("Where your mods are kept and new ones are downloaded. Next to the launcher, they go along when you copy its folder to another place or PC."), Location = new Point(20, 16), Size = new Size(520, 58), ForeColor = Theme.Muted });
            Controls.Add(now);
            void Add(int row, string text, Action click)
            {
                var b = new FlatButton { Text = Lang.T(text), Bounds = new Rectangle(20, 128 + row * 46, 520, 38) };
                b.Click += (s, e) =>
                {
                    try { click(); }
                    catch (Exception ex) { log(ex.Message); DarkBox.Show(this, ex.Message, Lang.T("Mods folder"), MessageBoxButtons.OK, MessageBoxIcon.Warning); }
                    Tell();
                };
                Controls.Add(b);
            }
            Add(0, "Next to the launcher", () => Use(Mods.ByLauncher, Mods.LauncherFolder));
            Add(1, "In the game's folder", () => Use(Mods.ByGame, Mods.GameFolder(game)));
            Add(2, "Choose a folder...", Choose);
            Tell();
        }

        void Tell() => now.Text = Lang.F("Now: {0}", Mods.Folder(game));

        void Choose()
        {
            using (var d = new FolderBrowserDialog { Description = Lang.T("A folder for your mods"), ShowNewFolderButton = true })
                if (d.ShowDialog(this) == DialogResult.OK)
                {
                    var to = Mods.Suited(d.SelectedPath);
                    Use(to, to);
                }
        }

        void Use(string where, string to)
        {
            var from = Mods.Folder(game);
            bool move = false;
            if (!string.Equals(Path.GetFullPath(from).TrimEnd('\\'), Path.GetFullPath(to).TrimEnd('\\'), StringComparison.OrdinalIgnoreCase) && Mods.Count(from) > 0)
            {
                var answer = DarkBox.Show(this, Lang.F("Move your mods to {0}?", to) + "\n\n" + Lang.T("No: they stay where they are, and the game stops using them."), Lang.T("Mods folder"), MessageBoxButtons.YesNoCancel, MessageBoxIcon.Question);
                if (answer != DialogResult.Yes && answer != DialogResult.No)
                    return;
                move = answer == DialogResult.Yes;
            }
            Cursor = Cursors.WaitCursor;
            try { Mods.SetFolder(game, where, move, settings, log); }
            finally { Cursor = Cursors.Default; }
        }
    }
}
