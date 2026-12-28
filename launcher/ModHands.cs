using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.Linq;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ the hands of a mod's character ("handTexture" in mod.json)
    // The game's first-person models share a few pictures of hands (models/texture/#512512cso_highq_hand__long_512.bmp and others),
    // the same gloves and skin laid out in three ways for a man and two for a woman. A mod gives one, laid out as the long ones, and
    // the other layouts are made here from it: each piece of the glove is the same shape everywhere, only moved, turned and
    // stretched. botassist's mod_hands.inl shows them in the hands of whoever wears the character.
    // The tables: where a point of the piece is in the long picture (u, v from 0 to 1: a b c, d e f), and the piece's outline (0-512).
    // Worked out by comparing the hands' meshes of 30 of the game's weapons, bone by bone (otro/tools/hands_table.py).
    public static partial class Mods
    {
        const string ManHands = "models/texture/#512512cso_highq_hand__long_512.bmp", WomanHands = "models/texture/#512512cso_girl_hand_long.bmp";
        internal static string HandsOf(bool woman) => woman ? WomanHands : ManHands;
        static readonly string[] ShortMan = // #512512cso_highq_hand_512, #508505cso_highq_hand_512
        {
            "0.8257 -0.0014 0.0066 -0.0004 0.8027 0.186|261 203 286 203 286 312 267 427 260 492 111 496 92 501 86 505 65 501 33 505 35 446 13 314 2 205 30 205 32 208 104 208 106 206",
            "0.8903 -0.1584 0.0219 0.1549 0.8913 0.0863|328 60 366 72 392 72 421 64 486 67 493 100 509 113 492 187 473 194 443 212 443 214 385 227 365 235 320 239 317 220 305 195 337 188 296 188 298 178 297 144 330 144 302 138 291 133 297 121 298 95 300 93 340 102 309 90 310 85 318 77 324 62",
            "0.9605 -0.0757 0.113 0.0767 0.9659 -0.0308|320 315 365 328 435 328 468 331 484 336 482 368 493 439 496 450 506 468 506 471 495 480 484 501 472 495 427 488 408 492 394 498 387 504 373 495 356 496 322 506 317 504 301 475 298 465 351 441 284 454 278 439 276 412 340 404 337 402 291 398 296 362 350 367 311 352 311 339",
            "1.0457 -0.0019 0.8633 -0.009 1.0009 0.0084|2 2 25 5 45 5 57 2 52 148 47 162 31 169 16 166 8 155",
            "0.9563 0.0008 0.7707 0.0092 0.9992 0.3488|68 1 107 4 102 127 95 143 91 144 72 142 63 131 61 84 63 9 60 3",
            "0.9982 -0.0106 0.3715 0.0128 0.9868 0.002|188 1 244 5 226 57 207 77 203 75 198 66 181 78 159 66 143 70 129 50 122 20 115 4 147 2 176 4",
            "0.9353 0.0016 -0.5538 0.0008 0.9522 -0.403|323 243 407 243 409 244 409 251 411 244 490 246 486 272 488 277 488 306 400 305 309 309 313 279 317 275 316 244",
            "1.0212 -0.0065 0.0498 0.0061 1.0049 -0.2095|245 110 257 112 267 138 292 182 280 189 262 191 236 199 213 196 197 190 197 188 187 183 187 179 198 146 201 120 213 123 223 114 239 117",
            "-0.1533 -0.9927 0.6926 1.0018 -0.1425 -0.0112|354 0 507 3 503 23 503 29 507 29 507 55 462 54 351 58 354 32 357 31",
            "0.0183 0.9712 0.5949 0.9899 0.0041 -0.0465|110 63 165 83 189 87 189 129 167 134 135 133 119 138 117 95",
            "0.6287 -0.5245 0.3405 0.5218 0.6296 -0.1191|296 2 323 13 350 38 340 45 317 25 301 16 284 18 272 37 264 68 273 93 273 96 264 103 249 71 255 31 275 6",
            "0.6314 -0.5239 0.3374 0.518 0.6329 -0.1175|309 27 315 27 341 50 333 56 313 39 292 42 285 50 281 60 281 76 285 89 273 88 269 74 269 63 275 44 288 30",
            "0.9751 -0.0184 0.1508 0.0121 0.9636 0.4599|200 79 245 80 244 82 249 91 246 105 204 110",
            "0.6401 -0.0035 0.6487 0.0187 0.672 0.3742|127 146 180 146 180 198 127 198",
            "0.0034 -0.7749 0.7798 0.7646 0.0078 0.1062|61 153 114 154 114 199 60 199;73 164 72 188 103 188 103 164",
            "0.7539 -0.0131 -0.3137 0.0236 0.7581 -0.3147|463 204 507 204 507 242 463 242;473 213 472 233 498 233 498 213",
            "0.7907 -0.0347 0.3505 -0.0148 0.8708 -0.2138|32 174 45 180 45 196 34 202 20 196 20 180",
        };
        static readonly string[] OldMan = // #256256hand, #256252hand
        {
            "0.7948 -0.0013 0.018 0.0028 0.8067 0.179|238 203 285 203 285 312 264 440 260 493 188 493 167 496 111 495 85 503 57 501 31 505 33 441 13 314 1 205 30 209 103 209 147 205 229 205",
            "0.82 -0.1164 0.0809 0.1084 0.8832 0.1315|323 55 369 70 421 65 485 71 492 105 507 122 484 197 469 200 427 222 367 231 349 239 302 240 302 221 290 193 327 188 282 185 286 160 284 140 319 142 280 132 275 130 274 127 284 102 285 86 330 99 301 84 302 79 313 69 318 58",
            "-0.0066 -0.7771 1.3522 0.7748 0.0041 0.198|470 232 474 233 482 246 509 260 500 277 497 294 487 321 491 351 496 366 505 377 492 402 501 454 500 460 487 464 464 477 450 480 433 429 428 421 437 494 435 497 423 502 392 504 386 502 380 425 371 484 328 476 334 417 316 457 302 456 273 445 292 389 293 308 303 262 309 248 327 252 392 249 441 244",
            "1.0737 0.0041 0.866 0.0747 1.0688 -0.0019|0 2 38 6 58 2 52 158 47 173 30 180 15 179 6 165",
            "0.9217 -0.008 0.3445 0.0529 0.8389 -0.0102|172 1 184 3 222 1 241 4 272 2 284 5 284 8 273 26 261 62 243 82 237 86 226 75 207 88 186 75 167 78 151 56 143 21 136 4",
            "0.7563 -0.0048 0.7933 0.2007 0.9646 0.3251|74 2 101 2 116 6 114 12 114 84 111 139 110 145 100 155 86 156 77 153 68 144 66 93 68 11 66 4",
            "-0.1592 -1.0015 0.7069 0.9138 -0.1418 0.0586|349 1 505 3 499 25 499 31 503 31 503 56 347 60 351 33 353 33",
            "1.3938 -0.0213 -0.1324 0.0395 1.2534 -0.3506|75 157 115 159 119 174 121 159 173 161 174 202 173 204 112 202 49 206 51 184 54 182 55 161",
            "0.0121 -0.8963 0.7614 0.9047 -0.1296 -0.2756|256 81 265 93 266 112 274 139 317 147 299 177 271 199 257 188 242 186 221 178 195 175 195 160 188 151 190 136 184 129 185 117 218 104",
            "-1.0319 -0.1031 1.1319 0.014 -0.7482 0.4182|129 77 172 82 174 108 187 165 156 152 129 147 114 147 120 125 122 100",
            "0.9353 0.3922 0.0114 -0.2867 0.7882 0.7689|287 17 322 25 325 36 320 45 285 43",
        };
        static readonly string[] ShortWoman = // #512512cso_girl_hand, #508506cso_girl_hand
        {
            "0.861 0.0059 -0.0025 0.0057 0.909 0.0916|262 203 286 203 286 312 266 434 260 492 111 496 91 501 86 505 65 501 33 505 35 447 14 314 2 205 25 205 32 206 32 208 104 208 138 205",
            "0.9045 0.003 0.0842 -0.0021 0.9097 0.0879|320 315 365 328 435 328 468 331 484 336 482 368 493 439 496 450 506 468 506 471 495 480 484 501 472 495 427 488 408 492 394 498 387 504 375 496 369 495 356 496 315 507 300 476 297 462 348 442 280 454 276 430 271 422 270 412 340 404 337 402 291 398 296 362 350 367 311 352 311 339",
            "0.8499 -0.0001 0.4941 0.0172 0.8716 0.4223|2 2 25 5 45 5 57 2 52 155 46 177 31 183 15 179 6 156 6 78",
            "0.9079 0.0018 0.0836 0.0003 0.9096 0.0867|328 60 366 72 392 72 421 64 486 67 493 100 509 113 492 187 473 194 443 212 443 214 385 227 365 235 320 239 317 220 305 195 337 188 296 188 298 178 297 144 330 144 290 133 299 120 301 103 297 96 343 103 309 86",
            "0.8448 0.0547 0.2994 -0.0062 0.8438 0.0151|188 1 244 5 226 57 207 77 203 75 198 67 180 80 159 66 143 70 129 50 122 20 115 4 147 2 176 4",
            "0.863 0.0015 0.3936 0.0042 0.8623 0.1538|68 1 107 4 102 127 95 143 91 144 72 142 63 131 61 84 63 9 60 3",
            "0.9382 -0.002 0.0602 -0.0029 0.9334 0.0756|331 243 407 243 409 244 409 251 411 244 490 246 486 273 488 276 489 304 487 307 400 305 309 309 308 304 313 278 317 275 316 244",
            "0.9125 -0.0043 0.0799 -0.0034 0.9507 0.0859|354 0 507 3 503 23 503 29 507 29 507 55 462 54 351 58 354 32 358 31",
            "0.7727 0.0008 0.1751 0.0003 0.7776 0.6904|245 110 257 112 271 145 293 182 280 189 262 191 236 199 213 196 197 190 197 188 187 183 187 179 198 146 201 120 213 123 223 114 239 117",
            "0.8577 0.0068 0.1642 0.0067 0.8631 -0.1014|110 63 165 83 189 87 189 129 167 134 135 133 119 138 117 95",
            "0.7289 -0.4938 -0.2696 0.51 0.7351 -0.2794|296 2 323 13 350 38 340 45 317 25 301 16 284 18 272 37 264 68 273 93 273 96 264 103 249 71 255 31 275 6",
            "0.699 0.0083 0.8229 0.006 0.6574 0.2562|61 153 114 154 114 199 60 199;73 164 72 188 103 188 103 164",
            "0.7524 -0.0301 0.063 0.0011 0.8793 -0.2196|127 146 180 146 180 198 127 198",
            "0.8759 -0.049 0.1359 0.0068 0.8747 0.0963|463 204 507 204 507 242 463 242;473 213 472 233 498 233 498 213",
            "0.9226 -0.0166 0.3893 -0.011 0.9142 -0.1145|200 79 245 80 244 82 250 91 246 105 204 110",
            "0.7288 -0.4973 -0.2686 0.5125 0.7272 -0.2802|309 27 315 27 341 50 333 56 313 39 292 42 285 48 281 60 281 76 285 89 273 88 269 74 269 63 276 41 288 30",
            "0.6072 0.0042 0.1826 0.075 0.7132 0.0642|284 475 298 481 298 497 286 503 273 497 273 481",
        };

        // one layout out of the long one
        static Bitmap OtherHands(Bitmap from, string[] pieces)
        {
            float[] Numbers(string s) => s.Split(' ').Select(x => float.Parse(x, CultureInfo.InvariantCulture)).ToArray();
            var to = new Bitmap(512, 512, PixelFormat.Format32bppArgb);
            using (var g = Graphics.FromImage(to))
            {
                g.Clear(Color.Transparent);
                g.InterpolationMode = InterpolationMode.HighQualityBilinear;
                g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                foreach (var piece in pieces) // the big ones first
                {
                    var half = piece.Split('|');
                    var a = Numbers(half[0]);
                    using (var path = new GraphicsPath(FillMode.Alternate))
                    using (var brush = new TextureBrush(from, WrapMode.TileFlipXY))
                    using (var back = new Matrix(a[0], a[3], a[1], a[4], a[2] * 512, a[5] * 512))
                    {
                        foreach (var loop in half[1].Split(';'))
                        {
                            var p = Numbers(loop);
                            path.AddPolygon(Enumerable.Range(0, p.Length / 2).Select(i => new PointF(p[2 * i], p[2 * i + 1])).ToArray());
                        }
                        back.Invert();
                        brush.Transform = back;
                        using (var edge = new Pen(brush, 6) { LineJoin = LineJoin.Round }) // (past the outline: the texture is seen smoothed)
                            g.DrawPath(edge, path);
                        g.FillPath(brush, path);
                    }
                }
            }
            HandBake.Around(to); // (what's between the pieces has the colour next to it, or it's seen as black lines at the wrist)
            return to;
        }

        // the pictures of a character's hands, by the layout: csnzmods/hands/<its model>_<layout>.png
        public static Dictionary<string, byte[]> HandPictures(Bitmap picture, bool woman)
        {
            var all = new Dictionary<string, byte[]>();
            byte[] Png(Bitmap b) { using (var s = new MemoryStream()) { b.Save(s, ImageFormat.Png); return s.ToArray(); } }
            using (var full = new Bitmap(512, 512, PixelFormat.Format32bppArgb))
            {
                using (var g = Graphics.FromImage(full))
                using (var edge = new ImageAttributes())
                {
                    g.Clear(Color.Black);
                    edge.SetWrapMode(WrapMode.TileFlipXY);
                    g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                    g.DrawImage(picture, new Rectangle(0, 0, 512, 512), 0, 0, picture.Width, picture.Height, GraphicsUnit.Pixel, edge);
                }
                all[woman ? "wl" : "ml"] = Png(full);
                foreach (var other in woman ? new[] { ("ws", ShortWoman) } : new[] { ("ms", ShortMan), ("mo", OldMan) })
                    using (var b = OtherHands(full, other.Item2))
                        all[other.Item1] = Png(b);
            }
            return all;
        }

        internal static bool GameHands(string picture) => picture.Equals("none", StringComparison.OrdinalIgnoreCase) || picture.Equals("game", StringComparison.OrdinalIgnoreCase);
        internal static bool OwnHands(string hands) => hands.Equals("own", StringComparison.OrdinalIgnoreCase);

        // the game's hands, to put on the mods' weapons and to see where each point of their picture is. null: they couldn't be read
        static HandSwap.Donor GameHandsOf(string game, Logger log)
        {
            try
            {
                ModModelFiles.Fetch(game, null, new[] { HandSwap.From });
                var d = new HandSwap.Donor(ModModelFiles.Load(game, null, HandSwap.From) ?? throw new Exception(HandSwap.From + " isn't in the game"));
                return d.Rig != null && d.Pairs.Count == 2 ? d : throw new Exception(HandSwap.From + " isn't as expected");
            }
            catch (Exception e)
            {
                log("The game's hands couldn't be read (" + e.Message + "): the mods' weapons keep their own arms, and their characters the game's hands.");
                return null;
            }
        }

        // a mod's weapon with the hands of whoever carries it. null: it stays as it was
        static HandSwap Held(ItemInfo i, HandSwap.Donor hold, Func<string, byte[]> bytes, Logger log)
        {
            string why;
            try
            {
                var r = HandSwap.Make(new StudioModel(bytes(i.View), part => bytes(System.Text.RegularExpressions.Regex.Replace(i.View, @"\.mdl$", part + ".mdl", System.Text.RegularExpressions.RegexOptions.IgnoreCase))), hold);
                if (r.Model != null)
                    return r;
                why = r.Why;
            }
            catch (Exception e) { why = e.Message; }
            log("Mod " + i.Mod.Name + ": " + i.Id + " keeps the hands of its model: " + why + ".");
            return null;
        }

        // a character without a picture of its hands: made from its model (HandBake.cs). null: its arms can't be told apart
        internal static Bitmap MadeHands(string game, StudioModel who, HandSwap.Donor hold, bool woman)
        {
            ModModelFiles.Fetch(game, null, new[] { HandsOf(woman) });
            using (var s = new MemoryStream(ModModelFiles.Bytes(null, HandsOf(woman)) ?? throw new Exception("the game's hands couldn't be read")))
            using (var theirs = new Bitmap(s))
                return HandBake.Make(who, hold, woman, theirs);
        }

        static void Hands(string game, List<ItemInfo> items, Dictionary<string, Item> files, Logger log)
        {
            var who = items.Where(i => i.Kind == "character" && i.Player.Length > 0 && !i.OwnHands).ToList();
            var hold = who.Any(i => i.HandPicture == null) ? GameHandsOf(game, log) : null;
            byte[] Bytes(string name) => files.TryGetValue(name.ToLowerInvariant(), out var f) ? f.Bytes ?? File.ReadAllBytes(f.Source) : ModModelFiles.Bytes(null, name);
            if (hold != null)
                ModModelFiles.Fetch(game, null, who.Where(i => i.HandPicture == null && !files.ContainsKey(i.Player.ToLowerInvariant())).Select(i => i.Player));
            var all = new List<Item>();
            System.Threading.Tasks.Parallel.ForEach(who, new System.Threading.Tasks.ParallelOptions { MaxDegreeOfParallelism = Math.Max(1, Math.Min(6, Environment.ProcessorCount / 2)) }, i =>
            {
                var made = new Dictionary<string, byte[]>();
                string wrong = null;
                try
                {
                    Bitmap picture = null;
                    if (i.HandPicture != null)
                        picture = PaintPicture(i.HandPicture);
                    else if (hold != null && Bytes(i.Player) is byte[] b)
                    {
                        var m = new StudioModel(b, part => Bytes(System.Text.RegularExpressions.Regex.Replace(i.Player, @"\.mdl$", part + ".mdl", System.Text.RegularExpressions.RegexOptions.IgnoreCase)));
                        picture = MadeHands(game, ModModelFiles.Whole(game, null, m), hold, i.Woman);
                        if (picture == null)
                            wrong = "has the game's hands: the arms of its model can't be told apart";
                    }
                    if (picture != null)
                        using (picture)
                            made = HandPictures(picture, i.Woman);
                }
                catch (Exception e) { wrong = i.HandPicture != null ? "has the game's hands: their picture can't be read (" + e.Message + ")" : "has the game's hands (" + e.Message + ")"; }
                lock (all)
                {
                    if (wrong != null)
                        log("Mod " + i.Mod.Name + ": " + i.Id + " " + wrong + ".");
                    foreach (var kv in made)
                        all.Add(new Item { Name = "csnzmods/hands/" + Path.GetFileNameWithoutExtension(i.Player).ToLowerInvariant() + "_" + kv.Key + ".png", Bytes = kv.Value });
                }
            });
            foreach (var f in all)
                files[f.Name] = f;
        }

        // the ones made from a character's model, to retouch
        public static void SaveMadeHands(string game, Mod mod, string model, bool woman, string file)
        {
            ModModelFiles.Fetch(game, mod, new[] { model, HandSwap.From });
            var who = ModModelFiles.Load(game, mod, model) ?? throw new Exception(Lang.F("{0} isn't in the mod nor in the game.", model));
            using (var b = MadeHands(game, who, new HandSwap.Donor(ModModelFiles.Load(game, null, HandSwap.From)), woman) ?? throw new Exception(Lang.T("The arms of its model can't be told apart.")))
                b.Save(file, ImageFormat.Png);
        }

        // the game's own hands, to paint over
        public static bool SaveGameHands(string game, bool woman, string file)
        {
            var temp = Path.Combine(Path.GetTempPath(), "csnz_mods_" + Guid.NewGuid().ToString("N").Substring(0, 8));
            try
            {
                var name = woman ? WomanHands : ManHands;
                StudioSamples.Extract(game, temp, new[] { name });
                if (!File.Exists(Path.Combine(temp, name)))
                    return false;
                using (var b = new Bitmap(Path.Combine(temp, name)))
                using (var copy = new Bitmap(b))
                    copy.Save(file, ImageFormat.Png);
                return true;
            }
            finally { try { Directory.Delete(temp, true); } catch { } }
        }
    }
}
