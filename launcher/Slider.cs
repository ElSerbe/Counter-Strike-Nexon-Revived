// A setting with a number: its name, a bar to drag and the number. The arrows move it too, a double click puts it back.
using System;
using System.Drawing;
using System.Globalization;
using System.Windows.Forms;

namespace CsnzLauncher
{
    sealed class Slider : Control
    {
        public double Min, Max = 100, Step = 1, Default;
        public string Unit = "";
        public int NameWidth = 190;
        public event Action<bool> Moved; // true: let go of, it's staying there
        double now;
        bool held;
        const int NumberWidth = 62;

        public Slider()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw | ControlStyles.Selectable, true);
            Font = Theme.UiFont(14);
            ForeColor = Theme.Text;
            Height = 28;
            TabStop = true;
            AccessibleRole = AccessibleRole.Slider;
        }

        public double Value
        {
            get => now;
            set
            {
                now = value;
                Invalidate();
            }
        }

        int From => NameWidth + 8;
        int Room => Math.Max(10, Width - From - NumberWidth - 14);

        void Go(double to, bool done)
        {
            to = Math.Round(Math.Max(Min, Math.Min(Max, Math.Round(to / Step) * Step)), 3);
            if (to == now && !done)
                return;
            now = to;
            Invalidate();
            Moved?.Invoke(done);
        }

        protected override void OnMouseDown(MouseEventArgs e)
        {
            Focus();
            if (e.Button == MouseButtons.Left && e.X >= From - 8)
            {
                held = true;
                Go(Min + (Max - Min) * (e.X - From) / Room, false);
            }
            base.OnMouseDown(e);
        }
        protected override void OnMouseMove(MouseEventArgs e)
        {
            if (held)
                Go(Min + (Max - Min) * (e.X - From) / Room, false);
            base.OnMouseMove(e);
        }
        protected override void OnMouseUp(MouseEventArgs e)
        {
            if (held)
            {
                held = false;
                Go(now, true);
            }
            base.OnMouseUp(e);
        }
        protected override void OnDoubleClick(EventArgs e)
        {
            held = false;
            Go(Default, true);
            base.OnDoubleClick(e);
        }
        protected override bool IsInputKey(Keys k) => k == Keys.Left || k == Keys.Right || base.IsInputKey(k);
        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Left || e.KeyCode == Keys.Right)
                Go(now + (e.KeyCode == Keys.Left ? -Step : Step), true);
            else if (e.KeyCode == Keys.Home)
                Go(Default, true);
            base.OnKeyDown(e);
        }
        protected override void OnGotFocus(EventArgs e) { Invalidate(); base.OnGotFocus(e); }
        protected override void OnLostFocus(EventArgs e) { Invalidate(); base.OnLostFocus(e); }
        protected override void OnEnabledChanged(EventArgs e) { Invalidate(); base.OnEnabledChanged(e); }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.Clear(BackColor);
            int y = Height / 2, x = From + (int)(Room * Math.Max(0, Math.Min(1, (now - Min) / (Max - Min))));
            var ink = Enabled ? ForeColor : Theme.Muted;
            TextRenderer.DrawText(g, Text, Font, new Rectangle(0, 0, NameWidth, Height), Enabled ? Theme.Muted : Theme.ButtonLine, TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
            using (var line = new SolidBrush(Theme.ButtonLine))
                g.FillRectangle(line, From, y - 2, Room, 4);
            using (var on = new SolidBrush(Enabled ? Theme.Accent : Theme.ButtonLine))
            {
                g.FillRectangle(on, From, y - 2, x - From, 4);
                g.FillRectangle(on, x - 5, y - 9, 10, 18);
            }
            if (Focused)
                using (var p = new Pen(Theme.Text))
                    g.DrawRectangle(p, x - 6, y - 10, 11, 19);
            TextRenderer.DrawText(g, now.ToString("0.##", CultureInfo.InvariantCulture) + Unit, Font, new Rectangle(Width - NumberWidth, 0, NumberWidth, Height), ink, TextFormatFlags.VerticalCenter | TextFormatFlags.Right);
        }
    }
}
