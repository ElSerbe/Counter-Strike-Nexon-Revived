using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Threading;

namespace CsnzLauncher
{
    // The mod's files put in place all or none. They were written one by one over the ones there: a file in use, a full disk, the
    // power or the launcher going half way left half of one version and half of the other, and a game that crashed for reasons
    // nobody could see. Now they're all taken out first next to the mod (mod\_update), and only then swapped, with the old
    // ones kept and a list of what is being changed; whatever goes wrong puts the old ones back, at once or when the launcher opens
    // again. The idea is Loner-Strike's, whose updates can be undone too.
    public static class SafeInstall
    {
        public class Part { public string Name, Dest; public ZipArchiveEntry Entry; }

        static string Room => Path.Combine(Paths.Mod, "_update");
        static string Fresh => Path.Combine(Room, "new");
        static string Before => Path.Combine(Room, "old");
        static string List => Path.Combine(Room, "changing.txt");
        static string Busy => Path.Combine(Paths.Mod, "_update.busy"); // held open while installing: another launcher leaves it alone
        static string Win(string name) => name.Replace('/', '\\');

        // an update that was cut half way: the files it had changed, back as they were (false when some couldn't be)
        public static bool Undo(Logger log)
        {
            if (!Directory.Exists(Room))
                return true;
            try
            {
                using (new FileStream(Busy, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None, 1, FileOptions.DeleteOnClose))
                    return Back(log);
            }
            catch (IOException) { return false; } // another launcher is installing right now
        }

        static bool Back(Logger log)
        {
            int back = 0, failed = 0;
            if (File.Exists(List))
                foreach (var line in File.ReadAllLines(List, Encoding.UTF8))
                {
                    if (line.Length < 3 || line.Contains(".."))
                        continue;
                    var name = line.Substring(2);
                    string dest = Path.Combine(Paths.Root, Win(name)), old = Path.Combine(Before, Win(name));
                    try
                    {
                        if (File.Exists(old))
                        {
                            if (File.Exists(dest))
                                Delete(dest);
                            Directory.CreateDirectory(Path.GetDirectoryName(dest));
                            File.Move(old, dest);
                            back++;
                        }
                        else if (line[0] == '+' && File.Exists(dest) && !File.Exists(Path.Combine(Fresh, Win(name)))) // (new, and already in its place)
                        {
                            Delete(dest);
                            back++;
                        }
                    }
                    catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
                    {
                        if (failed++ == 0)
                            log(name + ": " + e.Message);
                    }
                }
            if (failed > 0)
            {
                log($"An update that was cut couldn't be undone: {failed} files are in use. Close the game and open the launcher again.");
                return false;
            }
            if (back > 0)
                log($"An update was cut half way: the {back} files it had changed are as before.");
            Clear();
            return true;
        }

        public static int Install(List<Part> parts, Logger log)
        {
            Directory.CreateDirectory(Paths.Mod);
            FileStream busy;
            try { busy = new FileStream(Busy, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None, 1, FileOptions.DeleteOnClose); }
            catch (IOException) { throw new Exception("Another launcher is installing the mod right now."); }
            using (busy)
                return Put(parts, log);
        }

        static int Put(List<Part> parts, Logger log)
        {
            if (Directory.Exists(Room) && !Back(log))
                throw new Exception("The last update has to be undone first: close the game and try again.");
            long need = parts.Sum(p => p.Entry.Length);
            try
            {
                var drive = new DriveInfo(Path.GetPathRoot(Path.GetFullPath(Paths.Root)));
                if (drive.AvailableFreeSpace < need + (64L << 20))
                    throw new Exception($"There isn't enough room on {drive.Name}: the update needs {(need >> 20) + 64} MB free. Nothing was changed.");
            }
            catch (Exception e) when (e is ArgumentException || e is IOException || e is UnauthorizedAccessException) { } // (a network folder: it goes on)
            try
            {
                foreach (var p in parts)
                {
                    var to = Path.Combine(Fresh, Win(p.Name));
                    Directory.CreateDirectory(Path.GetDirectoryName(to));
                    p.Entry.ExtractToFile(to, true);
                    if (new FileInfo(to).Length != p.Entry.Length)
                        throw new Exception(p.Name + " came out incomplete. Nothing was changed.");
                }
                foreach (var p in parts) // programs that are running, before touching anything
                    if (File.Exists(p.Dest) && Regular(p.Name))
                        WaitFree(p);
            }
            catch
            {
                Clear();
                throw;
            }
            // (VERSION the last: until everything else is in its place, the mod is still the old one)
            var order = parts.OrderBy(p => p.Name.Equals("mod/VERSION", StringComparison.OrdinalIgnoreCase)).ToList();
            File.WriteAllLines(List, order.Select(p => (File.Exists(p.Dest) ? "= " : "+ ") + p.Name), new UTF8Encoding(false));
            try
            {
                foreach (var p in order)
                {
                    if (File.Exists(p.Dest))
                    {
                        var old = Path.Combine(Before, Win(p.Name));
                        Directory.CreateDirectory(Path.GetDirectoryName(old));
                        Move(p.Dest, old);
                    }
                    Directory.CreateDirectory(Path.GetDirectoryName(p.Dest));
                    Move(Path.Combine(Fresh, Win(p.Name)), p.Dest);
                }
                File.Delete(List); // from here on, it's done
            }
            catch (Exception e)
            {
                Back(log);
                throw new Exception("The update couldn't be put in place, and the mod is as it was before: " + e.Message, e);
            }
            Clear();
            return order.Count;
        }

        static bool Regular(string name) => new[] { ".exe", ".dll", ".asi", ".db3" }.Contains(Path.GetExtension(name).ToLowerInvariant());

        static void WaitFree(Part p)
        {
            for (int i = 0; ; i++)
                try
                {
                    File.SetAttributes(p.Dest, File.GetAttributes(p.Dest) & ~FileAttributes.ReadOnly);
                    using (new FileStream(p.Dest, FileMode.Open, FileAccess.ReadWrite, FileShare.None))
                        return;
                }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
                {
                    if (i == 20)
                        throw new Exception(p.Name + " is in use by another program (the game, its server, or the antivirus looking at it). Close them and try again. Nothing was changed.", e);
                    Thread.Sleep(250);
                }
        }

        // (an antivirus looks at each new file for a moment)
        static void Move(string from, string to)
        {
            for (int i = 0; ; i++)
                try { File.Move(from, to); return; }
                catch (Exception e) when ((e is IOException || e is UnauthorizedAccessException) && i < 12 && File.Exists(from)) { Thread.Sleep(250); }
        }

        static void Delete(string file)
        {
            File.SetAttributes(file, FileAttributes.Normal);
            File.Delete(file);
        }

        static void Clear()
        {
            try
            {
                if (!Directory.Exists(Room))
                    return;
                if (File.Exists(List))
                    File.Delete(List); // the first: without it there's nothing to undo
                Directory.Delete(Room, true);
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { } // (taken away the next time)
        }
    }
}
