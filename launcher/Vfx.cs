using System;
using System.IO;
using System.Text.RegularExpressions;
using Microsoft.Win32;

namespace CsnzLauncher
{
    // The game's VFX (Options > Video > VFX): deferred shading, shadows and light on the maps made for it (cs_italy, cs_assault,
    // de_dust, dm_skygarden...). Compiling its shaders closes the game inside AMD's driver on a Radeon RX 9060 XT, in the first
    // seconds of every match on those maps and on no other (#339). The game's crash log says whether the map was drawn with them
    // (botassist's vfx_guard.inl), and the player is offered to turn them off: it's the game's own setting, kept for this Windows
    // user, and the game's options turn it on again.
    public static class Vfx
    {
        const string Settings = @"Software\Nexon\CStrike-Online\Settings", Name = "hwadvanced";
        const int All = 15; // what the game takes when it isn't there: 1 the VFX, 2 to 8 what goes with them

        // the map, when the last crash since then was on one drawn with VFX. Null: it wasn't, or no crash
        public static string MapOfCrash(string game, DateTime since)
        {
            try { return MapIn(LogBundle.EndOf(LogBundle.CrashLog(game)), since); }
            catch (Exception) { return null; }
        }
        internal static string MapIn(string text, DateTime since)
        {
            var last = Graphics3D.LastCrash(text, since);
            if (last == null)
                return null;
            var m = Regex.Match(text.Substring(last.Index), @"^  VFX were on, and (\S+) has them", RegexOptions.Multiline);
            return m.Success ? m.Groups[1].Value : null;
        }

        public static bool On
        {
            get
            {
                using (var k = Registry.CurrentUser.OpenSubKey(Settings))
                    return ((k?.GetValue(Name) as int? ?? All) & 1) != 0;
            }
        }
        public static void TurnOff()
        {
            using (var k = Registry.CurrentUser.CreateSubKey(Settings))
                k.SetValue(Name, (k.GetValue(Name) as int? ?? All) & ~1, RegistryValueKind.DWord);
        }
    }
}
