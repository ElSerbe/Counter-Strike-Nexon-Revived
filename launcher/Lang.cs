// The launcher's languages and the game's.
// - The launcher: English is written in the code; lang/<code>.json (embedded) maps each English text to its translation.
//   A text without one stays English. Lang.Apply translates a window's controls, menus and tool tips once they're built,
//   DarkBox/DarkPrompt their texts, Log the lines that have a translation. Settings.LauncherLanguage picks it; empty:
//   Windows' own language when there is a file for it, else English.
// - The game: hw.dll reads "-lang na_xx" (0x0262b180) and loads Resource/cso_na_xx.txt from cstrike_na_xx.nar and the
//   Data/Packer na_xx packs. Without it the game takes Steam's language (0x02305300: en, de, fr, ru, tr, es, id). The
//   packs (the newest texts) are there for en, de, es, fr, ru, tr and id; it, pl and br only have the older .nar texts,
//   which may miss the names of newer items. Vietnamese has no game files: the game can't show it, the launcher can.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Windows.Forms;

namespace CsnzLauncher
{
    public static class Lang
    {
        public static readonly (string Code, string Name)[] LauncherLanguages =
        {
            ("en", "English"), ("es", "Español"), ("ru", "Русский"), ("vi", "Tiếng Việt"),
            ("zh", "简体中文"), ("ja", "日本語"), ("ko", "한국어"), ("sl", "Slovenščina"),
        };

        public static readonly (string Code, string Name)[] GameLanguages =
        {
            ("", "Steam's language"),
            ("na_en", "English"), ("na_de", "Deutsch"), ("na_es", "Español"), ("na_fr", "Français"),
            ("na_ru", "Русский"), ("na_tr", "Türkçe"), ("na_id", "Bahasa Indonesia"),
            ("na_br", "Português (Brasil), older texts"), ("na_it", "Italiano, older texts"), ("na_pl", "Polski, older texts"),
        };

        static Dictionary<string, string> map = new Dictionary<string, string>();
        public static string Code { get; private set; } = "en";

        // the language this launcher shows: the chosen one, else Windows' when there's a file for it
        public static string Pick(string chosen)
        {
            if (!string.IsNullOrEmpty(chosen) && Array.Exists(LauncherLanguages, l => l.Code == chosen))
                return chosen;
            var win = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName;
            return Array.Exists(LauncherLanguages, l => l.Code == win) ? win : "en";
        }

        public static void Load(string code, string own = "")
        {
            Code = code;
            map = new Dictionary<string, string>();
            if (code != "en")
                Embedded(code);
            foreach (var t in Translations.Own(own)) // the player's own come first
                map[t.Key] = t.Value;
        }

        static void Embedded(string code)
        {
            try
            {
                using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream("CsnzLauncher.lang." + code + ".json"))
                {
                    if (s == null)
                        return;
                    using (var r = new StreamReader(s))
                        if (MiniJson.Parse(r.ReadToEnd()) is Dictionary<string, object> d)
                            foreach (var kv in d)
                                if (kv.Value is string t && t.Length > 0)
                                    map[kv.Key] = t;
                }
            }
            catch { }
        }

        public static string T(string en)
        {
            if (string.IsNullOrEmpty(en) || map.Count == 0)
                return en;
            if (map.TryGetValue(en, out var t))
                return t;
            // a text that ends in a value of its own ("...: on", "Field of view: 100"): the label translated
            int c = en.LastIndexOf(": ", StringComparison.Ordinal);
            if (c > 0 && map.TryGetValue(en.Substring(0, c + 1), out t))
                return t + " " + T(en.Substring(c + 2));
            return en;
        }

        // a text with values in it: "Saved {0} files" translated, then filled
        public static string F(string en, params object[] values) => string.Format(T(en), values);

        // every text of a window that's built: its controls (Text, and the Title / Sub / Credits of ours), their tool tips,
        // and the menus they open
        public static void Apply(Control root, ToolTip tips = null)
        {
            if (map.Count == 0 || root == null)
                return;
            if (!(root is TextBoxBase) && !(root is Form))
                root.Text = T(root.Text);
            foreach (var name in new[] { "Title", "Sub", "Credits" })
            {
                var f = root.GetType().GetField(name, BindingFlags.Public | BindingFlags.Instance);
                if (f != null && f.FieldType == typeof(string))
                    f.SetValue(root, T((string)f.GetValue(root)));
            }
            if (tips != null)
            {
                var tip = tips.GetToolTip(root);
                if (!string.IsNullOrEmpty(tip))
                    tips.SetToolTip(root, T(tip));
            }
            if (root.ContextMenuStrip != null)
                Apply(root.ContextMenuStrip.Items);
            foreach (Control c in root.Controls)
                Apply(c, tips);
            root.Invalidate();
        }

        public static void Apply(ToolStripItemCollection items)
        {
            if (map.Count == 0)
                return;
            foreach (ToolStripItem i in items)
            {
                i.Text = T(i.Text);
                if (!string.IsNullOrEmpty(i.ToolTipText))
                    i.ToolTipText = T(i.ToolTipText);
                if (i is ToolStripDropDownItem dd && dd.HasDropDownItems)
                    Apply(dd.DropDownItems);
            }
        }
    }
}
