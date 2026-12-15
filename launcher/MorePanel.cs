// More: a panel that slides in from the window's left edge over part of the launcher, instead of a long menu of small
// texts. Each option has a title in a large font and a line saying what it does, grouped under headings. It scrolls with
// the wheel; Esc, the close button, More again or a click outside it closes it.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;

namespace CsnzLauncher
{
    class MorePanel : Control, IMessageFilter
    {
        public class Entry
        {
            public string Heading;            // a heading row (no action)
            public Func<string> Title;
            public string Description;
            public Action Click;
            public Func<bool> Enabled;
            internal Rectangle Box;           // where it was drawn (content coordinates)
        }

        readonly List<Entry> entries = new List<Entry>();
        readonly Timer slide = new Timer { Interval = 15 };
        int scroll, contentHeight, hot = -1;
        bool opening;
        Rectangle closeBox;
        const int Pad = 22, TitleTop = 64;

        public bool IsOpen => Visible && opening;

        // (the preview: the end of the list; paints once first to know its height)
        public void ScrollToEnd()
        {
            using (var b = new Bitmap(Math.Max(1, Width), Math.Max(1, Height)))
                DrawToBitmap(b, new Rectangle(0, 0, Width, Height));
            scroll = Math.Max(0, contentHeight - (Height - TitleTop));
            Invalidate();
        }

        public MorePanel()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw |
                     ControlStyles.Selectable, true);
            BackColor = Theme.Panel;
            Visible = false;
            slide.Tick += (s, e) => Step();
        }

        public void Heading(string text) => entries.Add(new Entry { Heading = text });
        public void Add(string title, string description, Action click, Func<bool> enabled = null) =>
            entries.Add(new Entry { Title = () => title, Description = description, Click = click, Enabled = enabled });
        public void Add(Func<string> title, string description, Action click, Func<bool> enabled = null) =>
            entries.Add(new Entry { Title = title, Description = description, Click = click, Enabled = enabled });

        public void Toggle()
        {
            if (IsOpen)
                Close();
            else
                Open();
        }

        public void Open(bool instant = false)
        {
            opening = true;
            scroll = 0;
            hot = -1;
            Left = instant ? 0 : -Width;
            Visible = true;
            BringToFront();
            Focus();
            Application.AddMessageFilter(this);
            if (instant)
                Invalidate();
            else
                slide.Start();
        }

        public void Close()
        {
            if (!Visible)
                return;
            opening = false;
            Application.RemoveMessageFilter(this);
            slide.Start();
        }

        void Step()
        {
            int target = opening ? 0 : -Width;
            int d = target - Left;
            if (Math.Abs(d) <= 2)
            {
                Left = target;
                slide.Stop();
                if (!opening)
                    Visible = false;
                return;
            }
            Left += (int)Math.Round(d * 0.35);
        }

        // a click anywhere outside the panel closes it (the click still goes where it was meant)
        public bool PreFilterMessage(ref Message m)
        {
            const int WM_LBUTTONDOWN = 0x201, WM_RBUTTONDOWN = 0x204;
            if ((m.Msg == WM_LBUTTONDOWN || m.Msg == WM_RBUTTONDOWN) && IsOpen && !IsDisposed)
            {
                var p = PointToClient(Cursor.Position);
                if (!ClientRectangle.Contains(p) && FindForm()?.ContainsFocus == true)
                {
                    var c = Control.FromHandle(m.HWnd);
                    if (c != Owner)
                        Close();
                }
            }
            return false;
        }

        // the More button: its own click toggles, so the filter leaves it alone
        public Control Owner;

        protected override bool IsInputKey(Keys keyData) => keyData == Keys.Escape || base.IsInputKey(keyData);

        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Escape)
                Close();
            base.OnKeyDown(e);
        }

        protected override void OnMouseWheel(MouseEventArgs e)
        {
            int max = Math.Max(0, contentHeight - (Height - TitleTop));
            scroll = Math.Max(0, Math.Min(max, scroll - e.Delta / 2));
            Invalidate();
        }

        int HitTest(Point p)
        {
            if (p.Y < TitleTop)
                return -1;
            var c = new Point(p.X, p.Y - TitleTop + scroll);
            for (int i = 0; i < entries.Count; i++)
                if (entries[i].Heading == null && entries[i].Box.Contains(c))
                    return i;
            return -1;
        }

        bool EnabledAt(int i) => i >= 0 && (entries[i].Enabled == null || entries[i].Enabled());

        protected override void OnMouseMove(MouseEventArgs e)
        {
            int h = HitTest(e.Location);
            if (h >= 0 && !EnabledAt(h))
                h = -1;
            bool overClose = closeBox.Contains(e.Location);
            Cursor = h >= 0 || overClose ? Cursors.Hand : Cursors.Default;
            if (h != hot)
            {
                hot = h;
                Invalidate();
            }
        }

        protected override void OnMouseLeave(EventArgs e)
        {
            hot = -1;
            Invalidate();
        }

        protected override void OnMouseUp(MouseEventArgs e)
        {
            if (e.Button != MouseButtons.Left)
                return;
            if (closeBox.Contains(e.Location))
            {
                Close();
                return;
            }
            int h = HitTest(e.Location);
            if (h < 0 || !EnabledAt(h))
                return;
            var click = entries[h].Click;
            Invalidate();
            BeginInvoke(new Action(() => { click?.Invoke(); Invalidate(); }));
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;
            g.Clear(Theme.Panel);
            using (var line = new Pen(Theme.Accent, 3))
                g.DrawLine(line, Width - 2, 0, Width - 2, Height);

            // the title bar
            using (var f = Theme.Display(30))
            using (var b = new SolidBrush(Theme.Text))
                g.DrawString(Lang.T("More"), f, b, Pad - 2, 14);
            closeBox = new Rectangle(Width - 58, 14, 38, 34);
            using (var p = new Pen(Theme.Muted, 2))
            {
                g.DrawLine(p, closeBox.X + 13, closeBox.Y + 11, closeBox.X + 25, closeBox.Y + 23);
                g.DrawLine(p, closeBox.X + 25, closeBox.Y + 11, closeBox.X + 13, closeBox.Y + 23);
            }
            using (var p = new Pen(Theme.PanelLine))
                g.DrawLine(p, Pad, TitleTop - 6, Width - Pad, TitleTop - 6);

            g.SetClip(new Rectangle(0, TitleTop, Width, Height - TitleTop));
            g.TranslateTransform(0, TitleTop - scroll);
            int y = 6, w = Width - Pad * 2 - 6;
            using (var head = Theme.Display(15))
            using (var title = Theme.UiFont(17, FontStyle.Bold))
            using (var desc = Theme.UiFont(13))
            using (var accent = new SolidBrush(Theme.Accent))
            using (var text = new SolidBrush(Theme.Text))
            using (var muted = new SolidBrush(Theme.Muted))
            using (var dim = new SolidBrush(Color.FromArgb(90, 100, 100)))
            using (var hotBack = new SolidBrush(Theme.ButtonHot))
            {
                for (int i = 0; i < entries.Count; i++)
                {
                    var en = entries[i];
                    if (en.Heading != null)
                    {
                        y += i == 0 ? 0 : 14;
                        g.DrawString(Lang.T(en.Heading).ToUpperInvariant(), head, accent, Pad, y);
                        y += 26;
                        continue;
                    }
                    string t = Lang.T(en.Title()), d = Lang.T(en.Description ?? "");
                    var ts = g.MeasureString(t, title, w - 20);
                    var ds = string.IsNullOrEmpty(d) ? SizeF.Empty : g.MeasureString(d, desc, w - 20);
                    int h = (int)ts.Height + (int)ds.Height + 16;
                    en.Box = new Rectangle(Pad - 8, y, w + 8, h);
                    bool on = EnabledAt(i);
                    if (i == hot)
                        using (var path = Round(en.Box, 6))
                            g.FillPath(hotBack, path);
                    g.DrawString(t, title, on ? (i == hot ? accent : text) : dim, new RectangleF(Pad + 2, y + 7, w - 20, ts.Height + 2));
                    if (!string.IsNullOrEmpty(d))
                        g.DrawString(d, desc, on ? muted : dim, new RectangleF(Pad + 2, y + 9 + ts.Height, w - 20, ds.Height + 2));
                    y += h + 4;
                }
            }
            contentHeight = y + 16;
            g.ResetTransform();
            g.ResetClip();
            // a scroll bar when it doesn't fit
            int view = Height - TitleTop;
            if (contentHeight > view)
            {
                int bar = Math.Max(30, view * view / contentHeight);
                int top = TitleTop + (view - bar) * scroll / Math.Max(1, contentHeight - view);
                using (var b = new SolidBrush(Theme.ButtonLine))
                    g.FillRectangle(b, Width - 10, top, 4, bar);
            }
        }

        static GraphicsPath Round(Rectangle r, int radius)
        {
            var p = new GraphicsPath();
            int d = radius * 2;
            p.AddArc(r.X, r.Y, d, d, 180, 90);
            p.AddArc(r.Right - d, r.Y, d, d, 270, 90);
            p.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
            p.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
            p.CloseFigure();
            return p;
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                Application.RemoveMessageFilter(this);
                slide.Dispose();
            }
            base.Dispose(disposing);
        }
    }
}
