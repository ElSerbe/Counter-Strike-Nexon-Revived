// The Studio's sample maps made out of the game's own maps ("Create a new studio map" > Sample map). Nexon's samples were popular
// Counter-Strike maps in blocks, sent by its servers and lost with them. These are made again on the player's PC, from the player's
// own copy of the game (nothing of the game's is shipped): a map comes out of the archives (nartool), every 32 units of it become
// a block (40 units in the Studio: a bit wider, as a block can't be thinner), each with the block whose colour is nearest to the
// texture there. They go to Data\Studio\resources\tmpl_game_<map>.vxl and are listed in Data\Studio\templates_local.json, what the
// server (studio.cpp) adds to the samples shipped with the mod (templates.json, tools/gen_templates.py).
//   - the classic ones below are made the first time the game starts, in the background;
//   - any other map: the navigation mesh editor's "Studio sample" button.
// Not carried over: doors, glass, ladders, water, lights and the map's models. A slope becomes steps one block high.
// The .vxl's format is in tools/gen_vxl.py, the GoldSrc map's in web/nav/bsp.js.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

namespace CsnzLauncher
{
    public static class StudioSamples
    {
        const int Version = 1; // raised when the conversion gets better: the maps are made again
        static readonly string[,] Classics =
        {
            { "de_dust2", "Dust 2" }, { "de_dust", "Dust" }, { "de_inferno", "Inferno" }, { "de_aztec", "Aztec" }, { "de_nuke", "Nuke" },
            { "de_train", "Train" }, { "cs_italy", "Italy" }, { "cs_office", "Office" }, { "cs_assault", "Assault" }, { "cs_militia", "Militia" },
        };
        static readonly object making = new object();

        static string StudioDir => Path.Combine(Paths.ServerBin, "Data", "Studio");
        static string ListFile => Path.Combine(StudioDir, "templates_local.json");

        // the classic ones still missing, without holding anything up
        public static void MakeInBackground(string game, Logger log)
        {
            new Thread(() =>
            {
                try
                {
                    var have = Read();
                    var missing = new List<string>();
                    for (int i = 0; i < Classics.GetLength(0); i++)
                        if (!have.Contains(Classics[i, 0]))
                            missing.Add(Classics[i, 0]);
                    if (missing.Count > 0)
                        Make(game, missing, log);
                }
                catch (Exception e) { log("Studio sample maps: not made this time (" + e.Message + ")."); }
            })
            { IsBackground = true, Priority = ThreadPriority.BelowNormal, Name = "StudioSamples" }.Start();
        }

        // makes these maps' samples; how many came out
        public static int Make(string game, List<string> maps, Logger log)
        {
            lock (making)
            {
                var temp = Path.Combine(Path.GetTempPath(), "csnz_samples");
                int made = 0;
                try
                {
                    Extract(game, temp, maps.Select(m => "maps/" + m + ".bsp"));
                    var bsps = new Dictionary<string, Bsp>();
                    var wads = new HashSet<string>();
                    foreach (var m in maps)
                    {
                        var f = Path.Combine(temp, "maps", m + ".bsp");
                        if (!File.Exists(f))
                        {
                            log("Studio sample maps: the game has no map called " + m + ".");
                            continue;
                        }
                        try { bsps[m] = new Bsp(File.ReadAllBytes(f)); }
                        catch (Exception e) { log("Studio sample maps: " + m + ": " + e.Message); continue; }
                        wads.UnionWith(bsps[m].Wads);
                    }
                    if (wads.Count > 0)
                        Extract(game, temp, wads);
                    var tones = new Dictionary<string, int[]>();
                    foreach (var w in wads)
                    {
                        var f = Path.Combine(temp, w);
                        if (File.Exists(f))
                            try { ReadWad(File.ReadAllBytes(f), tones); } catch { }
                    }
                    foreach (var m in bsps)
                    {
                        try
                        {
                            var vxl = Blocks(m.Value, tones);
                            Directory.CreateDirectory(Path.Combine(StudioDir, "resources"));
                            var to = Path.Combine(StudioDir, "resources", "tmpl_game_" + m.Key + ".vxl");
                            File.WriteAllBytes(to + ".new", vxl);
                            if (File.Exists(to))
                                File.Delete(to);
                            File.Move(to + ".new", to);
                            Add(m.Key);
                            made++;
                        }
                        catch (Exception e) { log("Studio sample maps: " + m.Key + ": " + e.Message); }
                    }
                }
                finally { try { Directory.Delete(temp, true); } catch { } }
                if (made > 0)
                    log("Studio sample maps made from the game's maps: " + made + ".");
                return made;
            }
        }

        internal static void Extract(string game, string to, IEnumerable<string> names)
        {
            var tool = Path.Combine(Paths.Mod, "tools", "nartool", "nartool.exe");
            if (!File.Exists(tool))
                throw new Exception("mod\\tools\\nartool\\nartool.exe is missing");
            Directory.CreateDirectory(to);
            var list = Path.Combine(to, "files.txt");
            File.WriteAllLines(list, names);
            // twice: it once closed by itself right after starting, and worked when started again (export_shop_assets.py)
            for (int i = 0; i < 2; i++)
            {
                var psi = new ProcessStartInfo(tool, "\"" + Path.Combine(game, "Bin") + "\" \"" + game + "\" \"" + to + "\" \"@" + list + "\"")
                { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true, WorkingDirectory = Path.Combine(game, "Bin") };
                using (var p = Process.Start(psi))
                {
                    p.ErrorDataReceived += (s, e) => { };
                    p.BeginErrorReadLine();
                    var text = p.StandardOutput.ReadToEnd();
                    p.WaitForExit();
                    if (text.Contains("extracted"))
                        return;
                }
            }
            throw new Exception("the game's files couldn't be read");
        }

        // ---- the list
        static HashSet<string> Read()
        {
            var have = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            if (!File.Exists(ListFile))
                return have;
            var root = MiniJson.Parse(File.ReadAllText(ListFile, Encoding.UTF8)) as Dictionary<string, object>;
            if (root == null || !root.TryGetValue("version", out var v) || Convert.ToInt32(v) != Version || !root.TryGetValue("templates", out var l))
                return have;
            foreach (var o in (System.Collections.IEnumerable)l)
                if (o is Dictionary<string, object> d && d.TryGetValue("id", out var id) && (id as string ?? "").StartsWith("tmpl_game_") &&
                    File.Exists(Path.Combine(StudioDir, "resources", id + ".vxl")))
                    have.Add(((string)id).Substring("tmpl_game_".Length));
            return have;
        }

        static void Add(string map)
        {
            HashSet<string> have;
            try { have = Read(); } catch { have = new HashSet<string>(StringComparer.OrdinalIgnoreCase); }
            have.Add(map);
            var order = Enumerable.Range(0, Classics.GetLength(0)).Select(i => Classics[i, 0]).ToList();
            var sb = new StringBuilder("{\n\t\"version\": " + Version + ",\n\t\"templates\": [\n");
            sb.Append(string.Join(",\n", have.OrderBy(m => order.IndexOf(m) < 0 ? 99 : order.IndexOf(m)).ThenBy(m => m).Select(m =>
                "\t\t{ \"id\": \"tmpl_game_" + m + "\", \"title\": \"" + Title(m) + "\", \"resource_id\": \"tmpl_game_" + m +
                "\", \"resource_mode\": 39, \"resource_max_player\": 16, \"creator_nickname\": \"Studio\" }")));
            sb.Append("\n\t]\n}\n");
            // whole or not at all: the server may be reading it
            File.WriteAllText(ListFile + ".new", sb.ToString(), new UTF8Encoding(false));
            if (File.Exists(ListFile))
                File.Replace(ListFile + ".new", ListFile, null);
            else
                File.Move(ListFile + ".new", ListFile);
        }

        static string Title(string map)
        {
            for (int i = 0; i < Classics.GetLength(0); i++)
                if (Classics[i, 0] == map)
                    return Classics[i, 1];
            return map;
        }

        // ---- the map's file (GoldSrc, version 30)
        sealed class Bsp
        {
            readonly byte[] b;
            public readonly List<Dictionary<string, string>> Entities = new List<Dictionary<string, string>>();
            public readonly HashSet<string> Wads = new HashSet<string>();
            readonly double[] planes; // nx ny nz d
            readonly int[] nodePlane, kids, leaf;
            public struct Model { public double[] Mins, Maxs; public int Head, Face, Faces; }
            public readonly Model[] Models;
            public readonly string[] Textures;
            public readonly int[][] Tones; // the textures kept in the map's own file

            int Ofs(int lump) => I(4 + 8 * lump);
            int Len(int lump) => I(8 + 8 * lump);
            float F(int p) => BitConverter.ToSingle(b, p);
            int I(int p) => BitConverter.ToInt32(b, p);

            public Bsp(byte[] bytes)
            {
                b = bytes;
                if (b.Length < 128 || I(0) != 30)
                    throw new Exception("not a map this can read");
                foreach (Match m in Regex.Matches(Encoding.GetEncoding(28591).GetString(b, Ofs(0), Len(0)), "\\{[^{}]*\\}"))
                {
                    var e = new Dictionary<string, string>();
                    foreach (Match p in Regex.Matches(m.Value, "\"([^\"]*)\"\\s+\"([^\"]*)\""))
                        e[p.Groups[1].Value] = p.Groups[2].Value;
                    Entities.Add(e);
                }
                if (Entities.Count > 0 && Entities[0].TryGetValue("wad", out var wad))
                    foreach (var w in wad.Split(';'))
                    {
                        var n = w.Substring(w.LastIndexOfAny(new[] { '\\', '/' }) + 1).Trim().ToLowerInvariant();
                        if (Regex.IsMatch(n, "^[a-z0-9_\\-]+\\.wad$"))
                            Wads.Add(n);
                    }
                planes = new double[Len(1) / 20 * 4];
                for (int i = 0; i < planes.Length; i++)
                    planes[i] = F(Ofs(1) + i / 4 * 20 + i % 4 * 4);
                leaf = new int[Len(10) / 28];
                for (int i = 0; i < leaf.Length; i++)
                    leaf[i] = I(Ofs(10) + i * 28);
                int nodes = Len(5) / 24;
                nodePlane = new int[nodes];
                kids = new int[nodes * 2];
                for (int i = 0; i < nodes; i++)
                {
                    nodePlane[i] = I(Ofs(5) + i * 24);
                    kids[i * 2] = BitConverter.ToInt16(b, Ofs(5) + i * 24 + 4);
                    kids[i * 2 + 1] = BitConverter.ToInt16(b, Ofs(5) + i * 24 + 6);
                }
                Models = new Model[Len(14) / 64];
                for (int i = 0; i < Models.Length; i++)
                {
                    int p = Ofs(14) + i * 64;
                    Models[i] = new Model
                    {
                        Mins = new double[] { F(p), F(p + 4), F(p + 8) }, Maxs = new double[] { F(p + 12), F(p + 16), F(p + 20) },
                        Head = I(p + 36), Face = I(p + 56), Faces = I(p + 60),
                    };
                }
                int to = Ofs(2), count = Len(2) >= 4 ? I(to) : 0;
                Textures = new string[count];
                Tones = new int[count][];
                for (int i = 0; i < count; i++)
                {
                    int q = I(to + 4 + i * 4);
                    Textures[i] = "";
                    if (q < 0)
                        continue;
                    Textures[i] = Name(b, to + q);
                    Tones[i] = Tone(b, to + q);
                }
            }

            // what a point is in, by the tree of a model: -1 nothing, -2 solid, -6 sky...
            public int At(int head, double x, double y, double z)
            {
                int n = head;
                while (n >= 0)
                {
                    int p = nodePlane[n] * 4;
                    n = kids[n * 2 + (planes[p] * x + planes[p + 1] * y + planes[p + 2] * z - planes[p + 3] >= 0 ? 0 : 1)];
                }
                return ~n < leaf.Length ? leaf[~n] : -1;
            }

            public int ModelOf(Dictionary<string, string> e) =>
                e.TryGetValue("model", out var m) && m.StartsWith("*") && int.TryParse(m.Substring(1), out int i) && i > 0 && i < Models.Length ? i : 0;

            public struct Face { public double[][] V; public double[] N; public int Tex; }

            // a model's faces: their corners, which way they look and their texture
            public IEnumerable<Face> Faces(int model)
            {
                int vo = Ofs(3), eo = Ofs(12), so = Ofs(13), fo = Ofs(7), xo = Ofs(6);
                for (int f = Models[model].Face; f < Models[model].Face + Models[model].Faces && (f + 1) * 20 <= Len(7); f++)
                {
                    int p = fo + f * 20, ne = BitConverter.ToInt16(b, p + 8), first = I(p + 4), tex = I(xo + BitConverter.ToInt16(b, p + 10) * 40 + 32);
                    if (ne < 3 || tex < 0 || tex >= Textures.Length)
                        continue;
                    var v = new double[ne][];
                    for (int k = 0; k < ne; k++)
                    {
                        int se = I(so + (first + k) * 4), vi = BitConverter.ToUInt16(b, eo + Math.Abs(se) * 4 + (se < 0 ? 2 : 0));
                        v[k] = new double[] { F(vo + vi * 12), F(vo + vi * 12 + 4), F(vo + vi * 12 + 8) };
                    }
                    int pl = BitConverter.ToUInt16(b, p) * 4, side = BitConverter.ToUInt16(b, p + 2) != 0 ? -1 : 1;
                    yield return new Face { V = v, N = new[] { planes[pl] * side, planes[pl + 1] * side, planes[pl + 2] * side }, Tex = tex };
                }
            }
        }

        static string Name(byte[] b, int p)
        {
            int n = 0;
            while (n < 16 && b[p + n] != 0)
                n++;
            return Encoding.ASCII.GetString(b, p, n).ToLowerInvariant();
        }

        // a texture's colour: its smallest picture, averaged, and how much it varies. null when its picture is in a .wad
        static int[] Tone(byte[] b, int p)
        {
            int w = BitConverter.ToInt32(b, p + 16), h = BitConverter.ToInt32(b, p + 20), o = BitConverter.ToInt32(b, p + 36);
            if (o <= 0 || w <= 0 || h <= 0 || w > 4096 || h > 4096)
                return null;
            int n = w / 8 * (h / 8), colours = p + o + n + 2;
            if (n == 0 || colours + 768 > b.Length)
                return null;
            var s = new double[3];
            double q = 0;
            int used = 0;
            bool holes = b[p] == '{';
            for (int i = 0; i < n; i++)
            {
                int c = b[p + o + i];
                if (holes && c == 255)
                    continue;
                for (int k = 0; k < 3; k++)
                    s[k] += b[colours + c * 3 + k];
                double g = (b[colours + c * 3] + b[colours + c * 3 + 1] + b[colours + c * 3 + 2]) / 3.0;
                q += g * g;
                used++;
            }
            if (used == 0)
                return null;
            double mean = (s[0] + s[1] + s[2]) / 3 / used;
            return new[] { (int)(s[0] / used), (int)(s[1] / used), (int)(s[2] / used), (int)Math.Sqrt(Math.Max(0, q / used - mean * mean)) };
        }

        static void ReadWad(byte[] b, Dictionary<string, int[]> tones)
        {
            if (b.Length < 12 || b[0] != 'W' || b[1] != 'A' || b[2] != 'D')
                return;
            int n = BitConverter.ToInt32(b, 4), at = BitConverter.ToInt32(b, 8);
            for (int i = 0; i < n && at + (i + 1) * 32 <= b.Length; i++)
            {
                int e = at + i * 32, p = BitConverter.ToInt32(b, e);
                if (b[e + 12] != 0x43 || p < 0 || p + 40 > b.Length)
                    continue;
                var name = Name(b, e + 16);
                if (!tones.ContainsKey(name) && Tone(b, p) is int[] t)
                    tones[name] = t;
            }
        }

        // ---- from the map to blocks
        const int Step = 32, NX = 384, NY = 384, NZ = 192, Spawn = 81, SpawnTop = 3;
        const byte Unknown = 0, Air = 1, Solid = 2, Sky = 3;
        static readonly int[,] Around = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
        // what stays in place and stops a body (doors and glass are left open)
        static readonly HashSet<string> Walls = new HashSet<string> { "func_wall", "func_breakable", "func_pushable", "func_conveyor", "func_wall_toggle" };

        struct Body { public int Model; public double[] Org; }

        static byte[] Blocks(Bsp map, Dictionary<string, int[]> tones)
        {
            var bodies = new List<Body> { new Body { Model = 0, Org = new double[3] } };
            var starts = new List<double[]>();
            foreach (var e in map.Entities)
            {
                e.TryGetValue("classname", out var cls);
                if (cls == "info_player_start" || cls == "info_player_deathmatch")
                    starts.Add(Vec(e, "origin"));
                int i = map.ModelOf(e);
                bool glass = cls == "func_breakable" && (!e.TryGetValue("material", out var mat) || mat == "0");
                if (i > 0 && cls != null && Walls.Contains(cls) && !glass)
                    bodies.Add(new Body { Model = i, Org = Vec(e, "origin") });
            }
            if (starts.Count == 0)
                throw new Exception("it has no places where players start");

            // the grid's corner: where most floors and walls of the map fall on its lines
            var corner = new double[3];
            var lines = new double[3, Step];
            foreach (var f in map.Faces(0))
                for (int k = 0; k < 3; k++)
                    if (Math.Abs(f.N[k]) > 0.99)
                        lines[k, (((int)Math.Round(f.V[0][k]) % Step) + Step) % Step] += Area(f.V);
            var size = new int[3];
            for (int k = 0; k < 3; k++)
            {
                int best = 0;
                for (int i = 1; i < Step; i++)
                    if (lines[k, i] > lines[k, best])
                        best = i;
                corner[k] = Math.Floor((map.Models[0].Mins[k] - best) / Step) * Step + best - Step;
                size[k] = (int)Math.Ceiling((map.Models[0].Maxs[k] - corner[k]) / Step) + 2;
            }
            int sx = size[0], sy = size[1], sz = size[2];
            if ((long)sx * sy * sz > 60000000)
                throw new Exception("it's too big");

            int Point(double x, double y, double z)
            {
                int c = map.At(map.Models[0].Head, x, y, z);
                if (c == -2 || c == -6)
                    return c;
                for (int i = 1; i < bodies.Count; i++)
                {
                    var m = map.Models[bodies[i].Model];
                    double px = x - bodies[i].Org[0], py = y - bodies[i].Org[1], pz = z - bodies[i].Org[2];
                    if (px >= m.Mins[0] && px <= m.Maxs[0] && py >= m.Mins[1] && py <= m.Maxs[1] && pz >= m.Mins[2] && pz <= m.Maxs[2] && map.At(m.Head, px, py, pz) == -2)
                        return -2;
                }
                return -1;
            }
            var cells = new byte[sx * sy * sz];
            int Cell(int x, int y, int z) => (z * sy + y) * sx + x;
            bool Within(int x, int y, int z) => x >= 0 && y >= 0 && z >= 0 && x < sx && y < sy && z < sz;
            byte Look(int x, int y, int z)
            {
                if (!Within(x, y, z))
                    return Sky;
                int at = Cell(x, y, z);
                if (cells[at] != Unknown)
                    return cells[at];
                double x0 = corner[0] + x * Step, y0 = corner[1] + y * Step, z0 = corner[2] + z * Step, half = Step / 2;
                int solid = 0, sky = 0;
                var layer = new int[3, 4];
                for (int k = 0; k < 4; k++)
                    for (int j = 0; j < 4; j++)
                        for (int i = 0; i < 4; i++)
                        {
                            int c = Point(x0 + 4 + i * 8, y0 + 4 + j * 8, z0 + 4 + k * 8);
                            if (c == -6)
                                sky++;
                            if (c != -2)
                                continue;
                            solid++;
                            layer[0, i]++;
                            layer[1, j]++;
                            layer[2, k]++;
                        }
                byte r = solid >= 32 ? Solid : sky >= 32 ? Sky : Air;
                // a wall or a floor thinner than half a block, with room on both its sides: a whole block
                if (r == Air && solid > 0)
                    for (int k = 0; k < 3 && r == Air; k++)
                    {
                        bool sheet = false;
                        for (int i = 0; i < 4; i++)
                            sheet |= layer[k, i] >= 15;
                        double ox = k == 0 ? Step : 0, oy = k == 1 ? Step : 0, oz = k == 2 ? Step : 0;
                        if (sheet && Point(x0 + half - ox, y0 + half - oy, z0 + half - oz) == -1 && Point(x0 + half + ox, y0 + half + oy, z0 + half + oz) == -1)
                            r = Solid;
                    }
                return cells[at] = r;
            }

            // everywhere a player could be, from where the players start
            var queue = new Queue<int>();
            var inside = new bool[cells.Length];
            bool In(int x, int y, int z) => Within(x, y, z) && inside[Cell(x, y, z)];
            var spawns = new List<int>();
            foreach (var s in starts)
            {
                int x = (int)Math.Floor((s[0] - corner[0]) / Step), y = (int)Math.Floor((s[1] - corner[1]) / Step), z = (int)Math.Floor((s[2] - 20 - corner[2]) / Step);
                for (int up = 0; up < 3; up++, z++)
                    if (Look(x, y, z) == Air && Look(x, y, z + 1) == Air)
                    {
                        int at = Cell(x, y, z);
                        if (!spawns.Contains(at))
                            spawns.Add(at);
                        if (!inside[at])
                        {
                            inside[at] = true;
                            queue.Enqueue(at);
                        }
                        break;
                    }
            }
            if (spawns.Count == 0)
                throw new Exception("the players' starting places don't fit in blocks");
            while (queue.Count > 0)
            {
                int at = queue.Dequeue(), x = at % sx, y = at / sx % sy, z = at / sx / sy;
                for (int k = 0; k < 6; k++)
                {
                    int nx = x + Around[k, 0], ny = y + Around[k, 1], nz = z + Around[k, 2];
                    if (Look(nx, ny, nz) != Air)
                        continue;
                    int to = Cell(nx, ny, nz);
                    if (inside[to])
                        continue;
                    inside[to] = true;
                    queue.Enqueue(to);
                }
            }

            // the texture seen on each block: from above and from its sides
            var top = new Dictionary<long, int>();
            var side = new Dictionary<long, int>();
            var unseen = new Regex("^(aaatrigger|clip|origin|skip|hint|null|sky|bevel)");
            foreach (var body in bodies)
                foreach (var f in map.Faces(body.Model))
                {
                    if (unseen.IsMatch(map.Textures[f.Tex]))
                        continue;
                    var seen = f.N[2] > 0.6 ? top : side;
                    for (int t = 1; t + 1 < f.V.Length; t++)
                    {
                        double[] a = f.V[0], q = f.V[t], r = f.V[t + 1];
                        int parts = Math.Max(1, (int)Math.Ceiling(Math.Max(Dist(a, q), Math.Max(Dist(a, r), Dist(q, r))) / 12));
                        for (int i = 0; i < parts; i++)
                            for (int j = 0; j < parts - i; j++)
                            {
                                double u = (i + 1.0 / 3) / parts, w = (j + 1.0 / 3) / parts;
                                int cx = 0, cy = 0, cz = 0;
                                for (int k = 0; k < 3; k++)
                                {
                                    int c = (int)Math.Floor((a[k] + (q[k] - a[k]) * u + (r[k] - a[k]) * w + body.Org[k] - f.N[k] * 6 - corner[k]) / Step);
                                    if (k == 0) cx = c; else if (k == 1) cy = c; else cz = c;
                                }
                                if (!Within(cx, cy, cz))
                                    continue;
                                long key = (long)Cell(cx, cy, cz) << 16 | (uint)f.Tex;
                                seen.TryGetValue(key, out var had);
                                seen[key] = had + 1;
                            }
                    }
                }
            var topOf = Most(top);
            var sideOf = Most(side);
            var kinds = new Dictionary<int, int>();
            int Block(int tex, int kind)
            {
                int key = tex * 2 + kind;
                if (!kinds.TryGetValue(key, out int id))
                    kinds[key] = id = Nearest(map.Tones[tex] ?? (tones.TryGetValue(map.Textures[tex], out var t) ? t : new[] { 128, 124, 116, 20 }), kind);
                return id;
            }

            // the map in the middle of the world, its lowest floor near the bottom
            int low = 0;
            while (!inside[low])
                low++; // (the lowest level comes first)
            int dx = (NX - sx) / 2, dy = (NY - sy) / 2, dz = 2 - low / sx / sy;
            var chunks = new Dictionary<int, ushort[]>();
            void Put(int x, int y, int z, int id)
            {
                x += dx;
                y += dy;
                z += dz;
                if (x < 0 || y < 0 || z < 0 || x >= NX || y >= NY || z >= NZ)
                    return;
                int key = (x / 16 * 24 + y / 16) * 12 + z / 16;
                if (!chunks.TryGetValue(key, out var c))
                    chunks[key] = c = new ushort[4096];
                c[z % 16 * 256 + y % 16 * 16 + x % 16] = (ushort)id;
            }
            // only the blocks next to somewhere a player could be: a shell, as the rest can't be seen
            int plain = Nearest(new[] { 128, 124, 116, 20 }, 1);
            for (int z = 0; z < sz; z++)
                for (int y = 0; y < sy; y++)
                    for (int x = 0; x < sx; x++)
                    {
                        int at = Cell(x, y, z);
                        if (cells[at] != Solid)
                            continue;
                        bool near = false, floor = In(x, y, z + 1);
                        for (int k = 0; k < 6 && !near; k++)
                            near = In(x + Around[k, 0], y + Around[k, 1], z + Around[k, 2]);
                        if (!near)
                            continue;
                        int id = plain;
                        if (floor && topOf.TryGetValue(at, out int tex))
                            id = Block(tex, 0);
                        else if (sideOf.TryGetValue(at, out tex))
                            id = Block(tex, 1);
                        else if (topOf.TryGetValue(at, out tex))
                            id = Block(tex, 0);
                        else
                            // a thin wall's other face is in the next block
                            for (int k = 0; k < 6; k++)
                            {
                                int nx = x + Around[k, 0], ny = y + Around[k, 1], nz = z + Around[k, 2];
                                if (!Within(nx, ny, nz) || !(sideOf.TryGetValue(Cell(nx, ny, nz), out tex) || topOf.TryGetValue(Cell(nx, ny, nz), out tex)))
                                    continue;
                                id = Block(tex, floor ? 0 : 1);
                                break;
                            }
                        Put(x, y, z, id);
                    }
            foreach (var s in spawns.Take(32))
            {
                // the device is two blocks high: itself and the one it keeps above
                Put(s % sx, s / sx % sy, s / sx / sy, Spawn);
                Put(s % sx, s / sx % sy, s / sx / sy + 1, SpawnTop);
            }
            return Vxl(chunks);
        }

        static double[] Vec(Dictionary<string, string> e, string key)
        {
            var r = new double[3];
            if (e.TryGetValue(key, out var s))
            {
                var p = s.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
                for (int k = 0; k < 3 && k < p.Length; k++)
                    double.TryParse(p[k], NumberStyles.Float, CultureInfo.InvariantCulture, out r[k]);
            }
            return r;
        }

        static double Dist(double[] a, double[] b) => Math.Sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));

        static double Area(double[][] v)
        {
            double s = 0;
            for (int t = 1; t + 1 < v.Length; t++)
            {
                double ax = v[t][0] - v[0][0], ay = v[t][1] - v[0][1], az = v[t][2] - v[0][2], bx = v[t + 1][0] - v[0][0], by = v[t + 1][1] - v[0][1], bz = v[t + 1][2] - v[0][2];
                double x = ay * bz - az * by, y = az * bx - ax * bz, z = ax * by - ay * bx;
                s += Math.Sqrt(x * x + y * y + z * z) / 2;
            }
            return s;
        }

        // the texture seen most on each block
        static Dictionary<int, int> Most(Dictionary<long, int> seen)
        {
            var best = new Dictionary<int, int>();
            var r = new Dictionary<int, int>();
            foreach (var p in seen)
            {
                int at = (int)(p.Key >> 16);
                if (best.TryGetValue(at, out var b) && b >= p.Value)
                    continue;
                best[at] = p.Value;
                r[at] = (int)(p.Key & 0xffff);
            }
            return r;
        }

        // ---- the Studio's whole blocks that need no theme (voxel/VoxelProp.json): id, 0 for floors or 1 for walls, the average
        // colour of its texture and how much it varies
        static readonly int[,] Palette =
        {
            { 5, 0, 86, 82, 74, 14 }, { 6, 0, 48, 50, 51, 6 }, { 9, 0, 116, 116, 116, 20 }, { 14, 1, 148, 152, 150, 19 },
            { 17, 1, 120, 113, 102, 39 }, { 18, 1, 95, 64, 47, 22 }, { 27, 1, 149, 148, 142, 31 }, { 34, 1, 85, 90, 91, 21 },
            { 36, 1, 164, 158, 146, 26 }, { 37, 1, 138, 143, 138, 15 }, { 38, 0, 134, 128, 125, 34 }, { 44, 1, 170, 158, 138, 31 },
            { 46, 1, 119, 94, 76, 40 }, { 184, 1, 141, 123, 93, 33 }, { 185, 0, 170, 134, 77, 17 }, { 186, 0, 144, 118, 85, 25 },
            { 193, 0, 165, 140, 113, 22 }, { 257, 1, 102, 103, 97, 21 }, { 258, 1, 203, 198, 192, 37 }, { 308, 1, 87, 89, 90, 29 },
            { 311, 0, 168, 157, 128, 8 }, { 316, 1, 82, 79, 76, 27 }, { 317, 1, 76, 76, 74, 14 }, { 321, 0, 149, 90, 48, 24 },
            { 403, 1, 134, 128, 117, 41 }, { 404, 0, 108, 112, 110, 40 }, { 405, 1, 144, 127, 109, 33 }, { 406, 1, 111, 102, 80, 36 },
            { 407, 1, 136, 131, 113, 38 }, { 417, 0, 128, 129, 126, 38 }, { 419, 1, 112, 107, 100, 27 }, { 422, 1, 149, 142, 113, 32 },
            { 425, 1, 92, 88, 79, 45 }, { 429, 1, 139, 137, 124, 33 }, { 432, 1, 113, 99, 89, 41 }, { 436, 0, 149, 123, 89, 20 },
            { 437, 1, 120, 116, 107, 30 }, { 442, 1, 145, 137, 117, 56 }, { 1103, 0, 59, 51, 44, 22 }, { 1105, 0, 112, 83, 65, 23 },
            { 1106, 0, 86, 86, 33, 32 }, { 1107, 0, 75, 69, 35, 22 }, { 1108, 1, 95, 84, 48, 41 }, { 1109, 1, 125, 115, 84, 38 },
            { 1120, 0, 106, 98, 55, 27 }, { 1130, 0, 93, 88, 77, 22 }, { 1131, 1, 100, 110, 82, 47 }, { 1132, 0, 101, 92, 74, 27 },
            { 1135, 1, 137, 116, 90, 56 }, { 1139, 0, 92, 76, 64, 34 }, { 1140, 0, 92, 88, 75, 31 }, { 1141, 1, 94, 81, 64, 35 },
            { 1142, 0, 58, 53, 47, 17 }, { 1164, 0, 69, 39, 27, 26 }, { 1167, 0, 143, 122, 95, 28 }, { 1170, 1, 160, 124, 87, 19 },
            { 1128, 1, 139, 111, 82, 46 }, { 1117, 1, 130, 103, 75, 25 }, { 1104, 1, 61, 56, 51, 19 }, { 1118, 1, 123, 101, 80, 40 },
            { 1119, 1, 107, 89, 68, 36 }, { 1151, 0, 131, 107, 88, 41 }, { 1102, 1, 95, 68, 50, 28 }, { 1198, 1, 174, 126, 98, 29 },
            { 1392, 0, 92, 163, 31, 10 }, { 1659, 1, 74, 71, 66, 14 }, { 1662, 1, 118, 110, 100, 19 }, { 1665, 1, 102, 105, 106, 24 },
            { 1668, 1, 99, 80, 78, 32 }, { 1671, 1, 114, 86, 80, 23 }, { 1672, 1, 100, 72, 65, 16 }, { 1673, 1, 64, 61, 62, 31 },
            { 1676, 0, 72, 71, 71, 22 }, { 1681, 0, 65, 65, 64, 33 }, { 1682, 0, 100, 92, 87, 29 }, { 1685, 0, 109, 107, 104, 34 },
            { 1688, 0, 128, 117, 104, 29 }, { 1753, 0, 50, 43, 39, 27 }, { 1754, 0, 30, 27, 26, 12 }, { 1755, 0, 34, 31, 29, 9 },
            { 1756, 0, 69, 61, 48, 29 }, { 1757, 0, 116, 105, 88, 62 }, { 1758, 0, 79, 73, 64, 36 }, { 1759, 0, 97, 89, 79, 29 },
            { 1760, 0, 84, 75, 65, 33 }, { 1761, 1, 81, 70, 59, 31 }, { 1762, 1, 104, 97, 84, 32 }, { 1763, 1, 104, 88, 79, 34 },
            { 1764, 1, 43, 41, 41, 15 }, { 1765, 1, 34, 33, 34, 6 }, { 1766, 1, 68, 55, 31, 27 }, { 1767, 1, 134, 139, 138, 31 },
            { 1768, 1, 71, 73, 73, 23 }, { 1769, 1, 38, 39, 40, 10 }, { 1770, 1, 40, 38, 40, 7 }, { 1771, 1, 38, 37, 40, 10 },
            { 1803, 0, 72, 70, 68, 31 }, { 1839, 0, 91, 86, 63, 30 }, { 1841, 0, 93, 91, 62, 33 }, { 1843, 1, 133, 110, 93, 45 },
            { 1844, 1, 77, 77, 68, 28 }, { 1845, 1, 95, 91, 83, 42 }, { 1846, 1, 90, 104, 32, 46 }, { 1847, 1, 91, 120, 69, 67 },
            { 1848, 1, 95, 88, 81, 42 }, { 1877, 1, 114, 106, 97, 57 }, { 1878, 1, 156, 147, 136, 51 }, { 1879, 1, 101, 93, 80, 44 },
            { 1880, 1, 110, 102, 85, 34 }, { 1881, 1, 103, 97, 86, 37 }, { 1882, 1, 107, 102, 86, 55 }, { 1883, 1, 87, 78, 50, 37 },
            { 1913, 0, 85, 84, 54, 24 }, { 1916, 0, 87, 80, 45, 40 }, { 1919, 1, 71, 66, 61, 30 }, { 1922, 1, 58, 56, 49, 28 },
            { 1925, 1, 81, 64, 52, 31 }, { 1928, 1, 86, 74, 61, 37 }, { 2058, 0, 180, 167, 147, 7 }, { 2059, 0, 179, 167, 146, 5 },
            { 2056, 0, 144, 130, 113, 24 }, { 2057, 0, 179, 167, 146, 5 },
        };

        static int Nearest(int[] c, int kind)
        {
            double best = double.MaxValue;
            int id = 1;
            for (int i = 0; i < Palette.GetLength(0); i++)
            {
                double dr = Palette[i, 2] - c[0], dg = Palette[i, 3] - c[1], db = Palette[i, 4] - c[2], light = (dr + dg + db) / 3, vary = Palette[i, 5] - c[3];
                // (the hue counts more than how light it is: the map's lights change that anyway)
                double d = light * light + 3 * ((dr - light) * (dr - light) + (dg - light) * (dg - light) + (db - light) * (db - light)) + vary * vary * 0.15 + (Palette[i, 1] != kind ? 250 : 0);
                if (d >= best)
                    continue;
                best = d;
                id = Palette[i, 0];
            }
            return id;
        }

        // ---- the .vxl
        // a new map's settings, as the game's editor writes them (gen_vxl.py)
        const string Settings = "fog_color 00005d4300005f4300006643|day_light ffffff|inv_light 0080ff|gamemode 27000000|playtime 14000000|respawn 01|weather 00|" +
            "maxplayernum 10000000|fog_density.v2 0000803e|vis_dist 0000c845|reset_trigger 00|friendly_fire 01|player_collision 01|enable_tps 00|minplayernum 01000000|" +
            "end_rule 00000000|init_back 00|human_destroy 00|zombi_destroy 00|zombi_seethru 00|fog_on 00|respawntime 00000000|defeatbywipe 00|enemyfire 01|" +
            "seekerPenalty 05000000|hiderproplimit 00000000|maxplaydate 1e000000|maxlevel 1e000000|maxsheltertier 04000000|shelterlastdaywin 00|" +
            "shelterbuildrange 14000000|shelterMonsterInfo -3000|remove_dim_light 00|gdmknifekillbonus 00|gdmupperlvkillbonus 00|use_level 00|" +
            "level_setting 1e000a000a00050a0a0a0100|use_diff 00|diff_setting 0a00640096005e015802";

        static byte[] Vxl(Dictionary<int, ushort[]> chunks)
        {
            var m = new MemoryStream();
            void Text(string s) { var t = Encoding.ASCII.GetBytes(s); m.Write(t, 0, t.Length); }
            void Blob(string key, byte[] d)
            {
                Text(key + ":");
                m.Write(BitConverter.GetBytes(d.Length), 0, 4);
                m.Write(d, 0, d.Length);
                Text("\n");
            }
            Text("[global_data]\nversion=20151013\nskyname=vostok\n");
            foreach (var p in Settings.Split('|'))
            {
                var v = p.Split(' ');
                Blob(v[0], v[1][0] == '-' ? new byte[int.Parse(v[1].Substring(1))] : Enumerable.Range(0, v[1].Length / 2).Select(i => Convert.ToByte(v[1].Substring(i * 2, 2), 16)).ToArray());
            }
            Text("[chunk]\nversion=20151002\n");
            bool first = true;
            foreach (var c in chunks.OrderBy(c => c.Key))
            {
                var d = new byte[8 + 8192];
                d[2] = (byte)d.Length;
                d[3] = (byte)(d.Length >> 8);
                d[4] = (byte)(c.Key / 12 / 24);
                d[5] = (byte)(c.Key / 12 % 24);
                d[6] = (byte)(c.Key % 12);
                d[7] = 7; // as they are
                Buffer.BlockCopy(c.Value, 0, d, 8, 8192);
                Blob(first ? "chunk" : "+", d);
                first = false;
            }
            Text("[entity]\nversion=20151003\n[water]\nversion=20151008\nfrontier_count=0\n");
            var body = m.ToArray();
            var o = new MemoryStream();
            o.Write(Encoding.ASCII.GetBytes("csov...."), 0, 8);
            o.Write(BitConverter.GetBytes(20151001), 0, 4);
            o.Write(BitConverter.GetBytes(body.Length), 0, 4);
            o.Write(new byte[] { 0x5d, 0, 0, 1, 0 }, 0, 5); // lc 3, lp 0, pb 2, a dictionary of 64 KB: what gen_vxl.py's files have
            new Lzma(o).Write(body);
            return o.ToArray();
        }

        // The simplest LZMA stream a decoder takes: every byte as a literal, then the end mark. The blocks repeat so much that the
        // probabilities alone make it many times smaller.
        sealed class Lzma
        {
            readonly Stream o;
            ulong low;
            uint range = 0xffffffff;
            long held = 1;
            byte cache;
            public Lzma(Stream to) { o = to; }

            void Shift()
            {
                if ((uint)low < 0xff000000 || (low >> 32) != 0)
                {
                    byte carry = (byte)(low >> 32), t = cache;
                    do
                    {
                        o.WriteByte((byte)(t + carry));
                        t = 0xff;
                    } while (--held != 0);
                    cache = (byte)((uint)low >> 24);
                }
                held++;
                low = (uint)low << 8;
            }
            void Grow()
            {
                while (range < 0x1000000)
                {
                    range <<= 8;
                    Shift();
                }
            }
            void Bit(ushort[] p, int i, int bit)
            {
                uint bound = (range >> 11) * p[i];
                if (bit == 0)
                {
                    range = bound;
                    p[i] += (ushort)((2048 - p[i]) >> 5);
                }
                else
                {
                    low += bound;
                    range -= bound;
                    p[i] -= (ushort)(p[i] >> 5);
                }
                Grow();
            }
            // a bit whose probability nothing has touched yet
            void Fresh(int bit, int times)
            {
                for (int i = 0; i < times; i++)
                    Bit(new ushort[] { 1024 }, 0, bit);
            }
            public void Write(byte[] d)
            {
                ushort[] match = Enumerable.Repeat((ushort)1024, 4).ToArray(), literal = Enumerable.Repeat((ushort)1024, 0x300 * 8).ToArray();
                int last = 0;
                for (int i = 0; i < d.Length; i++)
                {
                    Bit(match, i & 3, 0);
                    int b = d[i], at = 0x300 * (last >> 5), m = 1;
                    for (int k = 7; k >= 0; k--)
                    {
                        int bit = b >> k & 1;
                        Bit(literal, at + m, bit);
                        m = m << 1 | bit;
                    }
                    last = b;
                }
                // the end mark: a match of length 2 at distance 0xffffffff
                Bit(match, d.Length & 3, 1);
                Fresh(0, 1); // not a repeated distance
                Fresh(0, 4); // length 2: the short kind, then 3 bits of 0
                Fresh(1, 6); // distance slot 63
                for (int i = 0; i < 26; i++)
                {
                    range >>= 1;
                    low += range;
                    Grow();
                }
                Fresh(1, 4); // its last 4 bits
                for (int i = 0; i < 5; i++)
                    Shift();
            }
        }
    }
}
