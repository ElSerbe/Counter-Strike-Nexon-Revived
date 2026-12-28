// The windows of the mods (the list, the editor, the pictures, the game's models, the map editor) are apart from each other: any of
// them can be used, minimized or closed while the others are open. Each is opened once: asked for again, it comes to the front.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Windows.Forms;

namespace CsnzLauncher
{
    static class Windows
    {
        static readonly List<(string Key, Form Window)> open = new List<(string, Form)>();

        public static Form Find(string key) => open.FirstOrDefault(o => o.Key == key).Window;

        public static bool Getting => open.Any(o => o.Window is ModsForm m && m.Getting); // a mod is on its way

        // of: the window it belongs to, closed with it (null: none); fresh: the one that's open is about something else, and goes
        public static T Open<T>(string key, Form over, Func<T> make, Form of = null, bool fresh = false) where T : Form
        {
            if (Find(key) is T was)
            {
                if (!fresh)
                {
                    if (!was.Visible)
                        was.Show();
                    if (was.WindowState == FormWindowState.Minimized)
                        was.WindowState = FormWindowState.Normal;
                    was.Activate();
                    return was;
                }
                was.Close();
            }
            var f = make();
            f.MinimizeBox = true;
            f.ShowInTaskbar = true;
            f.Icon = over.Icon;
            f.StartPosition = FormStartPosition.Manual;
            var room = Screen.FromControl(over).WorkingArea;
            f.Location = new Point(Math.Max(room.Left, Math.Min(over.Left + (over.Width - f.Width) / 2, room.Right - f.Width)),
                Math.Max(room.Top, Math.Min(over.Top + (over.Height - f.Height) / 2, room.Bottom - f.Height)));
            open.Add((key, f));
            FormClosedEventHandler with = (s, e) => f.Close();
            if (of != null)
                of.FormClosed += with;
            f.FormClosed += (s, e) =>
            {
                open.RemoveAll(o => o.Window == f);
                if (of != null)
                    of.FormClosed -= with;
            };
            f.Show();
            return f;
        }

        // false: the player keeps one of them open (changes that aren't saved)
        public static bool Close(string start = "")
        {
            foreach (var (key, f) in open.Where(o => o.Key.StartsWith(start, StringComparison.OrdinalIgnoreCase)).Reverse().ToList())
            {
                if (f.IsDisposed)
                    continue;
                f.Close();
                if (!f.IsDisposed && f.Visible)
                    return false;
            }
            return true;
        }
    }
}
