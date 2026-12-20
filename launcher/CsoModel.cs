// The game's own models (.mdl) as any GoldSrc program reads them: Counter-Strike Nexon ciphers the vertices and textures of some
// (the zombies, for one; versions 20 and 21 of the format) with ICE, Matthew Kwan's cipher. The same as mod\tools\ice.py and
// mdl_export.py, for the map editor (MapTools.cs).
using System;
using System.Linq;

namespace CsnzLauncher
{
    static class CsoModel
    {
        static readonly int[,] SMod = { { 333, 313, 505, 369 }, { 379, 375, 319, 391 }, { 361, 445, 451, 397 }, { 397, 425, 395, 505 } };
        static readonly int[,] SXor = { { 0x83, 0x85, 0x9b, 0xcd }, { 0xcc, 0xa7, 0xad, 0x41 }, { 0x4b, 0x2e, 0xd4, 0x33 }, { 0xea, 0xcb, 0x2e, 0x04 } };
        static readonly int[] PBox = { 0, 7, 10, 13, 19, 21, 24, 30, 3, 5, 8, 14, 16, 23, 26, 29, 2, 4, 9, 15, 17, 22, 27, 28, 1, 6, 11, 12, 18, 20, 25, 31 };
        static readonly int[] KeyRot = { 0, 1, 2, 3, 2, 1, 3, 0, 1, 3, 2, 0, 3, 1, 0, 2 };
        static readonly uint[,] SBox = Boxes();

        static int Mult(int a, int b, int m)
        {
            int res = 0;
            for (; b != 0; b >>= 1)
            {
                if ((b & 1) != 0)
                    res ^= a;
                a <<= 1;
                if (a >= 256)
                    a ^= m;
            }
            return res;
        }

        static uint[,] Boxes()
        {
            var box = new uint[4, 1024];
            for (int i = 0; i < 1024; i++)
                for (int s = 0; s < 4; s++)
                {
                    int row = (i & 1) | ((i & 0x200) >> 8), m = SMod[s, row], b = ((i >> 1) & 0xff) ^ SXor[s, row];
                    int x = Mult(b, b, m); // b to the 7th
                    x = Mult(b, x, m);
                    x = Mult(x, x, m);
                    uint v = (uint)Mult(b, x, m) << (24 - 8 * s), p = 0;
                    for (int k = 0; k < 32; k++)
                        if ((v >> k & 1) != 0)
                            p |= 1u << PBox[k];
                    box[s, i] = p;
                }
            return box;
        }

        class Ice
        {
            readonly uint[][] keys;

            public Ice(string hex)
            {
                var key = Enumerable.Range(0, hex.Length / 2).Select(i => Convert.ToByte(hex.Substring(i * 2, 2), 16)).ToArray();
                int size = key.Length / 8, rounds = size * 16;
                keys = new uint[rounds][];
                for (int i = 0; i < size; i++)
                {
                    var kb = new int[4];
                    for (int j = 0; j < 4; j++)
                        kb[3 - j] = key[i * 8 + j * 2] << 8 | key[i * 8 + j * 2 + 1];
                    Build(kb, i * 8, 0);
                    Build(kb, rounds - 8 - i * 8, 8);
                }
            }

            void Build(int[] kb, int at, int rot)
            {
                for (int i = 0; i < 8; i++)
                {
                    var sk = keys[at + i] = new uint[3];
                    for (int j = 0; j < 15; j++)
                        for (int k = 0; k < 4; k++)
                        {
                            int n = (KeyRot[rot + i] + k) & 3, bit = kb[n] & 1;
                            sk[j % 3] = sk[j % 3] << 1 | (uint)bit;
                            kb[n] = kb[n] >> 1 | (bit ^ 1) << 15;
                        }
                }
            }

            static uint F(uint p, uint[] sk)
            {
                uint tl = (p >> 16 & 0x3ff) | ((p >> 14 | p << 18) & 0xffc00), tr = (p & 0x3ff) | (p << 2 & 0xffc00);
                uint al = sk[2] & (tl ^ tr), ar = al ^ tr;
                al ^= tl ^ sk[0];
                ar ^= sk[1];
                return SBox[0, al >> 10] | SBox[1, al & 0x3ff] | SBox[2, ar >> 10] | SBox[3, ar & 0x3ff];
            }

            // in chunks of 0x400 bytes; a last one that isn't a whole number of 8-byte blocks is plain
            public void Decrypt(byte[] d, int at, int size)
            {
                if (size < 0 || at < 0 || (long)at + size > d.Length)
                    throw new Exception("a model cut short");
                for (int end = at + size; at < end;)
                {
                    int n = Math.Min(0x400, end - at);
                    if (n % 8 != 0)
                        return;
                    for (int stop = at + n; at < stop; at += 8)
                    {
                        uint l = Read(d, at), r = Read(d, at + 4);
                        for (int i = keys.Length - 1; i > 0; i -= 2)
                        {
                            l ^= F(r, keys[i]);
                            r ^= F(l, keys[i - 1]);
                        }
                        Write(d, at, r);
                        Write(d, at + 4, l);
                    }
                }
            }

            static uint Read(byte[] d, int i) => (uint)(d[i] << 24 | d[i + 1] << 16 | d[i + 2] << 8 | d[i + 3]);
            static void Write(byte[] d, int i, uint v) { d[i] = (byte)(v >> 24); d[i + 1] = (byte)(v >> 16); d[i + 2] = (byte)(v >> 8); d[i + 3] = (byte)v; }
        }

        // true when it was one of the ciphered ones (it's now a plain version 10)
        public static bool Plain(byte[] d)
        {
            if (d.Length < 244 || d[0] != 'I' || d[1] != 'D' || d[2] != 'S' || d[3] != 'T')
                return false;
            Func<int, int> at = i => BitConverter.ToInt32(d, i);
            int version = at(4);
            if (version != 20 && version != 21)
                return false;
            var ice = new Ice(version == 20 ? "32a621e0ab6bf42c93c6f196fb387568ba701386e0b371f4e39b07220cfe883a" : "227a196f7b867de08cc6f196fb387568887a788678866770d991073a1474fe22");
            int textures = at(180), texture = at(184), parts = at(204), part = at(208);
            for (int i = 0; i < textures; i++)
            {
                int t = texture + i * 80;
                ice.Decrypt(d, at(t + 76), at(t + 68) * at(t + 72) + 0x300);
            }
            for (int p = 0; p < parts; p++)
                for (int m = 0, models = at(part + p * 76 + 64), first = at(part + p * 76 + 72); m < models; m++)
                    ice.Decrypt(d, at(first + m * 112 + 88), at(first + m * 112 + 80) * 12);
            BitConverter.GetBytes(10).CopyTo(d, 4);
            return true;
        }
    }
}
