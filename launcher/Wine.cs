// Wine and Proton (Linux, Steam Deck, #18, #73): the launcher runs in a Wine prefix as a Windows program, but some of
// its Windows steps mean nothing there or fail. The hosts file of the prefix isn't read (Wine asks Linux for names; the
// patches send the game's own servers to 127.0.0.1, and Linux's /etc/hosts can block the rest of the hosts block's
// addresses), Windows Firewall rules don't exist, every program in the prefix already has the same rights (no "runas"
// prompt to show), Windows display scaling isn't Wine's, and Steam is Linux's, with its libraries outside the prefix
// (drive Z: is Linux's /). Everything here is false and null on Windows, so its behaviour doesn't change there.
using System;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;

namespace CsnzLauncher
{
    static class Wine
    {
        // Wine's own exports in ntdll.dll; Windows' ntdll doesn't have them (EntryPointNotFoundException)
        [DllImport("ntdll.dll", CallingConvention = CallingConvention.Cdecl)] static extern IntPtr wine_get_version();
        [DllImport("ntdll.dll", CallingConvention = CallingConvention.Cdecl)] static extern IntPtr wine_get_build_id();
        [DllImport("ntdll.dll", CallingConvention = CallingConvention.Cdecl)] static extern void wine_get_host_version(out IntPtr sysname, out IntPtr release);

        static readonly Lazy<string> version = new Lazy<string>(() =>
        {
            try { return Marshal.PtrToStringAnsi(wine_get_version()); }
            catch { return null; }
        });

        // Wine's version ("9.0"), or null on Windows
        public static string Version => version.Value;
        public static bool Running => Version != null;

        // for the logs and problem reports: "Wine 9.0 (wine-9.0 (Proton-9.0-4)), Linux 6.5.0-valve22-1"
        public static string Describe()
        {
            if (!Running)
                return null;
            var text = "Wine " + Version;
            try { text += " (" + Marshal.PtrToStringAnsi(wine_get_build_id()) + ")"; } catch { }
            try
            {
                wine_get_host_version(out var sys, out var release);
                text += ", " + Marshal.PtrToStringAnsi(sys) + " " + Marshal.PtrToStringAnsi(release);
            }
            catch { }
            return text;
        }

        // a Steam Deck: SteamOS's Steam sets SteamDeck=1 for the games and programs it starts
        public static bool SteamDeck => Running && Environment.GetEnvironmentVariable("SteamDeck") == "1";

        // for problem reports and logs: "Windows", or "Linux through Wine/Proton (...)", with the Steam Deck said
        public static string Platform() =>
            !Running ? "Windows" : (SteamDeck ? "Steam Deck" : "Linux") + " through Wine/Proton (" + Describe() + ")";

        // a Linux path as the prefix sees it: drive Z: is Linux's root in Wine and Proton
        public static string FromLinux(string path) => path.StartsWith("/") ? "Z:" + path.Replace('/', '\\') : path;

        // Linux's Steam folder (where steamapps\libraryfolders.vdf is), or null. Proton started by Steam gives its path
        // in STEAM_COMPAT_CLIENT_INSTALL_PATH (umu-run leaves it empty); otherwise the usual places in the Linux home:
        // ~/.local/share/Steam (Steam Deck, most distributions), ~/.steam/steam (older installs) and the Flatpak's.
        public static string SteamDir()
        {
            if (!Running)
                return null;
            // newer Wine (Proton 11) hands Linux's HOME to Windows programs as WINE_HOST_HOME, older Wine as HOME
            var home = Environment.GetEnvironmentVariable("WINE_HOST_HOME") ?? Environment.GetEnvironmentVariable("HOME");
            var candidates = new[]
            {
                Environment.GetEnvironmentVariable("STEAM_COMPAT_CLIENT_INSTALL_PATH"),
                home == null ? null : home + "/.local/share/Steam",
                home == null ? null : home + "/.steam/steam",
                home == null ? null : home + "/.var/app/com.valvesoftware.Steam/.local/share/Steam",
            };
            foreach (var dir in candidates.Where(c => !string.IsNullOrEmpty(c) && c.StartsWith("/")).Select(FromLinux))
            {
                try
                {
                    if (File.Exists(Path.Combine(dir, "steamapps", "libraryfolders.vdf")))
                        return dir.TrimEnd('\\');
                }
                catch { }
            }
            return null;
        }
    }
}
