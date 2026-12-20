// Nexon's own Studio maps ("Create a new studio map" > Sample map, and playable from the maps list): its 20 templates and the maps
// its team published. They went with its servers; archive.org keeps a copy of those servers' Studio files. They aren't in the mod
// (Nexon's files can't be in a public repository): the first time the game starts, the launcher downloads each one (2.3 MB in all)
// in the background, checks its MD5 and leaves it in Data\Studio\resources\tmpl_nx_<id>.vxl. The server (studio.cpp) lists the
// ones that are there, from Data\Studio\templates_nexon.json. What they are: mod\tools\data\studio\nexon_maps.json.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net.Http;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

namespace CsnzLauncher
{
    public static class StudioNexon
    {
        class Manifest
        {
            public string from = "";
            public List<Map> maps = new List<Map>();
        }
        class Map
        {
            public string map = "", title = "", path = "", md5 = "";
            public int mode = 39, players = 16, size = 0;
            public bool play = false; // a map to play, not only to start from
        }

        static string StudioDir => Path.Combine(Paths.ServerBin, "Data", "Studio");
        static string ListFile => Path.Combine(StudioDir, "templates_nexon.json");
        static string FileOf(Map m) => Path.Combine(StudioDir, "resources", "tmpl_nx_" + m.map + ".vxl");

        static string Md5(byte[] b)
        {
            using (var md5 = MD5.Create())
                return BitConverter.ToString(md5.ComputeHash(b)).Replace("-", "").ToLowerInvariant();
        }

        // without holding anything up; what couldn't be had is tried again the next time the game starts
        public static void GetInBackground(Logger log)
        {
            new Thread(() =>
            {
                try { Get(log); }
                catch (Exception e) { log("Nexon's Studio maps: not downloaded this time (" + e.Message + ")."); }
            })
            { IsBackground = true, Priority = ThreadPriority.BelowNormal, Name = "StudioNexon" }.Start();
        }

        public static int Get(Logger log)
        {
            var list = Path.Combine(Paths.Mod, "tools", "data", "studio", "nexon_maps.json");
            if (!File.Exists(list))
                return 0;
            var all = MiniJson.Deserialize<Manifest>(File.ReadAllText(list, Encoding.UTF8));
            WriteList(all);
            var missing = new Queue<Map>(all.maps.Where(m => !File.Exists(FileOf(m)) || new FileInfo(FileOf(m)).Length != m.size));
            if (missing.Count == 0)
                return 0;
            log("Getting Nexon's own Studio maps from archive.org (" + missing.Count + ", " + (missing.Sum(m => (long)m.size) / 1e6).ToString("0.0") + " MB)...");
            Directory.CreateDirectory(Path.Combine(StudioDir, "resources"));
            int got = 0, failed = 0;
            string why = "";
            using (var http = Catalog.Client(TimeSpan.FromMinutes(2)))
            {
                void Work()
                {
                    while (true)
                    {
                        Map m;
                        lock (missing)
                        {
                            if (missing.Count == 0 || failed >= 6) // (no internet, or the site is down: not 80 times)
                                return;
                            m = missing.Dequeue();
                        }
                        try
                        {
                            var b = http.GetByteArrayAsync(all.from + m.path).GetAwaiter().GetResult();
                            if (b.Length != m.size || Md5(b) != m.md5)
                                throw new Exception(m.title + " isn't the expected file");
                            var to = FileOf(m);
                            File.WriteAllBytes(to + ".new", b);
                            if (File.Exists(to))
                                File.Delete(to);
                            File.Move(to + ".new", to);
                            Interlocked.Increment(ref got);
                        }
                        catch (Exception e)
                        {
                            lock (missing)
                            {
                                failed++;
                                why = e.GetBaseException().Message;
                            }
                        }
                    }
                }
                var threads = Enumerable.Range(0, 3).Select(i => new Thread(Work) { IsBackground = true }).ToList();
                threads.ForEach(t => t.Start());
                threads.ForEach(t => t.Join());
            }
            log("Nexon's Studio maps: " + got + " ready" + (failed > 0 ? "; some couldn't be downloaded (" + why + "): they're tried again the next time you play." : "."));
            return got;
        }

        static void WriteList(Manifest all)
        {
            var text = MiniJson.Serialize(new Dictionary<string, object> { { "templates", all.maps.Where(m => Regex.IsMatch(m.map, @"\A[0-9]{20}\z")).Select(m => (object)new Dictionary<string, object>
            {
                { "id", "tmpl_nx_" + m.map }, { "title", m.title }, { "resource_id", "tmpl_nx_" + m.map }, { "resource_mode", m.mode },
                { "resource_max_player", m.players }, { "creator_nickname", "Nexon" }, { "description", "One of Nexon's own Studio maps." }, { "play", m.play },
            }).ToList() } });
            if (File.Exists(ListFile) && File.ReadAllText(ListFile, Encoding.UTF8) == text)
                return;
            Directory.CreateDirectory(StudioDir);
            // whole or not at all: the server may be reading it
            File.WriteAllText(ListFile + ".new", text, new UTF8Encoding(false));
            if (File.Exists(ListFile))
                File.Replace(ListFile + ".new", ListFile, null);
            else
                File.Move(ListFile + ".new", ListFile);
        }
    }
}
