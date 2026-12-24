using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Net.Http;
using System.Security.Cryptography;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ lost content (Data\lostcso.nar)
    // Files the game no longer has (Attack on Titan's map, titans, knife, sounds), from https://archive.org/details/lost-cso-content.
    // They aren't in the mod (Nexon's files can't be in a public repository): on patching, the launcher downloads the zip once
    // (kept in mod\backup\lostcso), checks its MD5 and builds <game>\Data\lostcso.nar, the archive botassist mounts as
    // /lostcso/ (Nexon's file system reads no loose files). The archive's directory comes with the mod
    // (mod\tools\data\lostcso\lostcso_dir.bin, made by gen_lost_content.py: names, sizes and checksums only): the launcher
    // writes "NAR\0", the version, the zip's files in lostcso.json's order, then that directory. A file marked "mod" comes from
    // mod\tools\data\lostcso\override instead of the zip: a table today's game reads differently, fixed by gen_lost_content.py
    // (Attack on Titan's waves). An archive whose directory isn't the mod's (an older mod's) is made again.
    public static class LostContent
    {
        class Manifest
        {
            public string zip = "", url = "", md5 = "", nar = "";
            public List<Entry> files = new List<Entry>();
        }
        class Entry
        {
            public string name = "";
            public long size = 0;
            public bool mod = false; // from mod\tools\data\lostcso\override, not the zip
        }

        static string DataDir => Path.Combine(Paths.Mod, "tools", "data", "lostcso");
        static string CacheDir => Path.Combine(Paths.Mod, "backup", "lostcso");
        static string OverrideDir => Path.Combine(DataDir, "override");

        // the archive is this mod's: its size, and its directory (names, sizes and checksums) at the end
        static bool UpToDate(string nar, long size, byte[] dir)
        {
            try
            {
                if (!File.Exists(nar) || new FileInfo(nar).Length != size)
                    return false;
                var tail = new byte[dir.Length];
                using (var f = File.OpenRead(nar))
                {
                    f.Seek(-dir.Length, SeekOrigin.End);
                    int got = 0;
                    while (got < tail.Length)
                    {
                        int n = f.Read(tail, got, tail.Length - got);
                        if (n <= 0)
                            return false;
                        got += n;
                    }
                }
                for (int i = 0; i < dir.Length; i++)
                    if (tail[i] != dir[i])
                        return false;
                return true;
            }
            catch { return false; }
        }

        static Manifest Load()
        {
            var path = Path.Combine(DataDir, "lostcso.json");
            return File.Exists(path) ? MiniJson.File<Manifest>(path) : null;
        }

        static string Md5Of(string path)
        {
            try
            {
                using (var md5 = MD5.Create())
                using (var f = File.OpenRead(path))
                    return BitConverter.ToString(md5.ComputeHash(f)).Replace("-", "").ToLowerInvariant();
            }
            catch { return ""; }
        }

        public static string Url { get { try { return Load()?.url; } catch { return null; } } }

        // the zip the player downloaded in a browser (ByHand.cs), in place of a download
        public static void FromZip(string game, string file, Logger log)
        {
            var m = Load();
            if (m == null || Md5Of(file) != m.md5)
                throw new Exception(Lang.F("That file isn't the one that's needed, or it didn't download whole: it's called {0}.", m?.zip));
            Directory.CreateDirectory(CacheDir);
            File.Copy(file, Path.Combine(CacheDir, m.zip), true);
            Ensure(game, log, true);
        }

        static long ExpectedSize(Manifest m, byte[] dir)
        {
            long n = 8 + dir.Length;
            foreach (var e in m.files)
                n += e.size;
            return n;
        }

        public static string NarPath(string game) => Path.Combine(game, "Data", "lostcso.nar");

        public static bool Ready(string game)
        {
            try
            {
                var m = Load();
                var dirFile = Path.Combine(DataDir, "lostcso_dir.bin");
                if (m == null || !File.Exists(dirFile))
                    return true; // (this mod has no list of them)
                var dir = File.ReadAllBytes(dirFile);
                return UpToDate(NarPath(game), ExpectedSize(m, dir), dir);
            }
            catch { return false; }
        }

        // never throws: without it the game works, only the lost maps are missing. again: made anew from the zip, whose MD5 is checked
        public static void Ensure(string game, Logger log, bool again = false)
        {
            try
            {
                var m = Load();
                var dirFile = Path.Combine(DataDir, "lostcso_dir.bin");
                if (m == null || !File.Exists(dirFile))
                    return;
                var dir = File.ReadAllBytes(dirFile);
                var nar = NarPath(game);
                if (!again && UpToDate(nar, ExpectedSize(m, dir), dir))
                    return;
                Directory.CreateDirectory(CacheDir);
                var zip = Path.Combine(CacheDir, m.zip);
                if (Md5Of(zip) != m.md5)
                {
                    log("Getting the lost content (Attack on Titan, 3.5 MB) from archive.org...");
                    byte[] bytes;
                    using (var http = new HttpClient { Timeout = TimeSpan.FromMinutes(5) })
                    {
                        http.DefaultRequestHeaders.UserAgent.ParseAdd("CSNZ-Revived-Launcher");
                        bytes = http.GetByteArrayAsync(m.url).GetAwaiter().GetResult();
                    }
                    File.WriteAllBytes(zip + ".part", bytes);
                    if (Md5Of(zip + ".part") != m.md5)
                    {
                        File.Delete(zip + ".part");
                        throw new Exception("the downloaded zip isn't the expected one");
                    }
                    if (File.Exists(zip))
                        File.Delete(zip);
                    File.Move(zip + ".part", zip);
                }
                var part = nar + ".part";
                using (var archive = ZipFile.OpenRead(zip))
                using (var to = File.Create(part))
                {
                    to.Write(new byte[] { (byte)'N', (byte)'A', (byte)'R', 0, 0, 0, 0, 1 }, 0, 8);
                    foreach (var e in m.files)
                    {
                        if (e.mod)
                        {
                            var body = File.ReadAllBytes(Path.Combine(OverrideDir, e.name.Replace('/', Path.DirectorySeparatorChar)));
                            if (body.Length != e.size)
                                throw new Exception(e.name + " (the mod's) isn't the expected size");
                            to.Write(body, 0, body.Length);
                            continue;
                        }
                        var entry = archive.GetEntry(e.name) ?? throw new Exception("the zip has no " + e.name);
                        if (entry.Length != e.size)
                            throw new Exception(e.name + " isn't the expected size");
                        using (var from = entry.Open())
                            from.CopyTo(to);
                    }
                    to.Write(dir, 0, dir.Length);
                }
                if (new FileInfo(part).Length != ExpectedSize(m, dir))
                {
                    File.Delete(part);
                    throw new Exception("the archive came out the wrong size");
                }
                if (File.Exists(nar))
                    File.Delete(nar);
                File.Move(part, nar);
                log("Lost content ready (Data\\lostcso.nar): Attack on Titan's map, titans and sounds.");
            }
            catch (Exception ex)
            {
                try { File.Delete(NarPath(game) + ".part"); } catch { }
                log("Couldn't set up the lost content (" + ex.Message + "). The game works without it; Attack on Titan's map won't load. The next Play tries again, or More > Download the extra content again.");
            }
        }

        // "Restore the original game": the archive out of Data (the downloaded zip stays in mod\backup for the next patch)
        public static void Remove(string game, Logger log)
        {
            try
            {
                var nar = NarPath(game);
                if (File.Exists(nar))
                {
                    File.Delete(nar);
                    log("  removed Data\\lostcso.nar");
                }
            }
            catch (Exception ex) { log("  couldn't remove Data\\lostcso.nar: " + ex.Message); }
        }
    }
}
