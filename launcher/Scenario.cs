// The tables of a mod's Human Scenario and Zombie Scenario maps. The rounds, the waves, the enemies and their routes of those
// modes aren't in the .bsp: the game reads them from maps/zbs_<kind>_<map>.cso, encrypted CSV files (mod\tools\csodec.py). An
// author writes maps\zbs_<kind>_<map>.csv in the mod and ModPack.cs packs it as the game wants it. The ones the map can't run
// without are made here out of what was placed in the editor, so a map works from the first try and its author changes what they
// want later. What each column does: mod\tools\hammer\MAPPING.md.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    static class Scenario
    {
        public const int Zombies = 15, Humans = 17;
        // zbs_<map> has the rounds; the rest are zbs_<kind>_<map>
        static readonly string[] Kinds =
        { "sp", "wave", "zt", "ap", "move", "trg", "map_trg", "evt", "as", "heli", "path_d", "abot", "up", "sk", "pos", "rrr", "dropitem", "die_event", "supply", "itembox" };
        const string RoundsHead = "round,waveTypes,{0},damageAdd,attackRangeAdd,healthAdd,armorAdd,speedAdd,IntervalAdd,moneyAdd,BGM,PlayerSpawn";
        const string EnemiesHead = "id,appearance,attackDamage,attackRange,attackInterval,health,armor,speed,bonusMoney,priority,skill,color,Killtype,EventClass,propensity,clearpoint,dropItem,specialty,searchInterval,attackSpread,bombDamage,bombCoolTime,flinchAvoidRatio";

        public static string FileOf(string kind, string map) => "zbs_" + (kind.Length > 0 ? kind + "_" : "") + map;

        // "maps/zbs_wave_hs_mymap.csv" -> wave, when hs_mymap is the map asked for; null: it isn't a table of that map
        public static string KindOf(string name, string map)
        {
            var file = Path.GetFileNameWithoutExtension(name).ToLowerInvariant();
            return file == FileOf("", map) ? "" : Kinds.FirstOrDefault(k => file == FileOf(k, map));
        }

        // ---- the entities of a .bsp or of a .map (there, brushes are blocks of their own inside the entity)
        public static List<Dictionary<string, string>> Parse(string text)
        {
            var all = new List<Dictionary<string, string>>();
            Dictionary<string, string> now = null;
            int depth = 0;
            foreach (Match m in Regex.Matches(text, "^\\s*//[^\\n]*|\"([^\"\\n]*)\"[ \\t]+\"([^\"\\n]*)\"|[{}]", RegexOptions.Multiline))
                if (m.Value == "{")
                {
                    if (++depth == 1)
                        all.Add(now = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase));
                    else if (depth == 2 && now != null)
                        now["\tbrush"] = "1";
                }
                else if (m.Value == "}")
                    depth = Math.Max(0, depth - 1);
                else if (depth == 1 && m.Groups[1].Success)
                    now[m.Groups[1].Value] = m.Groups[2].Value;
            return all;
        }

        static string Get(Dictionary<string, string> e, string key) => e.TryGetValue(key, out var v) ? v.Trim() : "";
        static IEnumerable<Dictionary<string, string>> Of(List<Dictionary<string, string>> all, string name) => all.Where(e => Get(e, "classname") == name);
        static int Int(string s) => int.TryParse(s, NumberStyles.Integer, CultureInfo.InvariantCulture, out int n) ? n : 0;
        static float[] Place(Dictionary<string, string> e)
        {
            var p = Get(e, "origin").Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries)
                .Select(s => float.TryParse(s, NumberStyles.Float, CultureInfo.InvariantCulture, out float f) ? f : 0).ToArray();
            return p.Length == 3 ? p : new float[3];
        }

        // ---- text -> the rows the game counts: no empty lines, no notes (//), commas (a spreadsheet of many countries writes ;)
        public static List<string[]> Rows(string text)
        {
            var lines = text.TrimStart('\ufeff').Split('\n').Select(l => l.TrimEnd('\r')).Where(l => l.Trim(' ', '\t', ',', ';').Length > 0 && !l.TrimStart(' ', '"').StartsWith("//")).ToList();
            bool semicolons = lines.Count > 0 && lines.Sum(l => l.Count(c => c == ';')) > lines.Sum(l => l.Count(c => c == ','));
            return lines.Select(l => (semicolons ? l.Replace(',', '.').Replace(';', ',') : l).Split(',').Select(c => c.Trim().Trim('"')).ToArray()).ToList();
        }

        static string Text(List<string[]> rows) => string.Concat(rows.Select(r => string.Join(",", r) + "\r\n"));

        public static List<string[]> Read(string file) => Rows(File.ReadAllText(file, Encoding.UTF8));

        public static byte[] Pack(List<string[]> rows) => Encrypt(Encoding.UTF8.GetBytes(Text(rows)));

        // hw.dll 0x02758c80: TEA, 32 rounds, a fixed key, blocks of 8 bytes filled up with zeros
        static byte[] Encrypt(byte[] plain)
        {
            var b = new byte[(plain.Length + 7) / 8 * 8];
            Buffer.BlockCopy(plain, 0, b, 0, plain.Length);
            unchecked
            {
                for (int i = 0; i < b.Length; i += 8)
                {
                    uint x = BitConverter.ToUInt32(b, i), y = BitConverter.ToUInt32(b, i + 4), s = 0;
                    for (int n = 0; n < 32; n++)
                    {
                        s += 0x9E3779B9;
                        x += ((y << 4) + 0xB38520FD) ^ (y + s) ^ ((y >> 5) + 0x5F30E75F);
                        y += ((x << 4) + 0xE2EB67E0) ^ (x + s) ^ ((x >> 5) + 0xFC67A521);
                    }
                    Buffer.BlockCopy(BitConverter.GetBytes(x), 0, b, i, 4);
                    Buffer.BlockCopy(BitConverter.GetBytes(y), 0, b, i + 4, 4);
                }
            }
            return b;
        }

        // what the rules of the mode go by, also in MapList.csv (SubType): the first row of zbs_<map>
        public static int GameType(Dictionary<string, List<string[]>> tables) =>
            tables.TryGetValue("", out var r) && r.Count > 0 && r[0].Length > 1 && r[0][0].Equals("gametype", StringComparison.OrdinalIgnoreCase) ? Int(r[0][1]) : 0;

        // ---- the tables a map lacks, made from its entities
        public static Dictionary<string, List<string[]>> Make(List<Dictionary<string, string>> map, Dictionary<string, List<string[]>> own, int mode)
        {
            var made = new Dictionary<string, List<string[]>>();
            Action<string, IEnumerable<string>> add = (kind, lines) => made[kind] = Rows(string.Join("\n", lines));
            var spawns = Of(map, "zombiespawn").GroupBy(e => Int(Get(e, "id"))).OrderBy(g => g.Key).Select(g => g.First()).ToList();
            var starts = Of(map, "playerspawn").Where(e => Int(Get(e, "id")) >= 0).ToList();
            int first = starts.Count > 0 ? starts.Min(e => Int(Get(e, "id"))) : 0;
            bool humans = mode == Humans;

            if (!own.ContainsKey("zt"))
                add("zt", new[] { EnemiesHead }.Concat(humans ? Soldiers : Zombie));
            // the soldiers' routes: where csnz_attackpoint says, or else towards where the players start
            var points = Of(map, "csnz_attackpoint").Select(e => new { Id = Math.Max(1, Int(Get(e, "id"))), At = Place(e), Stand = Get(e, "stand") == "1" ? 1 : 0 }).ToList();
            if (points.Count == 0)
                points = (starts.Count > 0 ? starts : Of(map, "info_player_start").ToList()).Select(e => new { Id = 1, At = Place(e), Stand = 1 }).ToList();
            if (humans && !own.ContainsKey("ap") && !own.ContainsKey("move") && points.Count > 0)
            {
                add("ap", new[] { "id,x,y,z,standAttack" }.Concat(points.OrderBy(p => p.Id).Select(p =>
                    string.Format(CultureInfo.InvariantCulture, "{0},{1:0.###},{2:0.###},{3:0.###},{4}", p.Id, p.At[0], p.At[1], p.At[2], p.Stand))));
                add("move", new[] { "id,path0,path1,path2" }.Concat(points.Select(p => p.Id).Distinct().OrderBy(i => i).Select(i => i + "," + i + ",,")));
            }
            bool rounds = !own.ContainsKey(""), waves = !own.ContainsKey("wave");
            if (rounds && waves && spawns.Count > 0)
            {
                // (as many enemies a minute whatever the number of places they come from)
                int every = Math.Max(3, Math.Min(30, spawns.Count));
                var plan = humans ? SoldierRounds : ZombieRounds;
                int time = humans ? 300 : 180;
                var wave = new List<string> { "waveID,spawnPoint,startTime,endTime,intervalTime,zombi,zombiRatio,eventmessage,MovePath" };
                var round = new List<string> { "gametype," + (humans ? 2 : 0), "roundTime,180", "wall,0", "wall,0" };
                if (!humans)
                    round.Add("wallexp,0"); // (the game skips seven lines in Zombie Scenario, six in Human Scenario)
                round.AddRange(new[] { "RewardRound,0", string.Format(RoundsHead, humans ? "limit time" : "GoalKillCount") });
                for (int r = 1; r <= plan.Length; r++)
                {
                    foreach (var e in spawns)
                        wave.Add(string.Join(",", r, Int(Get(e, "id")), 5, time - 10, every, plan[r - 1].Who, plan[r - 1].Ratio, "", humans ? Route(e, points.Select(p => new KeyValuePair<int, float[]>(p.Id, p.At))).ToString() : ""));
                    if (plan[r - 1].Boss > 0)
                        wave.Add(string.Join(",", r, Int(Get(spawns[0], "id")), 30, 30, 0, plan[r - 1].Boss, 1, "", humans ? Route(spawns[0], points.Select(p => new KeyValuePair<int, float[]>(p.Id, p.At))).ToString() : ""));
                    int k = r - 1;
                    round.Add(string.Join(",", r, r, humans ? time : 0, k * 3, 0, k * 8, k * 5, k * 4, 0, k * 10, humans ? (plan[k].Boss > 0 ? 6 : 5) : (plan[k].Boss > 0 ? 3 : 2), first));
                }
                add("wave", wave);
                add("", round);
            }
            return made;
        }

        // "path" on the zombiespawn, or the nearest of the routes
        static int Route(Dictionary<string, string> spawn, IEnumerable<KeyValuePair<int, float[]>> points)
        {
            int own = Int(Get(spawn, "path"));
            if (own > 0)
                return own;
            var at = Place(spawn);
            return points.OrderBy(p => Enumerable.Range(0, 3).Sum(i => (p.Value[i] - at[i]) * (p.Value[i] - at[i]))).Select(p => p.Key).DefaultIfEmpty(1).First();
        }

        class Stage
        {
            public string Who, Ratio;
            public int Boss;
            public Stage(string who, string ratio, int boss = 0) { Who = who; Ratio = ratio; Boss = boss; }
        }
        // (clearpoint: a round of elimination ends when those of the dead add up to 100)
        static readonly string[] Soldiers =
        {
            "1,bot_light,60,2500,1.5,60,0,240,200,0,0,255 255 255,0,1,0,2.5,10,L,0.05,3,0,0,25",
            "2,bot_sniper,150,5000,5,50,0,200,300,0,0,255 255 255,0,3,0,3,10,S,0.05,0.75,0,0,10",
            "3,bot_rocket,200,4000,8,90,0,200,400,0,0,255 255 255,0,4,0,3,10,R,0.05,4,0,0,10",
            "4,bot_heavy,120,2500,1,900,200,170,1000,1,0,255 255 255,0,2,0,6,10,H,0.05,3,0,0,5",
            "5,bot_heavy_boss,180,2500,1,8000,500,180,5000,1,0,255 255 255,0,2,0,30,11,H,0.05,3,0,0,5",
        };
        static readonly Stage[] SoldierRounds =
        { new Stage("1", "1"), new Stage("1 2", "5 1"), new Stage("1 2 3", "6 1 1"), new Stage("1 2 3 4", "8 2 2 1"), new Stage("1 2 3", "6 1 1", 5) };
        static readonly string[] Zombie =
        {
            "1,zombi_host,12,40,4,60,0,140,60,0,0,255 255 255,0,100,0,0,1",
            "2,speed_zombi_host,14,50,5,45,0,190,60,0,0,255 255 255,0,110,0,0,1",
            "3,heavy_zombi_host,12,45,4,220,60,105,100,0,0,255 255 255,0,120,0,0,1",
            "4,zombi_origin,16,40,3,110,40,150,120,0,1,255 255 255,0,101,0,0,1",
            "5,speed_zombi_origin,20,50,4,80,30,210,120,0,2,255 255 255,0,111,0,0,1",
            "6,heavy_zombi_origin,18,45,3,320,120,120,150,0,3,255 255 255,0,121,0,0,1",
            "7,zbs_bossS_jun00,50,90,0.7,12000,1000,140,5000,1,3,255 255 255,0,150,0,0,2",
        };
        static readonly Stage[] ZombieRounds =
        {
            new Stage("1", "1"), new Stage("1 2", "4 1"), new Stage("1 2 3", "4 2 1"), new Stage("1 2 3", "3 3 1"), new Stage("1 2 4", "3 2 1", 7), new Stage("1 4 5", "2 2 1"),
            new Stage("4 5 3", "3 2 1"), new Stage("4 5 6", "4 2 1"), new Stage("4 5 6", "3 3 1"), new Stage("4 5 6", "3 3 2", 7),
        };

        // every monster the game has a look for (mp.dll's tables), by the name "appearance" uses
        public static readonly string[] Monsters = (
            "bot_heavy bot_light bot_sniper bot_rocket comanche airbot_drone airbot_hmissile airbot_osprey bot_heavy_boss goliath zombi_host zombi_origin speed_zombi_host " +
            "speed_zombi_origin heavy_zombi_host heavy_zombi_origin pc_zombi_host pc_zombi_origin heal_zombi_host heal_zombi_origin zbs_bossS_jun00 bonus_mon zbs_bossL_big00 " +
            "deimos_zombi_host deimos_zombi_origin bonus_mon02 zbs_bossL_big01 zbs_bossS_jun01 zbs_bossL_big02 zbs_bossS_jun02 zbs_bossS_jun03 stamper_zombi_host stamper_zombi_origin " +
            "witch_zombi_host witch_zombi_origin zbs_bossL_big03 zbs_bossL_big04 zbs_bossL_big05 zbs_bossL_big06 resident_zombi_host resident_zombi_origin boomer_zombi_host " +
            "boomer_zombi_origin zombiedog zbs_bossL_big07 zbs_bossL_big07_friend zbs_bossL_big08 zbs_bossL_big09 zbs_bossL_big09_nohealthbar kraken_tentacle krakenbody " +
            "krakenbody_Laser frozenterror frozenterror2 gluttony envy_zavist envy_neid zbs_bossL_big06_shelter bearboss drrex infectedrex grasshopper zombieclimber zombiejack " +
            "cronobotics53 cronobotics54 flydrone mx2000 mr-x_zb elite_forceC elite_forceT lightzombieboss bootleg bootlegArmorDummy brachyura zbs64 zbs64Comanche zbsgoliath zbs71 " +
            "zbs72 zbs73 cosspeed1_host cosspeed1_origin devilskinlight_host devilskinlight_origin santaskinlight_host santaskinlight_origin studentlight_host studentlight_origin " +
            "y19s2lightskin_host y19s2lightskin_origin chefskinheavy_host chefskinheavy_origin santaskinheavy_host santaskinheavy_origin twskinheavy_host twskinheavy_origin " +
            "y19s4psycho_host y19s4psycho_origin y20s1doctorskin_host y20s1doctorskin_origin stonedeimos2_host stonedeimos2_origin stoneboomer_host stoneboomer_origin " +
            "nurseskinresi_host nurseskinresi_origin mummystamper_host mummystamper_origin y20s1witchskin_host y20s1witchskin_origin flyingzombi_host flyingzombi_origin " +
            "y19s4rustywing_host y19s4rustywing_origin pass_zombi_host pass_zombi_origin y19s2bloterskin_host y19s2bloterskin_origin booster_zombi_host booster_zombi_origin " +
            "revival_zombi_host revival_zombi_origin teleport_zombi_host teleport_zombi_origin akshazombi_host akshazombi_origin china_zombi_host china_zombi_origin zbs_elite_01 zbs74 " +
            "zbs81mid zbs81 zbs82 zbs83 zbs83Tail zombielarva zbs83TailMidBoss zbs84mx2000 zbs84 zbs8defense zbs91 zbs92 zbs92_midboss91 zbs93 littlegiant armorgiant").Split(' ');

        // ---- what would stop the map from working, in words its author can act on
        // mods: the ids of its mod's own enemies ("enemies" in mod.json)
        public static List<string> Check(string name, List<Dictionary<string, string>> map, Dictionary<string, List<string[]>> own, int mode, IEnumerable<string> mods = null)
        {
            var wrong = new List<string>();
            if (mode != Zombies && mode != Humans)
                return wrong;
            var all = new Dictionary<string, List<string[]>>(own);
            foreach (var kv in Make(map, own, mode))
                all[kv.Key] = kv.Value;
            Func<string, string> file = kind => FileOf(kind, name) + ".csv";
            Func<string, int, HashSet<int>> ids = (kind, skip) => new HashSet<int>(all.TryGetValue(kind, out var t) ? t.Skip(skip).Select(r => Int(r[0])) : new int[0]);
            Func<string, IEnumerable<int>> numbers = s => s.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries).Select(Int);
            Func<string[], int, string> cell = (r, i) => i < r.Length ? r[i] : "";

            var points = new HashSet<int>(Of(map, "zombiespawn").Select(e => Int(Get(e, "id"))));
            var starts = new HashSet<int>(Of(map, "playerspawn").Select(e => Int(Get(e, "id"))));
            if (all.TryGetValue("sp", out var sp))
                foreach (var r in sp)
                    (cell(r, 0) == "Z" ? points : starts).Add(Int(cell(r, 1)));
            if (points.Count == 0)
                wrong.Add("it has no zombiespawn: the enemies have nowhere to come from");
            if (!all.ContainsKey("") || !all.ContainsKey("wave"))
            {
                if (points.Count > 0)
                    wrong.Add(file("") + " and " + file("wave") + " go together: write both, or neither and the launcher makes them");
                return wrong;
            }
            var rounds = all[""];
            int head = mode == Zombies ? 7 : 6;
            if (rounds.Count <= head || !int.TryParse(rounds[head][0], out _) || int.TryParse(rounds[head - 1][0], out _) || rounds[0][0].ToLowerInvariant() != "gametype")
            {
                wrong.Add(file("") + ": its first " + (mode == Zombies ? "seven lines have to be gametype, roundTime, wall, wall, wallexp," : "six lines have to be gametype, roundTime, wall, wall,") + " RewardRound and the names of the columns, and the rounds after them");
                return wrong;
            }
            foreach (var kind in new[] { "wave", "zt" })
                if (all[kind].Count > 0 && int.TryParse(all[kind][0][0], out _))
                    wrong.Add(file(kind) + ": its first line has to be the names of the columns, the game skips it");
            // (one the game doesn't know closes it while the map loads)
            var known = new HashSet<string>(Monsters.Concat((mods ?? new string[0]).SelectMany(m => new[] { m, m.EndsWith("_m") ? m.Substring(0, m.Length - 2) : m + "_m" })), StringComparer.OrdinalIgnoreCase);
            var strange = all["zt"].Skip(1).Select(r => cell(r, 1)).Where(a => !known.Contains(a)).Distinct().ToList();
            if (strange.Count > 0)
                wrong.Add(file("zt") + ": appearances that are neither the game's nor an enemy of this mod: " + string.Join(", ", strange));
            HashSet<int> waves = ids("wave", 1), enemies = ids("zt", 1), moves = ids("move", 1), routes = ids("ap", 1);
            var unknownWaves = rounds.Skip(head).SelectMany(r => numbers(cell(r, 1))).Concat(all.TryGetValue("trg", out var trg) ? trg.Skip(1).SelectMany(r => numbers(cell(r, 3))) : new int[0]).Where(w => !waves.Contains(w)).Distinct().ToList();
            if (unknownWaves.Count > 0)
                wrong.Add("waves that aren't in " + file("wave") + ": " + string.Join(", ", unknownWaves));
            var noStart = rounds.Skip(head).Select(r => Int(cell(r, 11))).Where(p => starts.Count > 0 && !starts.Contains(p)).Distinct().ToList();
            if (noStart.Count > 0)
                wrong.Add(file("") + ": PlayerSpawn " + string.Join(", ", noStart) + ", but no playerspawn has that id");
            var rows = all["wave"].Skip(1).Where(r => cell(r, 1) != "9999").ToList(); // (9999: only a message)
            var noPoint = rows.Select(r => Int(cell(r, 1))).Where(p => !points.Contains(p)).Distinct().ToList();
            if (noPoint.Count > 0)
                wrong.Add(file("wave") + ": spawnPoint " + string.Join(", ", noPoint) + ", but no zombiespawn has that id");
            var noEnemy = rows.SelectMany(r => numbers(cell(r, 5))).Where(z => !enemies.Contains(z)).Distinct().ToList();
            if (noEnemy.Count > 0)
                wrong.Add(file("wave") + ": enemies that aren't in " + file("zt") + ": " + string.Join(", ", noEnemy));
            if (rows.Any(r => numbers(cell(r, 5)).Count() != numbers(cell(r, 6)).Count()))
                wrong.Add(file("wave") + ": zombi and zombiRatio need as many numbers as each other");
            if (mode == Humans)
            {
                var noMove = rows.Select(r => Int(cell(r, 8))).Where(m => m > 0 && !moves.Contains(m)).Distinct().ToList();
                if (noMove.Count > 0)
                    wrong.Add(file("wave") + ": MovePath " + string.Join(", ", noMove) + " isn't in " + file("move"));
                var noRoute = all.TryGetValue("move", out var mv) ? mv.Skip(1).SelectMany(r => r.Skip(1)).SelectMany(numbers).Where(a => a > 0 && !routes.Contains(a)).Distinct().ToList() : new List<int>();
                if (noRoute.Count > 0)
                    wrong.Add(file("move") + ": points " + string.Join(", ", noRoute) + " aren't in " + file("ap"));
            }
            if (GameType(all) == 2 && all["zt"].Skip(1).All(r => cell(r, 15) == "" || cell(r, 15) == "0"))
                wrong.Add("gametype 2 is won with the enemies' clearpoint, and every one in " + file("zt") + " has 0");
            var touched = new HashSet<int>(Of(map, "zbstrigger").Select(e => Int(Get(e, "id"))).Concat(all.TryGetValue("map_trg", out var boxes) ? boxes.Select(r => Int(r[0])) : new int[0]));
            var noTrigger = trg == null ? new List<int>() : trg.Skip(1).Select(r => Int(cell(r, 2))).Where(t => !touched.Contains(t)).Distinct().ToList();
            if (noTrigger.Count > 0)
                wrong.Add(file("trg") + ": map trigger " + string.Join(", ", noTrigger) + ", but no zbstrigger has that id");
            return wrong;
        }

        // the missing tables, written into the mod for its author to change them; the ones written
        public static List<string> Write(string folder, string name, string entities, int mode)
        {
            var written = new List<string>();
            foreach (var kv in Make(Parse(entities), Own(folder, name), mode))
            {
                var file = Path.Combine(folder, FileOf(kv.Key, name) + ".csv");
                File.WriteAllText(file, Text(kv.Value), new UTF8Encoding(false));
                written.Add(Path.GetFileName(file));
            }
            return written;
        }

        // the tables a map has in its folder
        public static Dictionary<string, List<string[]>> Own(string folder, string name)
        {
            var own = new Dictionary<string, List<string[]>>();
            if (Directory.Exists(folder))
                foreach (var f in Directory.GetFiles(folder, "zbs_*.csv"))
                    if (KindOf(f, name) is string kind)
                        own[kind] = Read(f);
            return own;
        }
    }
}
