using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ maps made in the game's Studio, inside mods (studio\*.csnzmap)
    // The file is the server's (studionet.cpp ExportFile): {"csnzmap": 1, "slot": {what it is}, "vxl": its blocks, "nav": the bots'
    // mesh}. "Pack for GameBanana" on the Studio maps page makes the whole mod. The game's files aren't touched: before the server
    // starts, those of the mods that are on are copied to its Data\Studio\mods, each named by its contents, and the server makes
    // them maps of this PC and takes out the ones that aren't there any more (ImportModMaps).
    public static partial class Mods
    {
        public const string StudioExt = ".csnzmap";
        const long MaxStudio = 48L * 1024 * 1024; // (the server's FILE_MAX)

        static string StudioDir => Path.Combine(Paths.ServerBin, "Data", "Studio", "mods");

        public class StudioMap
        {
            public string Title = "", Author = "", About = "";
            public bool Good;
        }

        // what the file says of the map; the blocks, nearly all of it, aren't read
        public static StudioMap StudioInfo(string file)
        {
            var map = new StudioMap { Title = Path.GetFileNameWithoutExtension(file) };
            try
            {
                string head;
                using (var f = File.OpenRead(file))
                {
                    var b = new byte[65536];
                    int n = 0;
                    for (int got; n < b.Length && (got = f.Read(b, n, b.Length - n)) > 0;)
                        n += got;
                    head = Encoding.UTF8.GetString(b, 0, n);
                }
                var cut = Regex.Match(head, ",\\s*\"vxl\"\\s*:"); // (inside a text the quotes would have a \ before)
                if (cut.Success && MiniJson.Parse(head.Substring(0, cut.Index) + "}") is Dictionary<string, object> d && d.ContainsKey("csnzmap") &&
                    d.TryGetValue("slot", out var s) && s is Dictionary<string, object> slot)
                {
                    map.Good = true;
                    if (Str(slot, "title", 60).Length > 0)
                        map.Title = Str(slot, "title", 60);
                    map.Author = Str(slot, "creator_nickname", 60);
                    map.About = Str(slot, "description");
                }
            }
            catch { } // (its file name stays)
            return map;
        }

        // a map's file by itself, installed: the mod.json it needs, from what the map says
        static string Describe(string dir, string file)
        {
            var map = StudioInfo(Path.Combine(dir, file));
            if (!map.Good)
                throw new Exception(Lang.T("That file isn't a Studio map of this mod, or it's damaged."));
            var info = new Dictionary<string, object> { { "name", map.Title }, { "author", map.Author }, { "version", "1.0" }, { "description", map.About }, { "tags", new List<object>() } };
            File.WriteAllText(Path.Combine(dir, "mod.json"), MiniJson.Serialize(info), new UTF8Encoding(false));
            return map.Title;
        }

        // never throws: without it only these maps are missing
        static void PackStudio(List<Mod> mods, Logger log)
        {
            try
            {
                var want = new Dictionary<string, string>();
                foreach (var m in mods)
                    foreach (var f in Files(m.Folder).Where(f => f.EndsWith(StudioExt, StringComparison.OrdinalIgnoreCase)).OrderBy(f => f, StringComparer.OrdinalIgnoreCase))
                    {
                        if (new FileInfo(f).Length > MaxStudio || !StudioInfo(f).Good)
                        {
                            log("Mod " + m.Name + ": " + Path.GetFileName(f) + " left out, it isn't a Studio map of this mod, or it's damaged.");
                            continue;
                        }
                        using (var sha = SHA256.Create())
                        using (var from = File.OpenRead(f))
                            want[BitConverter.ToString(sha.ComputeHash(from), 0, 16).Replace("-", "").ToLowerInvariant() + StudioExt] = f;
                    }
                if (want.Count == 0 && !Directory.Exists(StudioDir))
                    return;
                Directory.CreateDirectory(StudioDir);
                foreach (var f in Directory.GetFiles(StudioDir).Where(f => !want.ContainsKey(Path.GetFileName(f))))
                    File.Delete(f);
                foreach (var kv in want.Where(kv => !File.Exists(Path.Combine(StudioDir, kv.Key))))
                {
                    var to = Path.Combine(StudioDir, kv.Key);
                    File.Copy(kv.Value, to + ".new", true); // (whole or not at all)
                    File.Move(to + ".new", to);
                }
                if (want.Count > 0)
                    log("Studio maps from your mods: " + want.Count + ".");
            }
            catch (Exception ex) { log("The mods' Studio maps couldn't be got ready (" + ex.Message + ")."); }
        }
    }
}
