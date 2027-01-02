using System;
using System.Collections.Generic;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ how one gets what a mod brings: weapons, characters, accessories, pets
    // "get" of each one in mod.json, or of the whole mod at its first level; "price" goes with "shop", in medals
    //   - "inventory" (without it too): in the inventory from the first start
    //   - "shop": for sale in the Mod Shop, a pass of the game's shop (the server's warbondmanager.cpp)
    //   - "decoder": it comes out of the Mod Decoder of the Supply Depot, or of the Mod Character Decoder (custompaints.cpp)
    //   - "both": the two
    // The player has the last word, for a mod or for all of them (Mods window). That's kept in Mods\.items.json, not in the mod's
    // folder, where an update of the mod would lose it. The paints have their own choice too (ModPaintWays.cs), which goes first.
    public static partial class Mods
    {
        public static readonly (string Way, string Text)[] ItemWays =
        {
            ("inventory", "In my inventory"), ("shop", "In the Mod Shop, for medals"), ("decoder", "In the decoder of the mods"),
            ("both", "In the Mod Shop and in the decoder"),
        };
        public const string EveryMod = "*";
        const int ModDecoderItem = 7198;
        const string ModDecoder = "moditemdecoder"; // its name in Item.csv
        const int CharacterDecoderItem = 7197;
        const string CharacterDecoder = "modchardecoder";
        const int DearestItem = 10000;              // the most medals anyone can pay (the server's limit too)

        // about what the game's own passes ask for the same kind of thing
        static int UsualPrice(string kind) => kind == "gun" ? 150 : kind == "knife" ? 100 : kind == "character" ? 175 : kind == "pet" ? 100 : kind == "music" ? 75 : 50;

        static string ItemChoicesFile(string game) => Path.Combine(Folder(game), ".items.json");
        static bool IsItemWay(string way) => ItemWays.Any(w => w.Way == way);

        static Dictionary<string, string> ItemChoices(string game)
        {
            var r = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            try
            {
                if (File.Exists(ItemChoicesFile(game)) && MiniJson.Parse(File.ReadAllText(ItemChoicesFile(game), Encoding.UTF8)) is Dictionary<string, object> all)
                    foreach (var kv in all)
                        if (kv.Value is string way && IsItemWay(way))
                            r[kv.Key] = way;
            }
            catch { } // (a damaged file: as the mods say)
            return r;
        }

        // what the player chose for a mod (null: for all of them); "": as the mod says
        public static string ItemChoice(string game, Mod m) => ItemChoices(game).TryGetValue(m == null ? EveryMod : ChoiceKey(m), out var way) ? way : "";

        // for all of them: the choices made for single mods go, so that everything really is in the same place
        public static void ChooseItems(string game, Mod m, string way)
        {
            lock (Gate)
            {
                var all = m == null ? new Dictionary<string, string>() : ItemChoices(game);
                all.Remove(m == null ? EveryMod : ChoiceKey(m));
                if (way.Length > 0)
                    all[m == null ? EveryMod : ChoiceKey(m)] = way;
                File.WriteAllText(ItemChoicesFile(game), MiniJson.Serialize(all.ToDictionary(kv => kv.Key, kv => (object)kv.Value)), new UTF8Encoding(false));
            }
        }

        public static bool HasItems(Mod m) => !m.Ours && ItemKinds.Any(k => Entries(m, k).Any());
        static readonly string[] ItemKinds = { "weapons", "characters", "accessories", "pets", "musicKits" };

        // nothing to see: GameBanana has a section of its own for those (GameBanana.cs)
        public static bool OnlySounds(Mod m) => m.Tags.Intersect(new[] { "Sounds", "Music" }).Any() && m.PluginNames.Count == 0 && !m.Tags.Intersect(new[]
            { "Maps", "Studio Maps", "Weapons", "Characters", "Accessories", "Pets", "Zombies", "Enemies", "Paints", "Models", "Sprites", "Textures" }).Any();

        // what the mod says, for the menu: null when its things say different ways
        public static string ItemDefault(Mod m)
        {
            var ways = ItemKinds.SelectMany(k => Entries(m, k)).Select(d => SaidWay(m, d)).Distinct().ToList();
            return ways.Count == 1 ? ways[0] : null;
        }

        public static bool Sells(Mod m) => ItemKinds.SelectMany(k => Entries(m, k)).Any(d => SaidWay(m, d) != "inventory");

        static string SaidWay(Mod m, Dictionary<string, object> d)
        {
            foreach (var from in new[] { d, m.Json })
            {
                var way = Str(from, "get", 20).ToLowerInvariant();
                if (IsItemWay(way))
                    return way;
            }
            return "inventory";
        }

        static void ReadItemWay(Mod m, Dictionary<string, object> d, ItemInfo i, Dictionary<string, string> choices, Logger log)
        {
            string choice = m.Ours ? "" // (the project's own: as its mod.json says, whatever's chosen for the player's mods)
                : choices.TryGetValue(ChoiceKey(m), out var one) ? one : choices.TryGetValue(EveryMod, out var all) ? all : "";
            if (i.Kind != "paint")
            {
                var said = Str(d, "get", 20).ToLowerInvariant();
                if (said.Length > 0 && !IsItemWay(said))
                    log("Mod " + m.Name + ": " + Str(d, "id", 60) + ": \"get\" can be inventory, shop, decoder or both.");
                i.Way = choice.Length > 0 ? choice : SaidWay(m, d);
                i.WayChosen = choice.Length > 0;
            }
            else if (!i.WayChosen && choice.Length > 0 && i.Way != "replace") // (that one isn't an item)
            {
                i.Way = choice;
                i.WayChosen = true;
            }
            i.Price = UsualPrice(i.Kind);
            foreach (var from in new[] { m.Json, d })
                if (from.TryGetValue("price", out var price))
                    try { i.Price = (int)Math.Max(0, Math.Min(DearestItem, Convert.ToDouble(price, CultureInfo.InvariantCulture))); }
                    catch (Exception) { log("Mod " + m.Name + ": " + Str(d, "id", 60) + ": \"price\" isn't a number."); }
        }

        static bool InShop(ItemInfo i) => i.Way == "shop" || i.Way == "both";
        static bool InDecoder(ItemInfo i) => i.Way == "decoder" || i.Way == "both";

        // for the server (CustomItems.json): only the ones that aren't just given. The key has no number: that can change
        static Dictionary<string, object> Ways(List<ItemInfo> items) => items.Where(i => InDecoder(i) || InShop(i) || (i.Kind == "paint" && i.Way == "weapon"))
            .ToDictionary(i => i.Number.ToString(CultureInfo.InvariantCulture), i => (object)new Dictionary<string, object>
            {
                { "how", i.Way == "both" ? "shop" : i.Way }, { "decoder", InDecoder(i) }, { "key", (i.Kind == "paint" ? "" : (i.Kind == "gun" || i.Kind == "knife" ? "weapon" : i.Kind.StartsWith("pet") ? "pet" : i.Kind) + ":") + BareId(i.Id) },
                { "chosen", i.WayChosen }, { "price", i.Price },
            });

        // the pictures of what's for sale, for the shop's page: the same ones the inventory has
        static void ShopPictures(List<ItemInfo> items, Dictionary<string, Item> files, Logger log)
        {
            var web = Path.Combine(Paths.Mod, "web", "shop", "icons");
            if (!items.Any(InShop))
                return;
            var temp = Path.Combine(Path.GetTempPath(), "csnz_mods_" + Guid.NewGuid().ToString("N").Substring(0, 8) + ".tga");
            try
            {
                Directory.CreateDirectory(web);
                foreach (var i in items.Where(InShop))
                    if (files.TryGetValue("gfx/vgui/basket/" + i.Res + ".tga", out var f) && f.Bytes != null)
                    {
                        File.WriteAllBytes(temp, f.Bytes);
                        using (var b = Tga(temp))
                            b?.Save(Path.Combine(web, i.Number.ToString(CultureInfo.InvariantCulture) + ".png"), ImageFormat.Png);
                    }
            }
            catch (Exception ex) { log("The Mod Shop has no pictures (" + ex.Message + ")."); }
            finally { try { File.Delete(temp); } catch { } }
        }
    }
}
