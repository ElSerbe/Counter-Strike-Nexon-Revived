using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net.Http;
using System.Net.Http.Headers;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace CsnzLauncher
{
    // ------------------------------------------------------------ Nexon's last updates (Data\newcso.nar, Data\newvoice_*.nar)
    // Maps and voices Nexon made after the version everybody has. They aren't in the mod (Nexon's files can't be in a public
    // repository): gaz keeps them in https://git.gtahub.st/gaz/test and lets every player download them from there. The mod has
    // the lists (mod\tools\data\newcontent, gen_new_content.py: names, sizes and checksums). From the repository's zip of one commit
    // only the files of the list are read (HTTP ranges), each one is checked, and they go into an archive of the game that
    // botassist mounts after the game's own (new_content.inl). What an archive of before already has isn't downloaded again,
    // nor what an interrupted download got (<archive>.got).
    // The new maps are in the room window only when their files are here: then the server gets their list (Data\NewMaps.json).
    // Everybody has them, as the lost content (LostContent.cs): downloaded with the first Play. What couldn't be is tried again with
    // the next one, and any time with More > Download the extra content again.
    public static class NewContent
    {
        class Entry
        {
            public string Source, Name; // in the repository, in the archive
            public long Size;
            public uint Crc;
        }
        class Pack
        {
            public string Url = "", Nar = "", Folder = "";
            public List<Entry> Files = new List<Entry>();
            public List<Edit> Edits = new List<Edit>();
        }
        // a table made from another of the archive: without the rows whose first cell is in Drop, and with those of Add
        class Edit
        {
            public string Name, From;
            public HashSet<string> Drop;
            public List<string> Add;
        }
        class Zipped
        {
            public long At, Packed; // its local header, its compressed size
            public int Method;
        }

        static string DataDir => Path.Combine(Paths.Mod, "tools", "data", "newcontent");
        static string ServerMaps => Path.Combine(Paths.ServerBin, "Data", "NewMaps.json");
        static string ListFile(string name) => Path.Combine(DataDir, name + ".json");
        static string NarFile(string game, string name) => Path.Combine(game, "Data", name + ".nar");
        static string StampFile(string game, string name) => Path.Combine(game, "Data", name + ".txt");
        static readonly string[] Names = { "newcso", "newvoice_zh", "newvoice_ko" };

        // the archive is the one this list made
        static string Stamp(string game, string name) =>
            BitConverter.ToString(System.Security.Cryptography.SHA256.Create().ComputeHash(File.ReadAllBytes(ListFile(name)))).Replace("-", "") + "|" + new FileInfo(NarFile(game, name)).Length;
        static bool UpToDate(string game, string name)
        {
            try { return File.ReadAllText(StampFile(game, name)) == Stamp(game, name); }
            catch { return false; }
        }

        static Pack Load(string name)
        {
            var d = (Dictionary<string, object>)MiniJson.Parse(File.ReadAllText(ListFile(name), Encoding.UTF8));
            var p = new Pack { Url = (string)d["url"], Nar = (string)d["nar"], Folder = (string)d["folder"] };
            foreach (var row in (System.Collections.IEnumerable)d["files"])
            {
                var r = ((System.Collections.IEnumerable)row).Cast<object>().ToList();
                p.Files.Add(new Entry { Source = (string)r[0], Name = (string)r[1], Size = Convert.ToInt64(r[2]), Crc = Convert.ToUInt32((string)r[3], 16) });
            }
            if (d.TryGetValue("edits", out var edits))
                foreach (var e in (Dictionary<string, object>)edits)
                {
                    var how = (Dictionary<string, object>)e.Value;
                    List<string> Strings(string key) => ((System.Collections.IEnumerable)how[key]).Cast<object>().Select(x => (string)x).ToList();
                    p.Edits.Add(new Edit { Name = e.Key, From = (string)how["from"], Drop = new HashSet<string>(Strings("drop")), Add = Strings("add") });
                }
            return p;
        }

        public static bool Ready(string game) => !File.Exists(ListFile("newcso")) || UpToDate(game, "newcso");
        static bool WantsVoice(string voice) => voice == "zh" || voice == "ko";
        // there's something to download before the game starts. Not when a try that took long failed less than an hour ago: Play
        // doesn't wait for it every time
        public static bool Missing(string game, string voice) =>
            !(Ready(game) && (!WantsVoice(voice) || HasVoice(game, voice))) && !Later(game);
        static string LaterFile(string game) => NarFile(game, "newcso") + ".later";
        static bool Later(string game)
        {
            var f = new FileInfo(LaterFile(game));
            return f.Exists && Math.Abs((DateTime.UtcNow - f.LastWriteTimeUtc).TotalMinutes) < 60;
        }

        // the maps, and the voices the player chose. Never throws: the game works without them. again: what's here is read and checked
        // too, and what's damaged comes again
        public static void Ensure(string game, string voice, Logger log, bool again = false)
        {
            Get(game, "newcso", "the maps, weapons, characters and accessories of Nexon's last updates", log, again);
            GetVoice(game, voice, log, again);
            Tell(game, voice, log);
        }
        public static void GetVoice(string game, string voice, Logger log, bool again = false)
        {
            if (WantsVoice(voice))
                Get(game, "newvoice_" + voice, voice == "zh" ? "the Chinese voices" : "the Korean voices", log, again);
        }

        // before the game starts: what it and the server have to know about them
        public static void Tell(string game, string voice, Logger log)
        {
            WriteGame(game, "VoiceLanguage", voice);
            ShowMaps(game, log);
        }

        public static bool HasVoice(string game, string voice) => UpToDate(game, "newvoice_" + voice);

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
        static extern bool WritePrivateProfileString(string section, string key, string value, string file);
        static void WriteGame(string game, string key, string value)
        {
            try { WritePrivateProfileString("Game", key, value ?? "", Path.Combine(game, "Bin", "botassist.ini")); } catch { }
        }

        // the server offers the maps only when the game can load them
        static void ShowMaps(string game, Logger log)
        {
            try
            {
                if (UpToDate(game, "newcso"))
                    File.Copy(ListFile("maps"), ServerMaps, true);
                else if (File.Exists(ServerMaps))
                    File.Delete(ServerMaps);
            }
            catch (Exception ex) { log("Couldn't tell the server about the new maps (" + ex.Message + ")."); }
        }

        // their rows of MapList.csv, for whoever reads that list (ModPack.cs)
        public static IEnumerable<string> MapRows()
        {
            try
            {
                if (File.Exists(ServerMaps) && MiniJson.Parse(File.ReadAllText(ServerMaps, Encoding.UTF8)) is Dictionary<string, object> d)
                    return ((System.Collections.IEnumerable)d["rows"]).Cast<string>().ToList();
            }
            catch { }
            return new string[0];
        }

        // one of the tables the game reads instead of its own (botassist new_content.inl), or null
        public static string Table(string game, string name)
        {
            try
            {
                var nar = Path.Combine(game, "Data", "newcso.nar");
                if (!File.Exists(nar))
                    return null;
                var e = Mods.NarEntries(nar).FirstOrDefault(x => x.Name == "/newcso/newcso_tables/" + name);
                if (e == null)
                    return null;
                var body = new byte[e.Size];
                using (var f = File.OpenRead(nar))
                {
                    f.Position = e.At;
                    for (int have = 0, n; have < body.Length; have += n)
                        if ((n = f.Read(body, have, body.Length - have)) <= 0)
                            return null;
                }
                return Encoding.GetEncoding(28591).GetString(body).TrimEnd('\0');
            }
            catch { return null; }
        }

        public static string Url { get { try { return File.Exists(ListFile("newcso")) ? Load("newcso").Url : null; } catch { return null; } } }

        // the repository's zip that the player downloaded in a browser (ByHand.cs), in place of the ranges of the one there
        static string byHand;
        public static void FromZip(string game, string voice, string file, Logger log)
        {
            byHand = file;
            try { Ensure(game, voice, log); }
            finally { byHand = null; }
        }

        static void Get(string game, string name, string what, Logger log, bool again)
        {
            var began = DateTime.UtcNow;
            try
            {
                if (!File.Exists(ListFile(name)) || !again && UpToDate(game, name))
                    return;
                Task.Run(() => Build(game, name, what, log)).GetAwaiter().GetResult();
                File.Delete(LaterFile(game));
            }
            catch (Exception ex)
            {
                while (ex is AggregateException && ex.InnerException != null)
                    ex = ex.InnerException;
                log("Couldn't get " + what + " (" + ex.Message + "). The game works without them, and what came is kept: More > Download the extra content again goes on from there, or a later Play.");
                try
                {
                    if ((DateTime.UtcNow - began).TotalSeconds > 45)
                        File.WriteAllText(LaterFile(game), "");
                }
                catch { }
            }
        }

        static void Build(string game, string name, string what, Logger log)
        {
            var pack = Load(name);
            string nar = NarFile(game, name), part = nar + ".part", got = nar + ".got", journal = part + ".txt", prefix = "/" + pack.Folder + "/";
            long total = pack.Files.Sum(f => f.Size);
            if (new DriveInfo(Path.GetPathRoot(Path.GetFullPath(game))).AvailableFreeSpace < total + (200L << 20))
                throw new Exception("there isn't enough free space on the game's drive: " + (total >> 20) + " MB and some room are needed");
            var done = new List<Mods.NarEntry>();
            var left = pack.Files.ToDictionary(f => f.Name);
            bool whole = false;
            Salvage(part, journal, got);
            try
            {
                using (var to = new FileStream(part, FileMode.Create, FileAccess.ReadWrite))
                using (var notes = new StreamWriter(journal, false) { AutoFlush = true })
                {
                    to.Write(Mods.NarHead, 0, Mods.NarHead.Length);
                    try
                    {
                        foreach (var old in new[] { nar, got })
                            Reuse(old, prefix, left, to, done, notes);
                        if (left.Count > 0)
                            Download(pack, prefix, left, to, done, notes, what, log);
                        foreach (var e in pack.Edits)
                            Make(e, prefix, to, done);
                        whole = true;
                    }
                    finally
                    {
                        // (an interrupted download: what it got makes a valid archive, for the next time)
                        long end = done.Count == 0 ? Mods.NarHead.Length : done.Max(e => e.At + e.Size);
                        to.SetLength(end);
                        to.Position = end;
                        Mods.WriteNarDirectory(to, done);
                    }
                }
            }
            finally
            {
                File.Delete(journal);
                if (!whole && File.Exists(part))
                {
                    if (File.Exists(got))
                        File.Delete(got);
                    File.Move(part, got);
                }
            }
            if (File.Exists(nar))
                File.Delete(nar);
            File.Move(part, nar);
            if (File.Exists(got))
                File.Delete(got);
            File.WriteAllText(StampFile(game, name), Stamp(game, name));
            log("Ready: " + what + " (" + done.Count + " files, Data\\" + pack.Nar + ").");
        }

        // each file that's in the archive already, in case the launcher is closed before its directory is written
        static void Note(TextWriter notes, Stream to, Mods.NarEntry e)
        {
            to.Flush();
            notes.WriteLine(e.At + "\t" + e.Size + "\t" + e.Crc + "\t" + e.Name);
        }

        // what a launcher closed in the middle of a download left (the files, and the notes of which) becomes an interrupted
        // download's archive, unless there's one with more. Every file is checked again when it's used
        static void Salvage(string part, string journal, string got)
        {
            try
            {
                if (!File.Exists(part) || !File.Exists(journal))
                    return;
                var done = new List<Mods.NarEntry>();
                long length = new FileInfo(part).Length, end = 0;
                foreach (var line in File.ReadAllLines(journal))
                {
                    var t = line.Split('\t');
                    if (t.Length != 4 || !long.TryParse(t[0], out long at) || !int.TryParse(t[1], out int size) || !uint.TryParse(t[2], out uint crc) || at + size > length)
                        continue;
                    done.Add(new Mods.NarEntry { Name = t[3], At = at, Size = size, Crc = crc });
                    end = Math.Max(end, at + size);
                }
                if (done.Count == 0 || File.Exists(got) && new FileInfo(got).Length > end)
                    return;
                using (var to = new FileStream(part, FileMode.Open, FileAccess.ReadWrite))
                {
                    to.SetLength(end);
                    to.Position = end;
                    Mods.WriteNarDirectory(to, done);
                }
                File.Delete(got);
                File.Move(part, got);
            }
            catch { } // (it's downloaded again)
        }

        static void Make(Edit e, string prefix, Stream to, List<Mods.NarEntry> done)
        {
            var from = done.First(x => x.Name == prefix + e.From);
            var body = new byte[from.Size];
            to.Position = from.At;
            for (int have = 0, n; have < body.Length; have += n)
                if ((n = to.Read(body, have, body.Length - have)) <= 0)
                    throw new IOException("the archive can't be read back");
            bool secret = e.Name.EndsWith(".cso");
            var latin = Encoding.GetEncoding(28591); // (every byte as it is)
            string text = latin.GetString(secret ? Tea(body, false) : body).TrimEnd('\0');
            var rows = text.Split('\n').Select(r => r.TrimEnd('\r')).Where(r => r.Length > 0 && !e.Drop.Contains(r.Split(',')[0].Trim())).Concat(e.Add);
            body = latin.GetBytes(string.Join("\r\n", rows) + "\r\n");
            if (secret)
                body = Tea(body, true);
            long end = done.Max(x => x.At + x.Size);
            to.Position = end;
            to.Write(body, 0, body.Length);
            done.Add(new Mods.NarEntry { Name = prefix + e.Name, At = end, Size = body.Length, Crc = ~Mods.Crc(0xffffffff, body, body.Length) });
        }

        // the game's encrypted tables (tools/csodec.py): TEA, blocks of 8 bytes, zeros at the end
        static byte[] Tea(byte[] data, bool encrypt)
        {
            const uint delta = 0x9E3779B9, k0 = 0xB38520FD, k1 = 0x5F30E75F, k2 = 0xE2EB67E0, k3 = 0xFC67A521;
            var r = new byte[(data.Length + 7) / 8 * 8];
            Array.Copy(data, r, data.Length);
            unchecked
            {
                for (int i = 0; i < r.Length; i += 8)
                {
                    uint a = BitConverter.ToUInt32(r, i), b = BitConverter.ToUInt32(r, i + 4), sum = encrypt ? 0 : delta << 5;
                    for (int n = 0; n < 32; n++)
                        if (encrypt)
                        {
                            sum += delta;
                            a += ((b << 4) + k0) ^ (b + sum) ^ ((b >> 5) + k1);
                            b += ((a << 4) + k2) ^ (a + sum) ^ ((a >> 5) + k3);
                        }
                        else
                        {
                            b -= ((a << 4) + k2) ^ (a + sum) ^ ((a >> 5) + k3);
                            a -= ((b << 4) + k0) ^ (b + sum) ^ ((b >> 5) + k1);
                            sum -= delta;
                        }
                    BitConverter.GetBytes(a).CopyTo(r, i);
                    BitConverter.GetBytes(b).CopyTo(r, i + 4);
                }
            }
            return r;
        }

        static void Reuse(string old, string prefix, Dictionary<string, Entry> left, Stream to, List<Mods.NarEntry> done, TextWriter notes)
        {
            if (!File.Exists(old))
                return;
            List<Mods.NarEntry> has;
            try { has = Mods.NarEntries(old); }
            catch { return; } // (a damaged one: everything is downloaded)
            using (var from = File.OpenRead(old))
                foreach (var e in has)
                {
                    if (!e.Name.StartsWith(prefix) || !left.TryGetValue(e.Name.Substring(prefix.Length), out var want) || e.Crc != want.Crc || e.Size != want.Size)
                        continue;
                    from.Position = e.At;
                    if (Put(new Part(from, e.Size), want, prefix, to, done))
                    {
                        left.Remove(want.Name);
                        Note(notes, to, done.Last());
                    }
                }
        }

        // a file into the archive; false when it isn't the one expected (the next one is written over it)
        static bool Put(Stream from, Entry f, string prefix, Stream to, List<Mods.NarEntry> done)
        {
            long at = to.Position, size = 0;
            uint crc = 0xffffffff;
            var buffer = new byte[81920];
            for (int n; (n = from.Read(buffer, 0, buffer.Length)) > 0 && size <= f.Size; size += n)
            {
                crc = Mods.Crc(crc, buffer, n);
                to.Write(buffer, 0, n);
            }
            if (size != f.Size || ~crc != f.Crc)
            {
                to.Position = at;
                return false;
            }
            done.Add(new Mods.NarEntry { Name = prefix + f.Name, At = at, Size = (int)size, Crc = ~crc });
            return true;
        }

        // ---- the repository's zip, read in pieces
        static void Download(Pack pack, string prefix, Dictionary<string, Entry> left, Stream to, List<Mods.NarEntry> done, TextWriter notes, string what, Logger log)
        {
            using (var http = new HttpClient { Timeout = TimeSpan.FromSeconds(60) }) // (for an answer to begin, not for all of it)
            {
                http.DefaultRequestHeaders.UserAgent.ParseAdd("CSNZ-Revived-Launcher");
                log("Getting " + what + (byHand != null ? " from " + byHand + "..." : " from gaz's repository (git.gtahub.st)..."));
                var news = DateTime.UtcNow; // the last file that came
                for (int failures = 0; ;)
                {
                    int before = left.Count;
                    try
                    {
                        var zip = Directory_(http, pack.Url);
                        var runs = Runs(left.Values, zip);
                        long total = runs.Sum(r => r.Sum(x => x.Value.Packed)), read = 0;
                        int told = 0;
                        foreach (var run in runs)
                            using (var s = Open(http, pack.Url, run[0].Value.At, run.Last().Value.At + run.Last().Value.Packed + 2048))
                                foreach (var x in run)
                                {
                                    s.SkipTo(x.Value.At - run[0].Value.At);
                                    var head = s.Exactly(30);
                                    if (BitConverter.ToUInt32(head, 0) != 0x04034b50)
                                        throw new InvalidDataException("the repository's zip isn't as expected");
                                    s.Exactly(BitConverter.ToUInt16(head, 26) + BitConverter.ToUInt16(head, 28));
                                    var body = new Part(s, x.Value.Packed);
                                    using (var plain = x.Value.Method == 8 ? new DeflateStream(body, CompressionMode.Decompress, true) : (Stream)body)
                                        if (!Put(plain, x.Key, prefix, to, done))
                                            throw new InvalidDataException(x.Key.Source + " isn't the expected one");
                                    left.Remove(x.Key.Name);
                                    Note(notes, to, done.Last());
                                    news = DateTime.UtcNow;
                                    read += x.Value.Packed;
                                    if (total > 0 && read * 10 / total > told)
                                    {
                                        told = (int)(read * 10 / total);
                                        log("  " + told * 10 + "% of " + Math.Max(1, total >> 20) + " MB");
                                    }
                                }
                        return;
                    }
                    catch (Exception ex) when (byHand == null && (ex is IOException && !(ex is InvalidDataException) || ex is HttpRequestException || ex is OperationCanceledException))
                    {
                        failures = left.Count < before ? 1 : failures + 1;
                        // (no Internet, or a repository that's too busy: Play doesn't wait for it)
                        if (failures > 3 || left.Count == before && ex is HttpRequestException || failures > 0 && (DateTime.UtcNow - news).TotalSeconds > 100)
                            throw new Exception("the repository doesn't answer: " + ex.Message);
                        log("  the connection dropped, trying again...");
                        Thread.Sleep(3000);
                    }
                }
            }
        }

        // the files wanted, in the zip's order, those near each other in one request. The repository's server only takes so many
        // requests in a while (it answered 429 after some fifty): what's between two files is read and thrown away when it's
        // little, and more of it when they would still be too many
        static List<List<KeyValuePair<Entry, Zipped>>> Runs(IEnumerable<Entry> files, Dictionary<string, Zipped> zip)
        {
            var all = files.ToList();
            for (long gap = 512 << 10; ; gap *= 2)
            {
                var runs = Runs(all, zip, gap);
                if (runs.Count <= 24 || gap >= 4 << 20)
                    return runs;
            }
        }

        static List<List<KeyValuePair<Entry, Zipped>>> Runs(IEnumerable<Entry> files, Dictionary<string, Zipped> zip, long gap)
        {
            var runs = new List<List<KeyValuePair<Entry, Zipped>>>();
            foreach (var x in files.Select(f => new KeyValuePair<Entry, Zipped>(f, zip.TryGetValue(f.Source, out var z) ? z : throw new InvalidDataException("the repository has no " + f.Source)))
                .OrderBy(x => x.Value.At))
            {
                var last = runs.LastOrDefault()?.Last().Value;
                if (last == null || x.Value.At - last.At - last.Packed > gap)
                    runs.Add(new List<KeyValuePair<Entry, Zipped>>());
                runs.Last().Add(x);
            }
            return runs;
        }

        // the zip's directory, at its end
        static Dictionary<string, Zipped> Directory_(HttpClient http, string url)
        {
            byte[] tail;
            using (var s = Open(http, url, null, 65536 + 22))
                tail = s.Rest();
            int end = tail.Length - 22;
            while (end >= 0 && BitConverter.ToUInt32(tail, end) != 0x06054b50)
                end--;
            if (end < 0)
                throw new InvalidDataException("the repository's zip isn't as expected");
            int count = BitConverter.ToUInt16(tail, end + 10);
            long size = BitConverter.ToUInt32(tail, end + 12), at = BitConverter.ToUInt32(tail, end + 16);
            if (count == 0xffff || at == 0xffffffff || size > 64 << 20)
                throw new InvalidDataException("the repository's zip isn't as expected");
            byte[] dir;
            using (var s = Open(http, url, at, at + size))
                dir = s.Exactly((int)size);
            var r = new Dictionary<string, Zipped>();
            for (int i = 0, p = 0; i < count; i++)
            {
                if (p + 46 > dir.Length || BitConverter.ToUInt32(dir, p) != 0x02014b50)
                    throw new InvalidDataException("the repository's zip isn't as expected");
                int name = BitConverter.ToUInt16(dir, p + 28);
                var file = Encoding.UTF8.GetString(dir, p + 46, name);
                r[file.Substring(file.IndexOf('/') + 1)] = new Zipped // (everything is in a folder with the repository's name)
                { At = BitConverter.ToUInt32(dir, p + 42), Packed = BitConverter.ToUInt32(dir, p + 20), Method = BitConverter.ToUInt16(dir, p + 10) };
                p += 46 + name + BitConverter.ToUInt16(dir, p + 30) + BitConverter.ToUInt16(dir, p + 32);
            }
            return r;
        }

        // bytes [from, to) of the file; from null: its last `to` bytes
        static Net Open(HttpClient http, string url, long? from, long to)
        {
            if (byHand != null)
            {
                var f = File.OpenRead(byHand);
                f.Position = Math.Max(0, Math.Min(f.Length, from ?? f.Length - to));
                return new Net(f);
            }
            for (int busy = 0; ; busy++)
            {
                var answer = Ask(http, url, from, to, out int wait);
                if (answer != null)
                    return answer;
                if (busy >= 5 || busy > 0 && wait > 30000)
                    throw new IOException("git.gtahub.st has too many requests now");
                Thread.Sleep(wait);
            }
        }

        // null: too many requests, again in `wait` (it says how long)
        static Net Ask(HttpClient http, string url, long? from, long to, out int wait)
        {
            wait = 0;
            using (var req = new HttpRequestMessage(HttpMethod.Get, url))
            {
                req.Headers.Range = new RangeHeaderValue(from, from == null ? to : to - 1);
                var resp = http.SendAsync(req, HttpCompletionOption.ResponseHeadersRead).GetAwaiter().GetResult();
                if (resp.StatusCode != System.Net.HttpStatusCode.PartialContent)
                {
                    int code = (int)resp.StatusCode;
                    if (code == 429)
                    {
                        double s = resp.Headers.RetryAfter?.Delta?.TotalSeconds ?? 10;
                        wait = (int)(Math.Max(1, Math.Min(60, s)) * 1000) + 500;
                        resp.Dispose();
                        return null;
                    }
                    resp.Dispose();
                    throw new HttpRequestException("git.gtahub.st answered " + code);
                }
                return new Net(resp);
            }
        }

        // an answer's bytes; a connection that sends nothing for 60 s counts as dropped
        class Net : Stream
        {
            readonly HttpResponseMessage resp;
            readonly Stream s;
            long at;
            public Net(FileStream file) { s = file; }
            public Net(HttpResponseMessage r) { resp = r; s = r.Content.ReadAsStreamAsync().GetAwaiter().GetResult(); }
            public override int Read(byte[] b, int o, int n)
            {
                if (resp == null)
                {
                    int read = s.Read(b, o, n);
                    at += read;
                    return read;
                }
                using (var idle = new CancellationTokenSource(TimeSpan.FromSeconds(60)))
                using (idle.Token.Register(resp.Dispose)) // (.NET Framework's network streams don't look at the token)
                    try
                    {
                        int got = s.ReadAsync(b, o, n, idle.Token).GetAwaiter().GetResult();
                        at += got;
                        return got;
                    }
                    catch (Exception ex) when (!(ex is IOException)) { throw new IOException(ex.Message, ex); }
            }
            public byte[] Exactly(int n)
            {
                var b = new byte[n];
                for (int have = 0; have < n;)
                {
                    int got = Read(b, have, n - have);
                    if (got <= 0)
                        throw new IOException("the connection was cut");
                    have += got;
                }
                return b;
            }
            public void SkipTo(long to)
            {
                if (to < at)
                    throw new InvalidDataException("the repository's zip isn't as expected");
                while (at < to)
                    Exactly((int)Math.Min(65536, to - at));
            }
            public byte[] Rest()
            {
                using (var m = new MemoryStream())
                {
                    CopyTo(m);
                    return m.ToArray();
                }
            }
            protected override void Dispose(bool all) { if (all) { resp?.Dispose(); s.Dispose(); } base.Dispose(all); }
            public override bool CanRead => true;
            public override bool CanSeek => false;
            public override bool CanWrite => false;
            public override long Length => throw new NotSupportedException();
            public override long Position { get => at; set => throw new NotSupportedException(); }
            public override void Flush() { }
            public override long Seek(long o, SeekOrigin w) => throw new NotSupportedException();
            public override void SetLength(long v) => throw new NotSupportedException();
            public override void Write(byte[] b, int o, int n) => throw new NotSupportedException();
        }

        // the next `size` bytes of another stream
        class Part : Stream
        {
            readonly Stream s;
            long left;
            public Part(Stream from, long size) { s = from; left = size; }
            public override int Read(byte[] b, int o, int n)
            {
                if (left <= 0 || n <= 0)
                    return 0;
                int got = s.Read(b, o, (int)Math.Min(n, left));
                if (got <= 0)
                    throw new IOException("the connection was cut");
                left -= got;
                return got;
            }
            public override bool CanRead => true;
            public override bool CanSeek => false;
            public override bool CanWrite => false;
            public override long Length => throw new NotSupportedException();
            public override long Position { get => throw new NotSupportedException(); set => throw new NotSupportedException(); }
            public override void Flush() { }
            public override long Seek(long o, SeekOrigin w) => throw new NotSupportedException();
            public override void SetLength(long v) => throw new NotSupportedException();
            public override void Write(byte[] b, int o, int n) => throw new NotSupportedException();
        }

        // "Restore the original game": the archives out of Data
        public static void Remove(string game, Logger log)
        {
            foreach (var name in Names)
                foreach (var f in new[] { NarFile(game, name), StampFile(game, name), NarFile(game, name) + ".got", NarFile(game, name) + ".part", NarFile(game, name) + ".part.txt", NarFile(game, name) + ".later" })
                    try
                    {
                        if (!File.Exists(f))
                            continue;
                        File.Delete(f);
                        if (f.EndsWith(".nar"))
                            log("  removed Data\\" + Path.GetFileName(f));
                    }
                    catch (Exception ex) { log("  couldn't remove Data\\" + Path.GetFileName(f) + ": " + ex.Message); }
            try { if (File.Exists(ServerMaps)) File.Delete(ServerMaps); } catch { }
        }
    }
}
