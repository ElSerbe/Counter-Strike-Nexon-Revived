// The launcher's news: the release notes of the last GitHub releases, in the News tab of the bottom card (beside Activity).
// They're saved in launcher-news.json beside launcher.json, so the tab still shows the last ones read with no internet.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.IO;
using System.Linq;
using System.Net.Http;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows.Forms;

namespace CsnzLauncher
{
    public class NewsItem
    {
        public string Tag, Title, Body, Url;
        public DateTime Published;
        public Version Version => Paths.ParseVersion(Tag);
    }

    public static class News
    {
        public static string CacheFile => Path.Combine(Paths.Root, "launcher-news.json");
        const int Count = 12;

        public static List<NewsItem> Cached()
        {
            try
            {
                if (File.Exists(CacheFile))
                    return new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.Deserialize<List<NewsItem>>(File.ReadAllText(CacheFile)) ?? new List<NewsItem>();
            }
            catch { }
            return new List<NewsItem>();
        }

        // the last releases (no drafts or pre-releases), newest first; saved for the next start
        public static async Task<List<NewsItem>> Fetch()
        {
            using (var c = new HttpClient { Timeout = TimeSpan.FromSeconds(20) })
            {
                c.DefaultRequestHeaders.UserAgent.ParseAdd("CSNZ-Revived-Launcher/" + Paths.LauncherVersion);
                c.DefaultRequestHeaders.Accept.ParseAdd("application/vnd.github+json");
                var text = await c.GetStringAsync($"https://api.github.com/repos/{GitHub.Owner}/{GitHub.Repo}/releases?per_page={Count + 4}");
                var list = new List<NewsItem>();
                foreach (Dictionary<string, object> r in new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.Deserialize<object[]>(text))
                {
                    if (r.TryGetValue("draft", out var d) && d is bool db && db) continue;
                    if (r.TryGetValue("prerelease", out var p) && p is bool pb && pb) continue;
                    var item = new NewsItem
                    {
                        Tag = r["tag_name"] as string,
                        Title = r.TryGetValue("name", out var n) ? n as string : null,
                        Body = r.TryGetValue("body", out var b) ? b as string ?? "" : "",
                        Url = r.TryGetValue("html_url", out var u) ? u as string : GitHub.PageUrl + "/releases",
                    };
                    if (r.TryGetValue("published_at", out var at) && DateTime.TryParse(at as string, out var when))
                        item.Published = when.ToLocalTime();
                    if (string.IsNullOrWhiteSpace(item.Title))
                        item.Title = item.Tag;
                    list.Add(item);
                    if (list.Count == Count) break;
                }
                try { File.WriteAllText(CacheFile, new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.Serialize(list)); } catch { }
                return list;
            }
        }

        // the release's Markdown shown in a RichTextBox: headings, bullets (two levels), **bold**, quotes; links keep their text
        public static void Render(RichTextBox box, NewsItem item)
        {
            box.SuspendLayout();
            box.Clear();
            if (item == null)
            {
                Add(box, "No news yet: the launcher reads the release notes from GitHub when it's online.", Theme.Muted, false);
                box.ResumeLayout();
                return;
            }
            using (var head = Theme.Display(17))
                Add(box, item.Title, Theme.Text, false, head);
            if (item.Published > DateTime.MinValue)
                Add(box, "   " + item.Published.ToString("MMM d, yyyy", System.Globalization.CultureInfo.InvariantCulture), Theme.Muted, false);
            box.AppendText("\n");
            bool lastBlank = true;
            foreach (var raw in (item.Body ?? "").Replace("\r", "").Split('\n'))
            {
                var line = raw.TrimEnd();
                if (line.Trim().Length == 0) { lastBlank = true; continue; }
                var t = line.TrimStart();
                int depth = (line.Length - t.Length) >= 2 ? 1 : 0;
                if (t.StartsWith("#"))
                {
                    box.AppendText(lastBlank ? "\n" : "");
                    box.SelectionIndent = 0; box.SelectionHangingIndent = 0;
                    using (var f = Theme.Display(14))
                        Add(box, t.TrimStart('#', ' ').ToUpperInvariant(), Theme.Accent, false, f);
                    box.AppendText("\n");
                }
                else if (t.StartsWith("- ") || t.StartsWith("* "))
                {
                    box.SelectionIndent = depth == 0 ? 2 : 22;
                    box.SelectionHangingIndent = 14;
                    Add(box, depth == 0 ? "\u203A  " : "\u00B7  ", Theme.Accent, false);
                    Inline(box, t.Substring(2), Color.FromArgb(170, 184, 184));
                    box.AppendText("\n");
                }
                else if (t.StartsWith(">"))
                {
                    box.SelectionIndent = 2; box.SelectionHangingIndent = 0;
                    Inline(box, t.TrimStart('>', ' '), Theme.Warn);
                    box.AppendText("\n");
                }
                else
                {
                    box.SelectionIndent = 0; box.SelectionHangingIndent = 0;
                    Inline(box, t, Color.FromArgb(170, 184, 184));
                    box.AppendText("\n");
                }
                lastBlank = false;
            }
            box.SelectionStart = 0;
            box.ScrollToCaret();
            box.ResumeLayout();
        }

        static readonly Regex Link = new Regex(@"\[([^\]]+)\]\([^)]+\)"), Code = new Regex("`([^`]+)`");

        static void Inline(RichTextBox box, string text, Color color)
        {
            text = Code.Replace(Link.Replace(text, "$1"), "$1").Replace("*", "\u0001");
            // **bold** became \u0001\u0001...\u0001\u0001; a single * (italic) is shown plain
            var parts = text.Split(new[] { "\u0001\u0001" }, StringSplitOptions.None);
            for (int i = 0; i < parts.Length; i++)
                Add(box, parts[i].Replace("\u0001", ""), i % 2 == 1 ? Theme.Text : color, i % 2 == 1);
        }

        static void Add(RichTextBox box, string text, Color color, bool bold, Font font = null)
        {
            if (text.Length == 0) return;
            box.SelectionStart = box.TextLength;
            box.SelectionLength = 0;
            box.SelectionColor = color;
            box.SelectionFont = font != null ? new Font(font, font.Style) : Theme.UiFont(13, bold ? FontStyle.Bold : FontStyle.Regular);
            box.AppendText(text);
        }
    }

    // the bottom card's two tabs, drawn like the card titles: NEWS (with how many releases are newer than the mod) and ACTIVITY
    class CardTab : Control
    {
        public bool Selected;
        public int Badge;
        bool hot;
        public CardTab()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
            Cursor = Cursors.Hand;
            Font = Theme.Display(15);
            BackColor = Theme.Panel;
        }
        protected override void OnMouseEnter(EventArgs e) { hot = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { hot = false; Invalidate(); base.OnMouseLeave(e); }
        public int PreferredWidth()
        {
            using (var g = CreateGraphics())
                return (int)g.MeasureString(Text.ToUpperInvariant(), Font).Width + 22 + (Badge > 0 ? 24 : 0);
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
            g.Clear(Selected ? Theme.PanelLine : Theme.Panel);
            if (Selected)
                using (var b = new SolidBrush(Theme.Accent))
                    g.FillRectangle(b, 0, Height - 2, Width, 2);
            var text = Text.ToUpperInvariant();
            var size = g.MeasureString(text, Font);
            using (var b = new SolidBrush(Selected || hot ? Theme.Text : Theme.Muted))
                g.DrawString(text, Font, b, 10, (Height - size.Height) / 2);
            if (Badge > 0)
            {
                var r = new RectangleF(10 + size.Width + 2, (Height - 16) / 2f, 18, 16);
                using (var b = new SolidBrush(Theme.Accent))
                    g.FillRectangle(b, r);
                using (var f = Theme.Display(11))
                using (var b = new SolidBrush(Theme.AccentText))
                    g.DrawString(Badge > 9 ? "9+" : Badge.ToString(), f, b, r, new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center });
            }
        }
    }

    // the releases on the News tab's left: version, date, NEW for the ones newer than the installed mod; the wheel scrolls
    class NewsList : Control
    {
        public List<NewsItem> Items = new List<NewsItem>();
        public Version Installed;
        public int SelectedIndex;
        public event EventHandler SelectedChanged;
        int top, hot = -1;
        const int RowH = 26;
        public NewsList()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw | ControlStyles.Selectable, true);
            BackColor = Theme.Panel;
            Cursor = Cursors.Hand;
        }
        public bool IsNew(NewsItem n) => Installed != null && n.Version != null && n.Version > Installed;
        public void SetItems(List<NewsItem> items, Version installed)
        {
            Items = items ?? new List<NewsItem>();
            Installed = installed;
            SelectedIndex = Items.Count > 0 ? 0 : -1;
            top = 0;
            Invalidate();
        }
        int Rows => Math.Max(1, Height / (RowH + 2));
        int At(Point p) { int i = top + p.Y / (RowH + 2); return i >= 0 && i < Items.Count ? i : -1; }
        protected override void OnMouseMove(MouseEventArgs e) { int h = At(e.Location); if (h != hot) { hot = h; Invalidate(); } base.OnMouseMove(e); }
        protected override void OnMouseLeave(EventArgs e) { hot = -1; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnMouseDown(MouseEventArgs e)
        {
            Focus();
            int i = At(e.Location);
            if (i >= 0 && i != SelectedIndex) { SelectedIndex = i; Invalidate(); SelectedChanged?.Invoke(this, EventArgs.Empty); }
            base.OnMouseDown(e);
        }
        protected override void OnMouseWheel(MouseEventArgs e)
        {
            int t = Math.Max(0, Math.Min(Items.Count - Rows, top - Math.Sign(e.Delta)));
            if (t != top) { top = t; Invalidate(); }
            base.OnMouseWheel(e);
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
            g.Clear(Theme.Panel);
            using (var vf = Theme.Display(15))
            using (var df = Theme.UiFont(11))
            using (var nf = Theme.Display(10))
                for (int i = top, y = 0; i < Items.Count && y < Height; i++, y += RowH + 2)
                {
                    var n = Items[i];
                    var r = new Rectangle(0, y, Width, RowH);
                    if (i == SelectedIndex || i == hot)
                        using (var b = new SolidBrush(i == SelectedIndex ? Color.FromArgb(29, 42, 40) : Color.FromArgb(24, 31, 33)))
                            g.FillRectangle(b, r);
                    if (i == SelectedIndex)
                        using (var b = new SolidBrush(Theme.Accent))
                            g.FillRectangle(b, 0, y, 3, RowH);
                    var tag = "v" + (n.Version?.ToString(3) ?? n.Tag);
                    var vs = g.MeasureString(tag, vf);
                    using (var b = new SolidBrush(Theme.Text))
                        g.DrawString(tag, vf, b, 10, y + (RowH - vs.Height) / 2);
                    float x = 10 + vs.Width + 4;
                    if (n.Published > DateTime.MinValue)
                    {
                        var ds = n.Published.ToString("MMM d", System.Globalization.CultureInfo.InvariantCulture);
                        var dsz = g.MeasureString(ds, df);
                        using (var b = new SolidBrush(Theme.Muted))
                            g.DrawString(ds, df, b, x, y + (RowH - dsz.Height) / 2 + 1);
                        x += dsz.Width + 4;
                    }
                    if (IsNew(n))
                    {
                        var br = new RectangleF(Width - 40, y + 5, 32, 16);
                        using (var b = new SolidBrush(Theme.Accent))
                            g.FillRectangle(b, br);
                        using (var b = new SolidBrush(Theme.AccentText))
                            g.DrawString("NEW", nf, b, br, new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center });
                    }
                }
            if (Items.Count > Rows)
            {
                // a thin scroll mark on the right
                int h = Math.Max(16, Height * Rows / Items.Count), y = (Height - h) * top / Math.Max(1, Items.Count - Rows);
                using (var b = new SolidBrush(Theme.PanelLine))
                    g.FillRectangle(b, Width - 2, y, 2, h);
            }
        }
    }
}
