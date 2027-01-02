using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ music kits: items that, turned on in the inventory, put their songs to a match
    // "musicKits" in mod.json: {"id", "name", "folder"}, with the songs in music\<folder>\ of the mod: start.mp3, win.mp3... or a folder of
    // several (start\...). Their items are copies of the project's own first one; botassist's music_kit.inl plays them. "seconds": {"start": 20},
    // how long each moment's music lasts before it fades away. The project's own (Data/MusicKits.json) only need their pictures here.
    public static partial class Mods
    {
        const int FirstKitItem = 7180; // Item.csv: musickit7180
        public static readonly string[] MusicMoments = { "start", "win", "lose", "draw", "mvp", "bomb", "defused", "death", "lobby" };

        static ItemInfo MusicKit(Mod m, Dictionary<string, object> d, Logger log)
        {
            string id = Str(d, "id", 60), full = KitFolder(m, id, Str(d, "folder", 80));
            if (full == null || !MusicMoments.Any(s => KitSongs(full, s).Count > 0))
            {
                log("Mod " + m.Name + ": the music kit " + id + " has no songs in music/" + (full == null ? "" : Path.GetFileName(full)) + " (start.mp3, win.mp3, lose.mp3...).");
                return null;
            }
            var seconds = new Dictionary<string, object>();
            if (d.TryGetValue("seconds", out var s2) && s2 is Dictionary<string, object> all)
                foreach (var kv in all)
                    try
                    {
                        if (MusicMoments.Contains(kv.Key))
                            seconds[kv.Key] = Math.Max(0, Math.Min(600, Convert.ToDouble(kv.Value, CultureInfo.InvariantCulture)));
                    }
                    catch (Exception) { log("Mod " + m.Name + ": " + id + ": \"seconds\": " + kv.Key + " isn't a number."); }
            var picture = Path.Combine(KitPictureFolder, "mod.png");
            return new ItemInfo
            {
                Kind = "music", Base = FirstKitItem, Seconds = seconds, Icon = File.Exists(picture) ? picture : null, // (until "icon" says another)
                Music = Path.GetFileName(m.Folder) + "\\music\\" + full.Substring(Path.GetFullPath(Path.Combine(m.Folder, "music")).Length + 1),
            };
        }

        // where its songs are, in the mod's music folder; null: outside of it
        public static string KitFolder(Mod m, string id, string folder)
        {
            folder = Slash(folder).Trim('/');
            if (folder.Length == 0)
                folder = BareId(id);
            string root = Path.GetFullPath(Path.Combine(m.Folder, "music"));
            try
            {
                var full = Path.GetFullPath(Path.Combine(root, folder));
                return full.StartsWith(root + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase) ? full : null;
            }
            catch (Exception) { return null; }
        }

        public static List<string> KitSongs(string folder, string moment)
        {
            var songs = new List<string>();
            if (Directory.Exists(Path.Combine(folder, moment)))
                songs.AddRange(Directory.GetFiles(Path.Combine(folder, moment), "*.mp3"));
            if (File.Exists(Path.Combine(folder, moment + ".mp3")))
                songs.Add(Path.Combine(folder, moment + ".mp3"));
            return songs;
        }

        static string KitPictureFolder => Path.Combine(Paths.Mod, "web", "shop", "kits");

        // the project's own: for the game's inventory, and for the shop's page
        static void KitPictures(Dictionary<string, Item> files, Logger log)
        {
            try
            {
                if (!Directory.Exists(KitPictureFolder))
                    return;
                var web = Path.Combine(Paths.Mod, "web", "shop", "icons");
                Directory.CreateDirectory(web);
                foreach (var file in Directory.GetFiles(KitPictureFolder, "*.png"))
                    if (int.TryParse(Path.GetFileNameWithoutExtension(file), out int item))
                    {
                        string name = "gfx/vgui/basket/musickit" + item.ToString(CultureInfo.InvariantCulture) + ".tga";
                        using (var b = new System.Drawing.Bitmap(file))
                            files[name] = new Item { Name = name, Bytes = TgaBytes(b) };
                        File.Copy(file, Path.Combine(web, Path.GetFileName(file)), true);
                    }
            }
            catch (Exception ex) { log("The music kits have no pictures (" + ex.Message + ")."); }
        }
    }
}
