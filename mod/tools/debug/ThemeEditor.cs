using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Text;
using System.IO;
using System.Text;
using System.Windows.Forms;

internal sealed class ThemeEditor : Form
{
    private static readonly string[] Assets = { "Background", "Header", "Button", "ButtonHover", "ButtonPressed", "SwitchOn", "SwitchOff", "FontFile" };
    private static readonly string[] Colors = { "WindowColor", "PanelColor", "TextColor", "AccentColor" };
    private readonly Dictionary<string, TextBox> fields = new Dictionary<string, TextBox>();
    private readonly Dictionary<string, string> values = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
    private readonly Dictionary<string, Image> images = new Dictionary<string, Image>();
    private readonly Dictionary<string, string> imagePaths = new Dictionary<string, string>();
    private readonly Panel preview = new Panel { Dock = DockStyle.Fill };
    private readonly Label status = new Label { AutoSize = true, Padding = new Padding(0, 7, 0, 0) };
    private readonly string file;
    private bool loading;

    public ThemeEditor(string file)
    {
        this.file = Path.GetFullPath(file);
        Text = "Revived Debug Theme Editor";
        StartPosition = FormStartPosition.CenterScreen;
        ClientSize = new Size(1000, 600);
        MinimumSize = new Size(790, 540);
        Font = new Font("Segoe UI", 9);

        var split = new SplitContainer { Size = ClientSize, Dock = DockStyle.Fill, SplitterDistance = 506, FixedPanel = FixedPanel.Panel1 };
        split.Panel1MinSize = 300;
        split.Panel2MinSize = 250;
        Controls.Add(split);

        var settings = new TableLayoutPanel { Dock = DockStyle.Fill, AutoScroll = true, Padding = new Padding(14), ColumnCount = 3 };
        settings.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 118));
        settings.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        settings.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 76));
        split.Panel1.Controls.Add(settings);
        string[] assetLabels = { "Background", "Window header", "Button normal", "Button hover", "Button pressed", "Switch on", "Switch off", "Font file" };
        for (int i = 0; i < Assets.Length; i++)
        {
            string key = Assets[i];
            AddField(settings, key, assetLabels[i], "Browse", delegate { PickFile(key); });
        }

        AddField(settings, "Caption", "Window title", null, null);
        AddField(settings, "FontName", "Font family", "Choose", PickFont);
        AddField(settings, "FontSize", "Text size", null, null);
        AddField(settings, "HeadingSize", "Heading size", null, null);
        string[] colorLabels = { "Window color", "Panel color", "Text color", "Accent color" };
        for (int i = 0; i < Colors.Length; i++)
        {
            string key = Colors[i];
            AddField(settings, key, colorLabels[i], "Choose", delegate { PickColor(key); });
        }

        var buttons = new FlowLayoutPanel { AutoSize = true, Dock = DockStyle.Fill };
        var save = new Button { Text = "Save theme", AutoSize = true };
        var restore = new Button { Text = "Load saved theme", AutoSize = true };
        var reset = new Button { Text = "Reset preview", AutoSize = true };
        save.Click += delegate { SaveTheme(); };
        restore.Click += delegate { LoadTheme(true); };
        reset.Click += delegate { LoadTheme(false); };
        buttons.Controls.AddRange(new Control[] { save, restore, reset });
        AddWide(settings, buttons);
        AddWide(settings, status);

        split.Panel2.Padding = new Padding(14);
        split.Panel2.Controls.Add(preview);
        preview.Paint += PaintPreview;
        preview.Resize += delegate { preview.Invalidate(); };
        LoadTheme(true);
    }

    private void AddField(TableLayoutPanel grid, string key, string label, string button, Action action)
    {
        int row = grid.RowCount++;
        grid.RowStyles.Add(new RowStyle(SizeType.Absolute, 30));
        grid.Controls.Add(new Label { Text = label, Dock = DockStyle.Fill, TextAlign = ContentAlignment.MiddleLeft }, 0, row);
        var input = new TextBox { Dock = DockStyle.Fill };
        input.TextChanged += delegate { if (!loading) UpdatePreview(); };
        fields[key] = input;
        grid.Controls.Add(input, 1, row);
        if (button != null)
        {
            var choose = new Button { Text = button, Dock = DockStyle.Fill };
            choose.Click += delegate { action(); };
            grid.Controls.Add(choose, 2, row);
        }
        else
            grid.SetColumnSpan(input, 2);
    }

    private static void AddWide(TableLayoutPanel grid, Control control)
    {
        int row = grid.RowCount++;
        grid.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        grid.Controls.Add(control, 0, row);
        grid.SetColumnSpan(control, 3);
    }

    private void LoadTheme(bool readFile)
    {
        values.Clear();
        foreach (string key in Assets)
            values[key] = "";
        values["Caption"] = "Counter-Strike Nexon | Debug";
        values["FontName"] = "Segoe UI";
        values["FontSize"] = "16";
        values["HeadingSize"] = "29";
        values["WindowColor"] = "131921";
        values["PanelColor"] = "29313B";
        values["TextColor"] = "E6EEF7";
        values["AccentColor"] = "E8B352";
        try
        {
            if (readFile && File.Exists(file))
            {
                bool theme = false;
                foreach (string line in File.ReadAllLines(file))
                {
                    string row = line.Trim();
                    if (row.StartsWith("["))
                        theme = string.Equals(row, "[Theme]", StringComparison.OrdinalIgnoreCase);
                    else if (theme)
                    {
                        int index = row.IndexOf('=');
                        if (index > 0 && values.ContainsKey(row.Substring(0, index).Trim()))
                            values[row.Substring(0, index).Trim()] = row.Substring(index + 1).Trim();
                    }
                }
            }
            status.Text = readFile ? "Editing " + Path.GetFileName(file) : "Defaults loaded in preview.";
        }
        catch (Exception err) { status.Text = err.Message; }

        loading = true;
        foreach (var field in fields)
            field.Value.Text = values[field.Key];
        loading = false;
        UpdatePreview();
    }

    private void SaveTheme()
    {
        try
        {
            var text = new StringBuilder("[Theme]\r\n");
            foreach (var field in fields)
                text.Append(field.Key).Append('=').Append(field.Value.Text.Trim()).Append("\r\n");
            string temporary = file + ".new";
            File.WriteAllText(temporary, text.ToString(), Encoding.Unicode);
            if (File.Exists(file))
                File.Replace(temporary, file, null);
            else
                File.Move(temporary, file);
            status.Text = "Saved. The debug reloads the theme automatically.";
        }
        catch (Exception err) { status.Text = err.Message; }
    }

    private string AssetPath(string value)
    {
        return string.IsNullOrWhiteSpace(value) ? "" :
            Path.IsPathRooted(value) ? value : Path.Combine(Path.GetDirectoryName(file), value);
    }

    private void PickFile(string key)
    {
        using (var dialog = new OpenFileDialog())
        {
            dialog.Filter = key == "FontFile" ? "Font files|*.ttf;*.otf" : "Pictures|*.png;*.jpg;*.jpeg;*.bmp;*.gif";
            if (dialog.ShowDialog(this) != DialogResult.OK)
                return;
            fields[key].Text = dialog.FileName;
            if (key == "FontFile")
                using (var fonts = new PrivateFontCollection())
                    try
                    {
                        fonts.AddFontFile(dialog.FileName);
                        if (fonts.Families.Length != 0)
                            fields["FontName"].Text = fonts.Families[0].Name;
                    }
                    catch (Exception err) { status.Text = err.Message; }
        }
    }

    private void PickFont()
    {
        using (var dialog = new FontDialog())
        {
            if (dialog.ShowDialog(this) != DialogResult.OK)
                return;
            fields["FontName"].Text = dialog.Font.Name;
            fields["FontSize"].Text = ((int)Math.Round(dialog.Font.SizeInPoints * 96 / 72)).ToString();
        }
    }

    private Color ReadColor(string key, Color fallback)
    {
        int rgb;
        string value = fields[key].Text.Trim();
        return value.Length == 6 && int.TryParse(value, System.Globalization.NumberStyles.HexNumber,
                   System.Globalization.CultureInfo.InvariantCulture, out rgb) ? Color.FromArgb(255, Color.FromArgb(rgb)) : fallback;
    }

    private void PickColor(string key)
    {
        using (var dialog = new ColorDialog { Color = ReadColor(key, Color.White), FullOpen = true })
            if (dialog.ShowDialog(this) == DialogResult.OK)
                fields[key].Text = (dialog.Color.ToArgb() & 0xffffff).ToString("X6");
    }

    private void UpdatePreview()
    {
        foreach (string key in Assets)
        {
            if (key == "FontFile")
                continue;
            string path = AssetPath(fields[key].Text.Trim());
            string old;
            if (imagePaths.TryGetValue(key, out old) && old == path)
                continue;
            Image prior;
            if (images.TryGetValue(key, out prior))
                prior.Dispose();
            images.Remove(key);
            imagePaths[key] = path;
            if (!string.IsNullOrEmpty(path))
                try
                {
                    using (Image source = Image.FromFile(path))
                        images[key] = new Bitmap(source);
                }
                catch (Exception err) { status.Text = err.Message; }
        }
        preview.Invalidate();
    }

    private void Texture(Graphics g, string key, Rectangle rect, Color color)
    {
        using (var brush = new SolidBrush(color))
            g.FillRectangle(brush, rect);
        Image image;
        if (images.TryGetValue(key, out image))
            g.DrawImage(image, rect);
    }

    private int SizeOf(string key, int fallback, int low, int high)
    {
        int pixels;
        return int.TryParse(fields[key].Text, out pixels) ? Math.Max(low, Math.Min(high, pixels)) : fallback;
    }

    private Font PreviewFont(PrivateFontCollection fonts, int size, FontStyle style)
    {
        string name = fields["FontName"].Text;
        try
        {
            foreach (var family in fonts.Families)
                if (string.Equals(family.Name, name, StringComparison.OrdinalIgnoreCase))
                    return new Font(family, size, family.IsStyleAvailable(style) ? style : FontStyle.Regular, GraphicsUnit.Pixel);
            return new Font(name, size, style, GraphicsUnit.Pixel);
        }
        catch { return new Font("Segoe UI", size, style, GraphicsUnit.Pixel); }
    }

    private void PaintPreview(object sender, PaintEventArgs ev)
    {
        var g = ev.Graphics;
        var window = ReadColor("WindowColor", Color.FromArgb(19, 25, 33));
        var panel = ReadColor("PanelColor", Color.FromArgb(41, 49, 59));
        var text = ReadColor("TextColor", Color.White);
        var accent = ReadColor("AccentColor", Color.Goldenrod);
        var box = preview.ClientRectangle;
        Texture(g, "Background", box, window);
        Texture(g, "Header", new Rectangle(0, 0, box.Width, 72), panel);
        using (var line = new Pen(accent, 2))
            g.DrawLine(line, 0, 72, box.Width, 72);
        using (var fonts = new PrivateFontCollection())
        {
            var fontFile = AssetPath(fields["FontFile"].Text);
            if (!string.IsNullOrEmpty(fontFile))
                try { fonts.AddFontFile(fontFile); } catch { }
            using (var title = PreviewFont(fonts, SizeOf("HeadingSize", 29, 16, 48), FontStyle.Bold))
            using (var body = PreviewFont(fonts, SizeOf("FontSize", 16, 10, 23), FontStyle.Regular))
            using (var brush = new SolidBrush(text))
            {
                g.DrawString(fields["Caption"].Text, title, brush, new RectangleF(14, 12, box.Width - 28, 54));
                string[] labels = { "Switch on", "Switch off", "Action button" };
                for (int i = 0; i < labels.Length; i++)
                {
                    var button = new Rectangle(14, 97 + i * 44, Math.Max(120, box.Width - 28), 33);
                    Texture(g, "Button", button, panel);
                    g.DrawString(labels[i], body, brush, button.X + 8, button.Y + 7);
                    if (i < 2)
                        Texture(g, i == 0 ? "SwitchOn" : "SwitchOff",
                                new Rectangle(button.Right - 48, button.Y + 9, 36, 16),
                                i == 0 ? accent : Color.DimGray);
                }
            }
        }
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing)
            foreach (var image in images.Values)
                image.Dispose();
        base.Dispose(disposing);
    }

    [STAThread]
    private static void Main(string[] args)
    {
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        string file = args.Length > 0 ? args[0] : Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "debug-theme.ini");
        Application.Run(new ThemeEditor(file));
    }
}
