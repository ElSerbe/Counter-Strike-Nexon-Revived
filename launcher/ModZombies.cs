using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;

namespace CsnzLauncher
{
    // Looks for the zombies people play ("zombies" of a mod.json; botassist's mod_zombies.inl puts them on):
    //   - "texture": a picture on the model of the class the look is for, and "handTexture" on its claws;
    //   - "model": another one, the mod's or one the game has and doesn't use.
    // The server says which pose a zombie has by its number in the class's own model, and each class has them in another order (and
    // three of them in another one for those infected later, "_host"): the models made here have the poses in the order of their class.
    // That's why there can be several files for one look: csnzmods/zombies.json says which goes with each of the game's.
    static partial class Mods
    {
        // the classes, with the model of the first zombies (the later ones': "_host") and their claws
        internal static readonly (string Class, string Title, string Body, string Claws)[] ZombieClasses =
        {
            ("normal", "Normal Zombie", "zombi", "zombi"), ("light", "Light Zombie", "speed_zombi", "zombiS"), ("heavy", "Heavy Zombie", "heavy_zombi", "zombiH"),
            ("psycho", "Psycho Zombie", "pc_zombi", "zombiPC"), ("voodoo", "Voodoo Zombie", "heal_zombi", "zombiHealer"), ("deimos", "Deimos", "deimos_zombi", "zombideimos"),
            ("ganymede", "Ganymede", "deimos2_zombi", "zombideimos2"), ("stamper", "Stamper", "stamper_zombi", "zombiUndertaker"), ("banshee", "Banshee", "witch_zombi", "zombiewitch"),
            ("jiangshi", "Jiangshi", "china_zombi", "zombichina"), ("venomguard", "Venom Guard", "boomer_zombi", "zombiboomer"), ("venomsting", "Venom Sting", "resident_zombi", "zombieresident"),
            ("metatron", "Metatron", "revival_zombi", "zombirevival"), ("lilith", "Lilith", "teleport_zombi", "zombiteleport"),
        };
        static string BodyFile(string name) => "models/player/" + name + "/" + name + ".mdl";

        static void Zombies(string game, List<Mod> mods, Dictionary<string, Item> files, Logger log)
        {
            var all = mods.SelectMany(m => Entries(m, "zombies").Select(d => (Mod: m, Json: d, Id: m.Ours ? BareId(Str(d, "id", 40)) : ModId(Str(d, "id", 40))))).Where(z => z.Id.Length > 0).ToList();
            if (all.Count == 0)
                return;
            string[] ClassesOf(Dictionary<string, object> d)
            {
                var some = d.TryGetValue("class", out var v) ? v is System.Collections.IList l ? l.OfType<string>().ToArray() : new[] { v as string ?? "" } : new string[0];
                some = some.Select(s => s.Trim().ToLowerInvariant()).Where(s => ZombieClasses.Any(c => c.Class == s)).Distinct().ToArray();
                return some.Length > 0 ? some : ZombieClasses.Select(c => c.Class).ToArray();
            }
            var temp = Path.Combine(Path.GetTempPath(), "csnz_zombies_" + Guid.NewGuid().ToString("N").Substring(0, 8));
            try
            {
                var wanted = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                foreach (var z in all)
                {
                    foreach (var c in ZombieClasses.Where(c => ClassesOf(z.Json).Contains(c.Class)))
                        wanted.UnionWith(new[] { BodyFile(c.Body + "_origin"), BodyFile(c.Body + "_host"), "models/v_knife_" + c.Claws + ".mdl", "models/v_knife_" + c.Claws + "_host.mdl" });
                    if (Str(z.Json, "model").Length > 0 && !files.ContainsKey(Slash(Str(z.Json, "model")).ToLowerInvariant()))
                        wanted.Add(Slash(Str(z.Json, "model")).ToLowerInvariant());
                }
                StudioSamples.Extract(game, temp, wanted.ToList());
                byte[] Model(string name) // the mod's, or the game's: null without it
                {
                    var b = files.TryGetValue(name.ToLowerInvariant(), out var f) ? (byte[])(f.Bytes ?? File.ReadAllBytes(f.Source)).Clone() : Games(name);
                    if (b != null)
                        CsoModel.Plain(b);
                    return b;
                }
                byte[] Games(string name)
                {
                    var path = Path.Combine(temp, name);
                    if (!File.Exists(path))
                        return null;
                    var b = File.ReadAllBytes(path);
                    CsoModel.Plain(b);
                    return b;
                }
                var table = new Dictionary<string, object>();
                foreach (var z in all)
                    try
                    {
                        var bodies = new Dictionary<string, object>();
                        var claws = new Dictionary<string, object>();
                        var made = new Dictionary<string, string>(); // the order of the poses (and the model they're put on) -> the file
                        string model = Slash(Str(z.Json, "model")), hands = Slash(Str(z.Json, "hands"));
                        string body = PictureFile(z.Mod, z.Id, Str(z.Json, "texture", 160), log), skin = PictureFile(z.Mod, z.Id, Str(z.Json, "handTexture", 160), log);
                        var own = model.Length > 0 ? Model(model) : null;
                        if (model.Length > 0 && own == null)
                            log("Mod " + z.Mod.Name + ": " + z.Id + ": " + model + " isn't in the mod nor in the game.");
                        if (own == null && body == null && skin == null && hands.Length == 0)
                            continue;
                        foreach (var c in ZombieClasses.Where(c => ClassesOf(z.Json).Contains(c.Class)))
                        {
                            foreach (var who in new[] { c.Body + "_origin", c.Body + "_host" })
                            {
                                var its = Games(BodyFile(who));
                                if (its == null || own == null && body == null)
                                    continue;
                                var order = (own == null ? who : "") + "|" + string.Join("|", ZombieModel.Poses(its));
                                if (!made.TryGetValue(order, out var name))
                                {
                                    made[order] = name = "z_" + z.Id + (made.Count > 0 ? "_" + made.Count : "");
                                    var b = own == null ? its : ZombieModel.InOrder(own, ZombieModel.Poses(its));
                                    if (body != null)
                                        b = Repainted(b, new Dictionary<int, string> { { ZombieModel.Biggest(b), body } });
                                    files[BodyFile(name)] = new Item { Name = BodyFile(name), Bytes = b };
                                }
                                bodies[who] = name;
                            }
                            foreach (var who in new[] { "models/v_knife_" + c.Claws + ".mdl", "models/v_knife_" + c.Claws + "_host.mdl" })
                            {
                                if (hands.Length > 0)
                                {
                                    claws[who.ToLowerInvariant()] = hands;
                                    continue;
                                }
                                var its = skin == null ? null : Games(who);
                                if (its == null)
                                    continue;
                                var name = "models/csnzmods/z_" + z.Id + "_" + Path.GetFileNameWithoutExtension(who).Substring(8).ToLowerInvariant() + ".mdl";
                                files[name] = new Item { Name = name, Bytes = Repainted(its, new Dictionary<int, string> { { ZombieModel.Biggest(its), skin } }) };
                                claws[who.ToLowerInvariant()] = name;
                            }
                        }
                        table[z.Id] = new Dictionary<string, object> { { "bodies", bodies }, { "claws", claws } };
                    }
                    catch (Exception ex) { log("Mod " + z.Mod.Name + ": the zombie " + z.Id + " isn't shown (" + ex.Message + ")."); }
                files["csnzmods/zombies.json"] = new Item { Name = "csnzmods/zombies.json", Bytes = new UTF8Encoding(false).GetBytes(MiniJson.Serialize(table)) };
                log("Mods: " + table.Count + " looks for zombies.");
            }
            finally { try { Directory.Delete(temp, true); } catch { } }
        }

        // the pictures the game's zombie of a class is painted with, for somebody to paint over: the body's and the claws'
        internal static string[] SaveZombiePictures(string game, string cls, string folder)
        {
            var c = ZombieClasses.First(z => z.Class == cls);
            var temp = Path.Combine(Path.GetTempPath(), "csnz_zombies_" + Guid.NewGuid().ToString("N").Substring(0, 8));
            try
            {
                var from = new[] { (File: BodyFile(c.Body + "_origin"), Name: cls + "_body.png"), (File: "models/v_knife_" + c.Claws + ".mdl", Name: cls + "_claws.png") };
                StudioSamples.Extract(game, temp, from.Select(f => f.File));
                var saved = new List<string>();
                foreach (var f in from)
                {
                    var b = File.ReadAllBytes(Path.Combine(temp, f.File));
                    CsoModel.Plain(b);
                    var to = Path.Combine(folder, f.Name);
                    using (var picture = ZombieModel.Picture(b, ZombieModel.Biggest(b)))
                        picture.Save(to, System.Drawing.Imaging.ImageFormat.Png);
                    saved.Add(to);
                }
                return saved.ToArray();
            }
            finally { try { Directory.Delete(temp, true); } catch { } }
        }

        static class ZombieModel
        {
            const int PoseSize = 176;
            static int I(byte[] d, int at) => BitConverter.ToInt32(d, at);

            internal static string[] Poses(byte[] d)
            {
                int count = I(d, 164), at = I(d, 168);
                if (count < 1 || count > 1000 || at < 244 || (long)at + count * PoseSize > d.Length)
                    throw new Exception("its model is damaged");
                return Enumerable.Range(0, count).Select(i => Encoding.ASCII.GetString(d, at + i * PoseSize, 32).Split('\0')[0].ToLowerInvariant()).ToArray();
            }

            // the texture the body is on: the biggest
            internal static int Biggest(byte[] d)
            {
                int count = I(d, 180), at = I(d, 184);
                if (count < 1)
                    throw new Exception("its textures are in another file");
                return Enumerable.Range(0, count).OrderByDescending(i => I(d, at + 80 * i + 68) * I(d, at + 80 * i + 72)).First();
            }

            internal static Bitmap Picture(byte[] d, int texture)
            {
                int o = I(d, 184) + 80 * texture, w = I(d, o + 68), h = I(d, o + 72), at = I(d, o + 76), colours = at + w * h;
                if (w < 1 || h < 1 || w > 4096 || h > 4096 || at < 0 || (long)colours + 768 > d.Length)
                    throw new Exception("its model is damaged");
                var b = new Bitmap(w, h);
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++)
                    {
                        int c = colours + 3 * d[at + y * w + x];
                        b.SetPixel(x, y, Color.FromArgb(d[c], d[c + 1], d[c + 2]));
                    }
                return b;
            }

            // the model with its poses in that order. One it doesn't have (each class has those of its skills) is the nearest of its own
            internal static byte[] InOrder(byte[] d, string[] order)
            {
                if (d.Length < 244 || I(d, 4) != 10)
                    throw new Exception("not a model of Counter-Strike 1.6");
                var mine = Poses(d);
                if (mine.SequenceEqual(order))
                    return d;
                int stand = Array.IndexOf(mine, "ref_aim_knife"), low = Array.IndexOf(mine, "crouch_aim_knife");
                if (stand < 0)
                    throw new Exception("its model isn't a player's: it has no ref_aim_knife");
                // before the pictures: the game drops what a model has from their first pixel on once they're on the graphics card
                // (at the end, its poses were all zeros and nobody saw the body, 2027-01-01)
                int at = I(d, 168), textures = I(d, 180), table = I(d, 184), cut = d.Length;
                for (int i = 0; i < textures; i++)
                    cut = Math.Min(cut, I(d, table + 80 * i + 76));
                if (textures > 0 && I(d, 188) > 244)
                    cut = Math.Min(cut, I(d, 188));
                int to = (cut + 3) & ~3, more = to - cut + order.Length * PoseSize;
                more = (more + 15) & ~15;
                var o = new byte[d.Length + more];
                Buffer.BlockCopy(d, 0, o, 0, cut);
                Buffer.BlockCopy(d, cut, o, cut + more, d.Length - cut);
                for (int i = 0; i < textures; i++)
                    BitConverter.GetBytes(I(d, table + 80 * i + 76) + more).CopyTo(o, table + 80 * i + 76);
                if (textures > 0)
                    BitConverter.GetBytes(cut + more).CopyTo(o, 188);
                for (int i = 0; i < order.Length; i++)
                {
                    int k = Array.IndexOf(mine, order[i]);
                    if (k < 0 && i < mine.Length && order[i].Any(c => c > 126 || c == '?')) // (the Voodoo's have names nobody can read)
                        k = i;
                    for (var s = order[i]; k < 0 && s.LastIndexOf('_') > 8; k = Array.IndexOf(mine, s)) // ref_aim_grenade_run: ref_aim_grenade
                        s = s.Substring(0, s.LastIndexOf('_'));
                    if (k < 0)
                        k = order[i].StartsWith("crouch", StringComparison.Ordinal) && low >= 0 ? low : stand;
                    Buffer.BlockCopy(d, at + k * PoseSize, o, to + i * PoseSize, PoseSize);
                }
                BitConverter.GetBytes(o.Length).CopyTo(o, 72);
                BitConverter.GetBytes(order.Length).CopyTo(o, 164);
                BitConverter.GetBytes(to).CopyTo(o, 168);
                return o;
            }
        }
    }
}
