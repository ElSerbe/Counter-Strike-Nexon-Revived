using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net.Http;
using System.Text;
using System.Threading.Tasks;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ the community's maps for the "Other" modes (Mods\community_maps)
    // Surf, Climb, Deathrun, Jailbreak, Race... need maps made for them, and the best are those the players of Counter-Strike 1.6 have
    // made for twenty years. They aren't in the mod: each one is downloaded from its author's page on GameBanana (CC BY-NC-ND 4.0: as
    // the author left it, and with their name). mod\tools\data\communitymaps.json says where each is and which of its files the game
    // needs, with checksums (gen_community_maps.py); nothing else of the archive is kept.
    //
    // They become one of the player's mods, so everything a mod has works with them: turning it off, the map list, who enters a room
    // without them. The first Play brings them; if the player deletes the mod it doesn't come back by itself, only with
    // More > Download the extra content again.
    // A .rar is opened with the tar.exe that Windows 10 and 11 have. Without it (Wine), those maps stay out.
    public static class CommunityMaps
    {
        const string Folder = "community_maps";
        class Entry
        {
            public string From, To;
            public long Size;
            public uint Crc;
        }
        class Map
        {
            public string File, Name, Author, About, Page, Url, Sha256;
            public bool Rar;
            public long Size;
            public List<Entry> Files = new List<Entry>();
        }

        static string ListFile => Path.Combine(Paths.Mod, "tools", "data", "communitymaps.json");
        static string StampFile(string game) => Path.Combine(game, "Data", "communitymaps.txt");
        static string LaterFile(string game) => StampFile(game) + ".later";
        static string Stamp() => BitConverter.ToString(System.Security.Cryptography.SHA256.Create().ComputeHash(File.ReadAllBytes(ListFile))).Replace("-", "");
        // the mod's folder, or the same one turned off
        static string Place(string game)
        {
            var on = Path.Combine(Mods.Folder(game), Folder);
            var off = Path.Combine(Mods.Folder(game), "_" + Folder);
            return !Directory.Exists(on) && Directory.Exists(off) ? off : on;
        }

        static List<Map> Load()
        {
            var all = new List<Map>();
            var d = (Dictionary<string, object>)MiniJson.Parse(File.ReadAllText(ListFile, Encoding.UTF8));
            foreach (Dictionary<string, object> m in (System.Collections.IEnumerable)d["maps"])
            {
                var map = new Map
                {
                    File = (string)m["map"], Name = (string)m["name"], Author = (string)m["author"], About = (string)m["about"], Page = (string)m["page"],
                    Url = (string)m["url"], Sha256 = (string)m["sha256"], Size = Convert.ToInt64(m["size"]), Rar = ((string)m["file"]).EndsWith(".rar"),
                };
                foreach (var row in (System.Collections.IEnumerable)m["files"])
                {
                    var r = ((System.Collections.IEnumerable)row).Cast<object>().ToList();
                    map.Files.Add(new Entry { From = (string)r[0], To = (string)r[1], Size = Convert.ToInt64(r[2]), Crc = Convert.ToUInt32((string)r[3], 16) });
                }
                all.Add(map);
            }
            return all;
        }

        public static bool Ready(string game)
        {
            try { return !File.Exists(ListFile) || File.ReadAllText(StampFile(game)) == Stamp(); }
            catch { return false; }
        }
        // before Play: there are some to bring, and it wasn't tried less than an hour ago
        public static bool Missing(string game)
        {
            var f = new FileInfo(LaterFile(game));
            return !Ready(game) && !(f.Exists && Math.Abs((DateTime.UtcNow - f.LastWriteTimeUtc).TotalMinutes) < 60);
        }

        // Never throws: the game works without them. again: the player asked, so the damaged ones come again, and all of them if the mod
        // was deleted
        public static void Ensure(string game, Logger log, bool again = false)
        {
            try
            {
                if (!File.Exists(ListFile) || !again && Ready(game))
                    return;
                Task.Run(() => Get(game, log)).GetAwaiter().GetResult();
            }
            catch (Exception ex) { log("The community's maps: not downloaded this time (" + ex.Message + ")."); }
        }

        static bool Here(string folder, Map m) => m.Files.All(f =>
        {
            var i = new FileInfo(Path.Combine(folder, f.To.Replace('/', '\\')));
            return i.Exists && i.Length == f.Size && Crc(File.ReadAllBytes(i.FullName)) == f.Crc;
        });

        static async Task Get(string game, Logger log)
        {
            var folder = Place(game);
            var all = Load();
            var missing = all.Where(m => !Here(folder, m)).ToList();
            var tar = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System), "tar.exe");
            var closed = !File.Exists(tar) ? missing.Where(m => m.Rar).ToList() : new List<Map>();
            missing = missing.Except(closed).ToList();
            int failed = 0;
            if (missing.Count > 0)
                log(string.Format("Getting {0} of the community's maps from GameBanana, for the modes in \"Other\" ({1} MB, only this once).", missing.Count,
                    missing.Sum(m => m.Size) / 1048576 + 1));
            var work = Path.Combine(Path.GetTempPath(), "csnz-maps-" + Guid.NewGuid().ToString("N").Substring(0, 8));
            Directory.CreateDirectory(work);
            try
            {
                using (var http = new HttpClient { Timeout = TimeSpan.FromMinutes(5) })
                {
                    http.DefaultRequestHeaders.UserAgent.ParseAdd("CSNZ-Revived-Launcher");
                    foreach (var m in missing)
                        try
                        {
                            var body = await http.GetByteArrayAsync(m.Url);
                            if (body.Length != m.Size || Hash(body) != m.Sha256)
                                throw new Exception("its author changed it: it will come with an update of the mod");
                            Unpack(m, body, folder, Path.Combine(work, m.File), tar);
                            log("  " + m.Name + ", by " + m.Author + " (" + m.Page + ")");
                        }
                        catch (Exception ex)
                        {
                            failed++;
                            log("  " + m.Name + ": not this time (" + ex.Message + ").");
                            if (ex is HttpRequestException && failed >= 3)
                                break; // (no internet, or the page is down)
                        }
                }
            }
            finally
            {
                try { Directory.Delete(work, true); } catch { }
            }
            var have = all.Where(m => Here(folder, m)).ToList();
            if (have.Count > 0)
                WriteMod(folder, have);
            if (closed.Count > 0)
                log("Without Windows' tar.exe these maps can't be opened: " + string.Join(", ", closed.Select(m => m.Name)) + ".");
            if (have.Count + closed.Count == all.Count)
            {
                File.WriteAllText(StampFile(game), Stamp());
                File.Delete(LaterFile(game));
            }
            else
                File.WriteAllText(LaterFile(game), "");
        }

        // only the files of the list, each one checked, and to its place in the mod
        static void Unpack(Map m, byte[] body, string folder, string work, string tar)
        {
            var got = new Dictionary<string, byte[]>();
            if (!m.Rar)
            {
                using (var zip = new ZipArchive(new MemoryStream(body), ZipArchiveMode.Read))
                    foreach (var f in m.Files)
                    {
                        var e = zip.Entries.FirstOrDefault(x => x.FullName.Replace('\\', '/') == f.From) ?? throw new Exception(f.From + " isn't in it");
                        if (e.Length != f.Size)
                            throw new Exception(f.From + " isn't the one expected");
                        using (var s = e.Open())
                        using (var to = new MemoryStream())
                        {
                            s.CopyTo(to);
                            got[f.To] = to.ToArray();
                        }
                    }
            }
            else
            {
                Directory.CreateDirectory(work);
                var file = work + ".rar";
                File.WriteAllBytes(file, body);
                using (var p = Process.Start(new ProcessStartInfo(tar, "-xf \"" + file + "\" -C \"" + work + "\"") { UseShellExecute = false, CreateNoWindow = true }))
                    if (!p.WaitForExit(120000))
                    {
                        p.Kill();
                        throw new Exception("it took too long to open");
                    }
                foreach (var f in m.Files)
                    got[f.To] = File.ReadAllBytes(Path.Combine(work, f.From.Replace('/', '\\')));
            }
            foreach (var f in m.Files)
                if (got[f.To].Length != f.Size || Crc(got[f.To]) != f.Crc)
                    throw new Exception(f.From + " came damaged");
            foreach (var f in m.Files)
            {
                var to = Path.Combine(folder, f.To.Replace('/', '\\'));
                Directory.CreateDirectory(Path.GetDirectoryName(to));
                File.WriteAllBytes(to, got[f.To]);
            }
        }

        static void WriteMod(string folder, List<Map> maps)
        {
            string Q(string s) => "\"" + s.Replace("\\", "\\\\").Replace("\"", "\\\"") + "\"";
            var text = new StringBuilder("{\n");
            text.Append("  \"name\": \"Community maps\",\n  \"author\": ").Append(Q(string.Join(", ", maps.Select(m => m.Author).Distinct()))).Append(",\n");
            text.Append("  \"description\": \"Counter-Strike 1.6 maps by the community, for Surf, Climb, Deathrun, Jailbreak, Race and Fun Maps (Other). ")
                .Append("Each one is as its author left it, from its page on GameBanana (CC BY-NC-ND 4.0).\",\n  \"maps\": {\n");
            text.Append(string.Join(",\n", maps.Select(m => "    " + Q(m.File) + ": { \"name\": " + Q(m.Name) + ", \"description\": " + Q(m.About + " By " + m.Author + ".") +
                ", \"modes\": [2] }"))).Append("\n  }\n}\n");
            File.WriteAllText(Path.Combine(folder, "mod.json"), text.ToString(), new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "credits.txt"), string.Concat(maps.Select(m => m.Name + " (" + m.File + "), by " + m.Author + "\r\n    " + m.Page + "\r\n")),
                new UTF8Encoding(false));
        }

        static string Hash(byte[] b) => BitConverter.ToString(System.Security.Cryptography.SHA256.Create().ComputeHash(b)).Replace("-", "").ToLowerInvariant();

        static uint[] table;
        static uint Crc(byte[] b)
        {
            if (table == null)
                table = Enumerable.Range(0, 256).Select(i =>
                {
                    uint c = (uint)i;
                    for (int k = 0; k < 8; k++)
                        c = (c & 1) != 0 ? 0xedb88320 ^ (c >> 1) : c >> 1;
                    return c;
                }).ToArray();
            uint r = 0xffffffff;
            foreach (var x in b)
                r = table[(r ^ x) & 0xff] ^ (r >> 8);
            return ~r;
        }
    }
}
