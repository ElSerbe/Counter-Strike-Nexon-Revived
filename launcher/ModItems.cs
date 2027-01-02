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
    // ------------------------------------------------------------ what the mods add, as items of the game
    // Every weapon, character, accessory and pet of the mods that are on gets a row of Item.csv of its own, copied from an item
    // of the game: it's in the inventory with its name and picture, it's equipped there, and the buy menu (which lists what the
    // player owns) sells it. Three places take it:
    //   - the server: Data\CustomItems.json (manager/customitems.cpp), the rows, the texts, and every number ever given;
    //   - botassist, from the archive: csnzmods/items.json (mod_items.inl), which item is which weapon or look of a mod.json;
    //   - the game, from the archive: the items' pictures, and the game's table of accessories with ours after it.
    // An item's number comes from its id, so the same mod has the same numbers on every PC (but for a rare clash).
    public static partial class Mods
    {
        const int MaxItems = 1500, ClassCell = 7;
        static readonly int[][] ItemNumbers = { new[] { 6161, 7000 }, new[] { 7219, 8000 }, new[] { 1057, 2000 } }; // free in Item.csv
        static string ItemsFile => Path.Combine(Paths.ServerBin, "Data", "CustomItems.json");
        // mod.json's "carrier" -> the game's item (botassist custom_guns.inl, g_cgCarriers)
        static readonly Dictionary<string, int> CarrierItems = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase)
        {
            { "glock18", 3 }, { "usp", 6 }, { "p228", 2 }, { "deagle", 4 }, { "fiveseven", 5 }, { "elite", 1 }, { "m3", 7 }, { "xm1014", 8 }, { "tmp", 9 },
            { "mac10", 10 }, { "p90", 11 }, { "mp5", 12 }, { "mp5navy", 12 }, { "ump45", 13 }, { "famas", 20 }, { "galil", 23 }, { "ak47", 21 }, { "m4a1", 15 },
            { "aug", 16 }, { "sg552", 19 }, { "scout", 17 }, { "awp", 14 }, { "sg550", 18 }, { "g3sg1", 22 }, { "m249", 24 }, { "hegrenade", 31 }, { "grenade", 31 },
            { "knife", 161 },
        };

        // any other gun of the game, by its name in Item.csv: "janus7" (custom_guns_game.inl). Not the melee weapons nor the grenades
        static bool GameGun(string[] r) => r.Length > ClassCell && r[3] == "Equipment" && Regex.IsMatch(r[4], "^[1-6]$") && int.TryParse(r[5], out int n) && n > 0 && n < 2000 &&
            Regex.IsMatch(r[2], @"^[A-Za-z0-9_\-]{1,40}$") && !Regex.IsMatch(r[2], "^(nightvision|kevlar|kevlar_helmet|defuser)$", RegexOptions.IgnoreCase);

        // the melee weapons and the grenades of the game, but for the plain ones (their carriers are "knife" and "hegrenade") and those of a mode
        static bool GameBlade(string[] r) => r.Length > ClassCell && r[3] == "Equipment" && r[4] == "11" && r[0] != "161" && Regex.IsMatch(r[2], @"^[A-Za-z0-9_\-]{1,40}$") &&
            !Regex.IsMatch(r[2], "^(standalone|vxl|zsh_|zhe|zbs64)", RegexOptions.IgnoreCase);
        static bool GameGrenade(string[] r) => r.Length > ClassCell && r[3] == "Equipment" && r[4] == "6" &&
            Regex.IsMatch(r[2], "^(cartfrag|holybomb|holybomb_ex|holybombzhc|sfgrenade|chaingren|stickybomb|y20s1grenade|ignitebomb)$", RegexOptions.IgnoreCase);

        // what a carrier is: "melee", "grenade" or "gun"
        static Dictionary<string, string> others;
        internal static string CarrierKind(string carrier)
        {
            carrier = carrier.ToLowerInvariant();
            if (carrier.StartsWith("weapon_"))
                carrier = carrier.Substring(7);
            if (others == null)
                others = File.ReadAllText(Path.Combine(Paths.ServerBin, "Data", "Item.csv"), Latin).Split(new[] { "\r\n" }, StringSplitOptions.RemoveEmptyEntries).Skip(2).Select(Cells)
                    .Where(r => GameBlade(r) || GameGrenade(r)).GroupBy(r => r[2].ToLowerInvariant()).ToDictionary(g => g.Key, g => GameBlade(g.First()) ? "melee" : "grenade");
            return carrier.Length == 0 || carrier == "knife" ? "melee" : carrier == "hegrenade" || carrier == "grenade" ? "grenade" : others.TryGetValue(carrier, out var kind) ? kind : "gun";
        }

        internal static bool IsPistol(string carrier) => Regex.IsMatch(carrier, "^(glock18|usp|p228|deagle|fiveseven|elite)$") || (!CarrierItems.ContainsKey(carrier) &&
            File.ReadAllText(Path.Combine(Paths.ServerBin, "Data", "Item.csv"), Latin).Split(new[] { "\r\n" }, StringSplitOptions.RemoveEmptyEntries).Skip(2).Select(Cells)
                .Any(r => GameGun(r) && r[4] == "1" && r[2].Equals(carrier, StringComparison.OrdinalIgnoreCase)));

        internal static List<(string Value, string Text)> Guns(string game, bool all = true)
        {
            var names = GameModels.Names(game);
            var classics = new HashSet<int>(CarrierItems.Values);
            return File.ReadAllText(Path.Combine(Paths.ServerBin, "Data", "Item.csv"), Latin).Split(new[] { "\r\n" }, StringSplitOptions.RemoveEmptyEntries).Skip(2).Select(Cells)
                .Where(r => (GameGun(r) || (all && (GameBlade(r) || GameGrenade(r)))) && int.TryParse(r[0], out int n) && !classics.Contains(n) && !CarrierItems.ContainsKey(r[2]))
                .Select(r => (Value: r[2].ToLowerInvariant(), Text: names.TryGetValue(r[2], out var n) ? n + " (" + r[2].ToLowerInvariant() + ")" : r[2]))
                .GroupBy(c => c.Value).Select(g => g.First()).OrderBy(c => c.Text, StringComparer.OrdinalIgnoreCase).ToList();
        }

        class ItemInfo
        {
            public string Kind = "", Id = "", Title = "", About = "", Like = "", Place = "", View = "", Player = "";
            public int Base, Number; // the item of the game it's copied from, its own
            public Mod Mod;
            public string Icon;      // the mod's own picture of it
            public string HudIcon, KillIcon, HudText = "", ClassPicture, Portrait; // and in the match (ModPictures.cs)
            public List<string> PictureHide; // parts of its model that aren't in the pictures taken of it; null: the hands
            public Bitmap Flat;      // a weapon from its side, made from its model
            public List<string> Faces = new List<string>(); // the names a character's pictures go by in the match
            public readonly string[] AmmoIcons = new string[2]; // of its bullets and of its second ammunition (ModSprites.cs)
            public string Hands;     // the model made for whoever holds it, when the mod has none
            public Bitmap Drawn;     // its picture, made from its model
            public string World = "", ViewPicture, PlayerPicture; // a paint's (ModPaints.cs)
            public int Weapon;       // the game's weapon it's for
            public string Way = "";  // and how the player gets it (ModPaintWays.cs)
            public bool WayChosen;   // by the player
            public int Price;        // in the Mod Shop, in medals (ModItemWays.cs)
            public string HandPicture; // a character's hands (ModHands.cs)
            public bool OwnHands;      // a weapon keeps the arms its model has (HandSwap.cs); a character, the game's gloves
            public object Places;      // and where it wears the game's accessories
            public string Ability = ""; // and what it can do: "heal", a number, or a character of the game's
            public bool Woman;
            public string From = ""; // a model of the game's its body is taken of, without what's in "hide", so many times as big
            public List<string> FromHide = new List<string>();
            public double FromScale = 1;
            public readonly int[] Levels = new int[5]; // a character's most of health, damage, speed, armor and ammunition in the scenarios, 0: its class's
            public readonly Dictionary<string, string> Textures = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            public bool Pictured => ViewPicture != null || PlayerPicture != null || Textures.Count > 0;
            public bool Native;      // an accessory of the game's: the game itself puts it on
            public string Music = ""; // a music kit's songs (ModMusic.cs), and how long each moment's last
            public object Seconds;
            public string Res => "csnzmod" + Number.ToString(CultureInfo.InvariantCulture);
        }

        static IEnumerable<Dictionary<string, object>> Entries(Mod m, string key) =>
            m.Json.TryGetValue(key, out var all) && all is System.Collections.IEnumerable l && !(all is string)
                ? l.OfType<Dictionary<string, object>>() : Enumerable.Empty<Dictionary<string, object>>();

        // where the mods' characters wear the game's accessories (accessory_places.inl), by the name of their model
        static Dictionary<string, object> WornPlaces(List<ItemInfo> items)
        {
            var r = new Dictionary<string, object>();
            foreach (var i in items.Where(i => i.Kind == "character" && i.Player.Length > 0))
                r[Path.GetFileNameWithoutExtension(i.Player).ToLowerInvariant()] = i.Places ?? new Dictionary<string, object>();
            return r;
        }

        static bool Is(Dictionary<string, object> d, string key, bool value) => d.TryGetValue(key, out var v) && v is bool b && b == value;

        // the game's characters a mod's can be on ("class"), those with an ability of their own first
        internal static List<(string Value, string Text)> Classes(string game)
        {
            var names = GameModels.Names(game);
            return File.ReadAllText(Path.Combine(Paths.ServerBin, "Data", "Item.csv"), Latin).Split(new[] { "\r\n" }, StringSplitOptions.RemoveEmptyEntries).Skip(2).Select(Cells)
                .Where(r => r.Length > ClassCell && r[4] == "7" && r[2].Length > 0)
                .Select(r => (Value: r[2].ToLowerInvariant(), Text: (names.TryGetValue(r[2], out var n) ? n : r[2]) + (r[ClassCell] == "2" ? " (CT)" : " (T)")))
                .GroupBy(c => c.Value).Select(g => g.First()).OrderBy(c => c.Value.StartsWith("buffclass") ? 0 : 1).ThenBy(c => c.Text, StringComparer.OrdinalIgnoreCase).ToList();
        }

        // a row of the table by its commas (some cells are quoted and have commas inside)
        static string[] Cells(string row)
        {
            var cells = new List<string>();
            int from = 0;
            bool quoted = false;
            for (int i = 0; i <= row.Length; i++)
                if (i == row.Length || (row[i] == ',' && !quoted))
                {
                    cells.Add(row.Substring(from, i - from));
                    from = i + 1;
                }
                else if (row[i] == '"')
                    quoted = !quoted;
            return cells.ToArray();
        }

        // told apart from the game's own: every id ends in _m and every name in (Mod), whatever mod.json says (botassist does the
        // same, custom_weapons.inl). An item's number comes from the id without it: the ones given before are kept
        static string BareId(string id)
        {
            id = id.ToLowerInvariant();
            return id.Length > 2 && id.EndsWith("_m", StringComparison.Ordinal) ? id.Substring(0, id.Length - 2) : id;
        }
        static string ModId(string id) => id.Length == 0 ? id : BareId(id) + "_m";
        static string ModTitle(string name) => name.EndsWith("(mod)", StringComparison.OrdinalIgnoreCase) ? name : name + " (Mod)";

        static List<ItemInfo> FindItems(List<Mod> mods, Dictionary<int, string[]> rows, Dictionary<string, object> ways, Dictionary<string, string> itemWays, Logger log)
        {
            var found = new Dictionary<string, ItemInfo>(); // (the same id in two mods: the last one, as botassist does)
            var guns = rows.Values.Where(r => GameGun(r) || GameBlade(r) || GameGrenade(r)).GroupBy(r => r[2].ToLowerInvariant()).ToDictionary(g => g.Key, g => int.Parse(g.First()[0]));
            var classes = rows.Values.Where(r => r[4] == "7").GroupBy(r => r[2].ToLowerInvariant()).ToDictionary(g => g.Key, g => int.Parse(g.First()[0]));
            void Add(Mod m, Dictionary<string, object> d, ItemInfo i)
            {
                i.Mod = m;
                i.Id = m.Ours ? BareId(Str(d, "id", 60)) : ModId(Str(d, "id", 60));
                i.Title = Clean(Str(d, "name", 60).Length > 0 ? Str(d, "name", 60) : BareId(i.Id));
                if (!m.Ours)
                    i.Title = ModTitle(i.Title);
                var about = Clean(Str(d, "description", 500));
                i.About = m.Ours ? about : (about.Length > 0 ? about + " " : "") + "(From the mod " + Clean(m.Name) + ")";
                ReadItemWay(m, d, i, itemWays, log);
                if (i.Id.Length == 0 || Is(d, "item", false) || !rows.ContainsKey(i.Base))
                    return;
                var icon = Str(d, "icon", 120).Replace('\\', '/');
                if (icon.Length > 0)
                {
                    var file = Path.GetFullPath(Path.Combine(m.Folder, icon));
                    if (Regex.IsMatch(icon, @"\.(png|jpe?g)$", RegexOptions.IgnoreCase) && file.StartsWith(m.Folder + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase) && File.Exists(file))
                        i.Icon = file;
                    else
                        log("Mod " + m.Name + ": the icon of " + i.Id + " (" + icon + ") has to be a .png or .jpg inside the mod's folder.");
                }
                found[i.Kind + ":" + i.Id] = i;
            }
            // a character with no "class" goes on one of these, a different one each while there are: the game tells them apart in
            // a match only by the class (#272)
            var bodies = new Dictionary<string, int[]>
            {
                { "t", new[] { 41, 40, 43, 44, 42 } }, { "ct", new[] { 51, 49, 50, 53, 52 } }, // Terror..., GIGN... (last, the two on which the game makes some hats 4 and 5 times bigger)
                { "t female", new[] { 155, 153, 154, 433 } }, { "ct female", new[] { 151, 152, 419 } }, // Yuri..., Natasha...
            };
            var given = bodies.Keys.ToDictionary(k => k, k => 0);
            foreach (var m in mods.OrderBy(m => Path.GetFileName(m.Folder), StringComparer.Ordinal))
            {
                foreach (var d in Entries(m, "weapons"))
                {
                    var carrier = Str(d, "carrier", 40).ToLowerInvariant();
                    if (carrier.StartsWith("weapon_"))
                        carrier = carrier.Substring(7);
                    if (carrier.Length == 0)
                        carrier = "knife";
                    if (!CarrierItems.TryGetValue(carrier, out int item) && !guns.TryGetValue(carrier, out item))
                    {
                        log("Mod " + m.Name + ": the carrier of " + Str(d, "id", 60) + " (" + carrier + ") isn't a gun of the game.");
                        continue;
                    }
                    if (Str(d, "viewModel", 120).Length == 0)
                        continue; // (botassist leaves it out too, and says why)
                    var it = new ItemInfo { Kind = item == 161 ? "knife" : "gun", Base = item, View = Slash(Str(d, "viewModel", 120)), Player = Slash(Str(d, "playerModel", 120)) };
                    for (int k = 0; k < 2 && it.Kind == "gun"; k++)
                        if (d.TryGetValue(k == 0 ? "gun" : "altShot", out var part) && part is Dictionary<string, object> p)
                            it.AmmoIcons[k] = PictureFile(m, Str(d, "id", 60), Str(p, "ammoIcon", 160), log);
                    it.HudIcon = PictureFile(m, Str(d, "id", 60), Str(d, "hudIcon", 160), log);
                    it.KillIcon = PictureFile(m, Str(d, "id", 60), Str(d, "killIcon", 160), log);
                    it.HudText = Clean(Str(d, "hudText", 17));
                    it.OwnHands = OwnHands(Str(d, "hands", 10));
                    it.PictureHide = PictureHide(d);
                    Add(m, d, it);
                }
                foreach (var d in Entries(m, "characters"))
                {
                    var team = Str(d, "team", 10).ToLowerInvariant();
                    bool terrorist = team == "t" || team == "terrorist" || team == "terrorists";
                    // (a "class" of the other team: an ordinary soldier of its own, and botassist gives it that one's ability)
                    var ability = d.TryGetValue("ability", out var what) ? (what as string ?? Convert.ToString(what, CultureInfo.InvariantCulture) ?? "").Trim().ToLowerInvariant() : "";
                    if (!classes.TryGetValue(Str(d, "class", 40).ToLowerInvariant(), out int item) || (team.Length > 0 && rows[item][ClassCell] != (terrorist ? "1" : "2")))
                    {
                        if (ability.Length == 0)
                            ability = Str(d, "class", 40).ToLowerInvariant();
                        var body = (terrorist ? "t" : "ct") + (Str(d, "hands", 10).ToLowerInvariant() == "female" ? " female" : "");
                        item = bodies[body][given[body]++ % bodies[body].Length];
                    }
                    var who = new ItemInfo
                    {
                        Kind = "character", Base = item, Ability = ability.Length <= 40 ? ability : "", Player = Slash(Str(d, "model", 120)), Woman = Str(d, "hands", 10).ToLowerInvariant() == "female",
                        OwnHands = GameHands(Str(d, "handTexture", 160)), HandPicture = GameHands(Str(d, "handTexture", 160)) ? null : PictureFile(m, Str(d, "id", 60), Str(d, "handTexture", 160), log),
                        ClassPicture = PictureFile(m, Str(d, "id", 60), Str(d, "classPicture", 160), log), Portrait = PictureFile(m, Str(d, "id", 60), Str(d, "portrait", 160), log)
                    };
                    who.From = Slash(Str(d, "from", 120)).ToLowerInvariant();
                    if (who.From.Length > 0 && !Regex.IsMatch(who.From, @"^models/[ -~]+\.mdl$"))
                    {
                        log("Mod " + m.Name + ": " + Str(d, "id", 60) + ": \"from\" has to be a model of the game's (models/monster/bot_light.mdl).");
                        who.From = "";
                    }
                    if (d.TryGetValue("fromHide", out var hide))
                        who.FromHide = (hide is System.Collections.IList some ? some.OfType<string>() : new[] { hide as string ?? "" }).Where(h => h.Length > 0).ToList();
                    if (d.TryGetValue("fromScale", out var times))
                        try { who.FromScale = Math.Max(0.25, Math.Min(4, Convert.ToDouble(times, CultureInfo.InvariantCulture))); }
                        catch (Exception) { log("Mod " + m.Name + ": " + Str(d, "id", 60) + ": \"fromScale\" isn't a number."); }
                    if (d.TryGetValue("places", out var places) && places is Dictionary<string, object>)
                        who.Places = places;
                    if (d.TryGetValue("scenario", out var levels) && levels is Dictionary<string, object> of)
                        for (int k = 0; k < 5; k++)
                            if (of.TryGetValue(LevelNames[k], out var most))
                                try { who.Levels[k] = Math.Max(1, Math.Min(30, Convert.ToInt32(most is System.Collections.IList two ? two[two.Count - 1] : most, CultureInfo.InvariantCulture))); }
                                catch (Exception) { log("Mod " + m.Name + ": " + Str(d, "id", 60) + ": \"scenario\": " + LevelNames[k] + " isn't a number from 1 to 30."); }
                    MissingVoices(m, d, log);
                    Add(m, d, who);
                }
                foreach (var d in Entries(m, "accessories"))
                {
                    var place = Str(d, "place", 10).ToLowerInvariant();
                    place = place == "back" || place == "body" ? place : "head";
                    Add(m, d, new ItemInfo { Kind = "accessory", Place = place, Base = 489, Player = Slash(Str(d, "model", 120)), Native = !Is(d, "native", false) });
                }
                foreach (var d in Entries(m, "pets"))
                {
                    // one that fights is a weapon of the Equipment, the others go with the rest of what one wears
                    var kind = Str(d, "item", 20).ToLowerInvariant();
                    bool arms = kind == "equipment" || (kind != "costume" && d.ContainsKey("shot"));
                    Add(m, d, new ItemInfo { Kind = arms ? "pet" : "petcostume", Base = arms ? 31 : 8253, Player = Slash(Str(d, "model", 120)) });
                }
                foreach (var d in Entries(m, "musicKits"))
                    if (MusicKit(m, d, log) is ItemInfo kit)
                        Add(m, d, kit);
                foreach (var d in Entries(m, "paints"))
                {
                    var i = new ItemInfo { Kind = "paint", Base = PaintItem, Weapon = PaintedWeapon(d, rows), PictureHide = PictureHide(d) };
                    if (i.Weapon == 0)
                    {
                        log("Mod " + m.Name + ": the paint " + Str(d, "id", 60) + " doesn't say which weapon of the game it's for (\"weapon\": \"ak47\").");
                        continue;
                    }
                    ReadPaint(m, d, i, log);
                    ReadWay(m, d, i, ways.TryGetValue(ChoiceKey(m), out var way) && way is string w && IsWay(w) ? w : "", log);
                    if (i.Pictured || i.View.Length + i.Player.Length + i.World.Length > 0)
                        Add(m, d, i);
                    else
                        log("Mod " + m.Name + ": the paint " + Str(d, "id", 60) + " has neither pictures nor models.");
                }
            }
            if (found.Count > MaxItems)
                log("Mods: only the first " + MaxItems + " of their " + found.Count + " items are in the inventory.");
            return found.Values.OrderBy(i => i.Kind, StringComparer.Ordinal).ThenBy(i => i.Id, StringComparer.Ordinal).Take(MaxItems).ToList();
        }

        static readonly string[] LevelNames = { "health", "damage", "speed", "armor", "ammo" };

        // a character's own sounds have to be .wav: in the mod, or the game's
        static void MissingVoices(Mod m, Dictionary<string, object> d, Logger log)
        {
            if (!d.TryGetValue("voices", out var v) || !(v is Dictionary<string, object> voices))
                return;
            foreach (var f in voices.Values.SelectMany(x => x is System.Collections.IList l ? l.OfType<string>() : x is string s ? new[] { s } : new string[0]).Distinct())
                if (!f.EndsWith(".wav", StringComparison.OrdinalIgnoreCase))
                    log("Mod " + m.Name + ": " + Str(d, "id", 60) + ": the voice " + f + " has to be a .wav.");
                else if (Slash(f).IndexOf("mods/", StringComparison.OrdinalIgnoreCase) >= 0 && !File.Exists(Path.Combine(m.Folder, "sound", Regex.Replace(Slash(f), "^sound/", "", RegexOptions.IgnoreCase))))
                    log("Mod " + m.Name + ": " + Str(d, "id", 60) + ": the voice " + f + " isn't in the mod.");
        }

        static string Slash(string s) => s.Replace('\\', '/');
        static string Clean(string s) => Regex.Replace(s, @"[\p{C}\s""]+", " ").Trim();

        // the numbers they had, then new ones. "ids": every one ever given, "bases": the game's item in its place (the server puts
        // it in the weapon sets of whoever had the mod's)
        static void Number(List<ItemInfo> items, Dictionary<int, string[]> rows, out Dictionary<string, object> ids, out Dictionary<string, object> bases)
        {
            ids = new Dictionary<string, object>();
            bases = new Dictionary<string, object>();
            var used = new HashSet<int>(rows.Keys);
            bool Ours(int n) => ItemNumbers.Any(r => n >= r[0] && n <= r[1]);
            try
            {
                if (File.Exists(ItemsFile) && MiniJson.Parse(File.ReadAllText(ItemsFile, Encoding.UTF8)) is Dictionary<string, object> old &&
                    old.TryGetValue("ids", out var o) && o is Dictionary<string, object> had)
                {
                    var was = old.TryGetValue("bases", out var b) ? b as Dictionary<string, object> : null;
                    foreach (var kv in had)
                    {
                        int n = Convert.ToInt32(kv.Value);
                        if (!Ours(n) || !used.Add(n))
                            continue;
                        ids[kv.Key] = n;
                        var key = n.ToString(CultureInfo.InvariantCulture);
                        if (was != null && was.TryGetValue(key, out var v))
                            bases[key] = v;
                    }
                }
            }
            catch { } // (a damaged file: new numbers)
            int room = ItemNumbers.Sum(r => r[1] - r[0] + 1);
            int At(int i)
            {
                foreach (var r in ItemNumbers)
                {
                    if (i <= r[1] - r[0])
                        return r[0] + i;
                    i -= r[1] - r[0] + 1;
                }
                return 0;
            }
            foreach (var i in items)
            {
                var key = i.Kind + ":" + BareId(i.Id);
                if (!ids.TryGetValue(key, out var has))
                {
                    uint h = 2166136261;
                    foreach (char c in key)
                        h = (h ^ c) * 16777619;
                    int at = (int)(h % (uint)room), tries = 0;
                    while (!used.Add(At(at)) && ++tries < room)
                        at = (at + 1) % room;
                    if (tries >= room) // every number was given once: those of the mods that aren't here any more are free again
                    {
                        var here = new HashSet<string>(items.Select(x => x.Kind + ":" + BareId(x.Id)));
                        var gone = ids.Keys.First(k => !here.Contains(k));
                        has = ids[gone];
                        ids.Remove(gone);
                    }
                    else
                        has = At(at);
                    ids[key] = has;
                }
                i.Number = Convert.ToInt32(has);
                bases[i.Number.ToString(CultureInfo.InvariantCulture)] = i.Base;
            }
        }

        static string ItemRow(ItemInfo i, string[] like)
        {
            var c = (string[])like.Clone();
            c[0] = i.Number.ToString(CultureInfo.InvariantCulture);
            c[1] = Regex.Replace(i.Title, @"[^ -~]|[,"";]", "").Trim();
            c[2] = i.Res;
            c[38] = c[39] = c[40] = c[41] = "0"; // nothing for taking it apart, no enhancement: it's given again at each login
            for (int k = 0; k < 5 && i.Kind == "character"; k++)
                if (i.Levels[k] > 0)
                    c[21 + k] = i.Levels[k].ToString(CultureInfo.InvariantCulture);
            if (i.Kind == "accessory")
            {
                c[3] = i.Place == "back" ? "BackCostume" : i.Place == "body" ? "PelvisCostume" : "HeadCostume";
                c[46] = i.Place == "back" ? "1101" : i.Place == "body" ? "1102" : "1100";
            }
            return string.Join(",", c);
        }

        // ---- everything: the server's file, and what goes in the archive
        static void PackItems(string game, List<Mod> mods, Dictionary<string, Item> files, Dictionary<string, string> swaps, Logger log)
        {
            var lines = File.ReadAllText(Path.Combine(Paths.ServerBin, "Data", "Item.csv"), Latin).Split(new[] { "\r\n" }, StringSplitOptions.RemoveEmptyEntries).Skip(2);
            var rows = new Dictionary<int, string[]>();
            foreach (var l in lines)
            {
                var c = Cells(l);
                if (c.Length > 46 && int.TryParse(c[0], out int n) && !rows.ContainsKey(n))
                    rows[n] = c;
            }
            var items = FindItems(mods, rows, Choices(game), ItemChoices(game), log);
            Number(items, rows, out var ids, out var bases);

            KitPictures(files, log);
            if (items.Count > 0)
            {
                Bodies(game, items, rows, files, log);
                Models(game, items, rows, files, log);
                AmmoIcons(items, files, log);
                try { Paints(game, items, rows, files, swaps, log); }
                catch (Exception ex) { log("The mods' paints with pictures aren't shown (" + ex.Message + ")."); }
                SwapModels(items, rows, files, swaps, log);
                items.RemoveAll(i => i.Way == "replace"); // (no items: the game's models have them on)
                DecoderPictures(game, items, files, log);
                Hands(game, items, files, log);
                try { Players(game, items, rows, files, log); }
                catch (Exception ex) { log("The mods' characters aren't seen in the inventory (" + ex.Message + ")."); }
                try { MatchPictures(items, rows, files, log); }
                catch (Exception ex) { log("The mods' weapons have the game's pictures in the match (" + ex.Message + ")."); }
                Pictures(game, items, rows, files, log);
                ShopPictures(items, files, log);
            }

            // the server's (customitems.cpp puts them in Item.csv, where no row of the game may change its place). The characters'
            // apart: for an in-game class the game takes the last item it reads, and that has to be the real character
            var texts = new Dictionary<string, object>();
            foreach (var i in items)
            {
                texts["CSO_Item_Name_" + i.Res] = i.Title;
                texts["CSO_Item_Desc_" + i.Res] = i.About;
            }
            List<object> Rows(bool characters) => items.Where(i => i.Kind == "character" == characters).Select(i => (object)ItemRow(i, rows[i.Base])).ToList();
            var json = MiniJson.Serialize(new Dictionary<string, object> { { "first", Rows(true) }, { "rows", Rows(false) }, { "texts", texts }, { "ids", ids }, { "bases", bases }, { "ways", Ways(items) },
                { "abilities", items.Where(i => i.Ability.Length > 0).ToDictionary(i => i.Number.ToString(CultureInfo.InvariantCulture), i => (object)i.Ability) },
                { "paints", items.Where(i => i.Kind == "paint").GroupBy(i => i.Weapon).ToDictionary(g => g.Key.ToString(CultureInfo.InvariantCulture), g => (object)g.Select(i => (object)i.Number).ToList()) } });
            File.WriteAllText(ItemsFile + ".new", json, new UTF8Encoding(false));
            if (File.Exists(ItemsFile))
                File.Delete(ItemsFile);
            File.Move(ItemsFile + ".new", ItemsFile);
            if (items.Count == 0)
                return;

            // botassist's
            var guns = rows.Values.Where(r => GameGun(r)).GroupBy(r => r[2], StringComparer.OrdinalIgnoreCase).ToDictionary(g => g.Key, g => int.Parse(g.First()[5]), StringComparer.OrdinalIgnoreCase);
            var list = items.Select(i => (object)new Dictionary<string, object>
            {
                { "item", i.Number }, { "kind", i.Kind }, { "id", i.Id }, { "title", i.Title }, { "base", i.Base }, { "res", rows[i.Base][2] }, { "native", i.Native }, { "ours", i.Mod.Ours },
                { "class", i.Kind == "character" ? int.Parse(rows[i.Base][5]) : 0 }, { "team", i.Kind == "character" ? int.Parse(rows[i.Base][ClassCell]) : 0 },
                { "weapon", i.Kind == "gun" || i.Kind == "knife" ? int.Parse(rows[i.Base][5]) : 0 }, { "like", i.Like }, { "likeWeapon", i.Kind == "gun" && i.Like != rows[i.Base][2] && guns.TryGetValue(i.Like, out int n) ? n : 0 },
                { "folder", i.Music }, { "seconds", i.Seconds ?? new Dictionary<string, object>() },
                { "view", i.View }, { "player", i.Player.Length > 0 ? i.Player : i.Hands ?? "" }, { "world", i.World }, { "about", i.About },
                { "ownModel", (i.Player.Length > 0 ? files.ContainsKey(i.Player) : i.Hands != null) }, // (nobody else's: a guest knows the weapon by it)
            }).ToList();
            files["csnzmods/items.json"] = new Item
            { Name = "csnzmods/items.json", Bytes = new UTF8Encoding(false).GetBytes(MiniJson.Serialize(new Dictionary<string, object> { { "items", list }, { "places", WornPlaces(items) } })) };
            log("Mods: " + items.Count + " items for the inventory.");
        }

        // ---- what the mods' weapons lack (ModModels.cs), next to their own files in the archive: botassist takes the models by the
        // weapon's id (custom_weapons.inl, CwMade), the game the shop's by the item's name
        static readonly Dictionary<int, int> CarrierLengths = new Dictionary<int, int> { { 3, 8 }, { 6, 9 }, { 2, 8 }, { 4, 10 }, { 5, 7 }, { 7, 36 }, { 8, 34 }, { 9, 17 }, { 10, 12 }, { 11, 22 }, { 12, 24 }, { 13, 24 }, { 20, 34 }, { 23, 40 }, { 21, 37 }, { 15, 41 }, { 16, 34 }, { 19, 30 }, { 17, 41 }, { 14, 40 }, { 18, 37 }, { 22, 42 }, { 24, 44 } };
        // (for the 3D view, by the carrier's name)
        internal static int CarrierLength(string carrier) => CarrierItems.TryGetValue(carrier, out int item) && CarrierLengths.TryGetValue(item, out int n) ? n : carrier.Length == 0 || CarrierItems.ContainsKey(carrier) ? 10 : 36;
        static readonly int[] OnTheLeft = { 9, 10, 11, 12, 13, 20, 16, 19 }, OnTheThigh = { 3, 6, 2, 4, 5, 1 }; // where the lobby's character has each carrier

        static List<string> PictureHide(Dictionary<string, object> d) => d.TryGetValue("pictureHide", out var v) && v is System.Collections.IList l ? l.OfType<string>().Take(200).ToList() : null;

        static void Models(string game, List<ItemInfo> items, Dictionary<int, string[]> rows, Dictionary<string, Item> files, Logger log)
        {
            byte[] Bytes(string name) => files.TryGetValue(name, out var f) ? f.Bytes ?? File.ReadAllBytes(f.Source) : null;
            var made = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
            var weapons = items.Where(i => (i.Kind == "gun" || i.Kind == "knife" || i.Kind == "paint") && files.ContainsKey(i.View)).ToList();
            var hold = weapons.Any(i => !i.OwnHands) ? GameHandsOf(game, log) : null;
            System.Threading.Tasks.Parallel.ForEach(weapons, new System.Threading.Tasks.ParallelOptions { MaxDegreeOfParallelism = Math.Max(1, Environment.ProcessorCount / 2) }, i =>
            {
                try
                {
                    bool paint = i.Kind == "paint", gun = paint ? !Regex.IsMatch(rows[i.Weapon][4], "^(6|11)$") : i.Kind == "gun" && i.Base != 31 && !GameBlade(rows[i.Base]) && !GameGrenade(rows[i.Base]);
                    string id = paint ? "paint_" + i.Id : i.Id, hands = "models/csnzmods/p_" + id + ".mdl", world = "models/csnzmods/w_" + id + ".mdl";
                    var m = new GunModel(Bytes(i.View), Bytes(Regex.Replace(i.View, @"\.mdl$", "T.mdl", RegexOptions.IgnoreCase)), WeaponLength(i, rows), true);
                    var mine = new Dictionary<string, byte[]>();
                    if (i.Player.Length == 0 && !m.Claws)
                        mine[hands] = m.Player(gun);
                    if ((!paint || i.World.Length == 0) && !m.Claws)
                        mine[world] = m.World(gun);
                    if (gun && !paint && !m.Claws)
                        mine["models/shop/s_weapon/s_" + i.Res + ".mdl"] = m.Shop(OnTheLeft.Contains(i.Base) || (rows[i.Base][4] == "3") ? "Bip01 L Hand" : OnTheThigh.Contains(i.Base) || rows[i.Base][4] == "1" ? "Bip01 R Thigh" : "Bip01 R Hand");
                    if (i.PictureHide != null)
                        m.Show(i.PictureHide);
                    if (i.Icon == null)
                        i.Drawn = m.Picture(i.Base == 31 && !paint ? 62 : 235, 81, gun, i.Base == 31 && !paint);
                    if (!paint && i.HudIcon == null)
                        i.Flat = m.Picture(3 * StripW, 3 * StripH, gun, i.Base == 31 || GameGrenade(rows[i.Base]), false);
                    if (m.Claws) // (it has its pictures; nothing else can be made of it)
                        throw new Exception("only hands were found in it");
                    if (i.PictureHide != null)
                        m.Show(null);
                    var held = i.OwnHands || hold == null ? null : Held(i, hold, Bytes, log);
                    mine[i.View] = m.View(held?.Model) ?? held?.Model; // (last: it moves the model to its shot)
                    mine[Regex.Replace(i.View, @"\.mdl$", "T.mdl", RegexOptions.IgnoreCase)] = held?.Textures;
                    lock (made)
                        foreach (var f in mine.Where(f => f.Value != null))
                        {
                            made[f.Key] = f.Value;
                            if (f.Key == hands)
                                i.Hands = f.Key;
                            if (paint && f.Key == world)
                                i.World = f.Key;
                        }
                }
                catch (Exception ex)
                {
                    lock (made)
                        log("Mod " + i.Mod.Name + ": the other models of " + i.Id + " couldn't be made from " + i.View + " (" + ex.Message + "): it has those of the game's weapon.");
                }
            });
            foreach (var f in made)
                files[f.Key.ToLowerInvariant()] = new Item { Name = f.Key.ToLowerInvariant(), Bytes = f.Value };
        }

        // the game's name of a thing, from its model's file: models/v_rpg7.mdl is rpg7
        static string NameOf(string model) => Regex.Replace(model.Split('/').Last().ToLowerInvariant(), @"^[vpw]_|\.mdl$", "");

        static void Pictures(string game, List<ItemInfo> items, Dictionary<int, string[]> rows, Dictionary<string, Item> files, Logger log)
        {
            const string Costumes = "models/costume/costume.csv";
            string Basket(string name) => "gfx/vgui/basket/" + name + ".tga";
            string Face(string name) => "resource/hud/portrait/hud_" + name + ".tga";
            var temp = Path.Combine(Path.GetTempPath(), "csnz_mods_" + Guid.NewGuid().ToString("N").Substring(0, 8));
            try
            {
                var ask = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { Costumes };
                foreach (var i in items)
                {
                    ask.Add(Basket(rows[i.Base][2]));
                    if (i.Kind == "paint")
                        continue;
                    foreach (var model in new[] { i.Player, i.View }.Where(m => m.Length > 0))
                        if (Regex.IsMatch(NameOf(model), @"^[a-z0-9_\-]{1,60}$"))
                            ask.Add(Basket(NameOf(model)));
                }
                // the accessories' pictures go by the name of their item, not of their model
                StudioSamples.Extract(game, temp, new[] { Costumes });
                var csv = Path.Combine(temp, Costumes);
                // (the game reads one table: with Nexon's last accessories in it, when they are here)
                var costumes = NewContent.Table(game, "costume.csv") ?? (File.Exists(csv) ? File.ReadAllText(csv, Latin) : "");
                var known = new Dictionary<string, string[]>(StringComparer.OrdinalIgnoreCase); // model -> its row, the first
                foreach (var l in costumes.Split('\n').Select(l => l.Trim().Split(',')).Where(l => l.Length >= 7))
                    if (!known.ContainsKey(l[1]))
                        known[l[1]] = l;
                var icons = new Dictionary<ItemInfo, List<string>>();
                var kinds = rows.Values.GroupBy(r => r[2], StringComparer.OrdinalIgnoreCase).ToDictionary(g => g.Key, g => g.First()[4], StringComparer.OrdinalIgnoreCase);
                foreach (var i in items)
                {
                    var names = new List<string>();
                    if (i.Kind == "accessory" && known.TryGetValue(NameOf(i.Player), out var row))
                    {
                        if (int.TryParse(row[0], out int n) && rows.TryGetValue(n, out var c))
                            names.Add(c[2]);
                    }
                    else if (i.Kind != "accessory" && i.Kind != "paint")
                        // (a character isn't the weapon with its name, nor a grenade the rifle)
                        names.AddRange(new[] { i.Player, i.View }.Where(m => m.Length > 0).Select(NameOf).Where(n => i.Kind.StartsWith("pet") ||
                            (kinds.TryGetValue(n, out var kind) ? kind == "7" == (i.Kind == "character") && kind == "6" == (i.Base == 31) : i.Kind != "character" && i.Base != 31)));
                    foreach (var n in names)
                        ask.Add(Basket(n));
                    if (i.Kind == "character" && i.Player.Length > 0)
                        ask.Add(Face(NameOf(i.Player)));
                    icons[i] = names;
                }
                StudioSamples.Extract(game, temp, ask.Where(n => Regex.IsMatch(n, @"^[ -~]{1,120}$")));

                var more = new StringBuilder();
                foreach (var i in items)
                    i.Like = icons[i].FirstOrDefault(n => File.Exists(Path.Combine(temp, Basket(n)))) ?? "";
                // (the game's models among them all at once, with the rifle the characters hold)
                ModModelFiles.Fetch(game, null, items.Where(i => i.Player.Length > 0 && i.Kind != "gun" && i.Kind != "knife" && i.Kind != "paint" && !files.ContainsKey(i.Player.ToLowerInvariant())).Select(i => i.Player)
                    .Concat(items.Any(i => i.Kind == "character") ? new[] { "models/p_ak47.mdl" } : new string[0]));
                // (several at once: each is a few pictures of a model, from close)
                System.Threading.Tasks.Parallel.ForEach(items.Where(i => i.Kind == "character" || i.Kind == "accessory" || i.Kind.StartsWith("pet")).ToList(),
                    new System.Threading.Tasks.ParallelOptions { MaxDegreeOfParallelism = Math.Max(1, Math.Min(6, Environment.ProcessorCount / 2)) }, i =>
                {
                    var mine = new Dictionary<string, Item>();
                    var said = new List<string>();
                    Portraits(game, i, i.Like.Length > 0, File.Exists(Path.Combine(temp, Face(NameOf(i.Player)))), rows[i.Base][ClassCell] == "1", mine, said.Add);
                    lock (files)
                    {
                        foreach (var f in mine)
                            files[f.Key] = f.Value;
                        said.ForEach(s => log(s));
                    }
                });
                foreach (var i in items)
                {
                    var carrier = rows[i.Base][2];
                    // a weapon or a character has its carrier's picture when there's none of its own; the rest, a plain card
                    var file = i.Like.Length > 0 ? Path.Combine(temp, Basket(i.Like)) : null;
                    if (file == null && (i.Kind == "gun" || i.Kind == "knife" || i.Kind == "character" || i.Kind == "paint"))
                        file = Path.Combine(temp, Basket(carrier));
                    if (i.Like.Length == 0)
                        i.Like = carrier;
                    var name = Basket(i.Res);
                    files[name] = new Item { Name = name, Bytes = Card(file, i, Path.Combine(temp, Basket(carrier))) };
                    foreach (var n in i.Faces)
                        files["gfx/vgui/basket/small/" + n + ".tga"] = new Item { Name = "gfx/vgui/basket/small/" + n + ".tga", Bytes = SmallCard(files[name].Bytes) };
                    if (i.Kind != "accessory")
                        continue;
                    // the game puts on by itself only its own accessories: each needs its place on every character, in a table we don't make
                    if (i.Native && i.Player.StartsWith("models/costume/", StringComparison.OrdinalIgnoreCase) && known.TryGetValue(NameOf(i.Player), out var own))
                    {
                        var c = (string[])own.Clone();
                        c[0] = i.Number.ToString(CultureInfo.InvariantCulture);
                        c[3] = c[5] = "0"; // (not part of a set)
                        more.Append(string.Join(",", c)).Append("\r\n");
                        // (it goes where the game has it: the row of the item has to say the same)
                        i.Place = c[2] == "1" ? "back" : c[2] == "2" ? "body" : c[2] == "0" ? "head" : i.Place;
                    }
                    else
                        i.Native = false;
                }
                if (more.Length > 0)
                    files["models/costume/csnzmod_costume.csv"] = new Item
                    {
                        Name = "models/costume/csnzmod_costume.csv",
                        Bytes = Latin.GetBytes(costumes.TrimEnd('\r', '\n') + "\r\n" + more),
                    };
            }
            finally { try { Directory.Delete(temp, true); } catch { } }
        }

        // ---- the item's picture: the mod's, or the game's of the same thing with its name under it
        static byte[] Card(string file, ItemInfo i, string sizeOf)
        {
            int w = 235, h = 81;
            using (var size = Tga(sizeOf))
                if (size != null && size.Width <= 512 && size.Height <= 512)
                { w = size.Width; h = size.Height; }
            using (var bmp = new Bitmap(w, h, PixelFormat.Format32bppArgb))
            {
                using (var g = Graphics.FromImage(bmp))
                {
                    g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                    g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.AntiAliasGridFit;
                    bool own = i.Icon != null || i.Drawn != null, drawn = false;
                    using (var src = i.Icon != null ? Photo(i.Icon) : i.Drawn ?? Tga(file))
                        if (src != null)
                        {
                            float k = Math.Min((float)w / src.Width, (float)h / src.Height);
                            g.DrawImage(src, (w - src.Width * k) / 2, (h - src.Height * k) / 2, src.Width * k, src.Height * k);
                            drawn = true;
                        }
                    if (!drawn)
                        using (var back = new LinearGradientBrush(new Rectangle(0, 0, w, h), Color.FromArgb(40, 74, 70), Color.FromArgb(14, 20, 22), 60f))
                            g.FillRectangle(back, 0, 0, w, h);
                    if (!own || !drawn)
                        using (var font = new Font("Segoe UI", drawn ? 10 : w < 100 ? 11 : 15, FontStyle.Bold, GraphicsUnit.Pixel))
                        using (var format = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center, Trimming = StringTrimming.EllipsisCharacter })
                        using (var shade = new SolidBrush(Color.FromArgb(190, 0, 0, 0)))
                        {
                            float strip = !drawn ? h : w < 100 ? 26 : 15;
                            var at = new RectangleF(0, h - strip, w, strip);
                            if (drawn)
                                g.FillRectangle(shade, at);
                            g.DrawString(i.Title, font, Brushes.White, at, format);
                        }
                }
                return TgaBytes(bmp);
            }
        }

        static Bitmap Photo(string file)
        {
            try
            {
                if (new FileInfo(file).Length > 8 << 20)
                    return null;
                using (var from = new MemoryStream(File.ReadAllBytes(file)))
                using (var src = Image.FromStream(from, false, false))
                    return src.Width > 4096 || src.Height > 4096 ? null : new Bitmap(src);
            }
            catch { return null; }
        }

        // the game's pictures: 24 or 32 bits, plain or run-length
        static Bitmap Tga(string file)
        {
            try
            {
                return file == null || !File.Exists(file) ? null : TgaOf(File.ReadAllBytes(file));
            }
            catch { return null; }
        }

        static Bitmap TgaOf(byte[] b)
        {
            try
            {
                int w = b[12] | b[13] << 8, h = b[14] | b[15] << 8, n = b[16] / 8, at = 18 + b[0];
                if ((b[2] != 2 && b[2] != 10) || (n != 3 && n != 4) || w < 1 || h < 1 || w > 2048 || h > 2048)
                    return null;
                var px = new byte[w * h * 4];
                int left = 0, same = 0;
                for (int i = 0; i < w * h; i++)
                {
                    if (b[2] == 10 && left == 0 && same == 0)
                    {
                        int c = b[at++];
                        if (c >= 128) same = c - 127; else left = c + 1;
                    }
                    int y = (b[17] & 0x20) != 0 ? i / w : h - 1 - i / w, to = (y * w + i % w) * 4;
                    px[to] = b[at]; px[to + 1] = b[at + 1]; px[to + 2] = b[at + 2];
                    px[to + 3] = n == 4 ? b[at + 3] : (byte)255;
                    if (same > 0) { if (--same == 0) at += n; }
                    else
                    {
                        at += n;
                        if (left > 0) left--;
                    }
                }
                var bmp = new Bitmap(w, h, PixelFormat.Format32bppArgb);
                var data = bmp.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
                for (int y = 0; y < h; y++)
                    Marshal.Copy(px, y * w * 4, data.Scan0 + y * data.Stride, w * 4);
                bmp.UnlockBits(data);
                return bmp;
            }
            catch { return null; }
        }
    }
}
