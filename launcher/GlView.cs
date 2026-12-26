// A window's worth of OpenGL, only what the oldest one has (1.1), so it draws on any PC: Windows brings its own when there's no
// graphics driver. For the 3D view of the mod editor (ModView.cs). Models are given in the game's axes: x ahead, y left, z up.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace CsnzLauncher
{
    // what there is to see. Draw calls it with everything ready
    sealed class GlScene
    {
        public double Fov = 60;                                  // up and down, degrees
        public double[] Eye = { 100, 0, 0 }, Look = { 0, 0, 0 }; // where from, and at what
        public double Flat;                                      // over 0: without perspective, and so tall is what's seen
        public bool Mirror;                                      // left and right changed over (the weapons in one's own hands)
        public double Roll, ShiftX, ShiftY;                      // leaning (degrees), and moved over the picture (1: half of it)
        public double Light = 1;                                 // brighter or darker, only what's drawn and not what's behind
        public Color? Clear;                                     // what's behind, when it isn't the window's own colour
        public StudioModel.Texture Back;                         // a picture behind
        public readonly List<(StudioModel Model, float[][] World, float Alpha)> Models = new List<(StudioModel, float[][], float)>();
        public readonly List<(double[] From, double[] To, Color Color, float Width)> Lines = new List<(double[], double[], Color, float)>();

        // the axes of what's seen: ahead, to the right and up
        public (double[] Ahead, double[] Right, double[] Up) Axes()
        {
            double[] ahead = GlView.Unit(GlView.Less(Look, Eye)), right = GlView.Unit(GlView.Cross(ahead, new double[] { 0, 0, 1 })), up = GlView.Cross(right, ahead);
            if (Roll != 0)
            {
                double c = Math.Cos(Roll * Math.PI / 180), n = Math.Sin(Roll * Math.PI / 180);
                var side = right;
                right = GlView.More(new[] { right[0] * c, right[1] * c, right[2] * c }, up, n);
                up = GlView.More(new[] { up[0] * c, up[1] * c, up[2] * c }, side, -n);
            }
            return (ahead, right, up);
        }

        // a line through a point of the window, of w x h: where it starts, and its way (from the eye, unless there's no perspective)
        public double[] From(double x, double y, double w, double h)
        {
            if (Flat <= 0)
                return Eye;
            var (_, right, up) = Axes();
            return GlView.More(GlView.More(Eye, right, (2 * x / w - 1 - ShiftX) * w / h * Flat / 2 * (Mirror ? -1 : 1)), up, (1 - 2 * y / h - ShiftY) * Flat / 2);
        }
        public double[] Way(double x, double y, double w, double h)
        {
            var (ahead, right, up) = Axes();
            if (Flat > 0)
                return ahead;
            double f = 1 / Math.Tan(Fov * Math.PI / 360);
            return GlView.More(GlView.More(ahead, right, (2 * x / w - 1 - ShiftX) * w / h / f * (Mirror ? -1 : 1)), up, (1 - 2 * y / h - ShiftY) / f);
        }
    }

    sealed class GlView : Control
    {
        IntPtr dc, gl;
        public bool Failed { get; private set; } // there's no OpenGL at all here
        readonly HashSet<StudioModel> known = new HashSet<StudioModel>();
        public GlScene Scene = new GlScene();

        public GlView()
        {
            SetStyle(ControlStyles.Opaque | ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.Selectable | ControlStyles.ResizeRedraw, true);
            SetStyle(ControlStyles.OptimizedDoubleBuffer, false);
        }

        protected override CreateParams CreateParams
        {
            get
            {
                var p = base.CreateParams;
                p.ClassStyle |= 0x20; // CS_OWNDC
                p.Style |= 0x06000000; // WS_CLIPCHILDREN | WS_CLIPSIBLINGS
                return p;
            }
        }

        protected override void OnHandleCreated(EventArgs e)
        {
            base.OnHandleCreated(e);
            dc = GetDC(Handle);
            gl = Context(dc, 0x25); // DRAW_TO_WINDOW | SUPPORT_OPENGL | DOUBLEBUFFER
            Failed = gl == IntPtr.Zero;
        }

        protected override void OnHandleDestroyed(EventArgs e)
        {
            if (gl != IntPtr.Zero)
            {
                wglMakeCurrent(IntPtr.Zero, IntPtr.Zero);
                wglDeleteContext(gl);
                gl = IntPtr.Zero;
            }
            known.Clear();
            if (dc != IntPtr.Zero)
                ReleaseDC(Handle, dc);
            dc = IntPtr.Zero;
            base.OnHandleDestroyed(e);
        }

        static IntPtr Context(IntPtr dc, int flags)
        {
            var f = new PixelFormat { Size = 40, Version = 1, Flags = flags, ColorBits = 32, DepthBits = 24 };
            int n = ChoosePixelFormat(dc, ref f);
            return n != 0 && SetPixelFormat(dc, n, ref f) ? wglCreateContext(dc) : IntPtr.Zero;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            if (gl == IntPtr.Zero || !wglMakeCurrent(dc, gl))
            {
                e.Graphics.Clear(Theme.Field);
                return;
            }
            Draw(Scene, Math.Max(1, Width), Math.Max(1, Height), known);
            SwapBuffers(dc);
        }

        // the same into a picture, without a window
        public static Bitmap Picture(GlScene scene, int w, int h)
        {
            var info = new BitmapInfo { Size = 40, W = w, H = h, Planes = 1, Bits = 32 };
            IntPtr dc = CreateCompatibleDC(IntPtr.Zero), dib = CreateDIBSection(dc, ref info, 0, out var bits, IntPtr.Zero, 0), old = SelectObject(dc, dib), gl = IntPtr.Zero;
            uint behind = scene.Back?.Id ?? 0; // (a window's, that goes on having it)
            if (scene.Back != null)
                scene.Back.Id = 0;
            try
            {
                gl = Context(dc, 0x28); // DRAW_TO_BITMAP | SUPPORT_OPENGL
                if (gl == IntPtr.Zero || !wglMakeCurrent(dc, gl))
                    throw new Exception("no OpenGL");
                var used = new HashSet<StudioModel>();
                Draw(scene, w, h, used);
                glFinish();
                foreach (var m in used)
                    foreach (var t in m.Textures)
                        t.Id = 0; // (they go with it)
                using (var b = new Bitmap(w, h, w * 4, PixelFormat32, bits))
                {
                    var r = new Bitmap(b);
                    r.RotateFlip(RotateFlipType.RotateNoneFlipY);
                    return r;
                }
            }
            finally
            {
                if (scene.Back != null)
                    scene.Back.Id = behind;
                wglMakeCurrent(IntPtr.Zero, IntPtr.Zero);
                if (gl != IntPtr.Zero)
                    wglDeleteContext(gl);
                SelectObject(dc, old);
                DeleteObject(dib);
                DeleteDC(dc);
            }
        }
        const System.Drawing.Imaging.PixelFormat PixelFormat32 = System.Drawing.Imaging.PixelFormat.Format32bppRgb;

        static void Draw(GlScene s, int w, int h, HashSet<StudioModel> known)
        {
            glViewport(0, 0, w, h);
            if (s.Clear is Color clear)
                glClearColor(clear.R / 255f, clear.G / 255f, clear.B / 255f, 1);
            else
                glClearColor(Theme.Field.R / 255f + 0.05f, Theme.Field.G / 255f + 0.06f, Theme.Field.B / 255f + 0.06f, 1);
            glClear(0x4100);
            if (s.Back != null)
                Behind(s.Back);
            glEnable(0x0B71);  // DEPTH_TEST
            glDepthMask(1);
            glDisable(0x0B44); // CULL_FACE: a costume may be seen from behind
            glMatrixMode(0x1701);
            const double Near = 1, Far = 4000;
            double f = s.Flat > 0 ? 2 / s.Flat : 1 / Math.Tan(s.Fov * Math.PI / 360);
            if (s.Flat > 0)
                glLoadMatrixd(new[] { (s.Mirror ? -1 : 1) * f * h / w, 0, 0, 0, 0, f, 0, 0, 0, 0, 2 / (Near - Far), 0, s.ShiftX, s.ShiftY, (Far + Near) / (Near - Far), 1 });
            else
                glLoadMatrixd(new[] { (s.Mirror ? -1 : 1) * f * h / w, 0, 0, 0, 0, f, 0, 0, -s.ShiftX, -s.ShiftY, (Far + Near) / (Near - Far), -1, 0, 0, 2 * Far * Near / (Near - Far), 0 });
            glMatrixMode(0x1700);
            var (ahead, right, up) = s.Axes();
            glLoadMatrixd(new[]
            {
                right[0], up[0], -ahead[0], 0, right[1], up[1], -ahead[1], 0, right[2], up[2], -ahead[2], 0, -Dot(right, s.Eye), -Dot(up, s.Eye), Dot(ahead, s.Eye), 1,
            });

            glDisable(0x0DE1); // TEXTURE_2D
            glDisable(0x0B50); // LIGHTING
            glDisable(0x0BE2); // BLEND
            foreach (var l in s.Lines)
            {
                glLineWidth(l.Width);
                glColor4f(l.Color.R / 255f, l.Color.G / 255f, l.Color.B / 255f, 1);
                glBegin(1);
                glVertex3d(l.From[0], l.From[1], l.From[2]);
                glVertex3d(l.To[0], l.To[1], l.To[2]);
                glEnd();
            }

            glEnable(0x0DE1);
            glEnableClientState(0x8074); // VERTEX, COLOR, TEXTURE_COORD
            glEnableClientState(0x8076);
            glEnableClientState(0x8078);
            var later = new List<(StudioModel.Texture, float[], float[])>();
            foreach (var (model, world, alpha) in s.Models)
            {
                if (known.Add(model))
                    foreach (var t in model.Textures)
                        Upload(t);
                foreach (var (t, d) in model.Triangles(world))
                {
                    if (t.Id == 0)
                        Upload(t);
                    // lit from above and from the eye's side
                    var colors = new float[d.Length / 2];
                    for (int i = 0, c = 0; i < d.Length; i += 8, c += 4)
                    {
                        float nx = d[i + 3], ny = d[i + 4], nz = d[i + 5];
                        double n = Math.Sqrt(nx * nx + ny * ny + nz * nz), light = 1;
                        if (n > 1e-6 && !t.Additive)
                            light = 0.55 + 0.25 * Math.Max(0, nz / n) + 0.4 * Math.Abs((nx * ahead[0] + ny * ahead[1] + nz * ahead[2]) / n);
                        colors[c] = colors[c + 1] = colors[c + 2] = (float)Math.Min(1, light);
                        colors[c + 3] = alpha;
                        if (t.Chrome && n > 1e-6) // shiny: its picture goes by where one looks from
                        {
                            d[i + 6] = (float)(0.5 + 0.5 * (nx * right[0] + ny * right[1] + nz * right[2]) / n);
                            d[i + 7] = (float)(0.5 - 0.5 * (nx * up[0] + ny * up[1] + nz * up[2]) / n);
                        }
                    }
                    if (t.Additive || alpha < 1)
                        later.Add((t, d, colors));
                    else
                        Triangles(t, d, colors);
                }
            }
            glEnable(0x0BE2);
            glDepthMask(0);
            foreach (var (t, d, colors) in later)
            {
                glBlendFunc(t.Additive ? 1u : 0x302u, t.Additive ? 1u : 0x303u);
                Triangles(t, d, colors);
            }
            glDepthMask(1);
            glDisable(0x0BE2);
            glDisableClientState(0x8074);
            glDisableClientState(0x8076);
            glDisableClientState(0x8078);
            if (s.Light != 1)
                Lit(s.Light);
        }

        // the whole view, at one depth
        static void Sheet(double depth)
        {
            glMatrixMode(0x1701);
            glLoadIdentity();
            glMatrixMode(0x1700);
            glLoadIdentity();
            glBegin(7);
            foreach (var (x, y) in new[] { (-1, -1), (1, -1), (1, 1), (-1, 1) })
            {
                glTexCoord2d((x + 1) / 2.0, (1 - y) / 2.0);
                glVertex3d(x, y, depth);
            }
            glEnd();
        }

        static void Behind(StudioModel.Texture t)
        {
            if (t.Id == 0)
                Upload(t);
            glDisable(0x0B71);
            glDisable(0x0B44);
            glEnable(0x0DE1);
            glBindTexture(0x0DE1, t.Id);
            glColor4f(1, 1, 1, 1);
            Sheet(0);
        }

        // what's drawn, so many times as bright: a sheet at the back that only shows where there's something before it
        static void Lit(double times)
        {
            glDisable(0x0DE1);
            glEnable(0x0BE2);
            glDepthMask(0);
            glDepthFunc(0x204); // GREATER
            for (int i = 0; i < 3 && times != 1; i++)
            {
                float k = (float)(times < 1 ? Math.Max(0, times) : Math.Min(1, times - 1));
                glBlendFunc(times < 1 ? 0u : 0x306u, times < 1 ? 0x300u : 1u); // (by what's there)
                glColor4f(k, k, k, 1);
                Sheet(0.9999);
                times = times < 1 ? 1 : times / (1 + k);
                if (times < 1.001)
                    break;
            }
            glDepthFunc(0x201);
            glDepthMask(1);
            glDisable(0x0BE2);
        }

        static void Triangles(StudioModel.Texture t, float[] d, float[] colors)
        {
            glBindTexture(0x0DE1, t.Id);
            if (t.Masked)
            {
                glEnable(0x0BC0); // ALPHA_TEST
                glAlphaFunc(0x204, 0.5f);
            }
            GCHandle a = GCHandle.Alloc(d, GCHandleType.Pinned), c = GCHandle.Alloc(colors, GCHandleType.Pinned);
            try
            {
                glVertexPointer(3, 0x1406, 32, a.AddrOfPinnedObject());
                glTexCoordPointer(2, 0x1406, 32, a.AddrOfPinnedObject() + 24);
                glColorPointer(4, 0x1406, 0, c.AddrOfPinnedObject());
                glDrawArrays(4, 0, d.Length / 8);
            }
            finally
            {
                a.Free();
                c.Free();
            }
            if (t.Masked)
                glDisable(0x0BC0);
        }

        static void Upload(StudioModel.Texture t)
        {
            // the oldest OpenGL only takes sizes that are powers of two
            int w = 1, h = 1;
            while (w < t.W && w < 1024) w *= 2;
            while (h < t.H && h < 1024) h *= 2;
            var d = t.Rgba;
            if (w != t.W || h != t.H)
            {
                d = new byte[w * h * 4];
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++)
                        Buffer.BlockCopy(t.Rgba, 4 * (y * t.H / h * t.W + x * t.W / w), d, 4 * (y * w + x), 4);
            }
            var id = new uint[1];
            glGenTextures(1, id);
            t.Id = id[0];
            glBindTexture(0x0DE1, t.Id);
            glTexParameteri(0x0DE1, 0x2801, 0x2601); // LINEAR
            glTexParameteri(0x0DE1, 0x2800, 0x2601);
            glPixelStorei(0x0CF5, 1);
            glTexImage2D(0x0DE1, 0, 0x1908, w, h, 0, 0x1908, 0x1401, d);
        }

        public void Forget(StudioModel.Texture t)
        {
            if (t == null || t.Id == 0)
                return;
            if (gl != IntPtr.Zero && wglMakeCurrent(dc, gl))
                glDeleteTextures(1, new[] { t.Id });
            t.Id = 0;
        }

        // a model that isn't going to be seen again: its pictures out of the graphics card
        public void Forget(StudioModel m)
        {
            if (m == null || !known.Remove(m) || gl == IntPtr.Zero || !wglMakeCurrent(dc, gl))
                return;
            foreach (var t in m.Textures)
                if (t.Id != 0)
                {
                    glDeleteTextures(1, new[] { t.Id });
                    t.Id = 0;
                }
        }

        public static double[] Less(double[] a, double[] b) => new[] { a[0] - b[0], a[1] - b[1], a[2] - b[2] };
        public static double[] More(double[] a, double[] b, double k = 1) => new[] { a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k };
        public static double Dot(double[] a, double[] b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        public static double[] Cross(double[] a, double[] b) => new[] { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
        public static double[] Unit(double[] a) { double n = Math.Sqrt(Dot(a, a)); return n < 1e-9 ? new double[] { 1, 0, 0 } : new[] { a[0] / n, a[1] / n, a[2] / n }; }

        // ---- Windows
        [StructLayout(LayoutKind.Sequential)]
        struct PixelFormat
        {
            public short Size, Version;
            public int Flags;
            public byte PixelType, ColorBits, R, Rs, G, Gs, B, Bs, A, As, Accum, Ar, Ag, Ab, Aa, DepthBits, StencilBits, Aux, Layer, Reserved;
            public int LayerMask, VisibleMask, DamageMask;
        }
        [StructLayout(LayoutKind.Sequential)]
        struct BitmapInfo { public int Size, W, H; public short Planes, Bits; public int Compression, Image, Xp, Yp, Used, Important, Colors; }
        [DllImport("user32.dll")] static extern IntPtr GetDC(IntPtr w);
        [DllImport("user32.dll")] static extern int ReleaseDC(IntPtr w, IntPtr dc);
        [DllImport("gdi32.dll")] static extern int ChoosePixelFormat(IntPtr dc, ref PixelFormat f);
        [DllImport("gdi32.dll")] static extern bool SetPixelFormat(IntPtr dc, int n, ref PixelFormat f);
        [DllImport("gdi32.dll")] static extern bool SwapBuffers(IntPtr dc);
        [DllImport("gdi32.dll")] static extern IntPtr CreateCompatibleDC(IntPtr dc);
        [DllImport("gdi32.dll")] static extern IntPtr CreateDIBSection(IntPtr dc, ref BitmapInfo i, uint use, out IntPtr bits, IntPtr section, uint offset);
        [DllImport("gdi32.dll")] static extern IntPtr SelectObject(IntPtr dc, IntPtr o);
        [DllImport("gdi32.dll")] static extern bool DeleteObject(IntPtr o);
        [DllImport("gdi32.dll")] static extern bool DeleteDC(IntPtr dc);
        const string Gl = "opengl32.dll";
        [DllImport(Gl)] static extern IntPtr wglCreateContext(IntPtr dc);
        [DllImport(Gl)] static extern bool wglDeleteContext(IntPtr gl);
        [DllImport(Gl)] static extern bool wglMakeCurrent(IntPtr dc, IntPtr gl);
        [DllImport(Gl)] static extern void glViewport(int x, int y, int w, int h);
        [DllImport(Gl)] static extern void glClearColor(float r, float g, float b, float a);
        [DllImport(Gl)] static extern void glClear(uint what);
        [DllImport(Gl)] static extern void glEnable(uint what);
        [DllImport(Gl)] static extern void glDisable(uint what);
        [DllImport(Gl)] static extern void glDepthMask(byte on);
        [DllImport(Gl)] static extern void glMatrixMode(uint mode);
        [DllImport(Gl)] static extern void glLoadMatrixd(double[] m);
        [DllImport(Gl)] static extern void glLoadIdentity();
        [DllImport(Gl)] static extern void glTexCoord2d(double s, double t);
        [DllImport(Gl)] static extern void glDepthFunc(uint f);
        [DllImport(Gl)] static extern void glLineWidth(float w);
        [DllImport(Gl)] static extern void glColor4f(float r, float g, float b, float a);
        [DllImport(Gl)] static extern void glBegin(uint what);
        [DllImport(Gl)] static extern void glEnd();
        [DllImport(Gl)] static extern void glVertex3d(double x, double y, double z);
        [DllImport(Gl)] static extern void glEnableClientState(uint what);
        [DllImport(Gl)] static extern void glDisableClientState(uint what);
        [DllImport(Gl)] static extern void glVertexPointer(int n, uint type, int stride, IntPtr p);
        [DllImport(Gl)] static extern void glTexCoordPointer(int n, uint type, int stride, IntPtr p);
        [DllImport(Gl)] static extern void glColorPointer(int n, uint type, int stride, IntPtr p);
        [DllImport(Gl)] static extern void glDrawArrays(uint what, int first, int n);
        [DllImport(Gl)] static extern void glBlendFunc(uint a, uint b);
        [DllImport(Gl)] static extern void glAlphaFunc(uint f, float v);
        [DllImport(Gl)] static extern void glGenTextures(int n, uint[] ids);
        [DllImport(Gl)] static extern void glDeleteTextures(int n, uint[] ids);
        [DllImport(Gl)] static extern void glBindTexture(uint what, uint id);
        [DllImport(Gl)] static extern void glTexParameteri(uint what, uint name, int v);
        [DllImport(Gl)] static extern void glPixelStorei(uint name, int v);
        [DllImport(Gl)] static extern void glTexImage2D(uint what, int level, int inside, int w, int h, int border, uint format, uint type, byte[] d);
        [DllImport(Gl)] static extern void glFinish();
    }
}
