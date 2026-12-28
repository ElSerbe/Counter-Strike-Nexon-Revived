using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ what a mod's character needs besides its model
    // A mod brings models/player/<name>/<name>.mdl, with Counter-Strike 1.6's 111 poses. The game wants two things more:
    //   - in the inventory and the shop, another model: models/shop/s_player/<the item's name>-shop.mdl, with poses of its own
    //     (GameUI 0x10612790). Without it the panel shows somebody else. It's made here: the shop model of the character it's on,
    //     with the mod's body on its bones. The .seq files with the rest of that model's poses go with it as they are, and
    //     csnzmods/shop_class_animation.csv says which pose goes with each weapon (botassist's model_aliases.inl opens it in place
    //     of the game's table).
    //   - in the match, the poses of this game's own weapons (katana, AT4, dragon tail, slingshot, the ball...) and the
    //     emotions: <name>1.seq, 2, 3 beside the model, which hw.dll adds after the model's own (0x023f64a0). The server asks for
    //     them by their number in the game's character, so without them the body stood in the first pose. They are made from that
    //     character's, turned to the mod's bones.
    static partial class Mods
    {
        // only those, for the window that puts their accessories right (OfficialPlaces.cs)
        internal static void MakeBodies(string game, Mod m, Logger log)
        {
            var items = new List<ItemInfo>();
            var rows = new Dictionary<int, string[]>();
            foreach (var d in Entries(m, "characters"))
            {
                rows[items.Count] = new[] { "", "", Str(d, "class", 40) };
                items.Add(new ItemInfo { Kind = "character", Mod = m, Id = Str(d, "id", 60), Base = items.Count, Player = Slash(Str(d, "model", 120)), From = Slash(Str(d, "from", 120)).ToLowerInvariant(),
                    FromHide = d.TryGetValue("fromHide", out var hide) && hide is System.Collections.IList some ? some.OfType<string>().ToList() : new List<string>(),
                    FromScale = d.TryGetValue("fromScale", out var times) ? Convert.ToDouble(times, CultureInfo.InvariantCulture) : 1 });
            }
            Bodies(game, items, rows, new Dictionary<string, Item>(StringComparer.OrdinalIgnoreCase), log);
        }

        // The characters whose model isn't a player's: one made of a model of the game's ("from": its enemies have some twenty poses of their
        // own), or a mod's own without Counter-Strike 1.6's 111. They get the poses of the character they're on, turned to their bones
        static void Bodies(string game, List<ItemInfo> items, Dictionary<int, string[]> rows, Dictionary<string, Item> files, Logger log)
        {
            byte[] Mods(string name)
            {
                Item f;
                lock (files)
                    if (!files.TryGetValue(name, out f))
                        return null;
                return (byte[])(f.Bytes ?? File.ReadAllBytes(f.Source)).Clone();
            }
            bool Short(ItemInfo i)
            {
                try { var b = Mods(i.Player); if (b == null) return false; CsoModel.Plain(b); return !PlayerBody.IsPlayer(b); }
                catch (Exception) { return false; } // (Players says what's wrong with it)
            }
            var all = items.Where(i => i.Kind == "character" && i.Player.Length > 0 && (i.From.Length > 0 || Short(i))).ToList();
            if (all.Count == 0)
                return;
            string Like(ItemInfo i) { var n = rows[i.Base][2].ToLowerInvariant(); return "models/player/" + n + "/" + n + ".mdl"; }
            var temp = Path.Combine(Path.GetTempPath(), "csnz_bodies_" + Guid.NewGuid().ToString("N").Substring(0, 8));
            try
            {
                StudioSamples.Extract(game, temp, all.Select(Like).Concat(all.Select(i => i.From).Where(f => f.Length > 0)).Distinct(StringComparer.OrdinalIgnoreCase).ToList());
                byte[] Games(string name)
                {
                    var path = Path.Combine(temp, name);
                    if (!File.Exists(path))
                        throw new Exception("the game's " + name + " isn't there");
                    var b = File.ReadAllBytes(path);
                    CsoModel.Plain(b);
                    return b;
                }
                System.Threading.Tasks.Parallel.ForEach(all, new System.Threading.Tasks.ParallelOptions { MaxDegreeOfParallelism = Math.Max(1, Environment.ProcessorCount / 2) }, i =>
                {
                    try
                    {
                        var body = i.From.Length > 0 ? Games(i.From) : Mods(i.Player);
                        CsoModel.Plain(body);
                        PlayerBody.Trim(body, i.FromHide, i.FromScale);
                        var name = i.Player.ToLowerInvariant();
                        body = PlayerBody.IsPlayer(body) ? body : PlayerBody.Player(body, Games(Like(i)));
                        lock (all)
                        {
                            files[name] = new Item { Name = name, Bytes = body };
                            i.Mod.Bodies[name] = body; // (its pictures are of this one)
                        }
                    }
                    catch (Exception ex) { lock (all) log("Mod " + i.Mod.Name + ": the model of " + i.Id + " can't be a player's (" + ex.Message + ")."); }
                });
            }
            finally { try { Directory.Delete(temp, true); } catch { } }
        }

        const string PosesTable = "shop_class_animation.csv";

        static void Players(string game, List<ItemInfo> items, Dictionary<int, string[]> rows, Dictionary<string, Item> files, Logger log)
        {
            var all = items.Where(i => i.Kind == "character" && i.Player.Length > 0).ToList();
            // the game's own characters that a mod changes for another model
            var others = files.Keys.Select(f => Regex.Match(f, @"^models/player/([^/]+)/\1\d*\.(mdl|seq)$")).Where(m => m.Success).Select(m => m.Groups[1].Value)
                .Where(n => !all.Any(i => i.Player.Equals("models/player/" + n + "/" + n + ".mdl", StringComparison.OrdinalIgnoreCase))).Distinct().ToList();
            // and those whose model in the inventory a mod changes
            var shops = files.Keys.Select(f => Regex.Match(f, @"^(models/shop/s_player/.+-shop)\d*\.(mdl|seq)$")).Where(m => m.Success).Select(m => m.Groups[1].Value).Distinct().ToList();
            if (all.Count == 0 && others.Count == 0 && shops.Count == 0)
                return;
            var temp = Path.Combine(Path.GetTempPath(), "csnz_mods_" + Guid.NewGuid().ToString("N").Substring(0, 8));
            string Base(ItemInfo i) => rows[i.Base][2].ToLowerInvariant();
            string InShop(string name) => "models/shop/s_player/" + name + "-shop";
            string InMatch(string name) => "models/player/" + name + "/" + name;
            byte[] Read(string name)
            {
                Item f;
                lock (files) // (the characters are made at the same time)
                    files.TryGetValue(name, out f);
                if (f != null)
                    return f.Bytes ?? File.ReadAllBytes(f.Source);
                var path = Path.Combine(temp, name);
                return File.Exists(path) ? File.ReadAllBytes(path) : null;
            }
            byte[] Model(string name)
            {
                var b = Read(name);
                if (b != null)
                    CsoModel.Plain(b);
                return b;
            }
            byte[] Games(string name) // the game's, whatever the mods bring
            {
                var path = Path.Combine(temp, name);
                var b = File.Exists(path) ? File.ReadAllBytes(path) : null;
                if (b != null && name.EndsWith(".mdl"))
                    CsoModel.Plain(b);
                return b;
            }
            List<byte[]> Seqs(string stem, Func<string, byte[]> read)
            {
                var l = new List<byte[]>();
                for (int k = 1; read(stem + k + ".seq") is byte[] seq; k++)
                    l.Add(seq);
                return l;
            }
            void Put(string name, byte[] bytes) { lock (files) files[name.ToLowerInvariant()] = new Item { Name = name.ToLowerInvariant(), Bytes = bytes }; }
            try
            {
                var ask = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "resource/" + PosesTable };
                foreach (var i in all)
                    foreach (var stem in new[] { InShop(Base(i)), InMatch(Base(i)), InShop(NameOf(i.Player)), InMatch(NameOf(i.Player)) })
                    {
                        ask.Add(stem + ".mdl");
                        ask.Add(stem + "T.mdl");
                        for (int k = 1; k <= 30; k++)
                            ask.Add(stem + k + ".seq");
                    }
                foreach (var stem in others.Select(InMatch).Concat(others.Select(InShop)).Concat(shops))
                {
                    ask.Add(stem + ".mdl");
                    for (int k = 1; k <= 30; k++)
                        ask.Add(stem + k + ".seq");
                }
                StudioSamples.Extract(game, temp, ask.Where(n => Regex.IsMatch(n, @"^[ -~]{1,120}$")));

                var table = NewContent.Table(game, PosesTable);
                if (table == null && Read("resource/" + PosesTable) is byte[] own)
                    table = Latin.GetString(own);
                var poses = (table ?? "").Split('\n').Select(l => l.Trim().Split(',')).Where(l => l.Length >= 2 && int.TryParse(l[0], out _)).GroupBy(l => int.Parse(l[0])).ToDictionary(g => g.Key, g => g.First()[1]);
                var more = new Dictionary<ItemInfo, string>();
                bool Brings(string file) { lock (files) return files.ContainsKey(file); }
                System.Threading.Tasks.Parallel.ForEach(all, new System.Threading.Tasks.ParallelOptions { MaxDegreeOfParallelism = Math.Max(1, Environment.ProcessorCount / 2) }, i =>
                {
                    bool ours = Brings(i.Player);
                    string name = NameOf(i.Player), from = InShop(Base(i)), to = InShop(i.Res);
                    var body = Model(i.Player);
                    if (body == null)
                        return;
                    try
                    {
                        if (!ours && Read(InShop(name) + ".mdl") is byte[] games) // one of the game's characters: it has its own
                        {
                            from = InShop(name);
                            Put(to + ".mdl", games);
                        }
                        else if (Model(from + ".mdl") is byte[] shop)
                            Put(to + ".mdl", new PlayerBody(body, Model(Regex.Replace(i.Player, @"\.mdl$", "T.mdl", RegexOptions.IgnoreCase))).On(shop));
                        else
                            throw new Exception("the game's " + from + ".mdl isn't there");
                        for (int k = 1; Read(from + k + ".seq") is byte[] seq; k++)
                            Put(to + k + ".seq", seq);
                        if (poses.TryGetValue(i.Base, out var with))
                            lock (more)
                                more[i] = i.Number.ToString(CultureInfo.InvariantCulture) + "," + with + "\r\n";
                    }
                    catch (Exception ex)
                    {
                        lock (more) log("Mod " + i.Mod.Name + ": the inventory can't show " + i.Id + " (" + ex.Message + ").");
                    }
                    var stem = i.Player.Substring(0, i.Player.Length - 4);
                    if (!ours)
                        return;
                    try
                    {
                        var like = Games(InMatch(Base(i)) + ".mdl"); // (not another mod's in its place)
                        var seqs = Seqs(InMatch(Base(i)), Games);
                        if (like == null || seqs.Count == 0)
                            return;
                        if (Brings(stem + "1.seq"))
                        {
                            // its own: good if they are this game's poses in its order, as the server asks for them by number. Those of
                            // another version of the game have more or fewer, and all the ones after stand for something else (#330)
                            if (PlayerBody.PoseNames(Seqs(stem, Read)).SequenceEqual(PlayerBody.PoseNames(seqs)))
                                return;
                            lock (more) log("Mod " + i.Mod.Name + ": the .seq files of " + i.Id + " are from another version of the game, with other poses; made again from this one's.");
                        }
                        var made = PlayerBody.Poses(body, like, seqs); // (it changes the model too: how far its bones can turn)
                        Put(i.Player, body);
                        for (int k = 0; k < made.Count; k++)
                            Put(stem + (k + 1) + ".seq", made[k]);
                    }
                    catch (Exception ex)
                    {
                        lock (more) log("Mod " + i.Mod.Name + ": " + i.Id + " stands in one pose with some of the game's weapons (" + ex.Message + ").");
                    }
                });
                // a mod that only changes how one of the game's characters looks in the match: the same in the inventory
                foreach (var n in others.Where(n => files.ContainsKey(InMatch(n) + ".mdl") && !files.ContainsKey(InShop(n) + ".mdl")))
                    try
                    {
                        if (Games(InShop(n) + ".mdl") is byte[] shop && Model(InMatch(n) + ".mdl") is byte[] body)
                            Put(InShop(n) + ".mdl", new PlayerBody(body, Model(InMatch(n) + "T.mdl")).On(shop));
                    }
                    catch (Exception ex)
                    {
                        log("Mods: the inventory shows the game's " + n + ", not " + Path.GetFileName(InMatch(n) + ".mdl") + " (" + ex.Message + ").");
                    }
                foreach (var stem in others.Select(InMatch).Concat(shops))
                {
                    string n = Path.GetFileName(stem), who = files.Where(f => f.Key.StartsWith(stem, StringComparison.OrdinalIgnoreCase)).Select(f => Path.GetFileName(f.Key)).FirstOrDefault();
                    try
                    {
                        byte[] body = Model(stem + ".mdl"), like = Games(stem + ".mdl");
                        var seqs = Seqs(stem, Games);
                        if (body == null || like == null || seqs.Count == 0)
                            continue;
                        // Its own .seq files are good if they are this game's poses, in its order. But the game's, copied beside a model with
                        // other bones, move the wrong ones (#330: its character in the inventory with the Giga Break)
                        bool brings = files.Keys.Any(f => f.StartsWith(stem, StringComparison.OrdinalIgnoreCase) && f.EndsWith(".seq", StringComparison.OrdinalIgnoreCase)), same = PlayerBody.SameBones(body, like);
                        var its = Seqs(stem, Read);
                        if (brings ? PlayerBody.PoseNames(its).SequenceEqual(PlayerBody.PoseNames(seqs)) && (same || !its.Zip(seqs, (x, y) => x.SequenceEqual(y)).Any(x => x))
                            : same) // (the game's own .seq files fit it as they are)
                            continue;
                        var made = PlayerBody.Poses(body, like, seqs);
                        Put(stem + ".mdl", body);
                        for (int k = 0; k < made.Count; k++)
                            Put(stem + (k + 1) + ".seq", made[k]);
                        log("Mods: " + who + " takes the place of the game's " + n + (brings ? ", with the .seq files of another version of the game" : ", on other bones") + ": the poses for this game's weapons were made again for it.");
                    }
                    catch (Exception ex)
                    {
                        log("Mods: " + who + " stands in one pose with some of the game's weapons (" + ex.Message + ").");
                    }
                }
                if (more.Count > 0 && table != null)
                    Put("csnzmods/" + PosesTable, Latin.GetBytes(table.TrimEnd('\r', '\n') + "\r\n" + string.Concat(all.Where(more.ContainsKey).Select(i => more[i]))));
            }
            finally { try { Directory.Delete(temp, true); } catch { } }
        }

        // a player model's bones and body
        sealed class PlayerBody
        {
            sealed class Bone { public string Name; public int Parent; public double[] Value = new double[6], Scale = new double[6], World; }
            readonly byte[] b, tex;
            readonly List<Bone> bones;

            static int I(byte[] d, int at) => BitConverter.ToInt32(d, at);
            static float F(byte[] d, int at) => BitConverter.ToSingle(d, at);
            static string Text(byte[] d, int at, int size) { int n = 0; while (n < size && d[at + n] != 0) n++; return Encoding.ASCII.GetString(d, at, n); }

            static void Check(byte[] d)
            {
                if (d == null || d.Length < 244 || Text(d, 0, 4) != "IDST" || I(d, 4) != 10)
                    throw new Exception("not a model of Counter-Strike 1.6");
            }

            public PlayerBody(byte[] model, byte[] textures)
            {
                Check(b = model);
                tex = b;
                if (I(b, 180) == 0)
                    Check(tex = textures);
                bones = Bones(b);
            }

            static List<Bone> Bones(byte[] d)
            {
                var all = new List<Bone>();
                for (int i = 0; i < I(d, 140); i++)
                {
                    int o = I(d, 144) + 112 * i;
                    var x = new Bone { Name = Text(d, o, 32).Trim(), Parent = I(d, o + 32) };
                    for (int k = 0; k < 6; k++)
                    {
                        x.Value[k] = F(d, o + 64 + 4 * k);
                        x.Scale[k] = F(d, o + 88 + 4 * k);
                    }
                    double sy = Math.Sin(x.Value[5]), cy = Math.Cos(x.Value[5]), sp = Math.Sin(x.Value[4]), cp = Math.Cos(x.Value[4]), sr = Math.Sin(x.Value[3]), cr = Math.Cos(x.Value[3]);
                    var m = new[]
                    {
                        cp * cy, sr * sp * cy - cr * sy, cr * sp * cy + sr * sy, x.Value[0],
                        cp * sy, sr * sp * sy + cr * cy, cr * sp * sy - sr * cy, x.Value[1],
                        -sp, sr * cp, cr * cp, x.Value[2],
                    };
                    x.World = x.Parent >= 0 && x.Parent < i ? Join(all[x.Parent].World, m) : m;
                    all.Add(x);
                }
                return all;
            }

            static double[] Join(double[] a, double[] c)
            {
                var r = new double[12];
                for (int i = 0; i < 3; i++)
                    for (int j = 0; j < 4; j++)
                        r[4 * i + j] = a[4 * i] * c[j] + a[4 * i + 1] * c[4 + j] + a[4 * i + 2] * c[8 + j] + (j == 3 ? a[4 * i + 3] : 0);
                return r;
            }

            static double[] Inverse(double[] m)
            {
                var r = new[] { m[0], m[4], m[8], 0, m[1], m[5], m[9], 0, m[2], m[6], m[10], 0 };
                for (int i = 0; i < 3; i++)
                    r[4 * i + 3] = -(r[4 * i] * m[3] + r[4 * i + 1] * m[7] + r[4 * i + 2] * m[11]);
                return r;
            }

            // a bone's place among the other skeleton's: itself by its name or, for one it doesn't have (a knee's helper, a coat's),
            // the nearest above it, and the way from one to the other as they stand
            int[] On(List<Bone> other, out double[][] moved)
            {
                var names = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
                for (int i = other.Count - 1; i >= 0; i--)
                    names[other[i].Name] = i;
                var to = new int[bones.Count];
                moved = new double[bones.Count][];
                int same = 0;
                for (int i = 0; i < bones.Count; i++)
                {
                    int a = i;
                    while (a >= 0 && !names.ContainsKey(bones[a].Name))
                        a = bones[a].Parent < a ? bones[a].Parent : -1;
                    to[i] = a < 0 ? 0 : names[bones[a].Name];
                    if (a != i)
                        moved[i] = a < 0 ? bones[i].World : Join(Inverse(bones[a].World), bones[i].World);
                    else
                        same++;
                }
                if (same < 15)
                    throw new Exception("its skeleton isn't the game's characters'");
                return to;
            }

            // how much longer each bone is than the other's, along its own axes; the legs, for how high it stands
            static double Legs(List<Bone> s)
            {
                double Long(string name) { var x = s.FirstOrDefault(q => q.Name.Equals(name, StringComparison.OrdinalIgnoreCase)); return x == null ? double.NaN : Math.Sqrt(x.Value[0] * x.Value[0] + x.Value[1] * x.Value[1] + x.Value[2] * x.Value[2]); }
                return Long("Bip01 L Calf") + Long("Bip01 L Foot");
            }

            // "shop": the model whose bones and poses it takes
            public byte[] On(byte[] shop)
            {
                Check(shop);
                var other = Bones(shop);
                var to = On(other, out var moved);
                int bodies = I(shop, 208), end = bodies;
                for (int i = 0; i < I(shop, 164); i++)
                    if (I(shop, I(shop, 168) + 176 * i + 124) >= bodies)
                        end = I(shop, 188); // (its body goes before its poses: it stays in the file, not used)
                foreach (var at in new[] { 144, 152, 160, 168, 176, 216 })
                    if (I(shop, at) >= bodies)
                        end = I(shop, 188);
                if (end < 244 || end > shop.Length)
                    throw new Exception("the game's shop model isn't as expected");

                var o = new MemoryStream();
                var w = new BinaryWriter(o);
                int Here(int by = 4) { while (o.Length % by != 0) w.Write((byte)0); return (int)o.Position; }
                void Name(string s, int n) { var t = new byte[n]; var x = Encoding.ASCII.GetBytes(s); Array.Copy(x, t, Math.Min(x.Length, n - 1)); w.Write(t); }
                w.Write(shop, 0, end);

                var models = new List<int>();
                for (int p = 0; p < I(b, 204); p++) // the first of each part, the one that is seen
                {
                    int m = I(b, I(b, 208) + 76 * p + 72);
                    if (I(b, I(b, 208) + 76 * p + 64) < 1 || I(b, m + 72) < 1 || I(b, m + 80) < 1)
                        continue;
                    int verts = I(b, m + 80), norms = I(b, m + 92), meshes = I(b, m + 72);
                    int[] Points(int count, int info, int from, bool way, out int infoAt)
                    {
                        infoAt = Here();
                        for (int k = 0; k < count; k++)
                            w.Write((byte)to[b[info + k]]);
                        int at = Here();
                        for (int k = 0; k < count; k++)
                        {
                            var x = moved[b[info + k]];
                            double[] v = { F(b, from + 12 * k), F(b, from + 12 * k + 4), F(b, from + 12 * k + 8) };
                            for (int j = 0; j < 3; j++)
                                w.Write((float)(x == null ? v[j] : x[4 * j] * v[0] + x[4 * j + 1] * v[1] + x[4 * j + 2] * v[2] + (way ? 0 : x[4 * j + 3])));
                        }
                        return new[] { at };
                    }
                    int va = Points(verts, I(b, m + 84), I(b, m + 88), false, out int vb)[0], na = Points(norms, I(b, m + 96), I(b, m + 100), true, out int nb)[0];
                    var tris = new List<int>();
                    for (int k = 0; k < meshes; k++)
                    {
                        int first = I(b, I(b, m + 76) + 20 * k + 4), at = first;
                        for (int n; (n = Math.Abs((int)BitConverter.ToInt16(b, at))) != 0; at += 2 + 8 * n) { }
                        tris.Add(Here());
                        w.Write(b, first, at + 2 - first);
                    }
                    int ma = Here();
                    for (int k = 0; k < meshes; k++)
                    {
                        int q = I(b, m + 76) + 20 * k;
                        foreach (var x in new[] { I(b, q), tris[k], I(b, q + 8), I(b, q + 12), I(b, q + 16) })
                            w.Write(x);
                    }
                    models.Add(Here());
                    w.Write(b, m, 72); // its name, kind and size
                    foreach (var x in new[] { meshes, ma, verts, vb, va, norms, nb, na, 0, 0 })
                        w.Write(x);
                }
                if (models.Count == 0)
                    throw new Exception("it has no body");
                int partsAt = Here();
                for (int p = 0; p < models.Count; p++) { Name("body" + p, 64); w.Write(1); w.Write(1); w.Write(models[p]); }

                int textures = I(tex, 180), refs = I(tex, 192), families = I(tex, 196);
                int skinAt = Here();
                w.Write(tex, I(tex, 200), 2 * refs * families);
                int texAt = Here(16), data = texAt + 80 * textures; // (the pixels go last: the .seq files are read on top of them)
                data = (data + 15) & ~15;
                int first0 = data;
                for (int i = 0; i < textures; i++)
                {
                    int t = I(tex, 184) + 80 * i, size = I(tex, t + 68) * I(tex, t + 72) + 768;
                    w.Write(tex, t, 76);
                    w.Write(data);
                    data += size;
                }
                Here(16);
                for (int i = 0; i < textures; i++)
                {
                    int t = I(tex, 184) + 80 * i;
                    w.Write(tex, I(tex, t + 76), I(tex, t + 68) * I(tex, t + 72) + 768);
                }
                Here();

                var r = o.ToArray();
                void Set(int at, int value) => BitConverter.GetBytes(value).CopyTo(r, at);
                Set(72, r.Length);
                Set(180, textures); Set(184, texAt); Set(188, first0); Set(192, refs); Set(196, families); Set(200, skinAt); Set(204, models.Count); Set(208, partsAt);
                // its own bones' lengths, and as high as its legs are long
                double taller = Legs(bones) - Legs(other);
                for (int i = 0; i < other.Count; i++)
                {
                    int at = I(r, 144) + 112 * i + 64;
                    if (other[i].Parent < 0)
                    {
                        if (!double.IsNaN(taller) && Math.Abs(taller) < 40)
                            BitConverter.GetBytes((float)(other[i].Value[2] + taller)).CopyTo(r, at + 8);
                        continue;
                    }
                    var x = bones.FirstOrDefault(q => q.Name.Equals(other[i].Name, StringComparison.OrdinalIgnoreCase));
                    if (x == null || x.Parent < 0 || other[other[i].Parent].Parent < 0 || !bones[x.Parent].Name.Equals(other[other[i].Parent].Name, StringComparison.OrdinalIgnoreCase))
                        continue;
                    for (int k = 0; k < 3; k++)
                        BitConverter.GetBytes((float)x.Value[k]).CopyTo(r, at + 4 * k);
                }
                return r;
            }

            // ---- poses
            // a bone's way in a frame, as it's kept: runs of (how many are written, how many they stand for)
            static int Kept(byte[] d, int p, int frame)
            {
                for (; ; )
                {
                    int valid = d[p], total = d[p + 1];
                    if (total == 0)
                        return 0;
                    if (total > frame)
                        return valid == 0 ? 0 : BitConverter.ToInt16(d, p + 2 * (Math.Min(frame, valid - 1) + 1));
                    frame -= total;
                    p += 2 * (valid + 1);
                }
            }

            static double Round(double a) { a %= 2 * Math.PI; return a > Math.PI ? a - 2 * Math.PI : a < -Math.PI ? a + 2 * Math.PI : a; }

            // how much farther each bone is from its parent than the other body's, in the poses both have (how they stand at rest isn't
            // told the same way in all of the game's characters)
            static double[][] Longer(byte[] model, List<Bone> mine, byte[] like, List<Bone> its, int[] from)
            {
                double At(byte[] d, List<Bone> bones, int q, int i, int k)
                {
                    int part = I(d, I(d, 168) + 176 * q + 124) + 12 * i, off = BitConverter.ToUInt16(d, part + 2 * k);
                    return bones[i].Value[k] + (off == 0 ? 0 : Kept(d, part + off, 0) * bones[i].Scale[k]);
                }
                var both = Enumerable.Range(0, I(model, 164)).Where(q => I(model, I(model, 168) + 176 * q + 156) == 0 && I(like, I(like, 168) + 176 * q + 156) == 0).ToList();
                return mine.Select((x, i) => Enumerable.Range(0, 3).Select(k =>
                {
                    if (from[i] < 0)
                        return 0;
                    if (both.Count == 0)
                        return x.Value[k] - its[from[i]].Value[k];
                    var all = both.Select(q => At(model, mine, q, i, k) - At(like, its, q, from[i], k)).OrderBy(v => v).ToList();
                    return all[all.Count / 2];
                }).ToArray()).ToArray();
            }

            // the names of the poses in a character's .seq files, in order
            public static List<string> PoseNames(List<byte[]> seqs)
            {
                var names = new List<string>();
                foreach (var s in seqs)
                {
                    int count = s.Length < 8 ? -1 : I(s, 0), rows = count < 0 ? 0 : I(s, 4);
                    if (count < 0 || count > 1000 || rows < 8 || rows + 176L * count > s.Length)
                        return new List<string> { "?" };
                    for (int q = 0; q < count; q++)
                        names.Add(Text(s, rows + 176 * q, 32));
                }
                return names;
            }

            // the game's .seq files fit both: they go by the bones' numbers, and tell each move from how the bone stands, in steps of its scale
            public static bool SameBones(byte[] a, byte[] b)
            {
                Check(a);
                Check(b);
                List<Bone> A = Bones(a), B = Bones(b);
                return A.Count == B.Count && A.Zip(B, (x, y) => x.Name.Equals(y.Name, StringComparison.OrdinalIgnoreCase) && x.Parent == y.Parent
                    && Enumerable.Range(0, 6).All(k => Math.Abs(x.Scale[k] - y.Scale[k]) <= 0.01 * Math.Abs(y.Scale[k])
                        && (k < 3 ? x.Parent >= 0 || Math.Abs(x.Value[k] - y.Value[k]) < 0.5 : Math.Abs(x.Value[k] - y.Value[k]) < 0.01))).All(x => x);
            }

            // every bone's way in every frame of some poses of "its" bones, as the difference with how "mine" stand. "still": what a bone
            // the other body doesn't have keeps to (null: as it stands)
            static Dictionary<long, double[]> Ways(List<Bone> mine, List<Bone> its, int[] from, double[][] longer, double taller, double[][] still, byte[] s, int count, int rows, int zero, double[][] most)
            {
                var all = new Dictionary<long, double[]>();
                for (int q = 0; q < count; q++)
                {
                    int d = rows + 176 * q, frames = I(s, d + 56), blends = I(s, d + 120), anim = I(s, d + 124) + zero;
                    for (int blend = 0; blend < blends; blend++)
                        for (int i = 0; i < mine.Count; i++)
                        {
                            int k0 = from[i];
                            if (k0 < 0 && (still == null || still[i] == null))
                                continue;
                            int part = anim + 12 * (blend * its.Count + Math.Max(k0, 0));
                            bool trunk = mine[i].Parent < 0 || mine[mine[i].Parent].Parent < 0;
                            for (int k = 0; k < 6; k++)
                            {
                                int off = k0 < 0 ? 0 : BitConverter.ToUInt16(s, part + 2 * k);
                                var way = new double[frames];
                                for (int f = 0; f < frames; f++)
                                {
                                    // (a limb moves out of its place too: some weapons' poses do that with the shoulders and hands, up
                                    // to 4 units, #330; but it keeps its own length)
                                    double v = k0 < 0 ? still[i][k] : its[k0].Value[k] + (off == 0 ? 0 : Kept(s, part + off, f) * its[k0].Scale[k]) - mine[i].Value[k];
                                    if (k0 >= 0 && k < 3 && !trunk)
                                        v += longer[i][k];
                                    if (k0 >= 0 && k == 2 && mine[i].Parent < 0)
                                        v += taller;
                                    way[f] = k < 3 ? v : Round(v);
                                    most[i][k] = Math.Max(most[i][k], Math.Abs(way[f]));
                                }
                                all[((long)q << 32) | (long)(blend << 16) | (long)(i * 6 + k)] = way;
                            }
                        }
                }
                return all;
            }

            // those ways as the game keeps them, after what "o" has; their place goes in "descs"
            static void Told(Stream o, byte[] descs, int count, List<Bone> mine, Dictionary<long, double[]> ways)
            {
                for (int q = 0; q < count; q++)
                {
                    int frames = I(descs, 176 * q + 56), blends = I(descs, 176 * q + 120);
                    BitConverter.GetBytes((int)o.Length).CopyTo(descs, 176 * q + 124); // (hw.dll keeps the distances between them)
                    var heads = new byte[12 * mine.Count * blends];
                    long start = o.Length;
                    o.Write(heads, 0, heads.Length);
                    for (int blend = 0; blend < blends; blend++)
                        for (int i = 0; i < mine.Count; i++)
                            for (int k = 0; k < 6; k++)
                            {
                                if (!ways.TryGetValue(((long)q << 32) | (long)(blend << 16) | (long)(i * 6 + k), out var way) || mine[i].Scale[k] <= 0)
                                    continue;
                                var v = way.Select(x => (short)Math.Max(-32767, Math.Min(32767, Math.Round(x / mine[i].Scale[k])))).ToArray();
                                if (v.All(x => x == 0))
                                    continue;
                                int head = 12 * (blend * mine.Count + i);
                                long off = o.Length - start - head;
                                if (off > 65535)
                                    throw new Exception("one of the game's poses doesn't fit its bones");
                                BitConverter.GetBytes((ushort)off).CopyTo(heads, head + 2 * k);
                                for (int f = 0; f < frames;)
                                {
                                    int total = Math.Min(255, frames - f), valid = total;
                                    while (valid > 1 && v[f + valid - 1] == v[f + valid - 2])
                                        valid--;
                                    o.WriteByte((byte)valid);
                                    o.WriteByte((byte)total);
                                    for (int j = 0; j < valid; j++)
                                        o.Write(BitConverter.GetBytes(v[f + j]), 0, 2);
                                    f += total;
                                }
                            }
                    while (o.Length % 4 != 0)
                        o.WriteByte(0);
                    o.Position = start;
                    o.Write(heads, 0, heads.Length);
                    o.Position = o.Length;
                }
            }

            // the poses of "seqs" (made for "like") for the bones of "model", whose reach grows when one needs it
            public static List<byte[]> Poses(byte[] model, byte[] like, List<byte[]> seqs)
            {
                Check(model);
                Check(like);
                if (I(model, 164) != I(like, 164))
                    throw new Exception("it has " + I(model, 164) + " poses, not " + I(like, 164));
                var mine = Bones(model);
                var its = Bones(like);
                var from = mine.Select(x => its.FindIndex(q => q.Name.Equals(x.Name, StringComparison.OrdinalIgnoreCase))).ToArray();
                if (from.Count(k => k >= 0) < 15)
                    throw new Exception("its skeleton isn't the game's characters'");
                if (SameBones(model, like))
                    return seqs; // (the game's own, as they are)
                double taller = Legs(mine) - Legs(its);
                if (double.IsNaN(taller) || Math.Abs(taller) > 40)
                    taller = 0;
                var longer = Longer(model, mine, like, its, from);

                // every bone's way in every frame, as the difference with how it stands
                var ways = new List<Dictionary<long, double[]>>();
                var most = mine.Select(x => new double[6]).ToArray();
                foreach (var s in seqs)
                {
                    int count = I(s, 0), rows = I(s, 4), at = 8;
                    if (count < 0 || count > 1000 || rows + 176 * count > s.Length)
                        throw new Exception("the game's poses aren't as expected");
                    for (int q = 0; q < count; q++)
                        at += I(s, rows + 176 * q + 48) * 76 + I(s, rows + 176 * q + 60) * 20;
                    ways.Add(Ways(mine, its, from, longer, taller, null, s, count, rows, at - I(s, rows + 124), most));
                }

                // a bone that has to go farther than its scale reaches: a bigger one, and its own poses told in it. And the places in steps of
                // 1/256, as all the game's characters: in the emotions (an ability plays one too) the game takes them as that, whatever the
                // model says, and with finer ones (Human Scenario's soldiers, 1/14000) the body flew to pieces
                var bigger = new Dictionary<int, double>();
                for (int i = 0; i < mine.Count; i++)
                    for (int k = 0; k < 6; k++)
                        if (most[i][k] > mine[i].Scale[k] * 32000 || k < 3 && Math.Abs(mine[i].Scale[k] - 1 / 256.0) > 1e-7)
                        {
                            double scale = k < 3 ? Math.Max(1 / 256.0, most[i][k] / 32000) : most[i][k] / 32000;
                            bigger[i * 6 + k] = mine[i].Scale[k] / scale;
                            mine[i].Scale[k] = (float)scale;
                            BitConverter.GetBytes((float)scale).CopyTo(model, I(model, 144) + 112 * i + 88 + 4 * k);
                        }
                var told = new HashSet<int>();
                for (int q = 0; q < I(model, 164) && bigger.Count > 0; q++)
                {
                    int d = I(model, 168) + 176 * q, frames = I(model, d + 56), blends = I(model, d + 120), anim = I(model, d + 124);
                    if (I(model, d + 156) != 0)
                        throw new Exception("its poses are in other files");
                    for (int blend = 0; blend < blends; blend++)
                        foreach (var x in bigger)
                        {
                            int part = anim + 12 * (blend * mine.Count + x.Key / 6), off = BitConverter.ToUInt16(model, part + 2 * (x.Key % 6));
                            for (int p = part + off, left = off == 0 ? 0 : frames; left > 0 && model[p + 1] > 0; p += 2 * (model[p] + 1))
                            {
                                left -= model[p + 1];
                                for (int k = 1; k <= model[p] && told.Add(p + 2 * k); k++)
                                    BitConverter.GetBytes((short)Math.Round(BitConverter.ToInt16(model, p + 2 * k) * x.Value)).CopyTo(model, p + 2 * k);
                            }
                        }
                }

                var made = new List<byte[]>();
                for (int n = 0; n < seqs.Count; n++)
                {
                    var s = seqs[n];
                    int count = I(s, 0), rows = I(s, 4), at = 8;
                    var descs = new byte[176 * count];
                    Buffer.BlockCopy(s, rows, descs, 0, descs.Length);
                    for (int q = 0; q < count; q++)
                        at += I(s, rows + 176 * q + 48) * 76 + I(s, rows + 176 * q + 60) * 20;
                    var o = new MemoryStream();
                    o.Write(s, 0, at);
                    Told(o, descs, count, mine, ways[n]);
                    int table = (int)o.Length;
                    o.Write(descs, 0, descs.Length);
                    var r = o.ToArray();
                    BitConverter.GetBytes(table).CopyTo(r, 4);
                    made.Add(r);
                }
                return made;
            }

            // ---- a player of something that isn't one: a monster of the game's (Human Scenario's soldiers), with the poses of "like"
            // its pieces of these textures (the weapon in its hands) left out, and all of it "times" as big
            public static void Trim(byte[] d, ICollection<string> hide, double times)
            {
                Check(d);
                void Times(int at, int count) { for (int k = 0; k < count; k++) BitConverter.GetBytes((float)(F(d, at + 4 * k) * times)).CopyTo(d, at + 4 * k); }
                for (int i = 0; times != 1 && i < I(d, 140); i++) { Times(I(d, 144) + 112 * i + 64, 3); Times(I(d, 144) + 112 * i + 88, 3); }
                for (int i = 0; times != 1 && i < I(d, 156); i++) Times(I(d, 160) + 32 * i + 8, 6);
                for (int p = 0; p < I(d, 204); p++)
                    for (int n = 0; n < I(d, I(d, 208) + 76 * p + 64); n++)
                    {
                        int m = I(d, I(d, 208) + 76 * p + 72) + 112 * n, kept = 0;
                        if (times != 1)
                            Times(I(d, m + 88), 3 * I(d, m + 80));
                        for (int k = 0; k < I(d, m + 72); k++)
                        {
                            int mesh = I(d, m + 76) + 20 * k, skin = BitConverter.ToInt16(d, I(d, 200) + 2 * I(d, mesh + 8));
                            var name = Regex.Replace(Text(d, I(d, 184) + 80 * skin, 64), @"\s*\.bmp$", "", RegexOptions.IgnoreCase).Trim();
                            if (hide.Contains(name, StringComparer.OrdinalIgnoreCase))
                                continue;
                            Buffer.BlockCopy(d, mesh, d, I(d, m + 76) + 20 * kept++, 20);
                        }
                        BitConverter.GetBytes(kept).CopyTo(d, m + 72);
                    }
            }

            // each bone's usual place and turn, in the middle of all its poses: how it stands at rest isn't told the same way in all models
            static double[][] Usual(byte[] d, List<Bone> bones)
            {
                var seqs = Enumerable.Range(0, I(d, 164)).Where(q => I(d, I(d, 168) + 176 * q + 156) == 0).ToList();
                return bones.Select((x, i) => Enumerable.Range(0, 6).Select(k =>
                {
                    var all = seqs.Select(q =>
                    {
                        int part = I(d, I(d, 168) + 176 * q + 124) + 12 * i, off = BitConverter.ToUInt16(d, part + 2 * k);
                        return x.Value[k] + (off == 0 ? 0 : Kept(d, part + off, 0) * x.Scale[k]);
                    }).OrderBy(v => v).ToList();
                    return all.Count == 0 ? x.Value[k] : all[all.Count / 2];
                }).ToArray()).ToArray();
            }

            public static bool IsPlayer(byte[] d) { Check(d); return I(d, 164) == 111; }

            public static byte[] Player(byte[] body, byte[] like)
            {
                Check(body);
                Check(like);
                if (I(body, 180) == 0)
                    throw new Exception("its textures are in another file");
                if (I(like, 164) != 111)
                    throw new Exception("the game's character isn't as expected");
                List<Bone> mine = Bones(body), its = Bones(like);
                int[] Same(List<Bone> a, List<Bone> of) => a.Select(x => of.FindIndex(q => q.Name.Equals(x.Name, StringComparison.OrdinalIgnoreCase))).ToArray();
                int[] from = Same(mine, its), to = Same(its, mine);
                if (from.Count(k => k >= 0) < 15)
                    throw new Exception("its skeleton isn't the game's characters'");
                int On(int bone) { while (bone >= 0 && to[bone] < 0) bone = its[bone].Parent; return bone < 0 ? 0 : to[bone]; }
                double taller = Legs(mine) - Legs(its);
                if (double.IsNaN(taller) || Math.Abs(taller) > 40)
                    taller = 0;
                double[][] here = Usual(body, mine), there = Usual(like, its);
                var longer = mine.Select((x, i) => Enumerable.Range(0, 3).Select(k => from[i] < 0 ? 0 : here[i][k] - there[from[i]][k]).ToArray()).ToArray();
                var still = mine.Select((x, i) => from[i] >= 0 ? null : Enumerable.Range(0, 6).Select(k => here[i][k] - x.Value[k]).ToArray()).ToArray();
                var most = mine.Select(x => new double[6]).ToArray();
                int count = I(like, 164);
                for (int q = 0; q < count; q++)
                    if (I(like, I(like, 168) + 176 * q + 156) != 0)
                        throw new Exception("the game's character has its poses in other files");
                var ways = Ways(mine, its, from, longer, taller, still, like, count, I(like, 168), 0, most);

                var o = new MemoryStream();
                int Here(int by = 4) { while (o.Length % by != 0) o.WriteByte(0); return (int)o.Length; }
                int Put(byte[] d, int at, int size) { int p = Here(); o.Write(d, at, size); return p; }
                o.Write(like, 0, 244); // (its eyes, its box and its flags too)

                int bonesAt = Put(body, I(body, 144), 112 * mine.Count), controlsAt = Put(like, I(like, 152), 24 * I(like, 148)), boxesAt = Put(body, I(body, 160), 32 * I(body, 156));
                var descs = new byte[176 * count];
                Buffer.BlockCopy(like, I(like, 168), descs, 0, descs.Length);
                int descsAt = Put(descs, 0, descs.Length), groupsAt = Put(like, I(like, 176), 104 * I(like, 172)), attachAt = Put(like, I(like, 216), 88 * I(like, 212));
                for (int q = 0; q < count; q++)
                {
                    int d = 176 * q;
                    foreach (var (many, where, size) in new[] { (48, 52, 76), (60, 64, 20) }) // what happens in it, its pivots
                        BitConverter.GetBytes(I(descs, d + many) > 0 ? Put(like, I(descs, d + where), size * I(descs, d + many)) : 0).CopyTo(descs, d + where);
                    BitConverter.GetBytes(On(I(descs, d + 72))).CopyTo(descs, d + 72);
                }
                Here();
                for (int i = 0; i < mine.Count; i++)
                    for (int k = 0; k < 6; k++)
                        if (most[i][k] > 0)
                            mine[i].Scale[k] = (float)(most[i][k] / 32000);
                Told(o, descs, count, mine, ways);

                int parts = I(body, 204), partsAt = Put(body, I(body, 208), 76 * parts);
                var models = new List<(int At, int From)>();
                var firsts = new List<int>();
                for (int p = 0; p < parts; p++)
                {
                    int n = I(body, I(body, 208) + 76 * p + 64), m = I(body, I(body, 208) + 76 * p + 72), at = Put(body, m, 112 * n);
                    firsts.Add(at);
                    for (int k = 0; k < n; k++)
                        models.Add((at + 112 * k, m + 112 * k));
                }
                var set = new List<(int At, int Value)>();
                foreach (var (at, m) in models)
                {
                    int meshes = I(body, m + 72), verts = I(body, m + 80), norms = I(body, m + 92);
                    set.Add((at + 84, Put(body, I(body, m + 84), verts)));
                    set.Add((at + 88, Put(body, I(body, m + 88), 12 * verts)));
                    set.Add((at + 96, Put(body, I(body, m + 96), norms)));
                    set.Add((at + 100, Put(body, I(body, m + 100), 12 * norms)));
                    set.Add((at + 104, 0));
                    set.Add((at + 108, 0));
                    int list = Put(body, I(body, m + 76), 20 * meshes);
                    set.Add((at + 76, list));
                    for (int k = 0; k < meshes; k++)
                    {
                        int first = I(body, I(body, m + 76) + 20 * k + 4), end = first;
                        for (int n; (n = Math.Abs((int)BitConverter.ToInt16(body, end))) != 0; end += 2 + 8 * n) { }
                        set.Add((list + 20 * k + 4, Put(body, first, end + 2 - first)));
                    }
                }
                int textures = I(body, 180), refs = I(body, 192), families = I(body, 196), skinAt = Put(body, I(body, 200), 2 * refs * families);
                Here(16);
                int texAt = Put(body, I(body, 184), 80 * textures), dataAt = Here(16);
                for (int i = 0; i < textures; i++) // (last: the .seq files are read on top of them)
                {
                    int t = I(body, 184) + 80 * i;
                    set.Add((texAt + 80 * i + 76, Put(body, I(body, t + 76), I(body, t + 68) * I(body, t + 72) + 768)));
                }
                Here();

                var r = o.ToArray();
                void Set(int at, int value) => BitConverter.GetBytes(value).CopyTo(r, at);
                foreach (var (at, value) in set)
                    Set(at, value);
                for (int p = 0; p < parts; p++)
                    Set(partsAt + 76 * p + 72, firsts[p]);
                descs.CopyTo(r, descsAt);
                for (int i = 0; i < mine.Count; i++)
                    for (int k = 0; k < 6; k++)
                    {
                        int at = bonesAt + 112 * i;
                        Set(at + 40 + 4 * k, from[i] < 0 ? -1 : I(like, I(like, 144) + 112 * from[i] + 40 + 4 * k)); // (what turns it: the look up and to the sides)
                        BitConverter.GetBytes((float)mine[i].Scale[k]).CopyTo(r, at + 88 + 4 * k);
                    }
                for (int i = 0; i < I(like, 148); i++)
                    Set(controlsAt + 24 * i, On(I(r, controlsAt + 24 * i)));
                for (int i = 0; i < I(like, 212); i++)
                    Set(attachAt + 88 * i + 36, On(I(r, attachAt + 88 * i + 36)));
                foreach (var (at, value) in new[] { (72, r.Length), (140, mine.Count), (144, bonesAt), (152, controlsAt), (156, I(body, 156)), (160, boxesAt), (168, descsAt), (176, groupsAt), (180, textures), (184, texAt),
                    (188, dataAt), (192, refs), (196, families), (200, skinAt), (204, parts), (208, partsAt), (216, attachAt), (220, 0), (224, 0), (228, 0), (232, 0), (236, 0), (240, 0) })
                    Set(at, value);
                return r;
            }
        }
    }
}
