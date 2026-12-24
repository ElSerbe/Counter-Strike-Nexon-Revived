// A model of the game (.mdl) with all its animations, to be looked at: the 3D view of the mod editor (ModView.cs). Reads the plain
// ones and the ones Counter-Strike Nexon ciphers (CsoModel.cs), with the textures and the animations in files of their own
// (nameT.mdl, name01.mdl...).
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    sealed class StudioModel
    {
        public sealed class Bone { public string Name; public int Parent; public float[] Value = new float[6], Scale = new float[6]; }
        public sealed class Sequence { public string Name; public float Fps; public bool Loops; public int Frames, Blends, Anim, Group; }
        public sealed class Texture { public string Name; public bool Masked, Additive, Chrome; public int W, H; public byte[] Rgba; public uint Id; public bool Apart; public void Set(Bitmap b) { W = b.Width; H = b.Height; Rgba = Bytes(b); } } // Apart: its picture is another file, models/texture/<name>
        public sealed class Mesh { public Texture Texture; public int[] Vertex, Normal; public float[] St; } // three to a triangle
        sealed class Part { public float[] V, N; public byte[] Vb, Nb; public List<Mesh> Meshes = new List<Mesh>(); }

        public readonly List<Bone> Bones = new List<Bone>();
        public readonly List<Sequence> Sequences = new List<Sequence>();
        public readonly List<Texture> Textures = new List<Texture>();
        public readonly byte[] File, TextureFile; // as they were made, not ciphered. The same one when the textures are inside
        readonly List<Part> parts = new List<Part>();
        readonly byte[][] groups;

        const int MaxTriangles = 400000;

        // more: the bytes of "T", "01", "02"..., or null. body: which model of each part, as the game says it (1: a woman's hands)
        public StudioModel(byte[] file, Func<string, byte[]> more, int body = 0)
        {
            var b = File = Read(file);
            byte[] Other(string with)
            {
                var o = more?.Invoke(with);
                return o != null && o.Length > 76 && o[0] == 'I' && o[1] == 'D' && o[2] == 'S' ? o : null;
            }
            int I(int at) => BitConverter.ToInt32(b, at);
            float F(int at) { float v = BitConverter.ToSingle(b, at); return float.IsNaN(v) || float.IsInfinity(v) ? 0 : v; }
            int Count(int at, int most) { int n = I(at); return n < 0 || n > most ? throw new Exception(Lang.T("The model is damaged.")) : n; }

            for (int i = 0, n = Count(140, 512); i < n; i++)
            {
                int o = I(144) + 112 * i;
                var bone = new Bone { Name = Text(b, o, 32).Trim(), Parent = I(o + 32) };
                if (bone.Parent >= i)
                    bone.Parent = -1;
                for (int k = 0; k < 6; k++)
                {
                    bone.Value[k] = F(o + 64 + 4 * k);
                    bone.Scale[k] = F(o + 88 + 4 * k);
                }
                Bones.Add(bone);
            }
            groups = new byte[Math.Max(1, Count(172, 32))][];
            groups[0] = b;
            for (int i = 1; i < groups.Length; i++)
                groups[i] = Other(i.ToString("00"));
            for (int i = 0, n = Count(164, 2048); i < n; i++)
            {
                int o = I(168) + 176 * i, g = I(o + 156);
                Sequences.Add(new Sequence
                {
                    Name = Text(b, o, 32), Fps = Math.Max(1, Math.Min(200, F(o + 32))), Loops = (I(o + 36) & 1) != 0, Frames = Math.Max(1, I(o + 56)), Blends = Math.Max(1, I(o + 120)),
                    Anim = I(o + 124), Group = g >= 0 && g < groups.Length ? g : 0,
                });
            }

            var t = b;
            if (I(180) == 0)
            {
                t = Other("T");
                if (t != null)
                    t = Read(t);
            }
            TextureFile = t ?? b;
            var white = new Texture { Name = "", W = 1, H = 1, Rgba = new byte[] { 160, 160, 160, 255 } };
            for (int i = 0, n = t == null ? 0 : BitConverter.ToInt32(t, 180); i < n && i < 512; i++)
            {
                int o = BitConverter.ToInt32(t, 184) + 80 * i, w = BitConverter.ToInt32(t, o + 68), h = BitConverter.ToInt32(t, o + 72), d = BitConverter.ToInt32(t, o + 76), flags = BitConverter.ToInt32(t, o + 64);
                // (#256256hand.BMP: the hands, with the ones the player has on in the game; so big, and a few pixels here)
                var apart = Regex.Match(Text(t, o, 64), @"\A#(\d{3})(\d{3})[\w\-. ]+\.bmp\z", RegexOptions.IgnoreCase);
                if (apart.Success && int.Parse(apart.Groups[1].Value) > 0 && int.Parse(apart.Groups[2].Value) > 0)
                {
                    Textures.Add(new Texture { Name = apart.Value, W = int.Parse(apart.Groups[1].Value), H = int.Parse(apart.Groups[2].Value), Apart = true });
                    continue;
                }
                if (w < 1 || h < 1 || w > 4096 || h > 4096 || d < 0 || (long)d + w * h + 768 > t.Length)
                {
                    Textures.Add(white);
                    continue;
                }
                var x = new Texture { Name = Text(t, o, 64), Chrome = (flags & 2) != 0, Additive = (flags & 0x20) != 0 || Text(t, o, 64).StartsWith("$0b_", StringComparison.OrdinalIgnoreCase), // (the game's way of saying so)
                    Masked = (flags & 0x40) != 0, W = w, H = h, Rgba = new byte[w * h * 4] };
                for (int k = 0, p = d + w * h; k < w * h; k++)
                {
                    int c = t[d + k];
                    if (x.Masked && c == 255)
                        continue;
                    x.Rgba[4 * k] = t[p + 3 * c];
                    x.Rgba[4 * k + 1] = t[p + 3 * c + 1];
                    x.Rgba[4 * k + 2] = t[p + 3 * c + 2];
                    x.Rgba[4 * k + 3] = 255;
                }
                Textures.Add(x);
            }

            int triangles = 0;
            for (int i = 0, n = Count(204, 64); i < n; i++)
            {
                int o = I(208) + 76 * i;
                if (I(o + 64) < 1)
                    continue;
                int m = I(o + 72) + 112 * (body / Math.Max(1, I(o + 68)) % I(o + 64)), nv = Count(m + 80, 65536), nn = Count(m + 92, 65536);
                var p = new Part { V = new float[3 * nv], N = new float[3 * nn], Vb = new byte[nv], Nb = new byte[nn] };
                Buffer.BlockCopy(b, I(m + 84), p.Vb, 0, nv);
                Buffer.BlockCopy(b, I(m + 88), p.V, 0, 12 * nv);
                Buffer.BlockCopy(b, I(m + 96), p.Nb, 0, nn);
                Buffer.BlockCopy(b, I(m + 100), p.N, 0, 12 * nn);
                for (int k = 0; k < nv; k++)
                    if (p.Vb[k] >= Bones.Count)
                        p.Vb[k] = 0;
                for (int k = 0; k < nn; k++)
                    if (p.Nb[k] >= Bones.Count)
                        p.Nb[k] = 0;
                for (int k = 0, meshes = Count(m + 72, 1024); k < meshes; k++)
                {
                    int q = I(m + 76) + 20 * k, at = I(q + 4), skin = I(q + 8);
                    int which = t == null ? -1 : BitConverter.ToInt16(t, BitConverter.ToInt32(t, 200) + 2 * skin);
                    var mesh = new Mesh { Texture = which >= 0 && which < Textures.Count ? Textures[which] : white };
                    var v = new List<int>();
                    var nr = new List<int>();
                    var st = new List<float>();
                    for (; ; )
                    {
                        int run = BitConverter.ToInt16(b, at), size = Math.Abs(run), from = at + 2;
                        if (run == 0)
                            break;
                        at = from + 8 * size;
                        void Corner(int j)
                        {
                            int c = from + 8 * j, vi = BitConverter.ToInt16(b, c), ni = BitConverter.ToInt16(b, c + 2);
                            v.Add(vi >= 0 && vi < nv ? vi : 0);
                            nr.Add(ni >= 0 && ni < nn ? ni : 0);
                            st.Add(BitConverter.ToInt16(b, c + 4) / (float)mesh.Texture.W);
                            st.Add(BitConverter.ToInt16(b, c + 6) / (float)mesh.Texture.H);
                        }
                        for (int j = 2; j < size; j++)
                        {
                            if (++triangles > MaxTriangles)
                                throw new Exception(Lang.T("The model is damaged."));
                            Corner(run < 0 ? 0 : j % 2 == 0 ? j - 2 : j - 1);
                            Corner(run < 0 ? j - 1 : j % 2 == 0 ? j - 1 : j - 2);
                            Corner(j);
                        }
                    }
                    mesh.Vertex = v.ToArray();
                    mesh.Normal = nr.ToArray();
                    mesh.St = st.ToArray();
                    if (nv > 0 && nn > 0 && mesh.Vertex.Length > 0)
                        p.Meshes.Add(mesh);
                }
                parts.Add(p);
            }
        }

        // another picture on the weapon's texture
        public void Paint(Bitmap with)
        {
            int i = Mods.MainPicture(Textures.Select(t => (t.Name, t.W, t.H)).ToList());
            if (with == null || i < 0)
                return;
            var to = Textures[i];
            using (with)
            using (var b = new Bitmap(with, Math.Min(2048, with.Width), Math.Min(2048, with.Height)))
                to.Set(b);
        }

        static byte[] Bytes(Bitmap b)
        {
            var d = b.LockBits(new Rectangle(0, 0, b.Width, b.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
            var px = new byte[b.Width * b.Height * 4];
            Marshal.Copy(d.Scan0, px, 0, px.Length);
            b.UnlockBits(d);
            for (int k = 0; k < px.Length; k += 4)
                (px[k], px[k + 2]) = (px[k + 2], px[k]);
            return px;
        }

        // the pictures that are files of their own; null: it isn't there
        public void Fill(Func<string, byte[]> file)
        {
            foreach (var t in Textures.Where(t => t.Apart && t.Rgba == null))
            {
                int w = t.W, h = t.H;
                t.Rgba = Enumerable.Repeat((byte)150, w * h * 4).ToArray();
                var b = file("models/texture/" + t.Name);
                if (b == null)
                    continue;
                try
                {
                    using (var from = new Bitmap(new MemoryStream(b)))
                    using (var to = new Bitmap(from, w, h))
                    {
                        var d = to.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
                        Marshal.Copy(d.Scan0, t.Rgba, 0, t.Rgba.Length);
                        to.UnlockBits(d);
                    }
                    for (int i = 0; i < t.Rgba.Length; i += 4)
                    {
                        byte blue = t.Rgba[i];
                        t.Rgba[i] = t.Rgba[i + 2];
                        t.Rgba[i + 2] = blue;
                    }
                }
                catch (ArgumentException) { } // (not a picture: it stays grey)
            }
        }

        static byte[] Read(byte[] file)
        {
            if (file.Length < 244 || file[0] != 'I' || file[1] != 'D' || file[2] != 'S' || file[3] != 'T')
                throw new Exception(Lang.T("That file isn't a model."));
            var b = (byte[])file.Clone();
            CsoModel.Plain(b);
            if (BitConverter.ToInt32(b, 4) != 10)
                throw new Exception(Lang.T("That file isn't a model."));
            return b;
        }

        static string Text(byte[] b, int at, int size) { int n = 0; while (n < size && b[at + n] != 0) n++; return Encoding.ASCII.GetString(b, at, n); }

        public int Find(string sequence) => Sequences.FindIndex(s => s.Name.Equals(sequence, StringComparison.OrdinalIgnoreCase));
        public int BoneAt(string name) => Bones.FindIndex(x => x.Name.Equals(name, StringComparison.OrdinalIgnoreCase));

        // ---- the skeleton: for each bone, where it is from its parent
        public float[][] Pose(int sequence, float frame)
        {
            var r = new float[Bones.Count][];
            var s = sequence >= 0 && sequence < Sequences.Count ? Sequences[sequence] : null;
            var d = s == null ? null : groups[s.Group];
            int f = 0;
            float part = 0;
            if (s != null)
            {
                frame = Math.Max(0, Math.Min(frame, s.Frames - 1));
                f = (int)frame;
                part = frame - f;
            }
            // (a sequence that aims has one for each way it looks: the one in the middle looks ahead)
            int anim = s == null ? 0 : (s.Group == 0 ? 0 : BitConverter.ToInt32(groups[0], BitConverter.ToInt32(groups[0], 176) + 104 * s.Group + 100)) + s.Anim + s.Blends / 2 * 12 * Bones.Count;
            var a = new float[6];
            var c = new float[6];
            for (int i = 0; i < Bones.Count; i++)
            {
                var bone = Bones[i];
                for (int k = 0; k < 6; k++)
                {
                    a[k] = c[k] = bone.Value[k];
                    int row = anim + 12 * i, o = d == null || row < 0 || row + 12 > d.Length ? 0 : BitConverter.ToUInt16(d, row + 2 * k);
                    if (o == 0)
                        continue;
                    a[k] += Frame(d, row + o, f) * bone.Scale[k];
                    c[k] += (part > 0 && f + 1 < s.Frames ? Frame(d, row + o, f + 1) : Frame(d, row + o, f)) * bone.Scale[k];
                }
                r[i] = Matrix(Between(Quaternion(a), Quaternion(c), part), a[0] + (c[0] - a[0]) * part, a[1] + (c[1] - a[1]) * part, a[2] + (c[2] - a[2]) * part);
            }
            return r;
        }

        static float Frame(byte[] d, int p, int k)
        {
            while (p >= 0 && p + 2 <= d.Length)
            {
                int valid = d[p], total = d[p + 1];
                if (total == 0)
                    return 0;
                if (total > k)
                {
                    int at = p + 2 * (Math.Min(k, valid - 1) + 1);
                    return at + 2 <= d.Length ? BitConverter.ToInt16(d, at) : 0;
                }
                k -= total;
                p += 2 * (valid + 1);
            }
            return 0;
        }

        static double[] Quaternion(float[] v)
        {
            double sr = Math.Sin(v[3] / 2), cr = Math.Cos(v[3] / 2), sp = Math.Sin(v[4] / 2), cp = Math.Cos(v[4] / 2), sy = Math.Sin(v[5] / 2), cy = Math.Cos(v[5] / 2);
            return new[] { sr * cp * cy - cr * sp * sy, cr * sp * cy + sr * cp * sy, cr * cp * sy - sr * sp * cy, cr * cp * cy + sr * sp * sy };
        }

        static double[] Between(double[] p, double[] q, float t)
        {
            if (t <= 0)
                return p;
            double dot = p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3], b = dot < 0 ? -t : t, a = 1 - t; // (two frames are close: straight, then to length one)
            var r = new[] { p[0] * a + q[0] * b, p[1] * a + q[1] * b, p[2] * a + q[2] * b, p[3] * a + q[3] * b };
            double n = Math.Sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]);
            return n < 1e-9 ? p : r.Select(x => x / n).ToArray();
        }

        static float[] Matrix(double[] q, float px, float py, float pz)
        {
            double x = q[0], y = q[1], z = q[2], w = q[3];
            return new[]
            {
                (float)(1 - 2 * y * y - 2 * z * z), (float)(2 * x * y - 2 * w * z), (float)(2 * x * z + 2 * w * y), px,
                (float)(2 * x * y + 2 * w * z), (float)(1 - 2 * x * x - 2 * z * z), (float)(2 * y * z - 2 * w * x), py,
                (float)(2 * x * z - 2 * w * y), (float)(2 * y * z + 2 * w * x), (float)(1 - 2 * x * x - 2 * y * y), pz,
            };
        }

        public static float[] Join(float[] a, float[] c)
        {
            var r = new float[12];
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 4; j++)
                    r[4 * i + j] = a[4 * i] * c[j] + a[4 * i + 1] * c[4 + j] + a[4 * i + 2] * c[8 + j] + (j == 3 ? a[4 * i + 3] : 0);
            return r;
        }

        // a place: turned (degrees, to the left) and so big
        public static float[] At(double x, double y, double z, double yaw = 0, double scale = 1)
        {
            float c = (float)(Math.Cos(yaw * Math.PI / 180) * scale), s = (float)(Math.Sin(yaw * Math.PI / 180) * scale);
            return new[] { c, -s, 0, (float)x, s, c, 0, (float)y, 0, 0, (float)scale, (float)z };
        }

        // where each bone is in the world. held: the bones it shares with another model are where that one has them (a gun in somebody's hands)
        public float[][] World(float[][] pose, float[] root, StudioModel on = null, float[][] held = null)
        {
            var r = new float[Bones.Count][];
            for (int i = 0; i < r.Length; i++)
            {
                int same = on == null ? -1 : on.BoneAt(Bones[i].Name);
                r[i] = same >= 0 ? held[same] : Join(Bones[i].Parent >= 0 ? r[Bones[i].Parent] : root, pose[i]);
            }
            return r;
        }

        // what each part of it is made of, as the bones have it (HandBake.cs)
        internal IEnumerable<(float[] V, float[] N, byte[] Vb, byte[] Nb, List<Mesh> Meshes)> Skin => parts.Select(p => (p.V, p.N, p.Vb, p.Nb, p.Meshes));

        // the triangles, ready to draw: x y z, normal, s t for each corner
        public IEnumerable<(Texture Texture, float[] Data)> Triangles(float[][] world)
        {
            foreach (var p in parts)
            {
                var v = Turned(p.V, p.Vb, world, true);
                var n = Turned(p.N, p.Nb, world, false);
                foreach (var m in p.Meshes)
                {
                    var d = new float[m.Vertex.Length * 8];
                    for (int i = 0, o = 0; i < m.Vertex.Length; i++, o += 8)
                    {
                        Array.Copy(v, 3 * m.Vertex[i], d, o, 3);
                        Array.Copy(n, 3 * m.Normal[i], d, o + 3, 3);
                        d[o + 6] = m.St[2 * i];
                        d[o + 7] = m.St[2 * i + 1];
                    }
                    yield return (m.Texture, d);
                }
            }
        }

        static float[] Turned(float[] from, byte[] bones, float[][] world, bool move)
        {
            var r = new float[from.Length];
            for (int i = 0; i < bones.Length; i++)
            {
                var m = world[bones[i]];
                float x = from[3 * i], y = from[3 * i + 1], z = from[3 * i + 2];
                for (int k = 0; k < 3; k++)
                    r[3 * i + k] = m[4 * k] * x + m[4 * k + 1] * y + m[4 * k + 2] * z + (move ? m[4 * k + 3] : 0);
            }
            return r;
        }

        public void Box(float[][] world, out float[] lo, out float[] hi)
        {
            lo = new[] { 1e9f, 1e9f, 1e9f };
            hi = new[] { -1e9f, -1e9f, -1e9f };
            foreach (var p in parts)
            {
                var v = Turned(p.V, p.Vb, world, true);
                for (int i = 0; i < v.Length; i++)
                {
                    lo[i % 3] = Math.Min(lo[i % 3], v[i]);
                    hi[i % 3] = Math.Max(hi[i % 3], v[i]);
                }
            }
            if (lo[0] > hi[0])
                lo = hi = new float[3];
        }
    }
}
