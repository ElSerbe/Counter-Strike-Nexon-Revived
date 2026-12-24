using System;
using System.Text.RegularExpressions;

namespace CsnzLauncher
{
    // What a report says about who sends it and who they played with, out of the copies of the logs that go in it (the logs
    // themselves stay as they are): the Windows user's folder, Steam ids, internet addresses, e-mails, passwords and keys.
    // What's left is enough to follow a problem: the end of an id tells the players apart, the start of an address its kind.
    // The idea is Loner-Strike's, whose reports leave them out too
    public static class PrivateData
    {
        const RegexOptions Any = RegexOptions.IgnoreCase | RegexOptions.CultureInvariant | RegexOptions.Compiled;
        static readonly Regex UserFolder = new Regex(@"([a-z]:(?:\\|/)+users(?:\\|/)+|(?<![\w.])/home/|(?<![\w.])/users/)(?!public\b|deck\b|steamuser\b)[^\\/\r\n"":*?<>|]+", Any);
        static readonly Regex SteamId = new Regex(@"(?<!\d)7656119\d{6}(\d{4})(?!\d)", RegexOptions.Compiled);
        static readonly Regex Address = new Regex(@"(?<![\d.])(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})(?![\d.])", RegexOptions.Compiled);
        static readonly Regex Address6 = new Regex(@"(?<![0-9a-f:])([0-9a-f]{1,4}:[0-9a-f]{1,4}):(?:[0-9a-f]{0,4}:){2,6}[0-9a-f]{1,4}(?![0-9a-f:])", Any);
        static readonly Regex Mail = new Regex(@"(?<![\w.+\-])[\w.+\-]+@[\w\-]+(?:\.[\w\-]+)+", Any);
        static readonly Regex Secret = new Regex(@"\b(pass(?:word|wd)?|token|secret|api_?key|authorization)(""?\s*[=:]\s*""?(?:bearer\s+)?)[^\s"",;]+", Any);

        public static string Hide(string text)
        {
            if (string.IsNullOrEmpty(text))
                return text;
            text = UserFolder.Replace(text, m => m.Groups[1].Value + "(user)");
            text = SteamId.Replace(text, m => "steam-" + m.Groups[1].Value);
            text = Address.Replace(text, HideAddress);
            text = Address6.Replace(text, m => m.Groups[1].Value + ":(hidden)");
            if (text.IndexOf('@') >= 0)
                text = Mail.Replace(text, "(e-mail)");
            return Secret.Replace(text, m => m.Groups[1].Value + m.Groups[2].Value + "(hidden)");
        }

        // this PC's own and the home network's say nothing about anyone, and matter for LAN play; a version (0.45.0.0) isn't one
        static string HideAddress(Match m)
        {
            int a = int.Parse(m.Groups[1].Value), b = int.Parse(m.Groups[2].Value), c = int.Parse(m.Groups[3].Value), d = int.Parse(m.Groups[4].Value);
            if (a > 255 || b > 255 || c > 255 || d > 255 || a == 0 || a == 10 || a == 127 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b < 32) ||
                (a == 169 && b == 254) || a >= 224 || (c == 0 && d == 0))
                return m.Value;
            return a + "." + b + ".x.x";
        }
    }
}
