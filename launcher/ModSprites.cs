using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;

namespace CsnzLauncher
{
    // The pictures of a mod's ammunition as the game's HUD wants them: a Half-Life sprite, drawn as light (black is see-through), 24x24
    // like every ammunition's. botassist (custom_guns_ammo.inl) puts them in the weapon's place of the HUD.
    public static partial class Mods
    {
        const int IconSide = 24, SpriteSide = 32; // (the engine takes sides that are powers of two)

        static void AmmoIcons(List<ItemInfo> items, Dictionary<string, Item> files, Logger log)
        {
            foreach (var i in items)
                for (int k = 0; k < 2; k++)
                {
                    if (i.AmmoIcons[k] == null)
                        continue;
                    using (var from = PaintPicture(i.AmmoIcons[k]))
                    {
                        if (from == null)
                        {
                            log("Mod " + i.Mod.Name + ": the picture " + Path.GetFileName(i.AmmoIcons[k]) + " can't be read.");
                            continue;
                        }
                        var name = "sprites/csnzmods/a" + (k + 1) + "_" + i.Id + ".spr";
                        files[name] = new Item { Name = name, Bytes = Sprite(from) };
                    }
                }
        }

        internal static byte[] Sprite(Bitmap from)
        {
            var px = new byte[SpriteSide * SpriteSide * 4];
            using (var b = new Bitmap(SpriteSide, SpriteSide, PixelFormat.Format32bppArgb))
            {
                using (var g = Graphics.FromImage(b))
                {
                    g.Clear(Color.Black);
                    g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                    float k = Math.Min((float)IconSide / from.Width, (float)IconSide / from.Height);
                    g.DrawImage(from, (IconSide - from.Width * k) / 2, (IconSide - from.Height * k) / 2, from.Width * k, from.Height * k);
                }
                var d = b.LockBits(new Rectangle(0, 0, SpriteSide, SpriteSide), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
                for (int y = 0; y < SpriteSide; y++)
                    System.Runtime.InteropServices.Marshal.Copy(d.Scan0 + y * d.Stride, px, y * SpriteSide * 4, SpriteSide * 4);
                b.UnlockBits(d);
            }
            // 256 colours: the exact ones when they fit, else the near ones together
            var of = new int[SpriteSide * SpriteSide];
            List<int> colors = null;
            for (int bits = 8; bits > 1; bits--)
            {
                int mask = 0xff << (8 - bits) & 0xff, half = bits == 8 ? 0 : 1 << (7 - bits);
                int Near(byte v) => v < half ? 0 : Math.Min(255, (v & mask) + half);
                for (int p = 0; p < of.Length; p++)
                    of[p] = Near(px[4 * p + 2]) << 16 | Near(px[4 * p + 1]) << 8 | Near(px[4 * p]);
                colors = of.Distinct().ToList();
                if (colors.Count <= 256)
                    break;
            }
            var at = colors.Select((c, n) => (c, n)).ToDictionary(c => c.c, c => c.n);
            using (var m = new MemoryStream())
            using (var w = new BinaryWriter(m))
            {
                w.Write(new[] { (byte)'I', (byte)'D', (byte)'S', (byte)'P' });
                w.Write(2); w.Write(2); w.Write(1); // version, faces the screen, drawn as light
                w.Write((float)Math.Sqrt(2) * SpriteSide / 2);
                w.Write(SpriteSide); w.Write(SpriteSide); w.Write(1); w.Write(0f); w.Write(1);
                w.Write((short)256);
                for (int c = 0; c < 256; c++)
                {
                    int rgb = c < colors.Count ? colors[c] : 0;
                    w.Write((byte)(rgb >> 16)); w.Write((byte)(rgb >> 8)); w.Write((byte)rgb);
                }
                w.Write(0); w.Write(-SpriteSide / 2); w.Write(SpriteSide / 2); w.Write(SpriteSide); w.Write(SpriteSide);
                foreach (int c in of)
                    w.Write((byte)at[c]);
                return m.ToArray();
            }
        }
    }
}
