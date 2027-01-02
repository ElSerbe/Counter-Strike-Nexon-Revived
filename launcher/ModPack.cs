using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ what the game and the server get from the mods (Mods.cs)
    // The game reads nothing loose, only .nar archives, so before the server starts Pack() puts the mods' files (all but the
    // music) in <game>\Data\custommods.nar, which botassist mounts after the game's folders (custom_files.inl): the game's own
    // files win, a mod adds. One that wants to change how something of the game looks or sounds says so in its mod.json ("replace"),
    // and botassist gives the game that file instead: the game's archives are never touched. The files go stored, not compressed; the format is in mod/tools/nar_index.py.
    // The maps' rows for the room window, their names and their numbers go to the server's Data\CustomMaps.json
    // (manager/custommaps.cpp).
    public static partial class Mods
    {
        const int PackVersion = 31; // raised when what Pack writes changes
        const int MaxMaps = 200, FirstMapID = 500;
        const string Prefix = "/custommods/";
        static readonly Encoding Latin = Encoding.GetEncoding("latin1");
        // the modes a .bsp can be played in, and their columns in MapList.csv (CRoomSettings::GetGameModeNameByID)
        static readonly Dictionary<int, int> ModeColumn = new Dictionary<int, int>
        {
            { 0, 3 }, { 1, 4 }, { 2, 5 }, { 3, 6 }, { 4, 7 }, { 5, 8 }, { 8, 11 }, { 9, 31 }, { 14, 46 }, { 22, 64 }, { 31, 96 },
            { 45, 93 }, { 54, 101 }, { 57, 106 }, { 58, 107 }, { 12, 44 }, { 15, 47 }, { 16, 54 }, { 17, 57 }, { 20, 71 }, { 37, 86 },
        };

        static string NarFile(string game) => Path.Combine(game, "Data", "custommods.nar");
        static string StampFile(string game) => Path.Combine(game, "Data", "custommods.txt");
        static string DiskMapFile(string game) => Path.Combine(game, "Data", "custommods_disk_map.txt");
        static string MapsFile => Path.Combine(Paths.ServerBin, "Data", "CustomMaps.json");

        class Item
        {
            public string Name = "", Source; // the name inside the archive, the file on disk
            public byte[] Bytes;             // or what was made for it
        }
        class MapInfo
        {
            public string File = "", Title = "", About = "", Mod = "";
            public int Ct, T, Players;
            public bool Bomb, Hostages, FloorGuns;
            public List<int> Modes = new List<int>();
            public int GameType; // how the rounds of a scenario are won (Scenario.cs)
            public int Scenario => Modes.Contains(CsnzLauncher.Scenario.Humans) ? CsnzLauncher.Scenario.Humans : Modes.Contains(CsnzLauncher.Scenario.Zombies) ? CsnzLauncher.Scenario.Zombies : 0;
            public Item Bsp;
        }

        // never throws: without it the game works, only the mods' files are missing
        public static void Pack(string game, Logger log)
        {
            lock (Gate)
                PackAll(game, log);
        }

        // what the mod itself needs in the game's file system, which doesn't open loose files: the kill combos' sprites (own_effects.inl)
        static Dictionary<string, string> OwnFiles(string game)
        {
            var from = Path.Combine(game, "Bin", "botassist_mods", "_Kill Combos", "sprites", "mods", "killcombos");
            return new Dictionary<string, string> { { "sprites/csnzr_combo.spr", Path.Combine(from, "combo.spr") }, { "sprites/csnzr_kill.spr", Path.Combine(from, "kind.spr") },
                    { "spray/csnzr_holes.wad", Path.Combine(game, "Bin", "botassist_effects", "csnzr_holes.wad") }, // (the marks of bullets: bullet_holes.inl)
                    { "resource/lobby/csnzr_patreon.tga", Path.Combine(game, "Bin", "botassist_effects", "csnzr_patreon.tga") }, // (the lobby's banner: patreon_banner.inl)
                    { "resource/lobby/csnzr_page1.tga", Path.Combine(game, "Bin", "botassist_effects", "csnzr_page1.tga") },
                    { "resource/lobby/csnzr_page2.tga", Path.Combine(game, "Bin", "botassist_effects", "csnzr_page2.tga") } }
                .Where(f => File.Exists(f.Value)).ToDictionary(f => f.Key, f => f.Value);
        }

        // Big Battle's tables (mod\tools\gen_big_battle.py), as the game wants them: maps/zbs_<kind>_<map>.cso
        static List<Item> Battles(string game)
        {
            var from = Path.Combine(game, "Bin", "botassist_battles");
            if (!Directory.Exists(from))
                return new List<Item>();
            return Directory.GetFiles(from, "zbs_*.csv").OrderBy(f => f, StringComparer.OrdinalIgnoreCase)
                .Select(f => new Item { Name = "maps/" + Path.GetFileNameWithoutExtension(f).ToLowerInvariant() + ".cso", Bytes = Scenario.Pack(Scenario.Read(f)) }).ToList();
        }

        static void PackAll(string game, Logger log)
        {
            try
            {
                TellGame(game, log);
                var mods = All(game).Where(m => m.Active).ToList();
                WriteActive(game, mods, log);
                PackStudio(mods, log);
                if (OurCharacters(game, log) is Mod ours) // (not one of the player's: no room has to tell of it)
                    mods.Insert(0, ours);
                foreach (var m in mods.Where(m => m.Problem != null))
                    log("Mod " + m.Name + ": " + m.Problem);
                // nothing changed since the last time?
                var stamp = new StringBuilder("v" + PackVersion + "\n");
                foreach (var f in new[] { Path.Combine(Paths.ServerBin, "Data", "MapList.csv"), Path.Combine(Paths.ServerBin, "Data", "Item.csv"), Path.Combine(game, "Data", "cstrike.nar"), Path.Combine(game, "Data", "dstrike.nar") }.Where(File.Exists))
                    stamp.Append(new FileInfo(f).Length).Append('|').Append(File.GetLastWriteTimeUtc(f).Ticks).Append('\n');
                stamp.Append(string.Join("|", NewContent.MapRows())).Append('\n'); // (Nexon's last maps, once they are here)
                var last = new FileInfo(Path.Combine(game, "Data", "newcso.nar")); // (and their accessories' table)
                stamp.Append(last.Exists ? last.Length : 0).Append('\n');
                foreach (var f in OwnFiles(game))
                    stamp.Append(f.Key).Append('|').Append(new FileInfo(f.Value).Length).Append('\n');
                var battles = Battles(game);
                using (var sum = System.Security.Cryptography.SHA256.Create())
                    foreach (var f in battles)
                        stamp.Append(f.Name).Append('|').Append(BitConverter.ToString(sum.ComputeHash(f.Bytes), 0, 8)).Append('\n');
                foreach (var c in Choices(game).OrderBy(c => c.Key, StringComparer.OrdinalIgnoreCase)) // (how the player gets the paints)
                    stamp.Append(c.Key).Append('=').Append(c.Value).Append('\n');
                foreach (var c in ItemChoices(game).OrderBy(c => c.Key, StringComparer.OrdinalIgnoreCase)) // (and everything else)
                    stamp.Append("items ").Append(c.Key).Append('=').Append(c.Value).Append('\n');
                foreach (var m in mods)
                    foreach (var f in Files(m.Folder).OrderBy(f => f, StringComparer.OrdinalIgnoreCase))
                        stamp.Append(f).Append('|').Append(new FileInfo(f).Length).Append('|').Append(File.GetLastWriteTimeUtc(f).Ticks).Append('\n');
                if (File.Exists(StampFile(game)) && File.Exists(MapsFile) && File.Exists(ItemsFile) && File.ReadAllText(StampFile(game)) == stamp.ToString())
                    return;

                var items = new Dictionary<string, Item>(StringComparer.OrdinalIgnoreCase);
                var maps = new List<MapInfo>();
                var official = new HashSet<string>(MapListRows().Skip(1).Where(r => r.Length > 2).Select(r => r[2].Trim()), StringComparer.OrdinalIgnoreCase);
                foreach (var m in mods)
                    Collect(m, items, maps, official, log);
                CheckWads(game, items, maps, log);
                CheckModels(game, items, maps, log);
                foreach (var map in maps)
                    Dress(map, items);
                var swaps = PackSwaps(mods, log);
                bool listed = true;
                try { Zombies(game, mods, items, log); } // ModZombies.cs
                catch (Exception ex) { log("The mods' zombies aren't shown (" + ex.Message + ")."); }
                try { PackItems(game, mods, items, swaps, log); } // ModItems.cs: their weapons and looks, in the inventory
                catch (Exception ex)
                {
                    listed = false;
                    try { if (File.Exists(ItemsFile)) File.Delete(ItemsFile); } catch { }
                    log("The mods' weapons and looks aren't in the inventory (" + ex.Message + "): in a match, /mods has them.");
                }
                WriteSwaps(swaps, items, log); // (some paints are shown that way too)
                int theirs = items.Count;
                foreach (var f in OwnFiles(game))
                    if (!items.ContainsKey(f.Key))
                        items[f.Key] = new Item { Name = f.Key, Source = f.Value };
                foreach (var f in battles)
                    if (!items.ContainsKey(f.Name)) // (a mod's map of that name has its own)
                        items[f.Name] = f;
                if (items.Count > 0)
                    Write(NarFile(game), items.Values.OrderBy(i => i.Name, StringComparer.Ordinal).ToList());
                else
                    foreach (var f in new[] { NarFile(game), DiskMapFile(game) }.Where(File.Exists))
                        File.Delete(f);
                WriteMaps(maps);
                if (listed) // (else it's tried again the next time)
                    File.WriteAllText(StampFile(game), stamp.ToString());
                else if (File.Exists(StampFile(game)))
                    File.Delete(StampFile(game));
                if (theirs > 0)
                    log("Mods: " + theirs + " files ready for the game" + (maps.Count > 0 ? "; maps: " + string.Join(", ", maps.Select(m => m.File)) : "") + ".");
            }
            catch (Exception ex)
            {
                try { File.Delete(NarFile(game) + ".part"); } catch { }
                log("Couldn't get the mods ready (" + ex.Message + "). The game works without them.");
            }
        }

        // what this PC's rooms say their host plays with (the server's roommods.cpp). Not the mods that only have music: nobody else
        // hears it
        static void WriteActive(string game, List<Mod> mods, Logger log)
        {
            try
            {
                var ids = Catalog.Load(game).GroupBy(kv => kv.Value.Folder, StringComparer.OrdinalIgnoreCase).ToDictionary(g => g.Key, g => g.First().Key, StringComparer.OrdinalIgnoreCase);
                var list = mods.Where(m => m.Maps + m.Weapons + m.CharacterNames.Count + m.AccessoryNames.Count + m.PetNames.Count + m.ZombieNames.Count + m.PaintNames.Count + m.EnemyNames.Count + m.KitNames.Count > 0 || m.Tags.Intersect(new[] { "Models", "Sounds", "Sprites" }).Any())
                    .Select(m => new KeyValuePair<Dictionary<string, object>, Mod>(new Dictionary<string, object> { { "id", ids.TryGetValue(Path.GetFileName(m.Folder).TrimStart('_'), out var id) ? id : "" }, { "name", m.Name } }, m)).ToList();
                SessionMods.Share(game, list, ShareOwn, log);
            }
            catch (Exception ex) { log("This PC's rooms can't say which mods are on (" + ex.Message + ")."); }
        }

        // "Restore the original game": our files out of Data (the Mods folder itself is the player's and stays)
        public static void Remove(string game)
        {
            foreach (var f in new[] { NarFile(game), DiskMapFile(game), StampFile(game), Path.Combine(game, "Bin", "botassist_mods_folder.txt"), Path.Combine(game, "Bin", "botassist_mods_session.txt") })
                try { if (File.Exists(f)) File.Delete(f); } catch { }
        }

        static List<string[]> MapListRows() =>
            File.ReadLines(Path.Combine(Paths.ServerBin, "Data", "MapList.csv"), Latin).Concat(NewContent.MapRows()).Select(l => l.Split(',')).ToList();

        static void Collect(Mod m, Dictionary<string, Item> items, List<MapInfo> maps, HashSet<string> official, Logger log)
        {
            var own = new List<MapInfo>();
            var tables = new List<string>(); // maps\zbs_*.csv, packed with the map they are of
            foreach (var f in Files(m.Folder).OrderBy(f => f, StringComparer.OrdinalIgnoreCase))
            {
                var rel = Rel(m.Folder, f).ToLowerInvariant();
                var ext = Path.GetExtension(rel);
                string name = null;
                if (ext == ".wad")
                    name = rel.Split('/').Last();
                else if (Roots.TryGetValue(rel.Split('/')[0], out var kinds) && kinds.Contains(ext))
                    name = rel;
                if (name == null)
                    continue;
                if (!Regex.IsMatch(name, @"^[ -~]{1,120}$"))
                {
                    log("Mod " + m.Name + ": " + rel + " left out, the game only takes plain letters in file names.");
                    continue;
                }
                if (ext == ".csv")
                {
                    tables.Add(f);
                    continue;
                }
                if (items.TryGetValue(name, out var other))
                {
                    log("Mod " + m.Name + ": " + name + " is in another mod too, that one is used (" + other.Source + ").");
                    continue;
                }
                var item = new Item { Name = name, Source = f };
                if (ext == ".bsp")
                {
                    MapInfo map = null;
                    string why = null;
                    try { map = ReadMap(m, item, official, log, out why); }
                    catch (Exception ex) { why = ex.Message; }
                    if (map == null)
                    {
                        log("Mod " + m.Name + ": " + name + " left out, " + why + ".");
                        continue;
                    }
                    maps.Add(map);
                    own.Add(map);
                }
                items[name] = item;
            }
            foreach (var map in own.Where(x => x.Scenario != 0))
                PackScenario(m, map, tables, items, log);
            foreach (var f in tables)
                log("Mod " + m.Name + ": " + Path.GetFileName(f) + " left out, it isn't a table of any Human Scenario or Zombie Scenario map in the mod.");
        }

        // ---- "replace" in mod.json: { "models/v_ak47.mdl": "models/mods/x/v_ak47.mdl" }, the game's file and the one shown instead
        static bool SwapFile(string file, string with) =>
            new[] { file, with }.All(n => Regex.IsMatch(n, @"^[ -~]{1,120}$") && !n.Contains("..") && Roots.TryGetValue(n.Split('/')[0], out var kinds) &&
                n.Split('/')[0] != "maps" && kinds.Contains(Path.GetExtension(n))) && Path.GetExtension(file) == Path.GetExtension(with) && file != with;

        static Dictionary<string, string> PackSwaps(List<Mod> mods, Logger log)
        {
            var swaps = new Dictionary<string, string>();
            foreach (var m in mods)
            {
                if (!m.Json.TryGetValue("replace", out var all) || !(all is Dictionary<string, object> list))
                    continue;
                foreach (var kv in list)
                {
                    string file = Slash(kv.Key).ToLowerInvariant(), with = Slash(kv.Value as string ?? "").ToLowerInvariant();
                    if (!SwapFile(file, with))
                        log("Mod " + m.Name + ": \"replace\" can't show " + with + " in place of " + file + ".");
                    else if (swaps.ContainsKey(file))
                        log("Mod " + m.Name + ": another mod replaces " + file + " too, that one is used.");
                    else
                        swaps[file] = with;
                }
            }
            return swaps;
        }

        static void WriteSwaps(Dictionary<string, string> swaps, Dictionary<string, Item> items, Logger log)
        {
            if (swaps.Count == 0)
                return;
            var files = swaps.Select(s => (object)new Dictionary<string, object> { { "file", s.Key }, { "with", s.Value } }).ToList();
            items["csnzmods/replace.json"] = new Item
            { Name = "csnzmods/replace.json", Bytes = new UTF8Encoding(false).GetBytes(MiniJson.Serialize(new Dictionary<string, object> { { "files", files } })) };
            log("Mods: " + swaps.Count + " of the game's files are shown as the mods' have them.");
        }

        static void PackScenario(Mod m, MapInfo map, List<string> tables, Dictionary<string, Item> items, Logger log)
        {
            var own = new Dictionary<string, List<string[]>>();
            foreach (var f in tables.ToList())
                if (Scenario.KindOf(f, map.File) is string kind)
                {
                    own[kind] = Scenario.Read(f);
                    tables.Remove(f);
                }
            var entities = Scenario.Parse(Entities(map.Bsp));
            foreach (var wrong in Scenario.Check(map.File, entities, own, map.Scenario, Entries(m, "enemies").Select(d => Str(d, "id", 60).ToLowerInvariant())))
                log("Map " + map.File + ": " + wrong + ".");
            var made = Scenario.Make(entities, own, map.Scenario);
            foreach (var kv in made)
                own[kv.Key] = kv.Value;
            map.GameType = Scenario.GameType(own);
            foreach (var kv in own)
            {
                var name = "maps/" + Scenario.FileOf(kv.Key, map.File) + ".cso";
                items[name] = new Item { Name = name, Bytes = Scenario.Pack(kv.Value) };
            }
            if (made.Count > 0)
                log("Map " + map.File + ": its " + (made.Count == 1 ? "table " : "tables ") + string.Join(", ", made.Keys.Select(k => Scenario.FileOf(k, map.File))) + " made from what's in the map.");
        }

        // what the launcher's Map Editor says of a map (.bsp) before anyone plays it
        public static List<string> CheckMap(string file, string game = null)
        {
            var wrong = new List<string>();
            var name = Path.GetFileNameWithoutExtension(file).ToLowerInvariant();
            var item = new Item { Name = "maps/" + name + ".bsp", Source = file };
            var map = Scenario.Parse(Entities(item));
            Func<string, int> count = c => map.Count(e => e.TryGetValue("classname", out var v) && v == c);
            int ct = count("info_player_start"), t = count("info_player_deathmatch"), scenario = name.StartsWith("hs_") ? Scenario.Humans : name.StartsWith("zs_") ? Scenario.Zombies : 0;
            if (scenario != 0)
            {
                if (count("playerspawn") + ct == 0)
                    wrong.Add("it has no places for the players to start (playerspawn)");
                if (ct == 0)
                    wrong.Add("put one info_player_start too, next to the playerspawns");
                if (count("func_buyzone") == 0)
                    wrong.Add("it has no func_buyzone: nobody can buy");
                wrong.AddRange(Scenario.Check(name, map, Scenario.Own(Path.GetDirectoryName(file), name), scenario,
                    game == null ? null : All(game).SelectMany(m => Entries(m, "enemies")).Select(d => Str(d, "id", 60).ToLowerInvariant())));
            }
            else if (ct + t == 0)
                wrong.Add("it has no places to spawn (info_player_start, info_player_deathmatch)");
            else if (ct == 0 || t == 0)
                wrong.Add("only one team has places to spawn: just Deathmatch and the Zombie modes can be played in it");
            if (count("light") + count("light_environment") + count("light_spot") == 0)
                wrong.Add("it has no lights: it will be either pitch black or fully bright");
            if (Reach(file) > 4096)
                wrong.Add("it reaches " + Reach(file) + " units from the centre, and the game's own maps stay within 4096: what's further may look wrong. Make what's around it smaller (the sky, the far ground, the water)");
            if (!File.Exists(Path.ChangeExtension(file, ".nav")) && (game == null || !File.Exists(Path.Combine(game, "Bin", "botassist_nav", name + ".nav"))))
                wrong.Add("it has no navigation mesh: bots and the enemies of the scenarios can't walk around it, and the zombie modes don't have where to put players and boxes but by the starting points (Navigation mesh editor)");
            return wrong;
        }

        static MapInfo ReadMap(Mod m, Item item, HashSet<string> official, Logger log, out string why)
        {
            var file = Path.GetFileNameWithoutExtension(item.Name);
            why = null;
            if (item.Name != "maps/" + file + ".bsp" || !Regex.IsMatch(file, "^[a-z0-9_\\-]{2,40}$"))
                why = "a map goes right in maps, with only letters, digits, _ and - in its name";
            else if (official.Contains(file))
                why = "the game has a map with that name: give it another";
            if (why != null)
                return null;
            var text = Entities(item);
            var map = new MapInfo { File = file, Mod = m.Name, Title = Title(file), Bsp = item };
            int starts = 0, enemies = 0, special = 0; // special: made for one mode, the only one it's offered in
            foreach (Match c in Regex.Matches(text, "\"classname\"\\s*\"([^\"]*)\""))
                switch (c.Groups[1].Value)
                {
                    case "info_player_start": map.Ct++; break;
                    case "info_player_deathmatch": map.T++; break;
                    case "func_bomb_target": case "info_bomb_target": map.Bomb = true; break;
                    case "hostage_entity": case "monster_scientist": map.Hostages = true; break;
                    case "armoury_entity": map.FloorGuns = true; break;
                    case "playerspawn": starts++; break;
                    case "zombiespawn": enemies++; break;
                    case "chall_start": special = 12; break;
                    case "ctgoal": special = 16; break;
                    case "ze_exit": special = 20; break;
                    case "func_escapezone": special = 37; break;
                }
            if (enemies > 0 && special == 0 && (file.StartsWith("hs_") || file.StartsWith("zs_")))
                special = file.StartsWith("hs_") ? Scenario.Humans : Scenario.Zombies;
            if (map.Ct + map.T + starts == 0)
            {
                why = "it has no places to spawn (info_player_start, info_player_deathmatch)";
                return null;
            }
            map.Players = Math.Max(2, Math.Min(32, (map.Ct + map.T) / 2 * 2));
            if (special == Scenario.Humans || special == Scenario.Zombies)
                map.Players = 10;
            if (special != 0)
                map.Modes.Add(special);
            else if (Regex.IsMatch(file, "^(surf|kz|bkz|bhop|dyd|cg|hns_climb|deathrun|dr|jail|jb|ba_jail|ka|kart|race|deathrace|fun)_"))
                map.Modes.AddRange(new[] { 0, 1, 2 }); // made for a mode of plugins ("Other", modes.txt): zombies or bombs have no place in it
            else if (map.Ct > 0 && map.T > 0)
                map.Modes.AddRange(new[] { 0, 1, 2, 3, 4, 5, 8, 9, 14, 22, 45, 54, 57, 58 });
            else // one side's places: everybody starts there, as in many zombie maps
                map.Modes.AddRange(new[] { 1, 4, 8, 9, 14, 45, 54, 58 });
            if (map.FloorGuns && special == 0)
                map.Modes.Add(31);
            // what mod.json says of it: "maps": { "x": { "name", "description", "players", "modes" } }
            if (m.Json.TryGetValue("maps", out var all) && all is Dictionary<string, object> d)
                foreach (var kv in d)
                    if (kv.Key.Equals(file, StringComparison.OrdinalIgnoreCase) && kv.Value is Dictionary<string, object> own)
                        Options(m, map, own, log);
            if (map.Modes.Count == 0)
                why = "its mod.json names no mode it can be played in";
            return why == null ? map : null;
        }

        static void Options(Mod m, MapInfo map, Dictionary<string, object> own, Logger log)
        {
            if (Str(own, "name", 40).Length > 0)
                map.Title = Str(own, "name", 40);
            map.About = Str(own, "description");
            if (int.TryParse(Str(own, "players"), out int n))
                map.Players = Math.Max(2, Math.Min(32, n));
            if (!own.TryGetValue("modes", out var mo) || mo is string || !(mo is System.Collections.IEnumerable l))
                return;
            var modes = l.Cast<object>().Select(o => int.TryParse(Convert.ToString(o, CultureInfo.InvariantCulture), out int x) ? x : -1).Distinct().ToList();
            foreach (var x in modes.Where(x => !ModeColumn.ContainsKey(x)))
                log("Mod " + m.Name + ": " + map.File + " can't be played in mode " + x + " (only " + string.Join(", ", ModeColumn.Keys) + ").");
            map.Modes = modes.Where(ModeColumn.ContainsKey).ToList();
        }

        // a map's entities, the first of the lumps its header lists: their place in the file
        static void Place(Stream f, out int at, out int size)
        {
            var head = new byte[12];
            f.Seek(0, SeekOrigin.Begin);
            if (f.Read(head, 0, 12) != 12 || BitConverter.ToInt32(head, 0) != 30)
                throw new Exception("it isn't a Counter-Strike 1.6 map (BSP version 30)");
            at = BitConverter.ToInt32(head, 4);
            size = BitConverter.ToInt32(head, 8);
            if (at < 124 || size < 0 || (long)at + size > f.Length)
                throw new Exception("the file is damaged");
        }

        // how far from the centre the map goes: the box of its world, the first record of its last lump
        static int Reach(string bsp)
        {
            using (var f = new BinaryReader(File.OpenRead(bsp)))
            {
                f.BaseStream.Position = 4 + 8 * 14;
                int at = f.ReadInt32(), size = f.ReadInt32();
                if (at < 124 || size < 64 || (long)at + size > f.BaseStream.Length)
                    return 0;
                f.BaseStream.Position = at;
                float far = 0;
                for (int i = 0; i < 6; i++)
                    far = Math.Max(far, Math.Abs(f.ReadSingle()));
                return far < 1e6f ? (int)far : 0;
            }
        }

        public static string EntitiesOf(string bsp) => Entities(new Item { Source = bsp });

        static string Entities(Item item)
        {
            using (var f = File.OpenRead(item.Source))
            {
                Place(f, out int at, out int size);
                var b = new byte[size];
                f.Seek(at, SeekOrigin.Begin);
                for (int got = 0, n; got < size; got += n)
                    if ((n = f.Read(b, got, size - got)) <= 0)
                        throw new Exception("the file is damaged");
                return Latin.GetString(b);
            }
        }

        static string Title(string file)
        {
            var t = Regex.Replace(file.Replace('_', ' ').Trim(), " +", " ");
            return t.Length == 0 ? file : CultureInfo.InvariantCulture.TextInfo.ToTitleCase(t);
        }

        // The engine stops when a map names a texture file (.wad) that isn't there. The map's list keeps only the ones the mods or
        // the game have: the copy in the archive is changed, in its place (the list only gets shorter), never the player's file
        static readonly Regex WadKey = new Regex("\"wad\"\\s*\"([^\"]*)\"");
        static void CheckWads(string game, Dictionary<string, Item> items, List<MapInfo> maps, Logger log)
        {
            var lists = maps.ToDictionary(m => m, m => WadKey.Match(Entities(m.Bsp)).Groups[1].Value.Split(';')
                .Select(s => s.Replace('\\', '/').Split('/').Last().Trim().ToLowerInvariant()).Where(s => s.Length > 0).Distinct().ToList());
            var ask = lists.Values.SelectMany(l => l).Distinct().Where(w => !items.ContainsKey(w) && Regex.IsMatch(w, @"^[a-z0-9_\-\.]{1,60}$")).ToList();
            var has = ask.Count == 0 ? new HashSet<string>() : GameFiles(game, ask);
            foreach (var map in maps)
            {
                var missing = lists[map].Where(w => !items.ContainsKey(w) && !has.Contains(w)).ToList();
                if (missing.Count == 0)
                    continue;
                log("Map " + map.File + ": " + string.Join(", ", missing) + " not found: put it in the mod's folder, its textures won't show without it.");
                var b = File.ReadAllBytes(map.Bsp.Source);
                int at, size;
                using (var f = new MemoryStream(b))
                    Place(f, out at, out size);
                var text = Latin.GetString(b, at, size);
                var kept = "\"wad\" \"" + string.Join(";", lists[map].Except(missing)) + "\"";
                var neu = WadKey.Replace(text, w => kept.PadRight(w.Length), 1);
                if (neu.Length != text.Length)
                    throw new Exception(map.File + ": the list of textures didn't fit");
                Latin.GetBytes(neu, 0, neu.Length, b, at);
                map.Bsp.Bytes = b;
            }
        }

        // The same with the models and sprites its things name: one that isn't anywhere closes the game while the map loads ("... not
        // found"). A thing that is only that picture is left out of the copy in the archive, and one of the map's walls loses the
        // key (its broken pieces). The idea of looking before playing is Loner-Strike's, which refuses such maps
        static readonly Regex MapThing = new Regex(@"\{[^{}]*\}"), MapKey = new Regex("\"([^\"]*)\"\\s*\"([^\"]*)\"");
        static readonly HashSet<string> LoadsModels = new HashSet<string> { "cycler", "cycler_sprite", "cycler_weapon", "cycler_wreckage", "env_sprite", "env_glow",
            "env_shooter", "env_beam", "env_laser", "env_lightning", "env_model", "func_breakable", "func_pushable" };
        static bool ModelFile(string v) => v.EndsWith(".mdl", StringComparison.OrdinalIgnoreCase) || v.EndsWith(".spr", StringComparison.OrdinalIgnoreCase);
        static string ModelName(string v) => Regex.Replace(v, @"[\\/]+", "/").TrimStart('/').ToLowerInvariant();

        static void CheckModels(string game, Dictionary<string, Item> items, List<MapInfo> maps, Logger log)
        {
            var texts = maps.ToDictionary(m => m, m => Entities(m.Bsp));
            IEnumerable<string> Asks(string thing)
            {
                var keys = MapKey.Matches(thing).Cast<Match>().ToList();
                return keys.Any(k => k.Groups[1].Value == "classname" && LoadsModels.Contains(k.Groups[2].Value.ToLowerInvariant()))
                    ? keys.Select(k => k.Groups[2].Value).Where(ModelFile).Select(ModelName) : new string[0];
            }
            var asks = maps.ToDictionary(m => m, m => MapThing.Matches(texts[m]).Cast<Match>().SelectMany(t => Asks(t.Value)).Distinct().ToList());
            var look = asks.Values.SelectMany(l => l).Distinct().Where(f => !items.ContainsKey(f) && Regex.IsMatch(f, @"^[a-z0-9_\-\./ ]{1,100}$") && !f.Contains("..")).ToList();
            var has = look.Count == 0 ? new HashSet<string>() : GameFiles(game, look);
            foreach (var map in maps)
            {
                var missing = new HashSet<string>(asks[map].Where(f => !items.ContainsKey(f) && !has.Contains(f)));
                if (missing.Count == 0)
                    continue;
                log("Map " + map.File + ": " + string.Join(", ", missing.OrderBy(f => f)) + " not found: what shows them is left out, or the game would close. Put them in the mod's folder to see them.");
                var b = map.Bsp.Bytes ?? File.ReadAllBytes(map.Bsp.Source);
                int at, size;
                using (var f = new MemoryStream(b))
                    Place(f, out at, out size);
                var neu = MapThing.Replace(Latin.GetString(b, at, size), t =>
                {
                    if (!Asks(t.Value).Any(missing.Contains))
                        return t.Value;
                    bool wall = MapKey.Matches(t.Value).Cast<Match>().Any(k => k.Groups[1].Value == "model" && k.Groups[2].Value.StartsWith("*"));
                    var kept = wall ? MapKey.Replace(t.Value, k => ModelFile(k.Groups[2].Value) && missing.Contains(ModelName(k.Groups[2].Value)) ? "" : k.Value)
                        : "{\n\"classname\" \"info_null\"\n}";
                    return kept.Length > t.Length ? t.Value : kept.Substring(0, kept.Length - 1).PadRight(t.Length - 1) + "}";
                });
                if (neu.Length != size)
                    throw new Exception(map.File + ": the list of things didn't fit");
                Latin.GetBytes(neu, 0, neu.Length, b, at);
                map.Bsp.Bytes = b;
            }
        }

        // which of these the game's archives have (nartool takes them out to a folder of its own, erased after)
        static HashSet<string> GameFiles(string game, List<string> names)
        {
            var temp = Path.Combine(Path.GetTempPath(), "csnz_mods_" + Guid.NewGuid().ToString("N").Substring(0, 8));
            try
            {
                StudioSamples.Extract(game, temp, names);
                return new HashSet<string>(names.Where(n => File.Exists(Path.Combine(temp, n))));
            }
            finally { try { Directory.Delete(temp, true); } catch { } }
        }

        // the picture of the room window and the briefing, made when the mod has none
        static void Dress(MapInfo map, Dictionary<string, Item> items)
        {
            var picture = "gfx/maps/" + map.File + "_cso.tga";
            if (!items.ContainsKey(picture))
            {
                var own = new[] { ".png", ".jpg", ".jpeg" }.Select(e => Path.ChangeExtension(map.Bsp.Source, e)).FirstOrDefault(File.Exists);
                items[picture] = new Item { Name = picture, Bytes = Picture(own, map.Title) };
            }
            var text = "maps/" + map.File + ".txt";
            if (!items.ContainsKey(text))
                items[text] = new Item { Name = text, Bytes = Encoding.UTF8.GetPreamble().Concat(Encoding.UTF8.GetBytes(map.Title + "\r\n\r\n" + About(map))).ToArray() };
        }

        static string About(MapInfo map) => map.About.Length > 0 ? map.About : "A map of the mod " + map.Mod + ".";

        // 256 x 124, 32 bits, bottom up: what the game's own pictures of maps are
        static byte[] Picture(string file, string title)
        {
            const int W = 256, H = 124;
            using (var bmp = new Bitmap(W, H, PixelFormat.Format32bppArgb))
            {
                using (var g = Graphics.FromImage(bmp))
                {
                    bool drawn = false;
                    if (file != null)
                        try
                        {
                            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                            using (var src = Image.FromFile(file))
                            {
                                float k = Math.Max((float)W / src.Width, (float)H / src.Height);
                                g.DrawImage(src, (W - src.Width * k) / 2, (H - src.Height * k) / 2, src.Width * k, src.Height * k);
                            }
                            drawn = true;
                        }
                        catch { }
                    if (!drawn)
                        using (var back = new LinearGradientBrush(new Rectangle(0, 0, W, H), Color.FromArgb(30, 58, 56), Color.FromArgb(12, 18, 20), 60f))
                        using (var font = new Font("Segoe UI", 19, FontStyle.Bold, GraphicsUnit.Pixel))
                        using (var center = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center })
                        {
                            g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.AntiAlias;
                            g.FillRectangle(back, 0, 0, W, H);
                            g.DrawString(title, font, Brushes.White, new RectangleF(8, 8, W - 16, H - 16), center);
                        }
                }
                var tga = new byte[18 + W * H * 4];
                tga[2] = 2;
                tga[12] = W & 255; tga[13] = W >> 8; tga[14] = H;
                tga[16] = 32; tga[17] = 8;
                var data = bmp.LockBits(new Rectangle(0, 0, W, H), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
                for (int y = 0; y < H; y++)
                    System.Runtime.InteropServices.Marshal.Copy(data.Scan0 + y * data.Stride, tga, 18 + (H - 1 - y) * W * 4, W * 4);
                bmp.UnlockBits(data);
                for (int i = 18 + 3; i < tga.Length; i += 4)
                    tga[i] = 255;
                return tga;
            }
        }

        // ---- the server's side: a row of MapList.csv for each map, with a number it keeps while the mods come and go (the
        // rooms' saved settings go by it)
        static void WriteMaps(List<MapInfo> maps)
        {
            var rows = MapListRows();
            int width = rows[1].Length; // (not the header's: two of its names have commas)
            var used = new HashSet<int>(rows.Skip(1).Select(r => int.TryParse(r[0], out int n) ? n : 0));
            var ids = new Dictionary<string, object>();
            try
            {
                if (File.Exists(MapsFile) && MiniJson.Parse(File.ReadAllText(MapsFile, Encoding.UTF8)) is Dictionary<string, object> old &&
                    old.TryGetValue("ids", out var o) && o is Dictionary<string, object> had)
                    foreach (var kv in had)
                        if (used.Add(Convert.ToInt32(kv.Value)))
                            ids[kv.Key] = Convert.ToInt32(kv.Value);
            }
            catch { } // (a damaged file: new numbers)
            var lines = new List<object>();
            var texts = new Dictionary<string, object>();
            foreach (var m in maps.Take(MaxMaps))
            {
                if (!ids.ContainsKey(m.File))
                {
                    int free = FirstMapID;
                    while (!used.Add(free))
                        free++;
                    ids[m.File] = free;
                }
                var id = Convert.ToString(ids[m.File], CultureInfo.InvariantCulture);
                var c = Enumerable.Repeat("", width).ToArray();
                c[0] = id; c[1] = "#CSO_custom_" + m.File; c[2] = m.File;
                foreach (var mode in m.Modes)
                    c[ModeColumn[mode]] = id;
                // the weapon restrictions a room can pick, full rewards
                foreach (int i in new[] { 13, 14, 15, 16, 17, 18, 19, 20, 32, 33, 35, 83 })
                    c[i] = "1";
                c[28] = m.Players.ToString(CultureInfo.InvariantCulture);
                c[60] = m.Bomb ? "1" : m.Hostages ? "3" : "2"; // Original's mission: bomb, hostages, elimination
                if (m.Scenario is int s && s != 0)
                {
                    // what the game's own scenario maps say: how the result is counted, the tab of the room window, the difficulties
                    c[48] = "1"; c[49] = "4"; c[50] = "6"; c[51] = "1"; c[52] = "4"; c[60] = "";
                    c[58] = m.GameType > 0 ? m.GameType.ToString(CultureInfo.InvariantCulture) : "";
                    if (s == Scenario.Zombies)
                    {
                        c[67] = "3"; c[68] = "1"; c[75] = "1"; c[102] = "7";
                    }
                }
                int fun = m.Modes.FirstOrDefault(x => x == 12 || x == 16 || x == 37); // (the FUN tab's: one kind a map)
                if (fun != 0)
                {
                    c[62] = id; c[63] = fun.ToString(CultureInfo.InvariantCulture);
                    if (fun == 16)
                        c[55] = c[56] = "1"; // balls
                }
                lines.Add(string.Join(",", c));
                texts["CSO_custom_" + m.File] = m.Title;
                texts["CSO_MapInfo_" + m.File] = About(m);
                texts["CSO_Loading_Story_" + m.File] = About(m);
            }
            var json = MiniJson.Serialize(new Dictionary<string, object> { { "rows", lines }, { "texts", texts }, { "ids", ids } });
            File.WriteAllText(MapsFile + ".new", json, new UTF8Encoding(false));
            if (File.Exists(MapsFile))
                File.Delete(MapsFile);
            File.Move(MapsFile + ".new", MapsFile);
        }

        // ---- the archive
        static readonly byte[] NarKey = { 0x19, 0x5b, 0x7b, 0x2c, 0x65, 0x5e, 0x79, 0x25, 0x6e, 0x4b, 0x07, 0x21, 0x62, 0x7f, 0x00, 0x29 };

        static void Write(string nar, List<Item> items)
        {
            var part = nar + ".part";
            using (var to = File.Create(part))
            {
                to.Write(NarHead, 0, NarHead.Length);
                var entries = new List<NarEntry>();
                var buffer = new byte[81920];
                foreach (var i in items)
                {
                    long at = to.Position;
                    uint crc = 0xffffffff;
                    using (var from = i.Bytes != null ? (Stream)new MemoryStream(i.Bytes) : File.OpenRead(i.Source))
                        for (int n; (n = from.Read(buffer, 0, buffer.Length)) > 0;)
                        {
                            crc = Crc(crc, buffer, n);
                            to.Write(buffer, 0, n);
                        }
                    if (to.Position > int.MaxValue)
                        throw new Exception("the mods that are on add up to more than 2 GB: turn some off");
                    entries.Add(new NarEntry { Name = Prefix + i.Name, At = at, Size = (int)(to.Position - at), Crc = ~crc });
                }
                WriteNarDirectory(to, entries);
                WriteDiskMap(nar, to.Length, entries);
            }
            if (File.Exists(nar))
                File.Delete(nar);
            File.Move(part, nar);
        }

        // where the characters and the weapons in hand are in it: botassist (first_sight.inl) reads them before they're seen, so the
        // picture doesn't stop while the disk looks for them. The same text as botassist_disk_map.txt
        static readonly Regex DiskCharacter = new Regex(@"^/[^/]+/models/player/([^/]+)/\1(t|\d+)?\.(mdl|seq)$", RegexOptions.IgnoreCase),
            DiskHand = new Regex(@"^/[^/]+/models/(?:.+/)?(p_[^/]+?)\.mdl$", RegexOptions.IgnoreCase);
        static void WriteDiskMap(string nar, long size, List<NarEntry> entries)
        {
            var text = new StringBuilder("a " + Path.GetFileName(nar) + " " + size + "\n");
            foreach (var g in entries.Where(e => e.Size > 0)
                .Select(e => new { e, c = DiskCharacter.Match(e.Name), p = DiskHand.Match(e.Name) })
                .Where(x => x.c.Success || x.p.Success)
                .GroupBy(x => (x.c.Success ? "c:" + x.c.Groups[1].Value : x.p.Groups[1].Value).ToLowerInvariant()))
                if (!g.Key.Any(char.IsWhiteSpace))
                    text.Append(g.Key).Append(string.Concat(g.Select(x => " 0 " + x.e.At + " " + x.e.Size))).Append('\n');
            try { File.WriteAllText(Path.Combine(Path.GetDirectoryName(nar), "custommods_disk_map.txt"), text.ToString()); }
            catch { } // (they're read when they're seen, then)
        }

        // ---- an archive's parts, for NewContent.cs too
        internal class NarEntry
        {
            public string Name;
            public long At;
            public int Size;
            public uint Crc;
        }
        internal static readonly byte[] NarHead = { (byte)'N', (byte)'A', (byte)'R', 0, 0, 0, 0, 1 };

        internal static uint Crc(uint crc, byte[] data, int n)
        {
            for (int k = 0; k < n; k++)
                crc = CrcTable[(crc ^ data[k]) & 255] ^ (crc >> 8);
            return crc;
        }

        // the list of files that ends an archive
        internal static void WriteNarDirectory(Stream to, List<NarEntry> entries)
        {
            using (var dir = new MemoryStream())
            {
                var w = new BinaryWriter(dir);
                w.Write(new byte[] { 1, 0, 0, 0, 0, 0, 0, 0, 0x2a, 0x10, 0, 0, 1, 0, 0, 0 });
                w.Write(entries.Count);
                foreach (var e in entries)
                {
                    var name = Encoding.ASCII.GetBytes(e.Name);
                    w.Write((ushort)name.Length);
                    w.Write(name);
                    w.Write(0); // stored
                    w.Write((int)e.At);
                    w.Write(e.Size);
                    w.Write(e.Size);
                    w.Write(0x6ADDAB54); // the time lostcso.nar's files have
                    w.Write(e.Crc);
                }
                w.Flush();
                var blob = Bzip2.Compress(dir.ToArray());
                for (int i = 0; i < blob.Length; i++) // (the key starts again every 0x2000 bytes: a multiple of its 16)
                    blob[i] ^= NarKey[i % 16];
                to.Write(blob, 0, blob.Length);
                to.Write(BitConverter.GetBytes((uint)blob.Length ^ 0x4076551F), 0, 4);
                to.Write(NarHead, 0, 4);
            }
        }

        // the names in an archive of the game (GameModels.cs)
        internal static List<string> NarNames(string nar) => NarEntries(nar).Select(e => e.Name).ToList();
        internal static List<NarEntry> NarEntries(string nar)
        {
            using (var f = new BinaryReader(new FileStream(nar, FileMode.Open, FileAccess.Read, FileShare.ReadWrite)))
            {
                f.BaseStream.Seek(-8, SeekOrigin.End);
                long size = f.ReadUInt32() ^ 0x4076551F;
                if (size > 16 << 20 || size > f.BaseStream.Length - 16)
                    throw new Exception(Path.GetFileName(nar) + " isn't an archive of the game");
                f.BaseStream.Seek(-8 - size, SeekOrigin.End);
                var blob = f.ReadBytes((int)size);
                for (int i = 0; i < blob.Length; i++)
                    blob[i] ^= NarKey[i % 16];
                var d = new BinaryReader(new MemoryStream(Bzip2.Decompress(blob)));
                d.BaseStream.Position = 16;
                var r = new List<NarEntry>();
                for (int i = 0, n = d.ReadInt32(); i < n; i++)
                {
                    var e = new NarEntry { Name = Encoding.ASCII.GetString(d.ReadBytes(d.ReadUInt16())) };
                    d.ReadInt32(); // how it's kept
                    e.At = d.ReadUInt32();
                    d.ReadInt32();
                    e.Size = d.ReadInt32();
                    d.ReadInt32(); // its time
                    e.Crc = d.ReadUInt32();
                    r.Add(e);
                }
                return r;
            }
        }

        // a file kept as it is in one of the archives the launcher downloads; null when it isn't there
        internal static byte[] FromNar(string nar, string name)
        {
            var e = !File.Exists(nar) ? null : NarEntries(nar).FirstOrDefault(x => x.Name.Equals(name, StringComparison.OrdinalIgnoreCase));
            if (e == null)
                return null;
            var body = new byte[e.Size];
            using (var f = new FileStream(nar, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
            {
                f.Position = e.At;
                for (int have = 0, n; have < body.Length; have += n)
                    if ((n = f.Read(body, have, body.Length - have)) <= 0)
                        return null;
            }
            return body;
        }

        static readonly uint[] CrcTable = Enumerable.Range(0, 256).Select(i =>
        {
            uint c = (uint)i;
            for (int k = 0; k < 8; k++)
                c = (c & 1) != 0 ? 0xEDB88320 ^ (c >> 1) : c >> 1;
            return c;
        }).ToArray();
    }

    // bzip2, which an archive's directory is in and .NET doesn't have. Valid and simple (all the codes are as long), not small:
    // a directory is a few KB
    static class Bzip2
    {
        // (without checking its sums: what's read says itself whether it makes sense)
        public static byte[] Decompress(byte[] data)
        {
            long at = 32; // the bit; after "BZh9"
            Exception Bad() => new Exception("a damaged archive");
            int Get(int n)
            {
                int v = 0;
                for (; n > 0; n--, at++)
                {
                    if (at >> 3 >= data.Length)
                        throw Bad();
                    v = v << 1 | data[at >> 3] >> (int)(7 - (at & 7)) & 1;
                }
                return v;
            }
            if (data.Length < 14 || data[0] != 'B' || data[1] != 'Z' || data[2] != 'h' || data[3] < '1' || data[3] > '9')
                throw Bad();
            int most = (data[3] - '0') * 100000;
            var to = new MemoryStream();
            for (;;)
            {
                int a = Get(24), b = Get(24);
                Get(32); // its sum
                if (a == 0x177245 && b == 0x385090) // the end
                    return to.ToArray();
                if (a != 0x314159 || b != 0x265359 || Get(1) != 0)
                    throw Bad();
                int origin = Get(24), rows = Get(16);
                var used = new List<byte>();
                for (int i = 0; i < 16; i++)
                    if ((rows >> (15 - i) & 1) != 0)
                        for (int k = 0, row = Get(16); k < 16; k++)
                            if ((row >> (15 - k) & 1) != 0)
                                used.Add((byte)(i * 16 + k));
                int tables = Get(3), selectors = Get(15), symbols = used.Count + 2;
                if (tables < 2 || tables > 6 || selectors == 0 || used.Count == 0)
                    throw Bad();
                var front = Enumerable.Range(0, tables).ToList();
                var which = new int[selectors];
                for (int i = 0; i < selectors; i++)
                {
                    int j = 0;
                    while (Get(1) != 0)
                        if (++j >= tables)
                            throw Bad();
                    which[i] = front[j];
                    front.RemoveAt(j);
                    front.Insert(0, which[i]);
                }
                var limit = new int[tables][];
                var first = new int[tables][];
                var order = new int[tables][];
                for (int t = 0; t < tables; t++)
                {
                    var length = new int[symbols];
                    for (int i = 0, n = Get(5); i < symbols; i++)
                    {
                        while (Get(1) != 0)
                            n += Get(1) == 0 ? 1 : -1;
                        if (n < 1 || n > 20)
                            throw Bad();
                        length[i] = n;
                    }
                    order[t] = Enumerable.Range(0, symbols).OrderBy(i => length[i]).ToArray(); // (it keeps the order of the equal ones)
                    limit[t] = new int[21]; // the last code of each length
                    first[t] = new int[21]; // code - this: its place in the order
                    for (int n = 1, code = 0, before = 0; n <= 20; n++, code <<= 1)
                    {
                        int here = length.Count(l => l == n);
                        first[t][n] = code - before;
                        code += here;
                        before += here;
                        limit[t][n] = here == 0 ? -1 : code - 1;
                    }
                }
                var next = new int[most];
                var counts = new int[256];
                int size = 0, run = 0, step = 1;
                for (int s = 0, left = 0, group = -1; ; left--)
                {
                    if (left == 0)
                    {
                        if (++group >= selectors)
                            throw Bad();
                        left = 50;
                    }
                    int t = which[group], code = 0, n = 0;
                    do
                    {
                        if (++n > 20)
                            throw Bad();
                        code = code << 1 | Get(1);
                    } while (code > limit[t][n]);
                    s = order[t][code - first[t][n]];
                    if (s < 2)
                    {
                        run += step << s;
                        step <<= 1;
                        if (run > most)
                            throw Bad();
                        continue;
                    }
                    if (size + run >= most && s != symbols - 1 || size + run > most)
                        throw Bad();
                    for (; run > 0; run--)
                    {
                        next[size++] = used[0];
                        counts[used[0]]++;
                    }
                    step = 1;
                    if (s == symbols - 1)
                        break;
                    var x = used[s - 1];
                    used.RemoveAt(s - 1);
                    used.Insert(0, x);
                    next[size++] = x;
                    counts[x]++;
                }
                if (origin >= size)
                    throw Bad();
                for (int i = 0, sum = 0; i < 256; i++)
                {
                    int c = counts[i];
                    counts[i] = sum;
                    sum += c;
                }
                for (int i = 0; i < size; i++)
                    next[counts[next[i] & 255]++] |= i << 8;
                int p = next[origin] >> 8, same = 0, was = -1;
                for (int i = 0; i < size; i++)
                {
                    int v = next[p] & 255;
                    p = next[p] >> 8;
                    if (same == 4) // after four alike, how many more
                    {
                        for (int k = 0; k < v; k++)
                            to.WriteByte((byte)was);
                        same = 0;
                        was = -1;
                        continue;
                    }
                    same = v == was ? same + 1 : 1;
                    was = v;
                    to.WriteByte((byte)v);
                }
            }
        }

        public static byte[] Compress(byte[] data)
        {
            var bits = new Bits();
            foreach (char c in "BZh9")
                bits.Put(c, 8);
            uint whole = 0;
            const int Block = 400000; // (the runs below can make it 5/4 as long, under the format's 900000)
            for (int at = 0; at < data.Length; at += Block)
            {
                int end = Math.Min(at + Block, data.Length);
                uint crc = 0xffffffff;
                for (int i = at; i < end; i++)
                {
                    crc ^= (uint)data[i] << 24;
                    for (int k = 0; k < 8; k++)
                        crc = (crc & 0x80000000) != 0 ? (crc << 1) ^ 0x04c11db7 : crc << 1;
                }
                crc = ~crc;
                whole = ((whole << 1) | (whole >> 31)) ^ crc;
                PutBlock(bits, Runs(data, at, end), crc);
            }
            bits.Put(0x177245, 24);
            bits.Put(0x385090, 24);
            bits.Put(whole, 32);
            return bits.Done();
        }

        // 4 to 259 equal bytes: four of them, then how many more
        static byte[] Runs(byte[] data, int at, int end)
        {
            var b = new List<byte>();
            for (int i = at; i < end;)
            {
                int n = 1;
                while (n < 259 && i + n < end && data[i + n] == data[i])
                    n++;
                for (int k = 0; k < Math.Min(n, 4); k++)
                    b.Add(data[i]);
                if (n >= 4)
                    b.Add((byte)(n - 4));
                i += n;
            }
            return b.ToArray();
        }

        static void PutBlock(Bits bits, byte[] s, uint crc)
        {
            // Burrows-Wheeler: the rotations in order, then their last bytes
            int size = s.Length;
            var rows = Enumerable.Range(0, size).ToArray();
            Array.Sort(rows, (x, y) =>
            {
                for (int k = 0; k < size && x != y; k++)
                {
                    int p = x + k, q = y + k;
                    int d = s[p >= size ? p - size : p] - s[q >= size ? q - size : q];
                    if (d != 0)
                        return d;
                }
                return 0;
            });
            // move to front, the zeros' runs in bijective base 2
            var used = s.Distinct().OrderBy(x => x).ToList();
            var front = new List<byte>(used);
            var symbols = new List<int>();
            int zeros = 0;
            void Flush()
            {
                for (int n = zeros; n > 0; n = (n - 1) / 2)
                    symbols.Add((n & 1) == 1 ? 0 : 1);
                zeros = 0;
            }
            foreach (int r in rows)
            {
                byte v = s[r == 0 ? size - 1 : r - 1];
                int j = front.IndexOf(v);
                if (j == 0)
                {
                    zeros++;
                    continue;
                }
                Flush();
                symbols.Add(j + 1);
                front.RemoveAt(j);
                front.Insert(0, v);
            }
            Flush();
            symbols.Add(used.Count + 1);

            bits.Put(0x314159, 24);
            bits.Put(0x265359, 24);
            bits.Put(crc, 32);
            bits.Put(0, 1);
            bits.Put((uint)Array.IndexOf(rows, 0), 24);
            for (int i = 0; i < 16; i++)
                bits.Put(used.Any(u => u >> 4 == i) ? 1u : 0, 1);
            for (int i = 0; i < 16; i++)
                if (used.Any(u => u >> 4 == i))
                    for (int k = 0; k < 16; k++)
                        bits.Put(used.Contains((byte)(i << 4 | k)) ? 1u : 0, 1);
            int alphabet = used.Count + 2, length = 1, groups = (symbols.Count + 49) / 50;
            while (1 << length < alphabet)
                length++;
            bits.Put(2, 3); // (the format wants two tables at least: the same one twice, every group on the first)
            bits.Put((uint)groups, 15);
            for (int i = 0; i < groups; i++)
                bits.Put(0, 1);
            for (int t = 0; t < 2; t++)
            {
                bits.Put((uint)length, 5);
                for (int i = 0; i < alphabet; i++)
                    bits.Put(0, 1);
            }
            foreach (int v in symbols)
                bits.Put((uint)v, length);
        }

        class Bits
        {
            readonly MemoryStream to = new MemoryStream();
            int held, count;
            public void Put(uint v, int n)
            {
                for (int i = n - 1; i >= 0; i--)
                {
                    held = held << 1 | (int)(v >> i & 1);
                    if (++count == 8)
                    {
                        to.WriteByte((byte)held);
                        held = count = 0;
                    }
                }
            }
            public byte[] Done()
            {
                while (count != 0)
                    Put(0, 1);
                return to.ToArray();
            }
        }
    }
}
