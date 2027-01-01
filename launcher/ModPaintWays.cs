using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ how one gets a mod's weapon paints ("get" of each of "paints")
    //   - "inventory" (without it too): the paint is in the inventory from the first start
    //   - "decoder": it comes out of the Custom Paint Jobs decoder of the Supply Depot (the server's custompaints.cpp)
    //   - "shop": for sale in the Mod Shop, for "price" medals (ModItemWays.cs)
    //   - "weapon": already on its weapon, which comes with the mod
    //   - "replace": the game's weapon looks like that, always. There's no item: the game's models are shown with it on, as "replace"
    //     does with whole files
    // The player can choose another one for all the paints of a mod (Mods window, Its paints...). That's kept in Mods\.paints.json,
    // not in the mod's folder, where an update of the mod would lose it.
    public static partial class Mods
    {
        public static readonly (string Way, string Text)[] PaintWays =
        {
            ("inventory", "In my inventory"), ("shop", "In the Mod Shop, for medals"), ("decoder", "In the Custom Paint Jobs decoder"), ("weapon", "On the weapon, with the weapon"), ("replace", "In place of the game's look"),
        };
        const string PaintDecoder = "custompaintdecoder"; // its name in Item.csv
        const int PaintDecoderItem = 7199;

        static string ChoicesFile(string game) => Path.Combine(Folder(game), ".paints.json");
        static string ChoiceKey(Mod m) => Path.GetFileName(m.Folder).TrimStart('_');
        static bool IsWay(string way) => PaintWays.Any(w => w.Way == way);

        static Dictionary<string, object> Choices(string game)
        {
            try
            {
                if (File.Exists(ChoicesFile(game)) && MiniJson.Parse(File.ReadAllText(ChoicesFile(game), Encoding.UTF8)) is Dictionary<string, object> all)
                    return new Dictionary<string, object>(all, StringComparer.OrdinalIgnoreCase);
            }
            catch { } // (a damaged file: as the mods say)
            return new Dictionary<string, object>(StringComparer.OrdinalIgnoreCase);
        }

        // what the player chose for a mod's paints; "": as the mod says
        public static string PaintChoice(string game, Mod m) => Choices(game).TryGetValue(ChoiceKey(m), out var v) && v is string way && IsWay(way) ? way : "";

        public static void ChoosePaints(string game, Mod m, string way)
        {
            lock (Gate)
            {
                var all = Choices(game);
                all.Remove(ChoiceKey(m));
                if (way.Length > 0)
                    all[ChoiceKey(m)] = way;
                File.WriteAllText(ChoicesFile(game), MiniJson.Serialize(all), new UTF8Encoding(false));
            }
        }

        // what the mod says, for the menu: null when its paints say different things
        public static string PaintDefault(Mod m)
        {
            var ways = Entries(m, "paints").Select(OwnWay).Distinct().ToList();
            return ways.Count == 1 ? ways[0] : null;
        }

        static string OwnWay(Dictionary<string, object> d)
        {
            var way = Str(d, "get", 20).ToLowerInvariant();
            return IsWay(way) ? way : "inventory";
        }

        static void ReadWay(Mod m, Dictionary<string, object> d, ItemInfo i, string choice, Logger log)
        {
            var said = Str(d, "get", 20).ToLowerInvariant();
            if (said.Length > 0 && !IsWay(said))
                log("Mod " + m.Name + ": the paint " + Str(d, "id", 60) + ": \"get\" can be inventory, shop, decoder, weapon or replace.");
            i.Way = choice.Length > 0 ? choice : OwnWay(d);
            i.WayChosen = choice.Length > 0;
        }

        static string Apart(string model) => Regex.Replace(model, @"\.mdl$", "T.mdl", RegexOptions.IgnoreCase);

        // the paints with models of their own that replace the game's
        static void SwapModels(List<ItemInfo> items, Dictionary<int, string[]> rows, Dictionary<string, Item> files, Dictionary<string, string> swaps, Logger log)
        {
            foreach (var i in items.Where(i => i.Way == "replace"))
                foreach (var (kind, model) in new[] { ("v_", i.View), ("p_", i.Player.Length > 0 ? i.Player : i.Hands ?? ""), ("w_", i.World) })
                {
                    if (model.Length == 0)
                        continue;
                    var file = "models/" + kind + ModelName(i.Weapon, rows) + ".mdl";
                    if (!Swap(swaps, file, model, i, log))
                        continue;
                    if (files.ContainsKey(Apart(model)))
                        Swap(swaps, Apart(file), Apart(model), i, log);
                }
        }

        static bool Swap(Dictionary<string, string> swaps, string file, string with, ItemInfo i, Logger log)
        {
            file = file.ToLowerInvariant();
            with = with.ToLowerInvariant();
            if (swaps.TryGetValue(file, out var other) && other != with)
            {
                if (other.StartsWith(("models/csnzmods/r_" + i.Id + "_").ToLowerInvariant())) // (its own picture for that one)
                    return false;
                log("Mod " + i.Mod.Name + ": something else replaces " + file + " too, that one is used and not the paint " + BareId(i.Id) + ".");
                return false;
            }
            swaps[file] = with;
            return true;
        }

        // the game's model (or the file of its textures) with pictures of a mod on some of them. Its sizes stay: the corners of the
        // triangles are counted in dots of the texture
        static byte[] Repainted(byte[] model, Dictionary<int, string> on)
        {
            var b = (byte[])model.Clone();
            CsoModel.Plain(b);
            int count = BitConverter.ToInt32(b, 180), at = BitConverter.ToInt32(b, 184);
            foreach (var kv in on)
            {
                if (kv.Key < 0 || kv.Key >= count)
                    continue;
                int o = at + 80 * kv.Key, flags = BitConverter.ToInt32(b, o + 64), w = BitConverter.ToInt32(b, o + 68), h = BitConverter.ToInt32(b, o + 72), data = BitConverter.ToInt32(b, o + 76);
                if (b[o] == '#' || w < 1 || h < 1 || w > 4096 || h > 4096 || data < 0 || (long)data + w * h + 768 > b.Length)
                    continue;
                using (var picture = PaintPicture(kv.Value))
                    if (picture != null)
                        Colours256(picture, w, h, (flags & 64) != 0, b, data);
            }
            return b;
        }

        // a picture as the models have them: a number of 256 colours for each dot, then the colours. "holes": the last one can't be seen
        internal static void Colours256(Bitmap from, int w, int h, bool holes, byte[] to, int at)
        {
            var px = new byte[w * h * 4];
            using (var b = new Bitmap(w, h, PixelFormat.Format32bppArgb))
            {
                using (var g = Graphics.FromImage(b))
                using (var edge = new ImageAttributes())
                {
                    edge.SetWrapMode(WrapMode.TileFlipXY);
                    g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                    g.CompositingMode = CompositingMode.SourceCopy;
                    g.DrawImage(from, new Rectangle(0, 0, w, h), 0, 0, from.Width, from.Height, GraphicsUnit.Pixel, edge);
                }
                var d = b.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
                for (int y = 0; y < h; y++)
                    Marshal.Copy(d.Scan0 + y * d.Stride, px, y * w * 4, w * 4);
                b.UnlockBits(d);
            }
            bool Hole(int i) => holes && px[4 * i + 3] < 128;
            // how many dots there are of each colour (of 32768), and their sum: the colours of the palette are the real ones' middle
            var many = new int[32768];
            var sums = new long[3][] { new long[32768], new long[32768], new long[32768] };
            int Of(int i) => px[4 * i + 2] >> 3 << 10 | px[4 * i + 1] >> 3 << 5 | px[4 * i] >> 3;
            for (int i = 0; i < w * h; i++)
                if (!Hole(i))
                {
                    int c = Of(i);
                    many[c]++;
                    for (int k = 0; k < 3; k++)
                        sums[k][c] += px[4 * i + 2 - k];
                }
            // the box with most in it, by its longest side, is cut in two until there are enough
            var boxes = new List<int[]> { Enumerable.Range(0, 32768).Where(c => many[c] > 0).ToArray() };
            int Part(int c, int k) => c >> (10 - 5 * k) & 31;
            var weight = new List<(double Size, int Side)>();
            (double, int) Weigh(int[] box)
            {
                if (box.Length < 2)
                    return (0, 0);
                long dots = box.Sum(c => (long)many[c]);
                var spans = Enumerable.Range(0, 3).Select(k => box.Max(c => Part(c, k)) - box.Min(c => Part(c, k))).ToArray();
                int side = Array.IndexOf(spans, spans.Max());
                return (Math.Sqrt(dots) * spans[side], side);
            }
            weight.Add(Weigh(boxes[0]));
            int most = holes ? 255 : 256;
            while (boxes.Count < most)
            {
                int best = 0;
                for (int i = 1; i < boxes.Count; i++)
                    if (weight[i].Size > weight[best].Size)
                        best = i;
                if (weight[best].Size <= 0)
                    break;
                int side = weight[best].Side;
                var box = boxes[best].OrderBy(c => Part(c, side)).ToArray();
                long half = box.Sum(c => (long)many[c]) / 2, seen = 0;
                int cut = 0;
                while (cut < box.Length - 1 && (seen += many[box[cut]]) < half)
                    cut++;
                cut = Math.Max(1, Math.Min(box.Length - 1, cut + 1));
                boxes[best] = box.Take(cut).ToArray();
                boxes.Add(box.Skip(cut).ToArray());
                weight[best] = Weigh(boxes[best]);
                weight.Add(Weigh(boxes[boxes.Count - 1]));
            }
            var number = new byte[32768];
            for (int i = 0; i < 256; i++)
            {
                var box = i < boxes.Count ? boxes[i] : new int[0];
                long dots = box.Sum(c => (long)many[c]);
                for (int k = 0; k < 3 && (dots > 0 || !(holes && i == 255)); k++) // (the hole's colour stays)
                    to[at + w * h + 3 * i + k] = dots > 0 ? (byte)(box.Sum(c => sums[k][c]) / dots) : (byte)0;
                foreach (int c in box)
                    number[c] = (byte)i;
            }
            for (int i = 0; i < w * h; i++)
                to[at + i] = Hole(i) ? (byte)255 : number[Of(i)];
        }

        // the decoders' pictures: the game's in other colours, in the game and in the web shop
        static void DecoderPictures(string game, List<ItemInfo> items, Dictionary<string, Item> files, Logger log)
        {
            if (items.Any(i => InDecoder(i) && i.Kind == "paint"))
                DecoderPicture(game, "paintdecoder", PaintDecoder, PaintDecoderItem, files, log);
            if (items.Any(i => InDecoder(i) && i.Kind != "paint" && i.Kind != "character"))
                DecoderPicture(game, "decoder", ModDecoder, ModDecoderItem, files, log);
            if (items.Any(i => InDecoder(i) && i.Kind == "character"))
                DecoderPicture(game, "decoder", CharacterDecoder, CharacterDecoderItem, files, log);
        }

        static void DecoderPicture(string game, string like, string name, int item, Dictionary<string, Item> files, Logger log)
        {
            string from = "gfx/vgui/basket/" + like + ".tga", to = "gfx/vgui/basket/" + name + ".tga";
            var temp = Path.Combine(Path.GetTempPath(), "csnz_mods_" + Guid.NewGuid().ToString("N").Substring(0, 8));
            try
            {
                StudioSamples.Extract(game, temp, new[] { from });
                using (var b = Tga(Path.Combine(temp, from)))
                {
                    if (b == null)
                        return; // (botassist shows the game's: model_aliases.inl)
                    for (int y = 0; y < b.Height; y++)
                        for (int x = 0; x < b.Width; x++)
                        {
                            var c = b.GetPixel(x, y);
                            if (item == ModDecoderItem || item == CharacterDecoderItem) // (all of it greener, or golden)
                            {
                                int most = Math.Max(c.R, Math.Max(c.G, c.B)), least = Math.Min(c.R, Math.Min(c.G, c.B));
                                int little = least + (most - least) / 5, half = least + (most - least) * 3 / 5;
                                b.SetPixel(x, y, item == ModDecoderItem ? Color.FromArgb(c.A, little, most, half) : Color.FromArgb(c.A, most, half, little));
                                continue;
                            }
                            // its red light turns into violet and blue, from left to right
                            int red = c.R - Math.Max(c.G, c.B);
                            if (red <= 0)
                                continue;
                            double t = (double)x / b.Width;
                            b.SetPixel(x, y, Color.FromArgb(c.A, (int)(c.R - red * t * 0.9), Math.Min(255, (int)(c.G + red * t * 0.55)), Math.Min(255, c.B + red)));
                        }
                    files[to] = new Item { Name = to, Bytes = TgaBytes(b) };
                    var web = Path.Combine(Paths.Mod, "web", "shop", "icons");
                    if (Directory.Exists(web))
                        b.Save(Path.Combine(web, item + ".png"), ImageFormat.Png);
                }
            }
            catch (Exception ex) { log("The decoder of the mods (" + name + ") has the picture of the game's (" + ex.Message + ")."); }
            finally { try { Directory.Delete(temp, true); } catch { } }
        }
    }
}
