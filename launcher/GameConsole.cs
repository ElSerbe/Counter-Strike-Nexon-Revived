using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ -debug: the game's console in a window of its own
    // The game doesn't know -debug (2026-12-20: a tester expected an outside console from it). With -debug in More > Launch
    // options the game gets -condebug (hw.dll writes its console to qconsole.log) and this window shows that file and
    // botassist's log as they grow. It's the launcher's own window: closing it leaves the game alone.
    public static class GameConsole
    {
        public static bool Wanted(string extra) =>
            Runner.CleanArgs(extra).Split(' ').Contains("-debug", StringComparer.OrdinalIgnoreCase);

        static Form open;

        public static void Show(IWin32Window owner, string game)
        {
            if (open != null && !open.IsDisposed)
            {
                open.Activate();
                return;
            }
            open = new ConsoleForm(game);
            open.Show();
        }

        sealed class Source
        {
            public string Name, Path;
            public long Done = -1; // read up to here; -1: not opened yet (what's there from before is skipped)
        }

        sealed class ConsoleForm : Form
        {
            readonly TextBox text;
            readonly Timer timer = new Timer { Interval = 500 };
            readonly List<Source> sources;

            public ConsoleForm(string game)
            {
                var bin = System.IO.Path.Combine(game, "Bin");
                // (where -condebug writes depends on the game folder the engine uses: the newest of these is it)
                sources = new List<Source>
                {
                    new Source { Name = "game", Path = System.IO.Path.Combine(bin, "qconsole.log") },
                    new Source { Name = "game", Path = System.IO.Path.Combine(bin, "cstrike", "qconsole.log") },
                    new Source { Name = "game", Path = System.IO.Path.Combine(game, "cstrike", "qconsole.log") },
                    new Source { Name = "game", Path = System.IO.Path.Combine(game, "qconsole.log") },
                    new Source { Name = "mod", Path = System.IO.Path.Combine(bin, "botassist.log") },
                };
                Text = Lang.T("Game console") + " (-debug)";
                BackColor = Theme.Back;
                ClientSize = new Size(900, 520);
                StartPosition = FormStartPosition.CenterScreen;
                ShowIcon = false;
                text = new TextBox
                {
                    Multiline = true,
                    ReadOnly = true,
                    ScrollBars = ScrollBars.Both,
                    WordWrap = false,
                    Dock = DockStyle.Fill,
                    BackColor = Theme.Panel,
                    ForeColor = Color.Gainsboro,
                    BorderStyle = BorderStyle.None,
                    Font = new Font("Consolas", 9f),
                };
                Controls.Add(text);
                Add(Lang.T("The game's console and the mod's log appear here while the game runs. Closing this window doesn't close the game."));
                timer.Tick += (s, e) => Read();
                timer.Start();
                FormClosed += (s, e) => timer.Dispose();
            }

            void Add(string line)
            {
                if (text.TextLength > 400000) // (a long session: the oldest half goes)
                    text.Text = text.Text.Substring(text.TextLength / 2);
                text.AppendText(line.TrimEnd('\r', '\n') + Environment.NewLine);
            }

            void Read()
            {
                foreach (var s in sources)
                {
                    try
                    {
                        if (!File.Exists(s.Path))
                        {
                            if (s.Done > 0)
                                s.Done = 0; // (the game starts the file again)
                            continue;
                        }
                        using (var f = new FileStream(s.Path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                        {
                            if (s.Done < 0 || f.Length < s.Done)
                                s.Done = s.Done < 0 ? f.Length : 0;
                            if (f.Length == s.Done)
                                continue;
                            f.Seek(s.Done, SeekOrigin.Begin);
                            var buf = new byte[Math.Min(f.Length - s.Done, 1 << 20)];
                            int n = f.Read(buf, 0, buf.Length);
                            int end = Array.LastIndexOf(buf, (byte)'\n', n - 1); // whole lines only
                            if (end < 0)
                                continue;
                            s.Done += end + 1;
                            foreach (var line in Encoding.UTF8.GetString(buf, 0, end).Split('\n'))
                                Add("[" + s.Name + "] " + line);
                        }
                    }
                    catch (IOException) { }
                    catch (UnauthorizedAccessException) { }
                }
            }
        }
    }
}
