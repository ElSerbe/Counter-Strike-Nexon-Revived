using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ the mods' weapon paints ("paints" in mod.json)
    // The game has paints of its own: items put on a weapon in the crafting window's Weapon Paint tab, which change how it looks and
    // nothing else. Each "paints" of a mod is one more of them (ModItems.cs gives it its item):
    //   - with pictures ("viewTexture", "playerTexture", "textures"): rows for the game's own table of paints, in
    //     csnzmods/paint_textures.csv (botassist model_aliases.inl opens it in that table's place). The game draws them by itself.
    //   - with models ("viewModel", "playerModel", "worldModel"): botassist puts them on the weapon in a match (mod_paints.inl). The
    //     ones it lacks are made from the first person's, as for the mods' weapons.
    // Which weapon takes which paint goes to the server, in CustomItems.json ("paints").
    public static partial class Mods
    {
        const int PaintItem = 745; // the game's first paint
        const string PaintTable = "resource/WeaponPaint/WeaponPaint_Texture.csv";
        static readonly string[] Pictured = { ".png", ".jpg", ".jpeg", ".bmp", ".tga" };

        // what "weapon" says: ak47, the name of any weapon of Item.csv, or its number. Without it, the one of the v_ model's file
        static int PaintedWeapon(Dictionary<string, object> d, Dictionary<int, string[]> rows)
        {
            bool Weapon(int n) => rows.TryGetValue(n, out var r) && Regex.IsMatch(r[4], @"^([1-6]|11)$");
            var name = d.TryGetValue("weapon", out var w) && w != null && !(w is Dictionary<string, object>) ? Convert.ToString(w, CultureInfo.InvariantCulture).Trim().ToLowerInvariant() : "";
            if (name.Length == 0)
                name = NameOf(Slash(Str(d, "viewModel", 120)));
            if (name.StartsWith("weapon_"))
                name = name.Substring(7);
            if (name.Length == 0)
                return 0;
            if (!CarrierItems.TryGetValue(name, out int item) && !(int.TryParse(name, out item) && Weapon(item)))
                item = rows.Where(r => r.Value[2].Equals(name, StringComparison.OrdinalIgnoreCase) && Weapon(r.Key)).Select(r => r.Key).DefaultIfEmpty(0).First();
            // (the SVDEX and two more have a broken item with the same name, and nobody has that one: the server changes it for the other)
            return Replaced().TryGetValue(item, out int works) && Weapon(works) ? works : item;
        }

        static Dictionary<int, int> Replaced()
        {
            var r = new Dictionary<int, int>();
            try
            {
                var list = Regex.Match(File.ReadAllText(Path.Combine(Paths.ServerBin, "ServerConfig.json")), "\"ReplacedItems\"\\s*:\\s*\\{([^}]*)\\}").Groups[1].Value;
                foreach (Match m in Regex.Matches(list, "\"(\\d+)\"\\s*:\\s*(\\d+)"))
                    r[int.Parse(m.Groups[1].Value)] = int.Parse(m.Groups[2].Value);
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { }
            return r;
        }

        // the name its models have in the game: v_deagle.mdl is the weapon "deserteagle"
        static string ModelName(int weapon, Dictionary<int, string[]> rows) =>
            CarrierItems.Where(c => c.Value == weapon).Select(c => c.Key).FirstOrDefault() ?? rows[weapon][2].ToLowerInvariant();

        // the size a weapon's models have, for the ones made (GunModel)
        static int WeaponLength(ItemInfo i, Dictionary<int, string[]> rows)
        {
            int n;
            if (i.Kind != "paint")
                return CarrierLengths.TryGetValue(i.Base, out n) ? n : i.Kind == "gun" && i.Base != 31 ? KindLength(rows[i.Base][4]) : 10;
            if (CarrierLengths.TryGetValue(i.Weapon, out n))
                return n;
            return KindLength(rows[i.Weapon][4]);
        }
        static int KindLength(string kind)
        {
            switch (kind) { case "1": return 9; case "2": return 35; case "3": return 22; case "4": return 38; case "5": return 44; default: return 10; }
        }

        // a picture of a mod, wherever it is in its folder; null, and why in the log
        static string PictureFile(Mod m, string id, string name, Logger log)
        {
            if (name.Length == 0)
                return null;
            var file = ModModelFiles.Own(m, Slash(name));
            if (file != null && Pictured.Contains(Path.GetExtension(file).ToLowerInvariant()))
                return file;
            log("Mod " + m.Name + ": the picture " + name + " of " + id + " has to be a .png, .jpg, .bmp or .tga inside the mod's folder.");
            return null;
        }

        static void ReadPaint(Mod m, Dictionary<string, object> d, ItemInfo i, Logger log)
        {
            i.View = Slash(Str(d, "viewModel", 120));
            i.Player = Slash(Str(d, "playerModel", 120));
            i.World = Slash(Str(d, "worldModel", 120));
            i.OwnHands = OwnHands(Str(d, "hands", 10));
            var id = Str(d, "id", 60);
            i.ViewPicture = PictureFile(m, id, Str(d, "viewTexture", 160), log);
            i.PlayerPicture = PictureFile(m, id, Str(d, "playerTexture", 160), log);
            if (d.TryGetValue("textures", out var t) && t is Dictionary<string, object> all)
                foreach (var kv in all)
                    if (PictureFile(m, id, kv.Value as string ?? "", log) is string file)
                        i.Textures[Regex.Replace(kv.Key, @"\.(bmp|tga)$", "", RegexOptions.IgnoreCase)] = file;
        }

        public static Bitmap PaintPicture(string file) => file == null ? null : file.EndsWith(".tga", StringComparison.OrdinalIgnoreCase) ? Tga(file) : Photo(file);

        // the engine takes sides that are powers of two
        static byte[] PaintBytes(Bitmap from)
        {
            int Side(int n) { int p = 16; while (p < 2048 && p * 1.42 < n) p *= 2; return p; }
            using (var b = new Bitmap(Side(from.Width), Side(from.Height), PixelFormat.Format32bppArgb))
            {
                using (var g = Graphics.FromImage(b))
                using (var edge = new ImageAttributes())
                {
                    edge.SetWrapMode(WrapMode.TileFlipXY); // (else its borders come out see-through)
                    g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                    g.CompositingMode = CompositingMode.SourceCopy;
                    g.DrawImage(from, new Rectangle(0, 0, b.Width, b.Height), 0, 0, from.Width, from.Height, GraphicsUnit.Pixel, edge);
                }
                return TgaBytes(b);
            }
        }

        // of the pictures of a model, the weapon's: not the hands', the biggest ("#512512hand.bmp": its size is in its name)
        public static int MainPicture(IList<(string Name, int W, int H)> all)
        {
            int best = -1;
            long most = -1;
            for (int i = 0; i < all.Count; i++)
            {
                var size = Regex.Match(all[i].Name, @"^#(\d{3})(\d{3})|^#(\d{4})(\d{4})");
                long area = size.Success && size.Groups[1].Success ? int.Parse(size.Groups[1].Value) * int.Parse(size.Groups[2].Value) : (long)all[i].W * all[i].H;
                if (!GunModel.IsHand(all[i].Name) && area > most)
                {
                    most = area;
                    best = i;
                }
            }
            return best;
        }

        // the rows of the game's table for these paints, and the items' pictures
        static void Paints(string game, List<ItemInfo> items, Dictionary<int, string[]> rows, Dictionary<string, Item> files, Dictionary<string, string> swaps, Logger log)
        {
            var paints = items.Where(i => i.Kind == "paint" && i.Pictured).ToList();
            if (paints.Count == 0)
                return;
            var temp = Path.Combine(Path.GetTempPath(), "csnz_mods_" + Guid.NewGuid().ToString("N").Substring(0, 8));
            try
            {
                string[] ModelsOf(int weapon)
                {
                    string name = ModelName(weapon, rows), res = rows[weapon][2].ToLowerInvariant();
                    return new[] { "models/v_" + name + ".mdl", "models/p_" + name + ".mdl", "models/w_" + name + ".mdl", "models/shop/s_weapon/s_" + res + ".mdl", "models/shop/s_weapon/s_" + name + ".mdl" }.Distinct().ToArray();
                }
                StudioSamples.Extract(game, temp, paints.Select(p => p.Weapon).Distinct().SelectMany(ModelsOf).SelectMany(m => new[] { m, Apart(m) }).Concat(new[] { PaintTable }));
                byte[] Bytes(string name) => File.Exists(Path.Combine(temp, name)) ? File.ReadAllBytes(Path.Combine(temp, name)) : null;
                // (the game reads one table: with Nexon's last paints in it, when they are here)
                var newer = NewContent.Table(game, "weaponpaint_texture.csv");
                var table = newer != null ? Latin.GetBytes(newer) : Bytes(PaintTable);
                if (table == null)
                {
                    log("The mods' paints with pictures can't be shown: the game's table of paints couldn't be read.");
                    return;
                }
                var text = Latin.GetString(table);
                // which of the pictures of a model the game's own paints change
                var known = text.Split('\n').Select(l => l.Trim().Split(',')).Where(c => c.Length == 4 && int.TryParse(c[1], out _))
                    .GroupBy(c => c[0], StringComparer.OrdinalIgnoreCase).ToDictionary(g => g.Key, g => g.Min(c => int.Parse(c[1])), StringComparer.OrdinalIgnoreCase);
                var more = new StringBuilder();
                foreach (var i in paints)
                {
                    var packed = new Dictionary<string, string>(); // a picture's file -> its name in the archive
                    int shown = 0;
                    foreach (var name in ModelsOf(i.Weapon))
                    {
                        var b = Bytes(name);
                        if (b == null || b.Length < 244 || Latin.GetString(b, 0, 4) != "IDST")
                            continue;
                        var head = Latin.GetString(b, 8, 64).Split('\0')[0];
                        var t = BitConverter.ToInt32(b, 180) == 0 ? Bytes(Apart(name)) : b;
                        if (t == null || t.Length < 244 || head.Length == 0)
                            continue;
                        int count = BitConverter.ToInt32(t, 180), at = BitConverter.ToInt32(t, 184);
                        if (count < 1 || count > 256 || at < 0 || (long)at + 80 * count > t.Length)
                            continue;
                        var has = Enumerable.Range(0, count).Select(k => (Name: Latin.GetString(t, at + 80 * k, 64).Split('\0')[0], W: BitConverter.ToInt32(t, at + 80 * k + 68), H: BitConverter.ToInt32(t, at + 80 * k + 72))).ToList();
                        var on = new Dictionary<int, string>();
                        var whole = name.StartsWith("models/v_") ? i.ViewPicture : i.PlayerPicture;
                        int main = known.TryGetValue(head, out int k0) && k0 < count ? k0 : MainPicture(has);
                        if (whole != null && main >= 0)
                            on[main] = whole;
                        for (int k = 0; k < count; k++)
                            if (i.Textures.TryGetValue(Regex.Replace(has[k].Name, @"\.(bmp|tga)$", "", RegexOptions.IgnoreCase), out var own))
                                on[k] = own;
                        if (i.Way == "replace")
                        {
                            // no item to put on: the game's model itself, with these on, in place of the game's
                            var painted = on.Count > 0 ? Repainted(t, on) : t;
                            var with = "models/csnzmods/r_" + i.Id + "_" + Path.GetFileName(t == b ? name : Apart(name)).ToLowerInvariant();
                            if (on.Count > 0 && Swap(swaps, t == b ? name : Apart(name), with, i, log))
                                files[with] = new Item { Name = with, Bytes = painted };
                            shown += on.Count;
                            continue;
                        }
                        foreach (var kv in on)
                        {
                            if (!packed.TryGetValue(kv.Value, out var inside))
                            {
                                using (var picture = PaintPicture(kv.Value))
                                    if (picture == null)
                                        log("Mod " + i.Mod.Name + ": " + Path.GetFileName(kv.Value) + " can't be used as the picture of a paint (up to 8 MB and 4096 pixels a side).");
                                    else
                                        files[inside = "csnzmods/paints/" + i.Number.ToString(CultureInfo.InvariantCulture) + "_" + packed.Count + ".tga"] = new Item { Name = inside, Bytes = PaintBytes(picture) };
                                packed[kv.Value] = inside;
                            }
                            if (inside == null)
                                continue;
                            more.Append(head).Append(',').Append(kv.Key).Append(',').Append(i.Number).Append(',').Append(inside).Append("\r\n");
                            shown++;
                        }
                        // its item's picture: the game's weapon with these on
                        if (name.StartsWith("models/v_") && on.Count > 0 && i.Icon == null && i.Drawn == null)
                            try
                            {
                                CsoModel.Plain(b);
                                var g = new GunModel(b, Bytes(Apart(name)), WeaponLength(i, rows));
                                foreach (var kv in on)
                                    using (var picture = PaintPicture(kv.Value))
                                        g.Paint(kv.Key, picture);
                                i.Drawn = g.Picture(235, 81, rows[i.Weapon][4] != "11" && rows[i.Weapon][4] != "6");
                            }
                            catch (Exception) { } // (the card with its name)
                    }
                    if (shown == 0)
                        log("Mod " + i.Mod.Name + ": the pictures of " + i.Id + " fit none of the models of " + ModelName(i.Weapon, rows) + (i.Textures.Count > 0 ? ": \"textures\" takes the names the pictures have inside the model" : "") + ".");
                }
                if (more.Length > 0)
                    files["csnzmods/paint_textures.csv"] = new Item { Name = "csnzmods/paint_textures.csv", Bytes = Latin.GetBytes(text.TrimEnd('\r', '\n') + "\r\n" + more) };
            }
            finally { try { Directory.Delete(temp, true); } catch { } }
        }

        // a picture as a .tga of 32 bits, not compressed
        public static byte[] TgaBytes(Bitmap bmp)
        {
            int w = bmp.Width, h = bmp.Height;
            var tga = new byte[18 + w * h * 4];
            tga[2] = 2;
            tga[12] = (byte)w; tga[13] = (byte)(w >> 8); tga[14] = (byte)h; tga[15] = (byte)(h >> 8);
            tga[16] = 32; tga[17] = 8;
            var data = bmp.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
            for (int y = 0; y < h; y++)
                Marshal.Copy(data.Scan0 + y * data.Stride, tga, 18 + (h - 1 - y) * w * 4, w * 4);
            bmp.UnlockBits(data);
            return tga;
        }
    }
}
