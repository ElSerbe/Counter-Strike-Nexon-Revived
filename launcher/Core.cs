// The launcher's work, without the window: settings, GitHub releases, the game's folder, the patches, the hosts block,
// the server certificate, the local server and the game. Every step logs through a callback.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Net.Http;
using System.Net.Http.Headers;
using System.Net.NetworkInformation;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.Win32;

namespace CsnzLauncher
{
    public delegate void Logger(string line);

    public static class Paths
    {
        public static readonly string Root = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
        public static string Mod => Path.Combine(Root, "mod");
        public static string SettingsFile => Path.Combine(Root, "launcher.json");
        public static string LogDir => Path.Combine(Mod, "logs");
        public static string VersionFile => Path.Combine(Mod, "VERSION");
        public static string PatchList => Path.Combine(Mod, "patches.json");
        public static string ServerBin => Path.Combine(Mod, "server", "CSNZ_Server", "bin");
        public static string BackupBin => Path.Combine(Mod, "backup", "original", "Bin");
        public static string BridgeExe => Path.Combine(Mod, "tools", "steambridge", "out", "CSNZ-SteamBridge.exe");
        public static string KeptSettings => Path.Combine(Mod, "backup", "settings");
        // a Git checkout of the project: updating would overwrite the sources
        public static bool IsDevCheckout => Directory.Exists(Path.Combine(Root, ".git"));

        public static Version InstalledVersion()
        {
            try { return ParseVersion(File.ReadAllText(VersionFile)); } catch { return null; }
        }
        public static Version ParseVersion(string s)
        {
            s = (s ?? "").Trim().TrimStart('v', 'V');
            return Version.TryParse(s, out var v) ? v : null;
        }
        public static Version LauncherVersion => typeof(Paths).Assembly.GetName().Version;
    }

    // ------------------------------------------------------------ settings (launcher.json next to the exe)
    public class Settings
    {
        public string GamePath = "";
        public string TokenProtected = ""; // a GitHub token, encrypted for this Windows user (DPAPI)
        public string PatchedWith = "";     // the mod's version that last patched the game ("": not patched by this launcher)
        public bool OnlinePlay = true;      // Steam / online lobby in the bridge (offline play works without it)
        public bool LanPlay;                // local network discovery & direct LAN links (works offline and alongside Steam); off
                                            // by default: it listens on the network, so Windows asks about its firewall
        public string LanPeers = "";        // optional comma-separated direct IP[:port] hosts for routed subnets / VPNs
        public bool DetailedLogs = true;    // the server and the Steam bridge log every packet (--verbose), for bug reports (on by default from v1.1.45)
        public bool DetailedLogsDefaulted;  // v1.1.45 turned detailed logs on once for settings saved before it
        public int Fov;                     // the game's field of view (default_fov): 0 = the game's own (90)
        public bool FpsUncapped;            // fps_max 1000 instead of the game's 101
        public bool MusicOff = false;       // More > the launcher music: never plays when true
        public bool PicturesAsked = false;  // the "extract the pictures?" question was shown once (yes or no): not again
        public string PicturesRefreshAsked = ""; // the mod version whose new shop items' pictures were offered (once per version)
        public bool HostsSkipped;            // Windows didn't let the hosts file be written and the player said to play without the block (#452)
        public bool AntivirusInfoShown = false; // the antivirus explanation was shown on the first start (More shows it again)
        public bool AutoCheckUpdates = true; // GitHub is asked for a new release on start and every hour while open (More)
        public bool AutoUpdate = true;       // ...and a new release is installed by itself when nothing of ours runs (More)
        public bool PlayDataOn;              // More > Share my play data: botassist records the player's play (PlayData.cs); off by default
        public bool PlayDataConsent;         // ...the player agreed to it once (asked the first time it's turned on)
        public bool PlayDataOthers;          // ...and the other people of the rooms hosted here are recorded too (they're told in the match)
        public bool PlayDataOthersAsked;     // asked once, also to who agreed before there was such a thing
        public string LauncherLanguage = ""; // More > Launcher language (Lang.cs): en, es, vi; empty: Windows' own when there's one
        public string Translation = "";      // the language button > Translation of the new content (Translations.cs): a file of Translations\, empty: English
        public bool TranslationRecord;       // what had no translation is written down while playing
        public string GameLanguage = "";     // More > Game language: na_en, na_de... passed as -lang; empty: Steam's language
        public string ModsFolder = "";       // Mods > Mods folder (ModsFolder.cs): "launcher", "game" or a folder; empty: next to the launcher, or where they already are
        public bool ShareOwnMods = true;     // Mods window: players of this PC's rooms can get the mods that are only on this PC (SessionMods.cs)
        public string Voice = "";            // More > Character voices (NewContent.cs): zh, ko; empty: the game's own
        public bool PluginsOn;               // More > Server plugins (Plugins.cs): AMX Mod X in the rooms this PC hosts; off by default
        public string PluginsAllowed = "";   // the mods whose plugins the player let in, or not (ModPlugins.cs)
        public string LaunchArgs = "";       // More > Launch options: extra parameters for the game's command line (-debug, -nomutex...)

        public static Settings Load()
        {
            try
            {
                if (File.Exists(Paths.SettingsFile))
                {
                    var s = MiniJson.Deserialize<Settings>(File.ReadAllText(Paths.SettingsFile)) ?? new Settings();
                    if (!s.DetailedLogsDefaulted)
                    {
                        s.DetailedLogs = true; // the user's call (2026-11-24): bug reports need them
                        s.DetailedLogsDefaulted = true;
                        try { s.Save(); } catch { }
                    }
                    return s;
                }
            }
            catch { }
            return new Settings();
        }
        public void Save() => File.WriteAllText(Paths.SettingsFile, MiniJson.Serialize(this));

        public string Token
        {
            get
            {
                if (string.IsNullOrEmpty(TokenProtected))
                    return "";
                try
                {
                    var raw = ProtectedData.Unprotect(Convert.FromBase64String(TokenProtected), null, DataProtectionScope.CurrentUser);
                    return Encoding.UTF8.GetString(raw);
                }
                catch { return ""; }
            }
            set
            {
                TokenProtected = string.IsNullOrWhiteSpace(value) ? "" :
                    Convert.ToBase64String(ProtectedData.Protect(Encoding.UTF8.GetBytes(value.Trim()), null, DataProtectionScope.CurrentUser));
            }
        }
    }

    // ------------------------------------------------------------ GitHub releases
    public class ReleaseAsset
    {
        public string Name, ApiUrl;
        public long Size;
        public string Sha256 = ""; // as GitHub worked it out when the file was uploaded
    }
    public class ReleaseInfo
    {
        public string Tag, Notes;
        public Version Version;
        public List<ReleaseAsset> Assets = new List<ReleaseAsset>();
        public ReleaseAsset Find(Func<string, bool> match) => Assets.FirstOrDefault(a => match(a.Name));

        public static string NotNewer; // the release whose launcher, once downloaded, turned out no newer than this one

        // it brings a launcher newer than this one. Never when that's this very file or was no newer once here, whatever its release
        // says: 2.3.0 went out for two hours with a launcher that called itself 1.0.0, so it updated to itself, started again and did
        // the same, until GitHub stopped answering (#367)
        public bool LauncherNewer
        {
            get
            {
                if (Version == null || Version <= Paths.LauncherVersion || (Tag != null && Tag == NotNewer))
                    return false;
                var exe = Find(n => n.EndsWith(".exe", StringComparison.OrdinalIgnoreCase));
                return exe == null || string.IsNullOrEmpty(exe.Sha256) || !exe.Sha256.Equals(Antivirus.LauncherSha256(), StringComparison.OrdinalIgnoreCase);
            }
        }
    }

    public static class GitHub
    {
        public const string Owner = "ElSerbe", Repo = "Counter-Strike-Nexon-Revived";
        public static string PageUrl => $"https://github.com/{Owner}/{Repo}";

        static GitHub()
        {
            ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
        }

        // an optional token (the repository is public): the one saved in the launcher, GH_TOKEN / GITHUB_TOKEN, or the GitHub CLI's
        public static string FindToken(Settings settings, out string source)
        {
            source = "none";
            var t = settings.Token;
            if (!string.IsNullOrEmpty(t)) { source = "saved in the launcher"; return t; }
            foreach (var name in new[] { "GH_TOKEN", "GITHUB_TOKEN" })
            {
                t = Environment.GetEnvironmentVariable(name);
                if (!string.IsNullOrEmpty(t)) { source = name; return t.Trim(); }
            }
            try
            {
                var psi = new ProcessStartInfo("gh", "auth token") { UseShellExecute = false, RedirectStandardOutput = true, RedirectStandardError = true, CreateNoWindow = true };
                using (var p = Process.Start(psi))
                {
                    var output = p.StandardOutput.ReadToEnd().Trim();
                    p.WaitForExit(5000);
                    if (p.ExitCode == 0 && output.Length > 10) { source = "GitHub CLI (gh)"; return output; }
                }
            }
            catch { }
            return "";
        }

        static HttpClient Client(string token, bool redirects = true)
        {
            var c = new HttpClient(new HttpClientHandler { AllowAutoRedirect = redirects }) { Timeout = TimeSpan.FromMinutes(30) };
            c.DefaultRequestHeaders.UserAgent.ParseAdd("CSNZ-Revived-Launcher/" + Paths.LauncherVersion);
            if (!string.IsNullOrEmpty(token))
                c.DefaultRequestHeaders.Authorization = new AuthenticationHeaderValue("Bearer", token);
            return c;
        }

        public static async Task<ReleaseInfo> Latest(string token)
        {
            using (var c = Client(token))
            {
                var req = new HttpRequestMessage(HttpMethod.Get, $"https://api.github.com/repos/{Owner}/{Repo}/releases/latest");
                req.Headers.Accept.ParseAdd("application/vnd.github+json");
                var res = await c.SendAsync(req);
                if (res.StatusCode == HttpStatusCode.NotFound)
                    throw new Exception(string.IsNullOrEmpty(token)
                        ? "No release found on GitHub (or GitHub can't be reached right now)."
                        : "No release found (or this token can't read the repository).");
                // a token that GitHub refuses (an old GH_TOKEN or GitHub CLI login, issue #14): the repository is public, so
                // the launcher asks again without one (it used to point at a "More > GitHub token" item that doesn't exist)
                if (res.StatusCode == HttpStatusCode.Unauthorized && !string.IsNullOrEmpty(token))
                {
                    RefusedToken = token;
                    return await Latest("");
                }
                // too many questions from this connection (60 an hour, for everybody behind the same address), or its API is down:
                // the project's page says which release is the last one, and its files have known names
                if (res.StatusCode == HttpStatusCode.Forbidden || (int)res.StatusCode == 429 || (int)res.StatusCode >= 500)
                {
                    var page = await LatestFromPage();
                    if (page != null)
                        return page;
                    if (res.Headers.TryGetValues("X-RateLimit-Remaining", out var left) && left.FirstOrDefault() == "0" &&
                        res.Headers.TryGetValues("X-RateLimit-Reset", out var reset) && long.TryParse(reset.FirstOrDefault(), out var at))
                        throw new Exception(Lang.F("GitHub takes no more questions from this connection until {0}.",
                            DateTimeOffset.FromUnixTimeSeconds(at).ToLocalTime().ToString("HH:mm")));
                }
                res.EnsureSuccessStatusCode();
                var json = MiniJson.Deserialize<Dictionary<string, object>>(await res.Content.ReadAsStringAsync());
                var info = new ReleaseInfo { Tag = json["tag_name"] as string, Notes = json.ContainsKey("body") ? json["body"] as string : "" };
                info.Version = Paths.ParseVersion(info.Tag);
                foreach (Dictionary<string, object> a in (System.Collections.IEnumerable)json["assets"])
                    info.Assets.Add(new ReleaseAsset { Name = (string)a["name"], ApiUrl = (string)a["url"], Size = Convert.ToInt64(a["size"]),
                        Sha256 = a.TryGetValue("digest", out var d) && d is string s && s.StartsWith("sha256:") ? s.Substring(7) : "" });
                return info;
            }
        }

        static async Task<ReleaseInfo> LatestFromPage()
        {
            try
            {
                using (var c = Client(null, false))
                using (var req = new HttpRequestMessage(HttpMethod.Head, PageUrl + "/releases/latest"))
                using (var res = await c.SendAsync(req))
                {
                    var to = System.Text.RegularExpressions.Regex.Match(res.Headers.Location?.ToString() ?? "", @"/releases/tag/(v?[0-9]+(?:\.[0-9]+){1,3})\z");
                    var info = new ReleaseInfo { Tag = to.Groups[1].Value, Notes = "" };
                    info.Version = to.Success ? Paths.ParseVersion(info.Tag) : null;
                    if (info.Version == null)
                        return null;
                    foreach (var name in new[] { "CSNZ-Revived-" + info.Tag.TrimStart('v') + ".zip", "CSNZ-Revived-Launcher.exe" })
                        info.Assets.Add(new ReleaseAsset { Name = name, ApiUrl = $"{PageUrl}/releases/download/{info.Tag}/{name}" });
                    return info;
                }
            }
            catch { return null; }
        }

        // a release asset: the API answers with a redirect to a signed download link, which must be fetched without the token
        // the token GitHub refused this session: not sent again (Latest drops it and asks without one)
        static string RefusedToken;

        public static async Task Download(ReleaseAsset asset, string token, string path, Logger log)
        {
            if (token == RefusedToken)
                token = "";
            string url;
            using (var c = Client(token, false))
            {
                var req = new HttpRequestMessage(HttpMethod.Get, asset.ApiUrl);
                req.Headers.Accept.ParseAdd("application/octet-stream");
                var res = await c.SendAsync(req);
                if (res.StatusCode == HttpStatusCode.Unauthorized && !string.IsNullOrEmpty(token))
                {
                    RefusedToken = token;
                    await Download(asset, "", path, log);
                    return;
                }
                if ((int)res.StatusCode >= 300 && (int)res.StatusCode < 400 && res.Headers.Location != null)
                    url = res.Headers.Location.ToString();
                else
                {
                    res.EnsureSuccessStatusCode();
                    using (var f = File.Create(path))
                        await res.Content.CopyToAsync(f);
                    return;
                }
            }
            using (var c = Client(null))
            using (var res = await c.GetAsync(url, HttpCompletionOption.ResponseHeadersRead))
            {
                res.EnsureSuccessStatusCode();
                long size = asset.Size > 0 ? asset.Size : res.Content.Headers.ContentLength ?? 0;
                using (var input = await res.Content.ReadAsStreamAsync())
                using (var f = File.Create(path))
                {
                    var buf = new byte[1 << 16];
                    long done = 0, next = 0;
                    int n;
                    while ((n = await input.ReadAsync(buf, 0, buf.Length)) > 0)
                    {
                        await f.WriteAsync(buf, 0, n);
                        done += n;
                        if (done >= next)
                        {
                            log($"  {asset.Name}: {done / 1048576} of {Math.Max(1, size / 1048576)} MB");
                            next = done + 16 * 1048576;
                        }
                    }
                }
            }
            // (whole, and the file that was published)
            if (!string.IsNullOrEmpty(asset.Sha256))
            {
                string sum;
                using (var sha = SHA256.Create())
                using (var f = File.OpenRead(path))
                    sum = string.Concat(sha.ComputeHash(f).Select(b => b.ToString("x2")));
                if (!sum.Equals(asset.Sha256, StringComparison.OrdinalIgnoreCase))
                {
                    File.Delete(path);
                    throw new Exception(Lang.F("{0} didn't arrive whole. Try again.", asset.Name));
                }
            }
        }
    }

    // ------------------------------------------------------------ installing a release of the mod
    public static class Installer
    {
        // the player's state: kept when an update brings its own copy
        static readonly string[] KeepIfPresent =
        {
            "mod/server/CSNZ_Server/bin/Data/BotPresets.json",
            "mod/server/CSNZ_Server/bin/Data/BingoState.json",
            "mod/server/CSNZ_Server/bin/Data/ZSRiftState.json",
            "mod/server/CSNZ_Server/bin/Data/botnames.txt",
        };

        public static void InstallZip(string zip, Logger log)
        {
            int kept = 0, written;
            var parts = new List<SafeInstall.Part>();
            using (var archive = ZipFile.OpenRead(zip))
            {
                foreach (var entry in archive.Entries)
                {
                    var name = entry.FullName.Replace('\\', '/');
                    if (!name.StartsWith("mod/") || name.Contains(".."))
                        continue;
                    var dest = Path.Combine(Paths.Root, name.Replace('/', '\\'));
                    if (name.EndsWith("/"))
                    {
                        Directory.CreateDirectory(dest);
                        continue;
                    }
                    if (File.Exists(dest) && KeepIfPresent.Contains(name, StringComparer.OrdinalIgnoreCase))
                    {
                        kept++;
                        continue;
                    }
                    parts.Add(new SafeInstall.Part { Name = name, Dest = dest, Entry = entry });
                }
                written = SafeInstall.Install(parts, log); // all or none
            }
            log($"Installed {written} files ({kept} of your own kept).");
        }
    }

    // ------------------------------------------------------------ the game's folder
    public static class GameLocator
    {
        // Counter-Strike Nexon on Steam
        public const int AppId = 273110;
        public static string StorePage => $"https://store.steampowered.com/app/{AppId}/";
        public static string InstallCommand => $"steam://install/{AppId}";
        public static string RunCommand => $"steam://run/{AppId}";
        public static string VerifyCommand => $"steam://validate/{AppId}";
        public const string SteamDownload = "https://store.steampowered.com/about/";

        public static bool IsGame(string dir) => !string.IsNullOrEmpty(dir) && File.Exists(Path.Combine(dir, "Bin", "cstrike-online.exe"));

        // Steam's own folder, or null when Steam isn't installed
        public static string SteamDir()
        {
            // Wine/Proton: Linux's Steam, outside the prefix (the prefix's own registry points at Proton's stand-in)
            var linux = Wine.SteamDir();
            if (linux != null)
                return linux;
            foreach (var (hive, key, value) in new[] {
                (Registry.CurrentUser, @"Software\Valve\Steam", "SteamPath"),
                (Registry.LocalMachine, @"SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath"),
                (Registry.LocalMachine, @"SOFTWARE\Valve\Steam", "InstallPath") })
            {
                try
                {
                    using (var k = hive.OpenSubKey(key))
                        if (k?.GetValue(value) is string s && File.Exists(Path.Combine(s, "steam.exe")))
                            return s.Replace('/', '\\');
                }
                catch { }
            }
            return null;
        }

        // every Steam library folder (Steam's own and the ones in libraryfolders.vdf)
        public static List<string> Libraries()
        {
            var libs = new List<string>();
            var steam = SteamDir();
            if (steam == null)
                return libs;
            libs.Add(steam);
            var vdf = Path.Combine(steam, "steamapps", "libraryfolders.vdf");
            try
            {
                if (File.Exists(vdf))
                    foreach (var line in File.ReadAllLines(vdf))
                    {
                        var parts = line.Trim().Split('"');
                        if (parts.Length >= 4 && parts[1] == "path")
                            libs.Add(Wine.FromLinux(parts[3].Replace(@"\\", @"\"))); // Linux's Steam writes /home/deck/..., /run/media/... (SD card)
                    }
            }
            catch { }
            return libs.Distinct(StringComparer.OrdinalIgnoreCase).Where(Directory.Exists).ToList();
        }

        // a "key" "value" line of a Steam .acf file
        static string AcfValue(string acf, string key)
        {
            foreach (var line in File.ReadAllLines(acf))
            {
                var parts = line.Trim().Split('"');
                if (parts.Length >= 4 && parts[1].Equals(key, StringComparison.OrdinalIgnoreCase))
                    return parts[3];
            }
            return null;
        }

        // Steam knows the game (its appmanifest) but its files aren't all there yet: Steam is still downloading it
        public static string Downloading()
        {
            foreach (var lib in Libraries())
            {
                var acf = Path.Combine(lib, "steamapps", $"appmanifest_{AppId}.acf");
                try
                {
                    if (File.Exists(acf))
                    {
                        var dir = Path.Combine(lib, "steamapps", "common", AcfValue(acf, "installdir") ?? "CSNZ");
                        if (!IsGame(dir) || AcfValue(acf, "StateFlags") != "4")
                            return dir;
                    }
                }
                catch { }
            }
            return null;
        }

        // Steam's build number of the installed game, for the log
        public static string BuildId(string game)
        {
            try
            {
                var acf = Path.Combine(Path.GetDirectoryName(Path.GetDirectoryName(game)), $"appmanifest_{AppId}.acf");
                return File.Exists(acf) ? AcfValue(acf, "buildid") : null;
            }
            catch { return null; }
        }

        public static string Find()
        {
            var libs = Libraries();
            // the app's manifest says which folder Steam installed it in
            foreach (var lib in libs)
            {
                var acf = Path.Combine(lib, "steamapps", $"appmanifest_{AppId}.acf");
                try
                {
                    if (File.Exists(acf))
                    {
                        var dir = Path.Combine(lib, "steamapps", "common", AcfValue(acf, "installdir") ?? "CSNZ");
                        if (IsGame(dir))
                            return dir;
                    }
                }
                catch { }
            }
            foreach (var lib in libs)
            {
                var dir = Path.Combine(lib, "steamapps", "common", "CSNZ");
                if (IsGame(dir))
                    return dir;
            }
            // Steam's uninstall entry for the game (app 273110)
            foreach (var key in new[] { @"SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 273110",
                                        @"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 273110" })
            {
                try
                {
                    using (var k = Registry.LocalMachine.OpenSubKey(key))
                        if (k?.GetValue("InstallLocation") is string s && IsGame(s))
                            return s;
                }
                catch { }
            }
            return null;
        }
    }

    // ------------------------------------------------------------ the client patches (patches.json, made by tools/release/build_release.py)
    public class PatchList
    {
        public class Patch { public string file, orig, @new, note; public long offset; public string va; public List<string> prev = new List<string>(); }
        public class Extra { public string src, dst; public bool overwrite; }
        public string version;
        public List<Patch> patches = new List<Patch>();
        public List<Extra> files = new List<Extra>();

        public static PatchList Load() => MiniJson.File<PatchList>(Paths.PatchList);
    }

    public static class Patcher
    {
        // Outdated: an older release's bytes at a place whose patch changed since (rewritten by Apply)
        public enum State { Original, Patched, Different, Outdated }

        static byte[] Hex(string s)
        {
            var b = new byte[s.Length / 2];
            for (int i = 0; i < b.Length; i++)
                b[i] = Convert.ToByte(s.Substring(i * 2, 2), 16);
            return b;
        }

        static State Check(FileStream f, PatchList.Patch p)
        {
            var orig = Hex(p.orig);
            var neu = Hex(p.@new);
            var cur = new byte[orig.Length];
            f.Seek(p.offset, SeekOrigin.Begin);
            if (f.Read(cur, 0, cur.Length) != cur.Length)
                return State.Different;
            if (cur.SequenceEqual(orig))
                return State.Original;
            // patched: the new bytes first, the original ones after them
            if (cur.Take(neu.Length).SequenceEqual(neu) && cur.Skip(neu.Length).SequenceEqual(orig.Skip(neu.Length)))
                return State.Patched;
            foreach (var old in (p.prev ?? new List<string>()).Select(Hex))
                if (cur.Take(old.Length).SequenceEqual(old) && cur.Skip(old.Length).SequenceEqual(orig.Skip(old.Length)))
                    return State.Outdated;
            return State.Different;
        }

        static Dictionary<string, List<State>> Survey(string bin, PatchList list)
        {
            var states = new Dictionary<string, List<State>>(StringComparer.OrdinalIgnoreCase);
            foreach (var group in list.patches.GroupBy(p => p.file, StringComparer.OrdinalIgnoreCase))
            {
                var path = Path.Combine(bin, group.Key);
                var s = new List<State>();
                if (!File.Exists(path))
                    s.Add(State.Different);
                else
                    using (var f = File.OpenRead(path))
                        foreach (var p in group)
                            s.Add(Check(f, p));
                states[group.Key] = s;
            }
            return states;
        }

        // copies of the untouched files, for "Restore the original game" (refreshed after a Steam update)
        static void Backup(string bin, Dictionary<string, List<State>> states, Logger log)
        {
            Directory.CreateDirectory(Paths.BackupBin);
            foreach (var kv in states)
            {
                if (!kv.Value.All(s => s == State.Original))
                    continue;
                var src = Path.Combine(bin, kv.Key);
                var dst = Path.Combine(Paths.BackupBin, kv.Key);
                var fi = new FileInfo(src);
                var bi = new FileInfo(dst);
                if (bi.Exists && bi.Length == fi.Length && bi.LastWriteTimeUtc == fi.LastWriteTimeUtc)
                    continue;
                File.Copy(src, dst, true);
                log($"  backed up {kv.Key}");
            }
        }

        public static string Status(string game)
        {
            var list = PatchList.Load();
            var states = Survey(Path.Combine(game, "Bin"), list);
            int patched = states.Values.Sum(v => v.Count(s => s == State.Patched)), original = states.Values.Sum(v => v.Count(s => s == State.Original));
            int different = states.Values.Sum(v => v.Count(s => s == State.Different));
            return different > 0 ? $"{different} patch places don't match this game version" : original == 0 ? "patched" : patched == 0 ? "original" : "partly patched";
        }

        // the game as a whole, for the window
        public enum GameState { NoMod, Original, Patched, Partly, Mismatch, Outdated }

        public static GameState Check(string game)
        {
            if (!File.Exists(Paths.PatchList))
                return GameState.NoMod;
            var list = PatchList.Load();
            var bin = Path.Combine(game, "Bin");
            var all = Survey(bin, list).Values.SelectMany(v => v).ToList();
            if (all.Contains(State.Different))
            {
                // a file the mod patched but Steam changed since: Restore can still put the backup back only if it's ours
                return GameState.Mismatch;
            }
            bool filesIn = list.files.Where(x => x.overwrite).All(x => File.Exists(Path.Combine(bin, x.dst.Replace('/', '\\'))));
            if (all.Contains(State.Outdated))
                return GameState.Outdated;
            if (all.All(s => s == State.Patched))
                return filesIn ? GameState.Patched : GameState.Partly;
            if (all.All(s => s == State.Original))
                return list.files.Any(x => x.overwrite && File.Exists(Path.Combine(bin, x.dst.Replace('/', '\\')))) ? GameState.Partly : GameState.Original;
            return GameState.Partly;
        }

        // a map's drawn links (botassist_nav\<map>.links) once the player has saved a mesh of his own for it with the navigation
        // mesh editor (<map>.nav): they go with that mesh, so the mod's copy doesn't replace them and unpatching leaves them
        static bool PlayersOwn(string bin, PatchList.Extra x)
        {
            return x.dst.StartsWith("botassist_nav/") && x.dst.EndsWith(".links") &&
                   File.Exists(Path.Combine(bin, Path.ChangeExtension(x.dst.Replace('/', '\\'), ".nav")));
        }

        // the game's own files that the mod changes and aren't there any more: a changed file loses its maker's signature, and an
        // antivirus may take it away (#307). The launcher said Steam had updated the game, and to look for an update of the mod
        public static List<string> Gone(string game)
        {
            if (!File.Exists(Paths.PatchList))
                return new List<string>();
            var bin = Path.Combine(game, "Bin");
            return PatchList.Load().patches.Select(p => p.file).Distinct(StringComparer.OrdinalIgnoreCase)
                .Where(f => !File.Exists(Path.Combine(bin, f))).ToList();
        }

        // the backup has that file as the game had it, for this version of the mod
        public static bool HasCopy(string file)
        {
            var path = Path.Combine(Paths.BackupBin, file);
            if (!File.Exists(path))
                return false;
            using (var f = File.OpenRead(path))
                return PatchList.Load().patches.Where(p => p.file.Equals(file, StringComparison.OrdinalIgnoreCase)).All(p => Check(f, p) == State.Original);
        }

        // back from the backup, as the game had them: the next Play changes them again
        public static void PutBack(string game, IEnumerable<string> files, Logger log)
        {
            foreach (var file in files)
            {
                var dst = Path.Combine(game, "Bin", file);
                Directory.CreateDirectory(Path.GetDirectoryName(dst));
                File.Copy(Path.Combine(Paths.BackupBin, file), dst, true);
                log($"  put back {file}");
            }
        }

        public static void Apply(string game, Logger log)
        {
            var bin = Path.Combine(game, "Bin");
            var list = PatchList.Load();
            var gone = Gone(game);
            if (gone.Count > 0)
                throw new Exception("These game files aren't there any more: " + string.Join(", ", gone) +
                    ".\nAn antivirus probably removed them. Play offers to put them back; or use Steam's \"Verify integrity of game files\".");
            var states = Survey(bin, list);
            var bad = states.Where(kv => kv.Value.Contains(State.Different)).Select(kv => kv.Key).ToList();
            if (bad.Count > 0)
                throw new Exception("These game files don't match the mod: " + string.Join(", ", bad) +
                    ".\nSteam probably updated the game. Check for an update of the mod (it has to be made for the new game version).");
            Backup(bin, states, log);
            int done = 0;
            foreach (var group in list.patches.GroupBy(p => p.file, StringComparer.OrdinalIgnoreCase))
            {
                using (var f = new FileStream(Path.Combine(bin, group.Key), FileMode.Open, FileAccess.ReadWrite))
                    foreach (var p in group)
                    {
                        var s = Check(f, p);
                        if (s != State.Original && s != State.Outdated)
                            continue;
                        var neu = Hex(p.@new);
                        f.Seek(p.offset, SeekOrigin.Begin);
                        f.Write(neu, 0, neu.Length);
                        done++;
                    }
            }
            int copied = 0;
            foreach (var x in list.files)
            {
                var src = Path.Combine(Paths.Mod, x.src.Replace('/', '\\'));
                var dst = Path.Combine(bin, x.dst.Replace('/', '\\'));
                var kept = Path.Combine(Paths.KeptSettings, x.dst.Replace('/', '\\'));
                if (!x.overwrite && !File.Exists(dst) && File.Exists(kept))
                    src = kept; // the player's settings from before an unpatch
                if (!File.Exists(src) || (File.Exists(dst) && (!x.overwrite || PlayersOwn(bin, x))))
                    continue;
                Directory.CreateDirectory(Path.GetDirectoryName(dst));
                File.Copy(src, dst, true);
                copied++;
            }
            log($"Game patched: {done} new patch places, {list.patches.Count - done} already in place, {copied} mod files copied into Bin.");
            LostContent.Ensure(game, log); // Data\lostcso.nar, the lost maps' files (downloaded once)
        }

        // Steam's files back: the backups of the patched files, the mod's files out of Bin. Returns false when a patched file
        // had no backup (then Steam's "Verify integrity of game files" fetches it again).
        public static bool Restore(string game, Logger log)
        {
            // a Steam install gets Valve's steam_api.dll back (online play off had put the emulator's there)
            SteamApi.ForPlayMode(game, true, log);
            Display.DpiAwareOff(game, log);
            LostContent.Remove(game, log);
            NewContent.Remove(game, log);
            Mods.Remove(game); // what was made from the mods; the Mods folder stays
            var bin = Path.Combine(game, "Bin");
            var list = PatchList.Load();
            var states = Survey(bin, list);
            bool complete = true;
            foreach (var kv in states)
            {
                var file = kv.Key;
                if (kv.Value.All(s => s == State.Original))
                    continue; // untouched already
                var b = Path.Combine(Paths.BackupBin, file);
                if (!File.Exists(Path.Combine(bin, file)) && HasCopy(file))
                {
                    File.Copy(b, Path.Combine(bin, file)); // (an antivirus took it away)
                    log($"  put back {file}");
                    continue;
                }
                if (!kv.Value.Contains(State.Patched) && !kv.Value.Contains(State.Outdated))
                {
                    // not our bytes: Steam changed this file since the mod's release, an old backup would only break it
                    log($"  {file} isn't patched by this mod (Steam updated it?): left as it is");
                    continue;
                }
                if (File.Exists(b))
                {
                    File.Copy(b, Path.Combine(bin, file), true);
                    log($"  restored {file}");
                }
                else
                {
                    log($"  no backup of {file}: Steam's \"Verify integrity of game files\" puts it back");
                    complete = false;
                }
            }
            foreach (var x in list.files)
            {
                var dst = Path.Combine(bin, x.dst.Replace('/', '\\'));
                if (!File.Exists(dst) || PlayersOwn(bin, x))
                    continue;
                if (!x.overwrite)
                {
                    // the player's settings (botassist.ini...): kept aside for the next patch
                    var keep = Path.Combine(Paths.KeptSettings, x.dst.Replace('/', '\\'));
                    Directory.CreateDirectory(Path.GetDirectoryName(keep));
                    File.Copy(dst, keep, true);
                }
                File.Delete(dst);
            }
            var tables = Path.Combine(bin, "botassist_tables");
            if (Directory.Exists(tables))
                Directory.Delete(tables, true);
            log(complete ? "The game is back to Steam's files." : "The mod's files are out of Bin; Steam has to put back the files without a backup.");
            return complete;
        }
    }

    // ------------------------------------------------------------ hosts block (the game's Nexon addresses -> 127.0.0.1)
    public static class Hosts
    {
        static string HostsFile => Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System), "drivers", "etc", "hosts");
        public static bool HasBlock()
        {
            try { return File.ReadAllText(HostsFile).Contains("# >>> CSNZ offline mod (begin)"); } catch { return false; }
        }
        public static bool Refused; // the last Run was let in by the player, and the file couldn't be written
        const string Begin = "# >>> CSNZ offline mod (begin)", End = "# <<< CSNZ offline mod (end)";

        // The launcher starts itself again with administrator rights (Windows asks the player first) and "--hosts add"
        // or "--hosts remove", which calls Edit: no script and no hidden console.
        public static bool Run(string action, Logger log)
        {
            if (Wine.Running)
            {
                log("hosts file: Windows' isn't used under Wine/Proton (Linux looks names up; the patched game's own servers are this PC). " +
                    "To block the other Nexon addresses too, add the lines of mod\\tools\\hosts_block.txt to Linux's /etc/hosts.");
                return true;
            }
            Refused = false;
            var psi = new ProcessStartInfo(System.Windows.Forms.Application.ExecutablePath, "--hosts " + (action == "remove" ? "remove" : "add"))
            {
                UseShellExecute = true,
                Verb = "runas",
                WorkingDirectory = Paths.Root,
            };
            try
            {
                using (var p = Process.Start(psi))
                {
                    p.WaitForExit();
                    log($"hosts file: {action} {(p.ExitCode == 0 ? "done" : "failed")}");
                    Refused = p.ExitCode != 0;
                    return p.ExitCode == 0;
                }
            }
            catch (System.ComponentModel.Win32Exception)
            {
                log("hosts file: Windows' permission prompt was cancelled.");
                return false;
            }
        }

        [DllImport("dnsapi.dll")]
        static extern bool DnsFlushResolverCache();

        // (the elevated launcher) takes the mod's block out of the hosts file and, for "add", puts mod\tools\hosts_block.txt
        // back at its end. The first time, the file as it was is kept in mod\backup\system\hosts.original.
        public static int Edit(string action, string hostsFile = null)
        {
            hostsFile = hostsFile ?? HostsFile; // another file: --check --hosts-test
            try
            {
                var text = File.Exists(hostsFile) ? File.ReadAllText(hostsFile) : "";
                var backupDir = Path.Combine(Paths.Mod, "backup", "system");
                Directory.CreateDirectory(backupDir);
                var backup = Path.Combine(backupDir, "hosts.original");
                if (!File.Exists(backup) && hostsFile == HostsFile)
                    File.WriteAllText(backup, text);

                var kept = new List<string>();
                bool inside = false;
                foreach (var line in text.Replace("\r\n", "\n").Split('\n'))
                {
                    if (line.StartsWith(Begin)) { inside = true; continue; }
                    if (inside) { if (line.StartsWith(End)) inside = false; continue; }
                    kept.Add(line);
                }
                var result = string.Join("\r\n", kept).TrimEnd();
                if (action == "add")
                    result += "\r\n\r\n" + File.ReadAllText(Path.Combine(Paths.Mod, "tools", "hosts_block.txt")).Trim() + "\r\n";
                else
                    result += "\r\n";

                var info = new FileInfo(hostsFile);
                bool readOnly = info.Exists && info.IsReadOnly;
                if (readOnly)
                    info.IsReadOnly = false;
                try { File.WriteAllText(hostsFile, result, Encoding.ASCII); }
                finally { if (readOnly) new FileInfo(hostsFile).IsReadOnly = true; }
                try { DnsFlushResolverCache(); } catch { }
                return 0;
            }
            catch (Exception ex)
            {
                try { File.AppendAllText(Path.Combine(Paths.LogDir, "launcher.log"), $"{DateTime.Now:yyyy-MM-dd HH:mm:ss} hosts file: {ex.Message}{Environment.NewLine}"); } catch { }
                return 1;
            }
        }
    }

    // ------------------------------------------------------------ Windows Firewall rules for LAN play (CSNZ-SteamBridge.exe)
    public static class Firewall
    {
        const string RuleTcp = "CSNZ Revived LAN (TCP)";
        const string RuleUdp = "CSNZ Revived LAN (UDP)";

        public static bool Run(string action, Logger log)
        {
            if (Wine.Running)
            {
                log("Windows Firewall: there is none under Wine/Proton (Linux's own firewall, if it has one, decides): nothing to do.");
                return true;
            }
            var psi = new ProcessStartInfo(System.Windows.Forms.Application.ExecutablePath, "--firewall " + (action == "remove" ? "remove" : "add"))
            {
                UseShellExecute = true,
                Verb = "runas",
                WorkingDirectory = Paths.Root,
            };
            try
            {
                using (var p = Process.Start(psi))
                {
                    p.WaitForExit();
                    log($"Windows Firewall: {action} {(p.ExitCode == 0 ? "done" : "failed")}");
                    return p.ExitCode == 0;
                }
            }
            catch (System.ComponentModel.Win32Exception)
            {
                log("Windows Firewall: Windows' permission prompt was cancelled.");
                return false;
            }
        }

        static int Netsh(string arguments)
        {
            var psi = new ProcessStartInfo("netsh", arguments)
            {
                UseShellExecute = false,
                CreateNoWindow = true,
            };
            using (var p = Process.Start(psi))
            {
                p.WaitForExit(15000);
                return p.ExitCode;
            }
        }

        public static int Edit(string action)
        {
            try
            {
                Netsh($"advfirewall firewall delete rule name=\"{RuleTcp}\"");
                Netsh($"advfirewall firewall delete rule name=\"{RuleUdp}\"");
                if (action == "add")
                {
                    var exe = Paths.BridgeExe.Replace("\"", "");
                    int r1 = Netsh($"advfirewall firewall add rule name=\"{RuleTcp}\" dir=in action=allow program=\"{exe}\" enable=yes protocol=TCP profile=private,domain");
                    int r2 = Netsh($"advfirewall firewall add rule name=\"{RuleUdp}\" dir=in action=allow program=\"{exe}\" enable=yes protocol=UDP profile=private,domain");
                    return (r1 == 0 && r2 == 0) ? 0 : 1;
                }
                return 0;
            }
            catch (Exception ex)
            {
                try { File.AppendAllText(Path.Combine(Paths.LogDir, "launcher.log"), $"{DateTime.Now:yyyy-MM-dd HH:mm:ss} firewall: {ex.Message}{Environment.NewLine}"); } catch { }
                return 1;
            }
        }
    }

    // ------------------------------------------------------------ the server's TLS certificate (made on this PC, never shipped)
    public static class Certificates
    {
        public static void Ensure(Logger log)
        {
            var dir = Path.Combine(Paths.ServerBin, "Data", "Certs");
            var cert = Path.Combine(dir, "server-cert.pem");
            var key = Path.Combine(dir, "server-key.pem");
            if (File.Exists(cert) && File.Exists(key))
                return;
            Directory.CreateDirectory(dir);
            using (var rsa = new RSACryptoServiceProvider(2048))
            {
                File.WriteAllText(cert, Pem("CERTIFICATE", SelfSigned(rsa, DateTime.UtcNow.AddDays(-1), DateTime.UtcNow.AddYears(20))));
                File.WriteAllText(key, Pem("RSA PRIVATE KEY", Pkcs1(rsa.ExportParameters(true))));
            }
            log("Made the local server's certificate (self-signed, this PC only).");
        }

        // The certificate is put together here byte by byte (DER), like the key below, instead of with .NET's
        // CertificateRequest: Wine Mono (the .NET in a Wine or Proton prefix: Linux, Steam Deck, Winlator) doesn't have
        // that class, and Play stopped at its first step with "Could not resolve type ... CertificateRequest" (#18, #189,
        // 2026-12-12). Same certificate as before: X.509 v3, CN=localhost for issuer and subject, RSA 2048, SHA-256.
        static readonly byte[] Sha256WithRsa = { 0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x0B, 0x05, 0x00 }; // 1.2.840.113549.1.1.11, NULL
        static readonly byte[] RsaEncryption = { 0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x01, 0x05, 0x00 }; // 1.2.840.113549.1.1.1, NULL
        static readonly byte[] CommonName = { 0x06, 0x03, 0x55, 0x04, 0x03 };                                                     // 2.5.4.3

        static byte[] SelfSigned(RSA rsa, DateTime notBefore, DateTime notAfter)
        {
            var pub = rsa.ExportParameters(false);
            // Name: CN=localhost (a UTF8String)
            var name = DerTag(0x30, DerTag(0x31, DerTag(0x30, CommonName.Concat(DerTag(0x0C, Encoding.UTF8.GetBytes("localhost"))).ToArray())));
            var serial = new byte[16];
            using (var rng = RandomNumberGenerator.Create())
                rng.GetBytes(serial);
            serial[0] &= 0x7F; // positive
            serial[0] |= 0x40; // and never shortened to fewer bytes
            var tbs = DerTag(0x30, Concat(
                DerTag(0xA0, DerInteger(new byte[] { 2 })),               // version: v3
                DerInteger(serial),
                DerTag(0x30, Sha256WithRsa),
                name,
                DerTag(0x30, Concat(DerTime(notBefore), DerTime(notAfter))),
                name,
                DerTag(0x30, Concat(                                       // SubjectPublicKeyInfo
                    DerTag(0x30, RsaEncryption),
                    DerBitString(DerTag(0x30, Concat(DerInteger(pub.Modulus), DerInteger(pub.Exponent))))))));
            var signature = rsa.SignData(tbs, HashAlgorithmName.SHA256, RSASignaturePadding.Pkcs1);
            return DerTag(0x30, Concat(tbs, DerTag(0x30, Sha256WithRsa), DerBitString(signature)));
        }

        // UTCTime up to 2049, GeneralizedTime from 2050 (RFC 5280 4.1.2.5)
        static byte[] DerTime(DateTime t) =>
            t.Year < 2050 ? DerTag(0x17, Encoding.ASCII.GetBytes(t.ToString("yyMMddHHmmss", System.Globalization.CultureInfo.InvariantCulture) + "Z"))
                          : DerTag(0x18, Encoding.ASCII.GetBytes(t.ToString("yyyyMMddHHmmss", System.Globalization.CultureInfo.InvariantCulture) + "Z"));
        static byte[] DerBitString(byte[] bytes) => DerTag(0x03, new byte[] { 0 }.Concat(bytes).ToArray());
        static byte[] Concat(params byte[][] parts) => parts.SelectMany(p => p).ToArray();

        static string Pem(string label, byte[] der)
        {
            var b64 = Convert.ToBase64String(der);
            var sb = new StringBuilder($"-----BEGIN {label}-----\n");
            for (int i = 0; i < b64.Length; i += 64)
                sb.Append(b64.Substring(i, Math.Min(64, b64.Length - i))).Append('\n');
            return sb.Append($"-----END {label}-----\n").ToString();
        }

        // RSAPrivateKey (PKCS#1) in DER
        static byte[] Pkcs1(RSAParameters k)
        {
            var body = new List<byte>();
            foreach (var part in new[] { new byte[] { 0 }, k.Modulus, k.Exponent, k.D, k.P, k.Q, k.DP, k.DQ, k.InverseQ })
                body.AddRange(DerInteger(part));
            return DerTag(0x30, body.ToArray());
        }
        static byte[] DerInteger(byte[] v)
        {
            int i = 0;
            while (i < v.Length - 1 && v[i] == 0)
                i++;
            var trimmed = v.Skip(i).ToArray();
            if ((trimmed[0] & 0x80) != 0)
                trimmed = new byte[] { 0 }.Concat(trimmed).ToArray();
            return DerTag(0x02, trimmed);
        }
        static byte[] DerTag(byte tag, byte[] content)
        {
            var len = new List<byte>();
            if (content.Length < 0x80)
                len.Add((byte)content.Length);
            else
            {
                var bytes = BitConverter.GetBytes(content.Length).Reverse().SkipWhile(b => b == 0).ToArray();
                len.Add((byte)(0x80 | bytes.Length));
                len.AddRange(bytes);
            }
            return new[] { tag }.Concat(len).Concat(content).ToArray();
        }
    }

    // ------------------------------------------------------------ playing: the local server and the game
    public static class Runner
    {
        public const int ServerPort = 30002;

        public static bool Listening(int port) =>
            IPGlobalProperties.GetIPGlobalProperties().GetActiveTcpListeners().Any(e => e.Port == port);
        public static bool GameRunning() => Process.GetProcessesByName("cstrike-online").Length > 0;
        public static bool ServerRunning() => Process.GetProcessesByName("CSNZ_Server").Length > 0;

        // the server already there answers: its web side says something within a few seconds. One left over from another
        // session (or another copy of the mod) can keep the game's port and answer nothing: the game then waits for ever
        // (#249)
        public static bool ServerAnswers()
        {
            for (int i = 0; i < 3; i++)
            {
                try
                {
                    var req = (System.Net.HttpWebRequest)System.Net.WebRequest.Create("http://127.0.0.1:30080/api/questtexts");
                    req.Timeout = req.ReadWriteTimeout = 3000;
                    req.Proxy = null;
                    using (req.GetResponse())
                        return true;
                }
                catch (System.Net.WebException ex) when (ex.Response != null) { return true; } // (an error page is an answer)
                catch { }
                Thread.Sleep(500);
            }
            return false;
        }

        public static void CloseServers(Logger log)
        {
            foreach (var p in Process.GetProcessesByName("CSNZ_Server"))
                try
                {
                    p.Kill();
                    p.WaitForExit(8000);
                    log($"Closed {p.ProcessName}.exe (PID {p.Id}).");
                }
                catch (Exception ex) { log($"Couldn't close {p.ProcessName}.exe (PID {p.Id}): {ex.Message}"); }
            for (int i = 0; i < 20 && Listening(ServerPort); i++)
                Thread.Sleep(250);
        }

        // the game, the local server and the Steam bridge: the server and the bridge have no window, so one left over
        // (a crash, a closed launcher) is invisible but keeps the mod's files in use
        static readonly string[] Ours = { "cstrike-online", "CSNZ_Server", "CSNZ-SteamBridge" };
        public static Process[] OursRunning() => Ours.SelectMany(Process.GetProcessesByName).ToArray();

        public static void CloseOurs(Logger log)
        {
            foreach (var p in OursRunning())
            {
                try
                {
                    p.Kill();
                    p.WaitForExit(8000);
                    log($"Closed {p.ProcessName}.exe (PID {p.Id}).");
                }
                catch (Exception ex) { log($"Couldn't close {p.ProcessName}.exe (PID {p.Id}): {ex.Message}"); }
            }
        }

        // CSNZ_Server with its console input kept open (it spins when the input hits its end), output in server\server.log
        public static Process StartServer(Logger log, bool verbose = false, string game = null)
        {
            var exe = Path.Combine(Paths.ServerBin, "CSNZ_Server.exe");
            var psi = new ProcessStartInfo(exe, verbose ? "--verbose" : "")
            {
                WorkingDirectory = Paths.ServerBin,
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardInput = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
            };
            // where the bots' meshes are: a Studio map shared with other players takes its mesh along (studionet.cpp)
            if (!string.IsNullOrEmpty(game))
                psi.EnvironmentVariables["CSNZ_NAV_DIR"] = Path.Combine(game, "Bin", "botassist_nav");
            var p = Process.Start(psi);
            var logFile = Path.Combine(Paths.Mod, "server", "server.log");
            var writer = new StreamWriter(logFile, false, Encoding.UTF8) { AutoFlush = true };
            p.OutputDataReceived += (s, e) => { if (e.Data != null) lock (writer) writer.WriteLine(e.Data); };
            p.ErrorDataReceived += (s, e) => { if (e.Data != null) lock (writer) writer.WriteLine(e.Data); };
            p.Exited += (s, e) => { lock (writer) writer.Dispose(); };
            p.EnableRaisingEvents = true;
            p.BeginOutputReadLine();
            p.BeginErrorReadLine();
            for (int i = 0; i < 60 && !Listening(ServerPort); i++)
            {
                if (p.HasExited)
                    throw new Exception("The local server stopped right away: see mod\\server\\server.log.");
                Thread.Sleep(500);
            }
            if (!Listening(ServerPort))
                throw new Exception("The local server didn't open port 30002: see mod\\server\\server.log.");
            log("Local server started" + (verbose ? " (detailed logs)." : "."));
            return p;
        }

        // the game asks Windows for administrator rights itself; its built-in browser gets a closed proxy so it can't reach the internet.
        // Under Wine/Proton there's no prompt to show: the game starts as it is (Wine runs it with the rights it asks for).
        // language: "na_xx" for the game's -lang (hw.dll 0x0262b180: it then loads cso_na_xx.txt), empty for Steam's
        // extra: the player's own parameters (More > Launch options), after ours
        public static string CleanArgs(string s) =>
            string.Join(" ", (s ?? "").Split(new[] { ' ', '\t', '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries));

        // -nomutex in them: several games at once (botassist's several_games.inl frees the game's own lock)
        public static bool SeveralGames(string extra) =>
            CleanArgs(extra).Split(' ').Contains("-nomutex", StringComparer.OrdinalIgnoreCase);

        public static void StartGame(string game, Logger log, string language = "", string extra = "", string plugins = "")
        {
            var bin = Path.Combine(game, "Bin");
            extra = CleanArgs(extra);
            var args = "--proxy-server=http://127.0.0.1:9" + (string.IsNullOrEmpty(language) ? "" : " -lang " + language) +
                       plugins + (extra.Length == 0 ? "" : " " + extra) + // (plugins: Plugins.cs)
                       (GameConsole.Wanted(extra) && !SeveralGames(extra) ? " -condebug" : ""); // (GameConsole.cs; two games can't share one file)
            var psi = new ProcessStartInfo(Path.Combine(bin, "cstrike-online.exe"), args)
            {
                WorkingDirectory = bin,
                UseShellExecute = true,
                Verb = Wine.Running ? "" : "runas",
            };
            try { Process.Start(psi); }
            catch (System.ComponentModel.Win32Exception) { throw new Exception("The game didn't start (Windows' permission prompt was cancelled)."); }
            log(string.IsNullOrEmpty(language) ? "Game started." : "Game started (language " + language + ").");
            if (extra.Length > 0)
                log("Launch options: " + extra);
        }

        // Steam's client is open (the game can use Valve's steam_api.dll, the bridge can use Steam)
        // Under Wine/Proton: no. The "steam" process there is Proton's stand-in, which is always running, and Valve's
        // steam_api.dll through Proton isn't tested with the mod yet: the game plays with the emulator's DLL, and online
        // play goes through the online lobby (2026-12-12, #18).
        public static bool SteamOpen()
        {
            if (Wine.Running)
                return false;
            try { return Process.GetProcessesByName("steam").Length > 0; }
            catch { return false; }
        }

        // Steam's client runs as administrator (its token can't be read from here, or says elevated)
        static bool SteamElevated()
        {
            try
            {
                foreach (var s in Process.GetProcessesByName("steam"))
                    using (s)
                        if (Elevation.Of(s.Id) != false)
                            return true;
            }
            catch { }
            return false;
        }

        static string SanitizePeers(string raw)
        {
            if (string.IsNullOrWhiteSpace(raw))
                return "";
            var clean = raw.Split(new[] { ',', ';', '\r', '\n', ' ' }, StringSplitOptions.RemoveEmptyEntries)
                .Select(s => s.Trim())
                .Where(s => s.Length > 0 && s.All(c => char.IsLetterOrDigit(c) || c == '.' || c == ':' || c == '-'))
                .Distinct()
                .ToList();
            return string.Join(",", clean);
        }

        public static int CountPeers(string raw) => string.IsNullOrWhiteSpace(raw) ? 0 : SanitizePeers(raw).Split(new[] { ',' }, StringSplitOptions.RemoveEmptyEntries).Length;

        // online & LAN play: the bridge. Online uses Steam (Spacewar) + Cloudflare lobby; LAN runs local UDP discovery
        // and direct TCP/UDP links (works completely offline without Steam, and accelerates LAN peers alongside Steam).
        public static Process StartBridge(string game, Logger log, bool online, bool lan, string lanPeers = "", bool verbose = false)
        {
            if (!online && !lan)
                return null;
            if (!File.Exists(Paths.BridgeExe))
            {
                log((online ? "Online" : "LAN") + " play: the bridge isn't installed.");
                return null;
            }
            bool steam = online && SteamOpen();
            var steamApi = steam ? SteamApi.ForBridge(game, log) : null;
            var data = Path.Combine(Paths.ServerBin, "Data");
            try { File.Delete(Path.Combine(data, "SteamBridge.stop")); } catch { }
            var sb = new StringBuilder();
            if (!online)
                sb.Append("--no-steam --no-online");
            else if (steamApi != null)
                sb.Append($"--steam-api \"{steamApi}\"");
            else
                sb.Append("--no-steam");
            if (lan)
            {
                sb.Append(" --lan");
                var peers = SanitizePeers(lanPeers);
                if (peers.Length > 0)
                    sb.Append($" --lan-peers \"{peers}\"");
            }
            sb.Append($" --data \"{data}\" --log \"{Path.Combine(Paths.LogDir, "steambridge.log")}\"");
            if (verbose)
                sb.Append(" --verbose");
            var args = sb.ToString();
            // Steam run as administrator only lets programs that run as administrator in (a player's bridge failed every
            // time, 2026-11-27, while the game, which runs as administrator, used Steam fine): the bridge asks for it too
            var psi = new ProcessStartInfo(Paths.BridgeExe, args) { UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = Path.GetDirectoryName(Paths.BridgeExe) };
            if (online && steamApi != null && SteamElevated() && !Elevation.Self())
            {
                log("Steam runs as administrator: the online bridge asks Windows for administrator rights too, or Steam doesn't let it in. " +
                    "(Opening Steam normally avoids the question.)");
                psi = new ProcessStartInfo(Paths.BridgeExe, args) { UseShellExecute = true, Verb = "runas", WindowStyle = ProcessWindowStyle.Hidden, WorkingDirectory = Path.GetDirectoryName(Paths.BridgeExe) };
            }
            try
            {
                Process p;
                try { p = Process.Start(psi); }
                catch (System.ComponentModel.Win32Exception) when (psi.Verb == "runas")
                {
                    log("Online play: administrator rights for the bridge were refused, so Steam won't let it in: continuing without Steam.");
                    psi = new ProcessStartInfo(Paths.BridgeExe, args) { UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = Path.GetDirectoryName(Paths.BridgeExe) };
                    p = Process.Start(psi);
                }
                Thread.Sleep(online ? 3000 : 1200);
                if (p.HasExited)
                {
                    log((online ? "Online" : "LAN") + " play is off this time: see mod\\logs\\steambridge.log. Offline play works as always.");
                    return null;
                }
                if (!online)
                    log("LAN play: the bridge is running in offline LAN mode (no Steam or internet required). LAN rooms show up in Game lobby.");
                else if (steamApi != null)
                    log("Online play: the bridge is running (Steam, the online lobby" + (lan ? ", and LAN" : "") + "). Other players' rooms show up in Game lobby.");
                else
                    log("Online play: the bridge is running without Steam (the online lobby" + (lan ? " and LAN" : "") + "). Other players' rooms show up in Game lobby.");
                return p;
            }
            catch (Exception ex)
            {
                log((online ? "Online" : "LAN") + " play: the bridge didn't start: " + ex.Message);
                return null;
            }
        }

        // The game is closed and players from other PCs were in its room: the server sends them their results and takes them back to
        // their own servers (GuestProfiles::SendGuestsHome); closing the bridge right away left them with nothing. Alone: no wait
        public static void WaitForGuests(Logger log)
        {
            bool said = false;
            for (int i = 0; i < 40; i++)
            {
                try
                {
                    var req = (System.Net.HttpWebRequest)System.Net.WebRequest.Create("http://127.0.0.1:30080/api/guest/pending");
                    req.Timeout = req.ReadWriteTimeout = 3000;
                    req.Proxy = null;
                    using (var r = new StreamReader(req.GetResponse().GetResponseStream()))
                    {
                        var m = System.Text.RegularExpressions.Regex.Matches(r.ReadToEnd(), "\"(guests|mail)\":\\s*(\\d+)").Cast<System.Text.RegularExpressions.Match>();
                        if (m.All(x => x.Groups[2].Value == "0"))
                            break;
                    }
                }
                catch (Exception) { return; }
                if (!said)
                    log("Players from other PCs were in your room: sending them their results and taking them back (up to 40 s)...");
                said = true;
                Thread.Sleep(1000);
            }
            if (said)
                log("They're back.");
        }

        // asks the bridge to close its Steam lobby, then makes sure it's gone
        public static void StopBridge(Process p, Logger log)
        {
            if (p == null || p.HasExited)
                return;
            try { File.WriteAllText(Path.Combine(Paths.ServerBin, "Data", "SteamBridge.stop"), ""); } catch { }
            if (!p.WaitForExit(8000))
                try { p.Kill(); } catch { }
            log("Online bridge stopped.");
        }

        public static void WaitForGame(Action each = null)
        {
            for (int i = 0; i < 60 && !GameRunning(); i++)
                Thread.Sleep(1000);
            ExitCode = null;
            Process game = null;
            try
            {
                game = Process.GetProcessesByName("cstrike-online").FirstOrDefault();
                if (game != null && game.Handle == IntPtr.Zero) // (asked for now: it keeps the code for when the game is gone)
                    game = null;
            }
            catch (Exception) { game = null; }
            while (GameRunning())
            {
                each?.Invoke();
                Thread.Sleep(1000);
            }
            try { if (game != null && game.WaitForExit(2000)) ExitCode = game.ExitCode; }
            catch (Exception) { }
        }
        // what the game said to Windows when it ended; null: it couldn't be known
        public static int? ExitCode;

        // What Windows wrote about the game's crash. Some never reach the game's own crash watch (botassist's crash_watch.inl): when
        // the memory is damaged (0xC0000374) Windows ends the program at once (#243, #293: no line about it in any log)
        public static string WindowsCrash(DateTime since)
        {
            try
            {
                for (int wait = 0; wait < 4; wait++) // (it's written a moment after)
                {
                    using (var log = new EventLog("Application"))
                    {
                        var all = log.Entries;
                        for (int i = all.Count - 1; i >= 0 && i > all.Count - 300; i--)
                        {
                            var e = all[i];
                            if (e.TimeGenerated < since)
                                break;
                            var s = e.Source == "Application Error" ? e.ReplacementStrings : null;
                            if (s != null && s.Length > 7 && s[0].StartsWith("cstrike-online", StringComparison.OrdinalIgnoreCase))
                                return "error 0x" + s[6].ToUpperInvariant().Replace("0X", "") + " in " + s[3] + " at 0x" + s[7].ToLowerInvariant().Replace("0x", "");
                        }
                    }
                    Thread.Sleep(1000);
                }
            }
            catch (Exception) { }
            return null;
        }
    }

    // ------------------------------------------------------------ the graphics card, for crash reports (#297: the game ended inside
    // Intel's driver after 15 s frozen, and nothing in the report said which card, which driver or whether Windows restarted it)
    public static class Graphics3D
    {
        // "Intel(R) Arc(TM) Graphics, driver 32.0.101.7092": the cards Windows has a driver for
        public static string Cards()
        {
            var found = new List<string>();
            try
            {
                using (var all = Microsoft.Win32.Registry.LocalMachine.OpenSubKey(@"SYSTEM\CurrentControlSet\Control\Class\{4d36e968-e325-11ce-bfc1-08002be10318}"))
                    foreach (var n in all?.GetSubKeyNames() ?? new string[0])
                    {
                        if (n.Length != 4 || !n.All(char.IsDigit)) // (the others can't be opened)
                            continue;
                        using (var k = all.OpenSubKey(n))
                        {
                            if (!(k?.GetValue("DriverDesc") is string name) || name.StartsWith("Microsoft", StringComparison.OrdinalIgnoreCase))
                                continue;
                            var card = name.Trim() + ", driver " + (k.GetValue("DriverVersion") ?? "?");
                            if (!found.Contains(card))
                                found.Add(card);
                        }
                    }
            }
            catch (Exception) { }
            return found.Count > 0 ? string.Join(" + ", found) : null;
        }

        // The graphics driver's file, when the game's crash (botassist_crash.log) happened inside it. Null: elsewhere, or no crash
        public static string CrashedDriver(string game, DateTime since)
        {
            try
            {
                return DriverIn(LogBundle.EndOf(LogBundle.CrashLog(game)), since);
            }
            catch (Exception) { return null; }
        }
        // the last crash the log has since then (when it happened, and the file it happened in). Null: none
        internal static System.Text.RegularExpressions.Match LastCrash(string text, DateTime since)
        {
            var all = System.Text.RegularExpressions.Regex.Matches(text ?? "", @"\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d)\] THE GAME CRASHED: \S+ at ([^\s+]+)\+");
            if (all.Count == 0)
                return null;
            var last = all[all.Count - 1];
            var at = DateTime.ParseExact(last.Groups[1].Value, "yyyy-MM-dd HH:mm:ss", System.Globalization.CultureInfo.InvariantCulture);
            return at >= since.AddSeconds(-1) ? last : null;
        }
        internal static string DriverIn(string text, DateTime since)
        {
            var last = LastCrash(text, since);
            if (last == null)
                return null;
            var dll = last.Groups[2].Value;
            // Intel, NVIDIA and AMD
            return System.Text.RegularExpressions.Regex.IsMatch(dll, @"^(ig\w*icd32|igc32|nvoglv32|nvgpucomp32|atio\w+|atig\w+|amdxc32|amdxx32)\.dll$",
                System.Text.RegularExpressions.RegexOptions.IgnoreCase) ? dll : null;
        }

        // What Windows noted of a graphics card that stopped answering when it didn't restart the whole driver (since Windows 10 it
        // often restarts only the part that hung, with no event in the System log): "LiveKernelEvent 141, noted at 14:46:50"
        public static string Hang(DateTime since) => Hang(since, "117", "141", "193");
        internal static string Hang(DateTime since, params string[] codes)
        {
            try
            {
                using (var log = new EventLog("Application"))
                {
                    var all = log.Entries;
                    for (int i = all.Count - 1; i >= 0 && i > all.Count - 300; i--)
                    {
                        var e = all[i];
                        if (e.TimeGenerated < since)
                            break;
                        if (e.Source != "Windows Error Reporting")
                            continue;
                        var parts = e.ReplacementStrings; // (..., the event's name, the answer, the cab, its code, ...)
                        int at = Array.IndexOf(parts, "LiveKernelEvent");
                        if (at >= 0 && at + 3 < parts.Length && codes.Contains(parts[at + 3], StringComparer.OrdinalIgnoreCase))
                            return "LiveKernelEvent " + parts[at + 3] + ", noted at " + e.TimeGenerated.ToString("HH:mm:ss");
                    }
                }
            }
            catch (Exception) { }
            return null;
        }

        // When Windows restarted the graphics driver because it had stopped answering (System log, Display 4101). Null: it didn't
        public static DateTime? Restarted(DateTime since)
        {
            try
            {
                using (var log = new EventLog("System"))
                {
                    var all = log.Entries;
                    for (int i = all.Count - 1; i >= 0 && i > all.Count - 300; i--)
                    {
                        var e = all[i];
                        if (e.TimeGenerated < since)
                            break;
                        if (e.Source == "Display" && (e.InstanceId & 0xffff) == 4101)
                            return e.TimeGenerated;
                    }
                }
            }
            catch (Exception) { }
            return null;
        }
    }

    // ------------------------------------------------------------ the last session's logs in one text (Logs button)
    public static class LogBundle
    {
        public const string PlayMark = "=== Play";
        public static string FilePath => Path.Combine(Paths.LogDir, "last-session.txt");

        // the last lines of a file, from the last line that contains `from` (when given)
        static List<string> Tail(string path, int max, string from = null)
        {
            var lines = new List<string>();
            try
            {
                using (var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                using (var r = new StreamReader(fs, Encoding.UTF8, true))
                {
                    string l;
                    while ((l = r.ReadLine()) != null)
                    {
                        if (from != null && l.Contains(from))
                            lines.Clear();
                        lines.Add(l);
                    }
                }
            }
            catch (Exception ex) { return new List<string> { "(couldn't read it: " + ex.Message + ")" }; }
            if (lines.Count > max)
            {
                int cut = lines.Count - max;
                lines.RemoveRange(0, cut);
                lines.Insert(0, "(" + cut + " earlier lines left out)");
            }
            return lines;
        }

        static void Section(StringBuilder sb, string title, string path, int max, string from = null, Func<string, bool> skip = null)
        {
            sb.AppendLine().AppendLine("==================== " + title + " (" + path + ")");
            if (!File.Exists(path))
            {
                sb.AppendLine("(not there)");
                return;
            }
            sb.AppendLine("modified " + File.GetLastWriteTime(path).ToString("yyyy-MM-dd HH:mm:ss"));
            int skipped = 0;
            foreach (var l in Tail(path, max, from))
                if (skip != null && skip(l))
                    skipped++;
                else
                    sb.AppendLine(l);
            if (skipped > 0)
                sb.AppendLine("(" + skipped + " repetitive lines left out)");
        }

        // Windows' real name and build: Environment.OSVersion says 6.2.9200 on Windows 8 to 11 (the launcher has no
        // manifest declaring them), which every problem report showed
        public static string WindowsName()
        {
            string windows = Environment.OSVersion.Version.ToString();
            try
            {
                using (var k = Registry.LocalMachine.OpenSubKey(@"SOFTWARE\Microsoft\Windows NT\CurrentVersion"))
                {
                    var name = k?.GetValue("ProductName") as string;
                    int.TryParse(k?.GetValue("CurrentBuild") as string, out int build);
                    // Windows 11 still says "Windows 10" in ProductName: its builds start at 22000
                    if (name != null && build >= 22000)
                        name = name.Replace("Windows 10", "Windows 11");
                    windows = $"{name} {k?.GetValue("DisplayVersion")} (build {k?.GetValue("CurrentBuild")})";
                }
            }
            catch { }
            // under Wine/Proton the registry is the prefix's: Wine's version and Linux's say where it really runs
            return windows + (Environment.Is64BitOperatingSystem ? " 64-bit" : "") + (Wine.Running ? ", " + Wine.Describe() : "");
        }

        // botassist's notes on the game's crashes and hangs (Bin\botassist_crash.log) and its dumps (Bin\crash-*.dmp)
        // the last 200 KB of a log (null: no file)
        internal static string EndOf(string file)
        {
            if (!File.Exists(file))
                return null;
            using (var f = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
            {
                f.Seek(Math.Max(0, f.Length - 200000), SeekOrigin.Begin);
                return new StreamReader(f).ReadToEnd();
            }
        }
        public static string CrashLog(string game) => Path.Combine(game ?? "", "Bin", "botassist_crash.log");
        public static string[] RecentDumps(string game)
        {
            try
            {
                return Directory.GetFiles(Path.Combine(game ?? "", "Bin"), "crash-*.dmp")
                    .Where(f => File.GetLastWriteTime(f) > DateTime.Now.AddDays(-2)).ToArray();
            }
            catch { return new string[0]; }
        }

        // writes mod\logs\last-session.txt and returns its text: the launcher, the Steam bridge, the server and the game
        public static string Build(Settings settings)
        {
            var sb = new StringBuilder();
            sb.AppendLine("Counter-Strike Nexon: Revived - logs of the last session, " + DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss"));
            sb.AppendLine("launcher v" + Paths.LauncherVersion.ToString(3) + ", mod " + (Paths.InstalledVersion()?.ToString(3) ?? "not installed") +
                ", " + WindowsName());
            sb.AppendLine("runs on: " + Wine.Platform());
            sb.AppendLine("graphics: " + (Graphics3D.Cards() ?? "unknown") + "; VFX " + (Vfx.On ? "on" : "off"));
            var game = settings.GamePath;
            bool hasGame = GameLocator.IsGame(game);
            sb.AppendLine("game: " + (hasGame ? game + ", Steam build " + GameLocator.BuildId(game) : "not found"));
            try { if (hasGame && File.Exists(Paths.PatchList)) sb.AppendLine("game state: " + Patcher.Check(game)); } catch (Exception ex) { sb.AppendLine("game state: " + ex.Message); }
            try { sb.AppendLine("hosts block: " + (Hosts.HasBlock() ? "yes" : "no") + (Wine.Running ? " (not used under Wine)" : "")); } catch { }
            try { if (hasGame) sb.AppendLine("game's steam_api.dll: " + (SteamApi.IsValves(SteamApi.InGame(game)) ? "Valve's" : "not Valve's (an emulator?)") + ", kept copy for the Steam bridge: " + (SteamApi.IsValves(SteamApi.Kept) ? "yes" : "no")); } catch { }
            sb.AppendLine("online play: " + (settings.OnlinePlay ? "on" : "off") + ", LAN play: " + (settings.LanPlay ? "on" : "off") +
                ", LAN direct peers: " + Runner.CountPeers(settings.LanPeers) + ", detailed logs: " + (settings.DetailedLogs ? "on" : "off"));

            Section(sb, "Launcher", Path.Combine(Paths.LogDir, "launcher.log"), 600, PlayMark);
            Section(sb, "Steam bridge", Path.Combine(Paths.LogDir, "steambridge.log"), 4000, "Bridge starting");
            Section(sb, "Local server", Path.Combine(Paths.Mod, "server", "server.log"), 4000);
            if (hasGame)
            {
                var bin = Path.Combine(game, "Bin");
                // the game's TLS handshake writes hundreds of these
                Section(sb, "Game (Error.log)", Path.Combine(bin, "Error.log"), 2000, null,
                    l => l.Contains("Socket::SSL_connect()>>") || (l.Contains("<<Socket::SSL_connect() /") && !l.Contains("success")));
                Section(sb, "Bots (botassist.log)", Path.Combine(bin, "botassist.log"), 150);
                Section(sb, "Offline hook", Path.Combine(bin, "offline_hook.log"), 200);
                var web = Path.Combine(bin, "cef.log"); // (#456)
                if (File.Exists(web) && File.GetLastWriteTime(web) > DateTime.Now.AddDays(-2))
                    Section(sb, "The game's web window (cef.log)", web, 80);
                var crashes = CrashLog(game);
                if (File.Exists(crashes) && File.GetLastWriteTime(crashes) > DateTime.Now.AddDays(-2))
                    Section(sb, "Game crashes and hangs (botassist_crash.log)", crashes, 400, "===== game started");
                var fatal = Path.Combine(bin, "FatalError.log");
                if (File.Exists(fatal) && File.GetLastWriteTime(fatal) > DateTime.Now.AddDays(-1))
                    Section(sb, "Game crash (FatalError.log)", fatal, 400);
            }
            var text = PrivateData.Hide(sb.ToString()); // (it's what one copies and sends)
            Directory.CreateDirectory(Paths.LogDir);
            File.WriteAllText(FilePath, text, Encoding.UTF8);
            return text;
        }
    }

    // ------------------------------------------------------------ the Logs menu's "Clean up logs": the mod's logs only grow
    // (botassist_debug.log reaches tens of MB). Config/data .txt files (botassist_weapons.txt, etc.) are preserved.
    public static class LogCleaner
    {
        static readonly HashSet<string> ProtectedBinDirs = new HashSet<string>(StringComparer.OrdinalIgnoreCase)
        {
            "BlackCipher", "botassist_battles", "botassist_mods", "botassist_nav", "botassist_tables",
            "DawnCache", "GPUCache", "Resources", "SAVE", "cstrike", "valve"
        };

        static readonly string[] CrashDumpPrefixes =
        {
            "cstrike-online.exe.", "CSNZ-SteamBridge.exe.", "CSNZ_Server.exe.",
            "CSNZ-Revived-Launcher.exe.", "CrashReportClient.exe.", "CefSubProcess.exe.",
            "wow_helper.exe.", "nartool.exe."
        };

        static void WalkFiles(string root, Func<string, bool> match, HashSet<string> outFiles)
        {
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root))
                return;
            try
            {
                foreach (var f in Directory.GetFiles(root))
                {
                    if (match(f))
                        outFiles.Add(f);
                }
            }
            catch { }
            try
            {
                foreach (var d in Directory.GetDirectories(root))
                    WalkFiles(d, match, outFiles);
            }
            catch { }
        }

        static bool IsCrashReportDir(string dir)
        {
            var name = Path.GetFileName(dir);
            if (string.IsNullOrEmpty(name) || ProtectedBinDirs.Contains(name))
                return false;
            if (name.Equals("Dump", StringComparison.OrdinalIgnoreCase) ||
                name.Equals("Report", StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("Dump_", StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("CrashDump", StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("CrashReport", StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("NexonCrashReport", StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("Report_", StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("BugReport", StringComparison.OrdinalIgnoreCase))
                return true;
            try
            {
                if (File.Exists(Path.Combine(dir, "CrashRepoterLog.txt")) ||
                    File.Exists(Path.Combine(dir, "CrashReporterLog.txt")))
                    return true;
                if (Directory.EnumerateFiles(dir, "*.dmp").Any() || Directory.EnumerateFiles(dir, "*.mdmp").Any())
                    return true;
            }
            catch { }
            return false;
        }

        public static List<string> CrashReportDirs(string game)
        {
            var dirs = new List<string>();
            if (!GameLocator.IsGame(game))
                return dirs;
            var bin = Path.Combine(game, "Bin");
            if (!Directory.Exists(bin))
                return dirs;
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            try
            {
                foreach (var d in Directory.GetDirectories(bin))
                {
                    if (IsCrashReportDir(d) && seen.Add(d))
                        dirs.Add(d);
                }
            }
            catch { }
            return dirs;
        }

        public static List<string> Files(string game, string crashDumpsDir = null)
        {
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            void Add(string p)
            {
                if (!string.IsNullOrEmpty(p) && File.Exists(p))
                    seen.Add(p);
            }

            Add(Path.Combine(Paths.LogDir, "launcher.log"));
            Add(Path.Combine(Paths.LogDir, "steambridge.log"));
            Add(LogBundle.FilePath);
            Add(Path.Combine(Paths.Mod, "server", "server.log"));
            var serverLogs = Path.Combine(Paths.Mod, "server", "CSNZ_Server", "bin", "Logs");
            try
            {
                if (Directory.Exists(serverLogs))
                    foreach (var f in Directory.GetFiles(serverLogs, "*.log"))
                        Add(f);
            }
            catch { }

            if (GameLocator.IsGame(game))
            {
                var bin = Path.Combine(game, "Bin");
                WalkFiles(bin, f =>
                {
                    var ext = Path.GetExtension(f);
                    if (ext.Equals(".log", StringComparison.OrdinalIgnoreCase) ||
                        ext.Equals(".dmp", StringComparison.OrdinalIgnoreCase) ||
                        ext.Equals(".mdmp", StringComparison.OrdinalIgnoreCase))
                        return true;
                    var name = Path.GetFileName(f);
                    return name.Equals("CrashRepoterLog.txt", StringComparison.OrdinalIgnoreCase) ||
                           name.Equals("CrashReporterLog.txt", StringComparison.OrdinalIgnoreCase);
                }, seen);

                foreach (var d in CrashReportDirs(game))
                    WalkFiles(d, _ => true, seen);
            }

            var dumpsDir = crashDumpsDir ?? Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "CrashDumps");
            try
            {
                if (Directory.Exists(dumpsDir))
                {
                    foreach (var f in Directory.GetFiles(dumpsDir))
                    {
                        var ext = Path.GetExtension(f);
                        if (!ext.Equals(".dmp", StringComparison.OrdinalIgnoreCase) &&
                            !ext.Equals(".mdmp", StringComparison.OrdinalIgnoreCase))
                            continue;
                        var name = Path.GetFileName(f);
                        if (CrashDumpPrefixes.Any(p => name.StartsWith(p, StringComparison.OrdinalIgnoreCase)))
                            Add(f);
                    }
                }
            }
            catch { }

            return seen.ToList();
        }

        // deletes them; a file in use is skipped and named in `failed`
        public static (int deleted, long bytes, List<string> failed) Clean(IEnumerable<string> files)
        {
            var (deleted, _, bytes, failed) = Clean(files, null);
            return (deleted, bytes, failed);
        }

        static bool TryDeleteEmptyTree(string dir)
        {
            try
            {
                foreach (var sub in Directory.GetDirectories(dir))
                    TryDeleteEmptyTree(sub);
                if (!Directory.EnumerateFileSystemEntries(dir).Any())
                {
                    Directory.Delete(dir, false);
                    return true;
                }
            }
            catch { }
            return false;
        }

        public static (int deleted, int dirsDeleted, long bytes, List<string> failed) Clean(
            IEnumerable<string> files, IEnumerable<string> dirs)
        {
            int deleted = 0;
            int dirsDeleted = 0;
            long bytes = 0;
            var failed = new List<string>();
            if (files != null)
            {
                foreach (var f in files)
                {
                    try
                    {
                        long size = new FileInfo(f).Length;
                        File.Delete(f);
                        deleted++;
                        bytes += size;
                    }
                    catch (Exception) { failed.Add(Path.GetFileName(f)); }
                }
            }
            if (dirs != null)
            {
                foreach (var d in dirs)
                {
                    if (!Directory.Exists(d))
                        continue;
                    if (TryDeleteEmptyTree(d))
                        dirsDeleted++;
                    else
                        failed.Add(Path.GetFileName(d));
                }
            }
            return (deleted, dirsDeleted, bytes, failed);
        }

        public static long Bytes(IEnumerable<string> files) => files.Sum(f => { try { return new FileInfo(f).Length; } catch { return 0L; } });

        public static string Size(long bytes) =>
            bytes >= 1024 * 1024 ? (bytes / 1048576.0).ToString("0.0") + " MB" : Math.Max(1, (bytes + 1023) / 1024) + " KB";
    }

    // ------------------------------------------------------------ CSNZ_Server's daily SQLite user database backups
    // CUserDatabaseSQLite::OnDayTick() creates UserDatabase_<y>_<m>_<d>_<h>.db3 without pruning old ones.
    // Never touches UserDatabase.db3, sidecar files (-wal/-shm/-journal), or custom-named backups.
    public static class DatabaseCleaner
    {
        public const int AutoKeepCount = 5;
        public const int ManualKeepCount = 3;
        public static string ServerBinDir => Path.Combine(Paths.Mod, "server", "CSNZ_Server", "bin");

        static readonly byte[] SqliteMagic = Encoding.ASCII.GetBytes("SQLite format 3\0");
        static readonly System.Text.RegularExpressions.Regex BackupRegex =
            new System.Text.RegularExpressions.Regex(
                @"^UserDatabase_\d{4}_\d{1,2}_\d{1,2}_\d{1,2}\.db3$",
                System.Text.RegularExpressions.RegexOptions.IgnoreCase |
                System.Text.RegularExpressions.RegexOptions.Compiled);

        public static bool IsBackupFileName(string path)
        {
            if (string.IsNullOrEmpty(path))
                return false;
            var name = Path.GetFileName(path);
            if (string.IsNullOrEmpty(name) || name.Equals("UserDatabase.db3", StringComparison.OrdinalIgnoreCase))
                return false;
            return BackupRegex.IsMatch(name);
        }

        public static bool IsValidSqliteFile(string path)
        {
            if (string.IsNullOrEmpty(path) || !File.Exists(path))
                return false;
            try
            {
                if (new FileInfo(path).Length < 100)
                    return false;
                byte[] hdr = new byte[16];
                using (var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
                {
                    if (fs.Read(hdr, 0, 16) != 16)
                        return false;
                }
                for (int i = 0; i < 16; i++)
                {
                    if (hdr[i] != SqliteMagic[i])
                        return false;
                }
                return true;
            }
            catch { return false; }
        }

        public static (List<string> toDelete, List<string> kept, string refuseReason) Plan(int keepCount, string serverBinDir = null)
        {
            var empty = new List<string>();
            var dir = serverBinDir ?? ServerBinDir;
            if (!Directory.Exists(dir))
                return (empty, empty, null);

            List<string> backups;
            try
            {
                backups = Directory.GetFiles(dir)
                    .Where(IsBackupFileName)
                    .OrderByDescending(f => File.GetLastWriteTimeUtc(f))
                    .ThenByDescending(f => Path.GetFileName(f), StringComparer.OrdinalIgnoreCase)
                    .ToList();
            }
            catch { return (empty, empty, null); }

            if (backups.Count == 0)
                return (empty, empty, null);

            var live = Path.Combine(dir, "UserDatabase.db3");
            if (!IsValidSqliteFile(live))
                return (empty, empty, "The active UserDatabase.db3 is missing or unreadable; keeping all backups for safety.");

            int targetKeep = Math.Max(1, keepCount);
            var kept = new List<string>();
            var toDelete = new List<string>();
            foreach (var f in backups)
            {
                if (kept.Count < targetKeep && IsValidSqliteFile(f))
                    kept.Add(f);
                else
                    toDelete.Add(f);
            }

            if (kept.Count == 0)
                return (empty, empty, "No valid SQLite backups were found to keep as a safety net; keeping all backup files.");

            return (toDelete, kept, null);
        }

        public static (int deleted, long bytes, List<string> failed) Clean(IEnumerable<string> files)
        {
            int deleted = 0;
            long bytes = 0;
            var failed = new List<string>();
            if (files == null)
                return (0, 0, failed);

            foreach (var f in files)
            {
                if (!IsBackupFileName(f))
                    continue;
                try
                {
                    long size = new FileInfo(f).Length;
                    File.Delete(f);
                    deleted++;
                    bytes += size;
                }
                catch (Exception) { failed.Add(Path.GetFileName(f)); }
            }
            return (deleted, bytes, failed);
        }

        public static (int deleted, long bytes, List<string> failed, string refuseReason) Rotate(int keepCount, string serverBinDir = null)
        {
            var (toDelete, _, refuseReason) = Plan(keepCount, serverBinDir);
            if (refuseReason != null || toDelete.Count == 0)
                return (0, 0, new List<string>(), refuseReason);
            var (deleted, bytes, failed) = Clean(toDelete);
            return (deleted, bytes, failed, null);
        }
    }

    // ------------------------------------------------------------ the web pages' pictures and models, exported from the player's game (needs Python)
    public static class Assets
    {
        // written when every script finished; updates never bring nor delete it (nor the pictures)
        public static string Marker => Path.Combine(Paths.Mod, "web", "pictures.json");

        static bool HasFiles(params string[] dir)
        {
            var d = Path.Combine(new[] { Paths.Mod, "web" }.Concat(dir).ToArray());
            try { return Directory.Exists(d) && Directory.EnumerateFiles(d).Any(); }
            catch { return false; }
        }

        // done: the marker, or (exported before the marker existed) the shop's icons and models, the medals and the missions' pictures
        public static bool Present => File.Exists(Marker) ||
                                      (HasFiles("shop", "icons") && HasFiles("shop", "models") && HasFiles("profile", "medals") && HasFiles("missions", "npc"));

        // the shop's items: battle passes, Black Market, Rift Exchange ("ItemID": n in the server's data)
        public static SortedSet<int> ShopItems()
        {
            var set = new SortedSet<int>();
            var data = Path.Combine(Paths.Mod, "server", "CSNZ_Server", "bin", "Data");
            foreach (var f in new[] { "Warbonds.json", "Missions.json", "RiftExchange.json" })
                try
                {
                    foreach (System.Text.RegularExpressions.Match m in System.Text.RegularExpressions.Regex.Matches(
                                 File.ReadAllText(Path.Combine(data, f)), "\"ItemID\"\\s*:\\s*(\\d+)"))
                        set.Add(int.Parse(m.Groups[1].Value));
                }
                catch { }
            // the bonus decoders of orders and mission requests (v1.1.52) and the Zombie Scenario add-ons (v1.1.64), shown on
            // the Missions page
            foreach (var f in new[] { "DailyDecoders.json", "MissionAddons.json" })
                try
                {
                    foreach (System.Text.RegularExpressions.Match m in System.Text.RegularExpressions.Regex.Matches(
                                 File.ReadAllText(Path.Combine(data, f)), "\"Item\"\\s*:\\s*(\\d+)"))
                        set.Add(int.Parse(m.Groups[1].Value));
                }
                catch { }
            // the reward boxes (their ids are the keys of Data/RewardBoxes.json), on the Missions page too
            try
            {
                foreach (System.Text.RegularExpressions.Match m in System.Text.RegularExpressions.Regex.Matches(
                             File.ReadAllText(Path.Combine(data, "RewardBoxes.json")), "\"(\\d+)\"\\s*:\\s*\\{|\"Item\"\\s*:\\s*(\\d+)"))
                    set.Add(int.Parse((m.Groups[1].Success ? m.Groups[1] : m.Groups[2]).Value)); // (and the event boxes)
            }
            catch { }
            // Nexon's last weapons have pictures only once their files are here (NewContent.cs): they are new to the shop then
            if (!File.Exists(Path.Combine(data, "NewMaps.json")))
                try
                {
                    foreach (System.Text.RegularExpressions.Match m in System.Text.RegularExpressions.Regex.Matches(File.ReadAllText(Path.Combine(data, "NewItems.json")), "\"(\\d+),"))
                        set.Remove(int.Parse(m.Groups[1].Value));
                }
                catch { }
            // the Craft page's blueprints, Durables, recipes and materials (export_shop_assets.py CRAFT_ITEMS)
            foreach (var (first, last) in new[] { (5015, 5050), (5101, 5106), (5201, 5204) })
                set.UnionWith(Enumerable.Range(first, last - first + 1));
            return set;
        }

        // shop items the pictures were never extracted for (an update brought new battle passes): those the marker's list
        // doesn't have, or (a marker from before the list) those without an icon
        public static int NewItemsSinceExport()
        {
            try
            {
                if (!File.Exists(Marker))
                    return 0;
                var current = ShopItems();
                var m = System.Text.RegularExpressions.Regex.Match(File.ReadAllText(Marker), "\"items\":\\[([0-9,]*)\\]");
                if (!m.Success)
                {
                    var icons = Path.Combine(Paths.Mod, "web", "shop", "icons");
                    return current.Count(id => !File.Exists(Path.Combine(icons, id + ".png"))) + NewMedals();
                }
                var known = new HashSet<int>(m.Groups[1].Value.Split(new[] { ',' }, StringSplitOptions.RemoveEmptyEntries).Select(int.Parse));
                return current.Count(id => !known.Contains(id)) + NewMedals();
            }
            catch { return 0; }
        }

        // the medals of the profile page that weren't there when their pictures were made (medals\preview.json is the list
        // gen_medals.py had then)
        static int NewMedals()
        {
            try
            {
                var list = Path.Combine(Paths.Mod, "web", "profile", "medals", "preview.json");
                if (!File.Exists(list))
                    return 0;
                HashSet<string> Ids(string file) => new HashSet<string>(System.Text.RegularExpressions.Regex.Matches(File.ReadAllText(file), "\"ID\"\\s*:\\s*(\\d+)")
                    .Cast<System.Text.RegularExpressions.Match>().Select(m => m.Groups[1].Value));
                var known = Ids(list);
                return Ids(Path.Combine(Paths.Mod, "server", "CSNZ_Server", "bin", "Data", "Medals.json")).Count(id => !known.Contains(id));
            }
            catch { return 0; }
        }

        static readonly string[] Scripts = { "export_shop_assets.py", "export_bingo_icons.py", "export_bot_catalog.py", "gen_medals.py", "gen_missions.py" };

        static int Run(string file, string args, Logger log, string game = null)
        {
            var psi = new ProcessStartInfo(file, args)
            {
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                // the mod's scripts run in mod\tools (a check for Python runs anywhere)
                WorkingDirectory = Directory.Exists(Path.Combine(Paths.Mod, "tools")) ? Path.Combine(Paths.Mod, "tools") : Path.GetTempPath(),
            };
            if (game != null)
                psi.EnvironmentVariables["CSNZ_GAME"] = game;
            psi.EnvironmentVariables["PYTHONIOENCODING"] = "utf-8";
            psi.EnvironmentVariables["PYTHONUNBUFFERED"] = "1"; // the scripts' lines show up as they're printed
            using (var p = Process.Start(psi))
            {
                p.OutputDataReceived += (s, e) => { if (!string.IsNullOrWhiteSpace(e.Data)) log("  " + e.Data); };
                p.ErrorDataReceived += (s, e) => { if (!string.IsNullOrWhiteSpace(e.Data)) log("  " + e.Data); };
                p.BeginOutputReadLine();
                p.BeginErrorReadLine();
                p.WaitForExit();
                return p.ExitCode;
            }
        }

        // the Pythons this launcher may have installed (per user, python.org's installer) or the PATH's
        static IEnumerable<(string exe, string prefix)> PythonCandidates()
        {
            var dirs = new List<string>();
            foreach (var root in new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", "Python"),
                                         Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles) })
                try { dirs.AddRange(Directory.GetDirectories(root, "Python3*")); } catch { }
            foreach (var d in dirs.OrderByDescending(d => d.Length).ThenByDescending(d => d, StringComparer.OrdinalIgnoreCase))
                if (File.Exists(Path.Combine(d, "python.exe")))
                    yield return (Path.Combine(d, "python.exe"), "");
            // the PATH's (Windows' "python" Store alias fails the test below, so it's skipped)
            yield return ("py", "-3 ");
            yield return ("python", "");
            yield return ("python3", "");
        }

        static string FindPython(out string prefix)
        {
            foreach (var (exe, pre) in PythonCandidates())
            {
                try
                {
                    if (Run(exe, pre + "-c \"import sys; assert sys.version_info >= (3, 8)\"", _ => { }) == 0)
                    {
                        prefix = pre;
                        return exe;
                    }
                }
                catch { }
            }
            prefix = "";
            return null;
        }

        public static bool HasPython() => FindPython(out _) != null;

        // Older mod releases still import pefile; the current exporter uses only the standard library.
        static bool NeedsPefile() => !File.Exists(Path.Combine(Paths.Mod, "tools", "pe_image.py"));

        // the newest Python 3 with a Windows installer on python.org (newer folders can hold only previews)
        public static (Version version, string url) LatestPython()
        {
            var arch = RuntimeInformation.OSArchitecture == Architecture.Arm64 ? "-arm64" : Environment.Is64BitOperatingSystem ? "-amd64" : "";
            using (var http = new HttpClient { Timeout = TimeSpan.FromSeconds(30) })
            {
                http.DefaultRequestHeaders.UserAgent.ParseAdd("CSNZ-Revived-Launcher");
                var index = http.GetStringAsync("https://www.python.org/ftp/python/").GetAwaiter().GetResult();
                var versions = System.Text.RegularExpressions.Regex.Matches(index, "href=\"(3\\.\\d+\\.\\d+)/\"")
                    .Cast<System.Text.RegularExpressions.Match>().Select(m => new Version(m.Groups[1].Value)).Distinct().OrderByDescending(v => v);
                foreach (var v in versions.Take(20))
                {
                    var url = $"https://www.python.org/ftp/python/{v}/python-{v}{arch}.exe";
                    using (var head = new HttpRequestMessage(HttpMethod.Head, url))
                    using (var r = http.SendAsync(head).GetAwaiter().GetResult())
                        if (r.IsSuccessStatusCode)
                            return (v, url);
                }
            }
            throw new Exception("No Python installer found on python.org.");
        }

        // python.org's installer, for this Windows user only (no administrator rights), with the py launcher and PATH
        public static void InstallPython(Logger log)
        {
            log("Looking for the latest Python on python.org...");
            var (version, url) = LatestPython();
            var file = Path.Combine(Path.GetTempPath(), Path.GetFileName(url));
            log($"Downloading Python {version} ({url})...");
            using (var http = new HttpClient { Timeout = TimeSpan.FromMinutes(10) })
            {
                http.DefaultRequestHeaders.UserAgent.ParseAdd("CSNZ-Revived-Launcher");
                using (var r = http.GetAsync(url, HttpCompletionOption.ResponseHeadersRead).GetAwaiter().GetResult())
                {
                    r.EnsureSuccessStatusCode();
                    long total = r.Content.Headers.ContentLength ?? 0, done = 0;
                    int shown = 0;
                    using (var src = r.Content.ReadAsStreamAsync().GetAwaiter().GetResult())
                    using (var dst = File.Create(file))
                    {
                        var buf = new byte[81920];
                        int n;
                        while ((n = src.Read(buf, 0, buf.Length)) > 0)
                        {
                            dst.Write(buf, 0, n);
                            done += n;
                            if (total > 0 && done * 4 / total > shown)
                                log($"  {++shown * 25}% of {total / 1048576} MB");
                        }
                    }
                }
            }
            // only an installer signed by the Python Software Foundation runs
            string signer;
            try { signer = new X509Certificate2(X509Certificate.CreateFromSignedFile(file)).GetNameInfo(X509NameType.SimpleName, false); }
            catch { signer = null; }
            if (signer == null || signer.IndexOf("Python Software Foundation", StringComparison.OrdinalIgnoreCase) < 0)
            {
                try { File.Delete(file); } catch { }
                throw new Exception("The Python installer isn't signed by the Python Software Foundation" + (signer != null ? " (" + signer + ")" : "") + ": not run.");
            }
            log($"Installing Python {version} for your Windows user (a minute or two, no window)...");
            int includePip = !Wine.Running || NeedsPefile() ? 1 : 0;
            var psi = new ProcessStartInfo(file, "/quiet InstallAllUsers=0 PrependPath=1 Include_launcher=1 InstallLauncherAllUsers=0 " +
                                                 $"Include_pip={includePip} Include_test=0 Include_doc=0 Shortcuts=0") { UseShellExecute = false, CreateNoWindow = true };
            using (var p = Process.Start(psi))
            {
                p.WaitForExit();
                try { File.Delete(file); } catch { }
                if (p.ExitCode != 0 && p.ExitCode != 3010)
                    throw new Exception($"The Python installer stopped with code {p.ExitCode}. Install Python from https://www.python.org/downloads/ and press Store assets again.");
            }
            if (!HasPython())
                throw new Exception("Python was installed but the launcher can't find it: restart the launcher and press Store assets again.");
            log($"Python {version} is installed.");
        }

        public static void Export(string game, Logger log)
        {
            var py = FindPython(out var pre);
            if (py == null)
                throw new Exception("Python 3 isn't installed: press Store assets to let the launcher install it, or get it from https://www.python.org/downloads/.\n" +
                                    "Without these pictures the in-game shop and profile pages show no item images; everything else works.");
            log("Python: " + py);
            if (NeedsPefile() && Run(py, pre + "-c \"import pefile\"", _ => { }) != 0)
            {
                log("Installing the Python package pefile...");
                if (Run(py, pre + "-m pip install --user --disable-pip-version-check pefile", log) != 0)
                    throw new Exception("pip couldn't install pefile.");
            }
            if (File.Exists(Path.Combine(Paths.Mod, "tools", "export_all.py")))
            {
                // every export in one process: the game's archives are opened once (each start of the mod's nartool.exe is
                // checked by the antivirus, and one per file group made it pop up again and again)
                log("Extracting the pictures from your game (a few minutes)...");
                if (Run(py, pre + "-u export_all.py", log, game) != 0)
                    throw new Exception("The pictures couldn't be extracted: see the lines above in Activity (or Logs).");
            }
            else
                foreach (var script in Scripts)
                {
                    log($"Running {script} (it can take a few minutes)...");
                    if (Run(py, pre + "\"" + script + "\"", log, game) != 0)
                        throw new Exception(script + " failed: see the lines above.");
                }
            try
            {
                // (the shop's items at this export: an update that brings others asks to extract them)
                File.WriteAllText(Marker, "{\"exported\":\"" + DateTime.UtcNow.ToString("o") + "\",\"mod\":\"" + Paths.InstalledVersion()?.ToString(3) +
                                          "\",\"steamBuild\":\"" + GameLocator.BuildId(game) + "\",\"items\":[" + string.Join(",", ShopItems()) + "]}");
            }
            catch { }
            log("Shop, profile and mission pictures exported from your game.");
        }
    }
}
