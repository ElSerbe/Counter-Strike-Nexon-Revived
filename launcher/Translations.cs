// What this mod adds, in the player's own language. The game's texts come in its packs, one file for each language; what is new here (the
// server's notices, the shop and the other pages, the "Other" modes, names of things, this launcher) is written in English. Each .txt of
// the Translations folder, beside the launcher (kept by updates, like Mods), translates as much of it as its author likes, in the
// format of the game's own files (cso_koreana.txt...), which can be used as they are too:
//     "Redeem a code"        "..."        the English text, as it's seen; %s, %d or {0} for what changes in the middle
//     "CSO_Item_Name_AK47"   "..."        or the name of one of the game's texts
// mod\translation\texts.txt has all the English ones (mod/tools/gen_translation_texts.py): a new translation begins as a copy of it.
// At Play the chosen one goes to the server (Data\Translation.txt, manager/translation.cpp), which gives it to the game (botassist's
// translation.inl) and to the web pages; here Lang.T looks in it first. It's what each player sees: in other people's rooms too.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace CsnzLauncher
{
    public static class Translations
    {
        public static string Dir => Path.Combine(Paths.Root, "Translations");
        static string Template => Path.Combine(Paths.Mod, "translation", "texts.txt");
        static string Data => Path.Combine(Paths.ServerBin, "Data");
        static string Missing => Path.Combine(Data, "TranslationMissing.txt");

        public static List<string> Names()
        {
            try { return Directory.GetFiles(Dir, "*.txt").Select(Path.GetFileNameWithoutExtension).OrderBy(n => n, StringComparer.CurrentCultureIgnoreCase).ToList(); }
            catch { return new List<string>(); }
        }

        static string FileOf(string name) => Path.Combine(Dir, name + ".txt");

        // UTF-8 with or without its mark, UTF-16 (the game's own files), or this Windows' code page
        static string[] Lines(string file)
        {
            var b = File.ReadAllBytes(file);
            string text;
            if (b.Length > 1 && b[0] == 0xff && b[1] == 0xfe)
                text = Encoding.Unicode.GetString(b, 2, b.Length - 2);
            else if (b.Length > 1 && b[0] == 0xfe && b[1] == 0xff)
                text = Encoding.BigEndianUnicode.GetString(b, 2, b.Length - 2);
            else if (b.Length > 3 && b[1] == 0 && b[3] == 0)
                text = Encoding.Unicode.GetString(b);
            else
                try { text = new UTF8Encoding(false, true).GetString(b).TrimStart('\ufeff'); }
                catch (ArgumentException) { text = Encoding.Default.GetString(b); }
            return text.Split('\n');
        }

        // the "..." from at on; false when there's none
        static bool Quoted(string line, ref int at, out string text)
        {
            text = null;
            while (at < line.Length && char.IsWhiteSpace(line[at]))
                at++;
            if (at >= line.Length || line[at] != '"')
                return false;
            var s = new StringBuilder();
            for (at++; at < line.Length; at++)
            {
                char c = line[at];
                if (c == '"')
                {
                    at++;
                    text = s.ToString();
                    return true;
                }
                if (c == '\\' && at + 1 < line.Length && "nt\"\\".IndexOf(line[at + 1]) >= 0)
                {
                    c = line[++at];
                    c = c == 'n' ? '\n' : c == 't' ? '\t' : c;
                }
                s.Append(c);
            }
            return false;
        }

        static string Quote(string s) => "\"" + s.Replace("\\", "\\\\").Replace("\"", "\\\"").Replace("\r", "").Replace("\n", "\\n").Replace("\t", "\\t") + "\"";

        // its lines with a text; all: those left empty too
        static List<KeyValuePair<string, string>> Read(string file, bool all = false)
        {
            var list = new List<KeyValuePair<string, string>>();
            foreach (var line in Lines(file))
            {
                int at = 0;
                if (!Quoted(line, ref at, out var key) || !Quoted(line, ref at, out var text) || key.Length == 0 || (!all && (text.Length == 0 || text == key)))
                    continue;
                if (key == "Language" && list.Count == 0) // (the head of the game's own files)
                    continue;
                list.Add(new KeyValuePair<string, string>(key, text));
            }
            return list;
        }

        // for this launcher's own texts (Lang.Load)
        public static Dictionary<string, string> Own(string name)
        {
            var d = new Dictionary<string, string>();
            if (!string.IsNullOrEmpty(name))
                try { foreach (var t in Read(FileOf(name))) d[t.Key] = t.Value; }
                catch { }
            return d;
        }

        // before the server starts. A name without its file: English, and said
        public static void Give(string name, bool record, Action<string> log)
        {
            try
            {
                string to = Path.Combine(Data, "Translation.txt"), flag = Path.Combine(Data, "Translation.record");
                if (!string.IsNullOrEmpty(name) && !File.Exists(FileOf(name)))
                {
                    log(string.Format("The translation {0} isn't in the Translations folder any more: the new content is in English.", name));
                    name = "";
                }
                if (record)
                    File.WriteAllText(flag, "");
                else
                    File.Delete(flag);
                if (string.IsNullOrEmpty(name))
                {
                    File.Delete(to);
                    return;
                }
                var texts = Read(FileOf(name));
                var s = new StringBuilder();
                foreach (var t in texts)
                    s.Append(Quote(t.Key)).Append('\t').Append(Quote(t.Value)).Append("\r\n");
                File.WriteAllText(to, s.ToString(), new UTF8Encoding(false));
                log(string.Format("Translation of the new content: {0} ({1} texts).", name, texts.Count));
            }
            catch (Exception ex) { log(string.Format("The translation couldn't be read: {0}", ex.Message)); }
        }

        static string Create(string name)
        {
            Directory.CreateDirectory(Dir);
            var file = FileOf(name);
            if (!File.Exists(file))
                File.Copy(Template, file);
            return file;
        }

        // the English texts of this version it doesn't have yet, at its end, to be translated
        static int AddNew(string name)
        {
            var file = FileOf(name);
            var has = new HashSet<string>(Read(file, true).Select(t => t.Key), StringComparer.OrdinalIgnoreCase);
            var fresh = Read(Template, true).Where(t => has.Add(t.Key)).ToList();
            if (fresh.Count == 0)
                return 0;
            var s = new StringBuilder(string.Join("\n", Lines(file)).TrimEnd('\r', '\n'));
            s.Append("\r\n\r\n// ---- new in ").Append(Paths.InstalledVersion()).Append("\r\n");
            foreach (var t in fresh)
                s.Append(Quote(t.Key)).Append('\t').Append("\"\"\r\n");
            File.WriteAllText(file, s.ToString(), new UTF8Encoding(true));
            return fresh.Count;
        }

        // the language button's menu
        public static void Fill(ToolStripMenuItem root, IWin32Window owner, Settings settings, Action<string> log)
        {
            var items = root.DropDownItems;
            items.Clear();
            void Item(string text, string tip, Action what, bool on = false, bool can = true)
            {
                items.Add(new ToolStripMenuItem(text, null, (s, e) =>
                {
                    try { what(); }
                    catch (Exception ex) { log(ex.Message); DarkBox.Show(owner, ex.Message, Lang.T("Translation of the new content"), MessageBoxButtons.OK, MessageBoxIcon.Warning); }
                }) { ToolTipText = tip, Checked = on, Enabled = can });
            }
            void Use(string name)
            {
                settings.Translation = name;
                settings.Save();
                log(name == "" ? "The new content in English, from the next Play." : string.Format("Translation of the new content: {0}, from the next Play (this window, the next time it opens).", name));
            }
            Item("English", "", () => Use(""), string.IsNullOrEmpty(settings.Translation));
            foreach (var n in Names())
            {
                var name = n;
                Item(name, "", () => Use(name), string.Equals(name, settings.Translation, StringComparison.OrdinalIgnoreCase));
            }
            items.Add(new ToolStripSeparator());
            Item("New translation...", "Makes a file with all the English texts of the mod, for you to write yours beside them. Translate as many as you like.", () =>
            {
                string name;
                using (var ask = new DarkPrompt("The name of your language (the file is called like this):", "New translation", ""))
                    name = ask.ShowDialog(owner) == DialogResult.OK ? ask.Value : "";
                name = new string((name ?? "").Where(c => Array.IndexOf(Path.GetInvalidFileNameChars(), c) < 0).ToArray()).Trim().TrimEnd('.');
                if (name == "")
                    return;
                var file = Create(name);
                Use(name);
                Process.Start(file);
            }, false, File.Exists(Template));
            bool chosen = !string.IsNullOrEmpty(settings.Translation) && File.Exists(FileOf(settings.Translation));
            Item("Add this version's new texts to it", "Adds the English texts that your file doesn't have yet at its end. Nothing you wrote changes.", () =>
            {
                int n = AddNew(settings.Translation);
                log(string.Format("{0} new texts added to {1}.", n, settings.Translation));
                if (n > 0)
                    Process.Start(FileOf(settings.Translation));
            }, false, chosen && File.Exists(Template));
            Item("Open the Translations folder", "Put here the files other people share (.txt).", () => { Directory.CreateDirectory(Dir); Process.Start(Dir); });
            items.Add(new ToolStripSeparator());
            Item("Write down what has no translation", "While you play, the texts that are seen in English are written in a file, ready to be translated.", () =>
            {
                settings.TranslationRecord = !settings.TranslationRecord;
                settings.Save();
            }, settings.TranslationRecord);
            Item("See what had no translation", "", () => Process.Start(Missing), false, File.Exists(Missing));
        }
    }
}
