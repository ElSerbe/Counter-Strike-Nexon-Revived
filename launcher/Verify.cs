// More > "Verify the mod's files" (issue #161): every release carries mod/files.json, the SHA-256 of each of its files
// (build_release.py). The launcher hashes the installed files against it and lists the missing and changed ones; Repair
// takes only those out of the release's zip again. Left out of the list (build_release.py VERIFY_SKIP): the files the
// server, the launcher or the player change on purpose (ServerConfig.json and the other tables next to the server, the
// player's own state). The game's own files are Steam's to check (More > Verify the game's files with Steam).
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;

namespace CsnzLauncher
{
    public static class ModVerifier
    {
        public static string ListFile => Path.Combine(Paths.Mod, "files.json");

        public class Result
        {
            public int Checked;
            public List<string> Missing = new List<string>(), Changed = new List<string>();
            public IEnumerable<string> Broken => Missing.Concat(Changed);
            public int Count => Missing.Count + Changed.Count;
        }

        // null when this install has no list (a release before v1.1.79)
        public static Result Check(Logger log)
        {
            if (!File.Exists(ListFile))
                return null;
            var json = MiniJson.Deserialize<Dictionary<string, object>>(File.ReadAllText(ListFile));
            if (!(json.TryGetValue("files", out var o) && o is Dictionary<string, object> files))
                return null;
            var r = new Result();
            using (var sha = SHA256.Create())
                foreach (var kv in files)
                {
                    var name = kv.Key.Replace('\\', '/');
                    if (!name.StartsWith("mod/") || name.Contains(".."))
                        continue;
                    var path = Path.Combine(Paths.Root, name.Replace('/', '\\'));
                    r.Checked++;
                    if (!File.Exists(path))
                    {
                        r.Missing.Add(name);
                        continue;
                    }
                    string hash;
                    try
                    {
                        using (var f = File.OpenRead(path))
                            hash = string.Concat(sha.ComputeHash(f).Select(b => b.ToString("x2")));
                    }
                    catch (Exception ex)
                    {
                        log($"Verify: {name} can't be read ({ex.Message}).");
                        r.Changed.Add(name);
                        continue;
                    }
                    if (!string.Equals(hash, kv.Value as string, StringComparison.OrdinalIgnoreCase))
                        r.Changed.Add(name);
                }
            return r;
        }

        // the given files out of a release zip, nothing else
        public static int Restore(string zip, IEnumerable<string> names, Logger log)
        {
            var wanted = new HashSet<string>(names, StringComparer.OrdinalIgnoreCase);
            int written = 0;
            using (var archive = ZipFile.OpenRead(zip))
                foreach (var entry in archive.Entries)
                {
                    var name = entry.FullName.Replace('\\', '/');
                    if (!wanted.Contains(name) || name.Contains(".."))
                        continue;
                    var dest = Path.Combine(Paths.Root, name.Replace('/', '\\'));
                    Directory.CreateDirectory(Path.GetDirectoryName(dest));
                    entry.ExtractToFile(dest, true);
                    written++;
                }
            log($"Repaired {written} of {wanted.Count} files.");
            return written;
        }
    }
}
