// ---------------------------------------------------------------- the texts that are new here, in the player's language
// The game's own texts come in its packs, a file for each language (cso_na_en.txt...). What this mod adds (its rooms' notices, the modes
// of the "Other" section, the names it gives things) is written in English in its programs. A file of the Translations folder, beside
// the launcher, gives the ones somebody has translated, in the game's own format, as many as they like:
//     "Welcome to Counter-Strike Nexon: Revived!"   "..."        the English text, as it's seen; %s, %d or {0}: whatever comes there
//     "CSO_Item_Name_AK47"                          "..."        or the name of one of the game's texts
// The launcher gives the chosen file to CSNZ_Server (Data\Translation.txt), which serves it here (GET /api/translation, one flat
// object) and to its own pages. It's on each player's PC, by what they see: in a room of somebody else too.
// Where the texts go by:
//   the game's texts by their name: vgui2's ILocalize (botassist.cpp, QuestText)
//   what the server says in the lobby: hw.dll's Packet_UMsg reads each text with 0x02750f40 (thiscall: reader, where to put it)
//   what a match's server says: the messages SayText, TextMsg, HudText and ShowMenu, at the list of the engine (hw.dll 0x02f47d14:
//   number, size, name[16], next, function), and the texts on the screen (screen_texts.inl)
// Data\Translation.record (the launcher makes it): what had no translation is sent back, for whoever is translating.
#include <unordered_map>
#include <unordered_set>
struct TrPattern
{
    std::vector<std::string> parts; // what's between the things that change, in lower case
    std::string to;
};
struct TrTable
{
    std::unordered_map<std::string, std::string> texts; // by the text or the name, in lower case
    std::vector<TrPattern> patterns;
};
static TrTable* volatile g_trTable = nullptr; // null: none chosen
static volatile LONG g_trRecord = 0;
static SRWLOCK g_trLock = SRWLOCK_INIT;
static std::unordered_map<std::string, std::string> g_trSeen;   // what was asked before, and "" for nothing
static std::unordered_map<std::string, std::wstring> g_trWide;  // those the game keeps a pointer to: never taken away
static std::unordered_set<std::string> g_trLack, g_trLackTold;

static std::string TrLower(std::string s)
{
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c += 32;
    return s;
}

// "%s", "%-3d", "%.1f", "%1$s" or "{0}" at s[i]: how long it is, 0 for none; which: the number it says, -1 the next one
static size_t TrHole(const std::string& s, size_t i, int& which)
{
    which = -1;
    size_t k = i + 1;
    if (s[i] == '{')
    {
        while (k < s.size() && isdigit((unsigned char)s[k]))
            k++;
        if (k == i + 1 || k > i + 3 || k >= s.size() || (s[k] != '}' && s[k] != ':'))
            return 0;
        which = atoi(s.c_str() + i + 1);
        while (k < s.size() && s[k] != '}')
            k++;
        return k < s.size() ? k + 1 - i : 0;
    }
    if (s[i] != '%')
        return 0;
    size_t digits = k;
    while (k < s.size() && isdigit((unsigned char)s[k]))
        k++;
    if (k > digits && k < s.size() && s[k] == '$')
        which = atoi(s.c_str() + digits) - 1, k++;
    while (k < s.size() && strchr("-+0123456789.l", s[k]))
        k++;
    return k < s.size() && s[k] && strchr("sdiufgcxSDIUFGX", s[k]) ? k + 1 - i : 0;
}

static void TrAdd(TrTable& t, const std::string& from, const std::string& to)
{
    if (from.empty() || to.empty())
        return;
    TrPattern p;
    std::string part, low = TrLower(from);
    int which, letters = 0;
    for (size_t i = 0; i < low.size();)
    {
        size_t hole = TrHole(low, i, which);
        if (hole)
        {
            p.parts.push_back(part);
            part.clear();
            i += hole;
            continue;
        }
        if (low[i] == '%' && i + 1 < low.size() && low[i + 1] == '%')
            i++;
        letters += isalpha((unsigned char)low[i]) || (unsigned char)low[i] >= 0x80;
        part += low[i++];
    }
    if (p.parts.empty())
    {
        t.texts[part] = to;
        return;
    }
    if (letters < 3) // ("%s: %s" is anything)
        return;
    p.parts.push_back(part);
    p.to = to;
    t.patterns.push_back(std::move(p));
}

static bool TrFits(const TrPattern& p, const std::string& low, const std::string& text, std::vector<std::string>& found)
{
    if (low.size() < p.parts[0].size() || low.compare(0, p.parts[0].size(), p.parts[0]))
        return false;
    const std::string& end = p.parts.back();
    found.clear();
    size_t at = p.parts[0].size();
    for (size_t i = 1; i < p.parts.size(); i++)
    {
        bool last = i + 1 == p.parts.size();
        size_t next = last ? (low.size() >= at + end.size() && !low.compare(low.size() - end.size(), end.size(), end) ? low.size() - end.size() : std::string::npos)
                           : p.parts[i].empty() ? at : low.find(p.parts[i], at);
        if (next == std::string::npos)
            return false;
        found.push_back(text.substr(at, next - at));
        at = next + p.parts[i].size();
    }
    return true;
}

static std::string TrFill(const std::string& to, const std::vector<std::string>& with)
{
    std::string out;
    int which, next = 0;
    for (size_t i = 0; i < to.size();)
    {
        size_t hole = TrHole(to, i, which);
        if (!hole)
        {
            if (to[i] == '%' && i + 1 < to.size() && to[i + 1] == '%')
                i++;
            out += to[i++];
            continue;
        }
        int n = which >= 0 ? which : next++;
        if (n < (int)with.size())
            out += with[n];
        i += hole;
    }
    return out;
}

// a whole text, or "" when there's no translation for it
static std::string TrOne(const TrTable& t, const std::string& text, int inside = 0)
{
    std::string low = TrLower(text);
    auto it = t.texts.find(low);
    if (it != t.texts.end())
        return it->second;
    std::vector<std::string> found;
    for (auto& p : t.patterns)
        if (TrFits(p, low, text, found))
        {
            for (auto& f : found) // (what's inside it may have its own: a weapon's name, "It belongs to %s" in a longer one)
                if (inside < 2 && std::any_of(f.begin(), f.end(), [](char c) { return isalpha((unsigned char)c) != 0; }))
                {
                    std::string own = TrOne(t, f, inside + 1);
                    if (!own.empty())
                        f = own;
                }
            return TrFill(p.to, found);
        }
    return "";
}

static std::vector<std::string> TrPieces(const std::string& text, size_t room, int letters = 0); // (below)

// what goes before and after the words: colours (\y, \w..., bytes 1 to 4), the number of a menu's line, signs
static size_t TrStart(const std::string& s)
{
    size_t i = 0;
    while (i < s.size())
    {
        unsigned char c = s[i];
        if (c == '\\' && i + 1 < s.size() && strchr("ywrdRYWD", s[i + 1]))
            i += 2;
        else if (c <= ' ' || strchr("*->#.)]", c))
            i++;
        else if (isdigit(c))
        {
            size_t k = i;
            while (k < s.size() && isdigit((unsigned char)s[k]))
                k++;
            if (k >= s.size() || (s[k] != '.' && s[k] != ')' && s[k] != ']'))
                break;
            i = k + 1;
        }
        else if (c == '[' && i + 1 < s.size() && isdigit((unsigned char)s[i + 1]))
            i++;
        else
            break;
    }
    return i;
}
static size_t TrEnd(const std::string& s, size_t start)
{
    size_t n = s.size();
    for (;;)
        if (n > start && (unsigned char)s[n - 1] <= ' ')
            n--;
        else if (n > start + 1 && s[n - 2] == '\\' && strchr("ywrdRYWD", s[n - 1]))
            n -= 2;
        else
            return n;
}

static std::string TrLine(const TrTable& t, const std::string& line, bool& any)
{
    std::string whole = TrOne(t, line);
    if (!whole.empty())
    {
        any = true;
        return whole;
    }
    size_t a = TrStart(line), b = TrEnd(line, a);
    std::string words = line.substr(a, b - a), to = a || b < line.size() ? TrOne(t, words) : "";
    size_t name = to.empty() && words[0] == '[' ? words.find(']') : std::string::npos; // "[Climb] Up to the end...", each by itself
    if (name != std::string::npos && name > 1 && name < 48 && name + 1 < words.size() && (unsigned char)words[name + 1] <= ' ')
    {
        size_t rest = name + 1;
        while (rest < words.size() && (unsigned char)words[rest] <= ' ')
            rest++;
        std::string title = TrOne(t, words.substr(1, name - 1)), text = TrOne(t, words.substr(rest));
        if (!text.empty())
            to = "[" + (title.empty() ? words.substr(1, name - 1) : title) + words.substr(name, rest - name) + text;
    }
    if (to.empty()) // "Best: 0:24", with "Best:" or "Best"
    {
        size_t colon = words.find(": ");
        if (colon != std::string::npos && colon > 1)
        {
            to = TrOne(t, words.substr(0, colon + 1));
            if (to.empty() && !(to = TrOne(t, words.substr(0, colon))).empty())
                to += ":";
            if (!to.empty())
            {
                std::string value = words.substr(colon + 2), its = TrOne(t, value);
                to += " " + (its.empty() ? value : its);
            }
        }
    }
    if (to.empty()) // a menu's line with a second colour, "Undead Scourge \dVampiric Aura, Levitation": each part by itself
        for (size_t at = words.find('\\'); at != std::string::npos; at = words.find('\\', at + 1))
            if (at > 0 && at + 2 < words.size() && strchr("ywrdRYWD", words[at + 1]))
            {
                bool some = false;
                std::string first = TrLine(t, words.substr(0, at), some), second = TrLine(t, words.substr(at), some);
                any |= some;
                return some ? line.substr(0, a) + first + second + line.substr(b) : line;
            }
    if (to.empty() && words.find(", ") != std::string::npos) // a list of names
    {
        bool some = false;
        for (size_t at = 0;;)
        {
            size_t end = words.find(", ", at);
            std::string one = words.substr(at, end == std::string::npos ? end : end - at), own = one.size() < 40 ? TrOne(t, one) : "";
            some |= !own.empty();
            to += own.empty() ? one : own;
            if (end == std::string::npos)
                break;
            to += ", ";
            at = end + 2;
        }
        if (!some)
            to.clear();
    }
    if (to.empty())
    {
        int letters = 0;
        for (char c : words)
            letters += isalpha((unsigned char)c) != 0;
        if (g_trRecord && letters > 3 && words.size() < 600 && words[0] != '#' && (words.find(' ') != std::string::npos || words.back() == '!') /* (a word alone is a player's name) */ && g_trLack.size() < 4000)
            g_trLack.insert(words);
        return line;
    }
    any = true;
    return line.substr(0, a) + to + line.substr(b);
}

// a text as it's seen, in UTF-8; "" when nothing of it has a translation
static std::string Tr(const std::string& text)
{
    TrTable* t = g_trTable;
    if (!t || text.size() < 2)
        return "";
    if (text.find('\r') != std::string::npos) // (the tables of missions have some; a translation's file can't)
    {
        std::string clean = text;
        clean.erase(std::remove(clean.begin(), clean.end(), '\r'), clean.end());
        return Tr(clean);
    }
    AcquireSRWLockExclusive(&g_trLock);
    auto seen = g_trSeen.find(text);
    if (seen != g_trSeen.end())
    {
        std::string got = seen->second;
        ReleaseSRWLockExclusive(&g_trLock);
        return got;
    }
    std::string out = TrOne(*t, text);
    if (out.empty())
    {
        bool any = false;
        for (size_t at = 0; at <= text.size();)
        {
            size_t end = text.find('\n', at);
            std::string line = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
            // a text too long for its line was cut in two or more (AMX Mod X does it at 69 letters)
            if (end != std::string::npos && line.size() > 40 && line.size() < 72 && TrOne(*t, line).empty())
            {
                std::string joined = line;
                size_t to = end;
                for (int more = 0; more < 4 && to != std::string::npos; more++)
                {
                    size_t next = text.find('\n', to + 1);
                    joined += " " + text.substr(to + 1, next == std::string::npos ? std::string::npos : next - to - 1);
                    to = next;
                    std::string own = TrOne(*t, joined);
                    if (own.empty())
                        continue;
                    for (auto& piece : TrPieces(own, 72))
                        out += piece + "\n";
                    out.pop_back();
                    any = true;
                    line.clear();
                    end = to;
                    break;
                }
            }
            out += line.empty() ? line : TrLine(*t, line, any);
            if (end == std::string::npos)
                break;
            out += '\n';
            at = end + 1;
        }
        if (!any)
            out.clear();
    }
    if (g_trSeen.size() > 3000)
        g_trSeen.clear();
    g_trSeen[text] = out;
    ReleaseSRWLockExclusive(&g_trLock);
    return out;
}

// what the game has room for: the lines at the end stay as they were until it fits, and no letter is cut
static std::string TrInto(const std::string& text, size_t room)
{
    std::string all = Tr(text);
    if (all.size() <= room)
        return all;
    std::vector<std::string> was, now;
    for (size_t at = 0; at <= text.size();)
    {
        size_t end = (std::min)(text.find('\n', at), text.size());
        was.push_back(text.substr(at, end - at));
        std::string own = Tr(was.back());
        now.push_back(own.empty() ? was.back() : own);
        at = end + 1;
    }
    size_t size = was.size();
    for (auto& s : now)
        size += s.size();
    for (size_t i = now.size(); i-- > 1 && size > room;)
        if (now[i].size() > was[i].size())
        {
            size -= now[i].size() - was[i].size();
            now[i] = was[i];
        }
    std::string out;
    for (size_t i = 0; i < now.size(); i++)
        out += (i ? "\n" : "") + now[i];
    if (out.size() > room)
    {
        size_t n = room;
        while (n && ((unsigned char)out[n] & 0xc0) == 0x80)
            n--;
        out.resize(n);
    }
    return out;
}

// one of the game's texts, by its name; or by the English one we'd give for it
static const wchar_t* TrToken(const char* token, const std::wstring* english)
{
    TrTable* t = g_trTable;
    if (!t || !token || !*token)
        return nullptr;
    if (*token == '#')
        token++;
    std::string key = TrLower(token);
    AcquireSRWLockExclusive(&g_trLock);
    auto it = g_trWide.find(key);
    const wchar_t* out = it == g_trWide.end() || it->second.empty() ? nullptr : it->second.c_str();
    if (it == g_trWide.end())
    {
        auto wide = [](const std::string& s) {
            std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], (int)w.size());
            return w;
        };
        auto own = t->texts.find(key);
        std::string to = own == t->texts.end() ? "" : own->second;
        if (to.empty() && english)
        {
            std::string e(WideCharToMultiByte(CP_UTF8, 0, english->c_str(), (int)english->size(), nullptr, 0, nullptr, nullptr), '\0');
            WideCharToMultiByte(CP_UTF8, 0, english->c_str(), (int)english->size(), &e[0], (int)e.size(), nullptr, nullptr);
            to = TrOne(*t, e);
            if (to.empty())
            {
                bool any = false;
                std::string line = TrLine(*t, e, any);
                to = any ? line : "";
            }
        }
        if (!to.empty() || english) // (the game asks for thousands that aren't here)
        {
            auto& kept = g_trWide[key] = wide(to);
            out = kept.empty() ? nullptr : kept.c_str();
        }
    }
    ReleaseSRWLockExclusive(&g_trLock);
    return out;
}

// ---- what the server says in the lobby
static const DWORD TR_READ_STRING = 0x02750f40, TR_UMSG = 0x02676530, TR_UMSG_END = 0x026795c0, TR_MESSAGES = 0x02f47d14;
struct TrReader // hw.dll's PacketReader
{
    void* vt;
    const char* data;
    int at, size;
};
typedef void*(__fastcall* TrReadFn)(TrReader* r, void* edx, void* to);
static TrReadFn g_trRead = nullptr;
static DWORD g_trHw = 0;

static bool TrPacketText(TrReader* r, std::string& text)
{
    __try
    {
        if (!r->data || r->at < 0 || r->at >= r->size)
            return false;
        const char* s = r->data + r->at;
        size_t n = strnlen(s, r->size - r->at);
        if (n < 2 || n >= (size_t)(r->size - r->at))
            return false;
        text.assign(s, n);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void* TrRead(TrReader* r, void* edx, void* to)
{
    std::string text, own;
    if (!TrPacketText(r, text) || (own = Tr(text)).empty())
        return g_trRead(r, edx, to);
    TrReader ours = { r->vt, own.c_str(), 0, (int)own.size() + 1 };
    void* got = g_trRead(&ours, edx, to);
    r->at += (int)text.size() + 1;
    return got;
}

static void* __fastcall HookedTrRead(TrReader* r, void* edx, void* to)
{
    DWORD from = (DWORD)_ReturnAddress() - g_trHw;
    return g_trTable && from >= TR_UMSG && from < TR_UMSG_END ? TrRead(r, edx, to) : g_trRead(r, edx, to);
}

// ---- what a match's server says
typedef int (*TrMessageFn)(const char* name, int size, void* bytes);
struct TrMessage // the engine's list
{
    int number, size;
    char name[16];
    TrMessage* next;
    TrMessageFn fn;
};
static struct
{
    const char* name;
    int start;   // the bytes before its texts
    size_t room; // how much client.dll keeps of each
    TrMessageFn game, ours;
} g_trMessages[4];

// one of the game's own ("#Game_connected"): what follows are names, or what a player says
static bool TrNamed(const char* text, int size)
{
    size_t n = strnlen(text, size);
    return n && (text[0] == '#' || (!memchr(text, ' ', n) && memchr(text, '_', n)));
}

// a long line in pieces of so many bytes, by its words; and of so many letters (a Chinese, Japanese or Korean one takes the place
// of two), 0: any number
static std::vector<std::string> TrPieces(const std::string& text, size_t room, int letters)
{
    std::vector<std::string> out;
    for (size_t at = 0; at < text.size();)
    {
        size_t n = (std::min)(room, text.size() - at);
        if (letters)
        {
            int wide = 0;
            size_t k = 0;
            for (; k < n && wide <= letters; k++)
                wide += ((unsigned char)text[at + k] & 0xc0) == 0x80 ? 0 : (unsigned char)text[at + k] >= 0xe3 ? 2 : 1;
            if (wide > letters)
                n = k - 1; // (the first byte of the one that doesn't fit)
        }
        if (at + n < text.size())
        {
            size_t space = text.rfind(' ', at + n);
            if (space != std::string::npos && space > at + n / 2)
                n = space + 1 - at;
            while (n > 1 && ((unsigned char)text[at + n] & 0xc0) == 0x80)
                n--;
        }
        out.push_back(text.substr(at, n));
        at += n;
    }
    return out;
}

// A line of the chat (TextMsg, 3): client.dll keeps 127 bytes of it and lost the rest. A longer one goes in several lines. The host's
// own come already in pieces, each but the last with a 0x1f at its end (ChatTell): joined here, to be translated as one.
static int TrChatLine(TrMessageFn game, const char* name, const char* b, std::string text)
{
    static std::string before;
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
        text.pop_back();
    if (!text.empty() && text.back() == '\x1f' && before.size() < 2000)
    {
        text.pop_back();
        before += text;
        return 1;
    }
    text = before + text;
    before.clear();
    std::string own = Tr(text);
    int r = 1;
    for (auto& piece : TrPieces(own.empty() ? text : own, 120, 56)) // (the game breaks a line anywhere, in the middle of a word)
    {
        std::string out(b, 4);
        out.append("%s", 3); // (so that a % in the line is only a %)
        out += piece + "\n";
        out += '\0';
        r = game(name, (int)out.size(), &out[0]);
    }
    return r;
}

// A line that comes as a text with holes and what goes in them, whole: AMX Mod X sends "%s" and then the line. false: one of them is
// the name of a text of the game's own
static bool TrChatText(const char* b, int start, int size, std::string& text)
{
    std::vector<std::string> parts;
    for (int at = start; at < size; at += (int)strnlen(b + at, size - at) + 1)
    {
        if (TrNamed(b + at, size - at) && (parts.empty() || b[at] == '#'))
            return false;
        parts.push_back(std::string(b + at, strnlen(b + at, size - at)));
    }
    if (parts.empty())
        return false;
    size_t next = 1;
    text.clear();
    for (size_t i = 0; i < parts[0].size(); i++)
        if (parts[0][i] == '%' && i + 1 < parts[0].size() && parts[0][i + 1] == 's' && next < parts.size())
        {
            text += parts[next++];
            i++;
        }
        else
            text += parts[0][i];
    return true;
}

static int TrPass(int i, const char* name, int size, void* bytes)
{
    TrMessageFn game = g_trMessages[i].game;
    int start = g_trMessages[i].start;
    const char* b = (const char*)bytes;
    if (!b || size <= start || size > 4096)
        return game(name, size, bytes);
    std::string line;
    if (i == 1 && b[0] == 3 && TrChatText(b, start, size, line))
        return TrChatLine(game, name, b, line);
    if (!g_trTable)
        return game(name, size, bytes);
    std::string out(b, start);
    bool any = false, named = false;
    if (i == 3) // a menu comes in pieces: all of it at once, at the last one
    {
        static std::string menu;
        menu.append(b + start, strnlen(b + start, size - start));
        if (b[3])
        {
            if (menu.size() < 8192)
                return 1;
        }
        std::string whole, own;
        whole.swap(menu);
        own = TrInto(whole, 500);
        if (own.empty())
            own = whole;
        // (in pieces again, none of them cutting a letter)
        for (size_t at = 0;;)
        {
            size_t n = (std::min)((size_t)170, own.size() - at);
            while (n && at + n < own.size() && ((unsigned char)own[at + n] & 0xc0) == 0x80)
                n--;
            bool more = at + n < own.size();
            std::string piece(b, 3);
            piece += (char)(more ? 1 : 0);
            piece += own.substr(at, n);
            piece += '\0';
            int r = game(name, (int)piece.size(), &piece[0]);
            at += n;
            if (!more)
                return r;
        }
    }
    for (int at = start; at < size;)
    {
        size_t n = strnlen(b + at, size - at);
        std::string text(b + at, n), own;
        named |= at == start && TrNamed(b + at, size - at);
        if (!named)
            own = TrInto(text, g_trMessages[i].room);
        any |= !own.empty();
        out += own.empty() ? text : own;
        if (at + (int)n < size)
            out += '\0';
        at += (int)n + 1;
    }
    return any ? game(name, (int)out.size(), &out[0]) : game(name, size, bytes);
}
template <int I> static int TrTake(const char* name, int size, void* bytes) { return TrPass(I, name, size, bytes); }

static void TrTakeMessages()
{
    if (!g_trMessages[0].name)
    {
        g_trMessages[0] = { "SayText", 1, 250, nullptr, TrTake<0> };
        g_trMessages[1] = { "TextMsg", 4 /* the kind, and three more */, 127, nullptr, TrTake<1> };
        g_trMessages[2] = { "HudText", 0, 500, nullptr, TrTake<2> };
        g_trMessages[3] = { "ShowMenu", 4, 500, nullptr, TrTake<3> };
    }
    __try
    {
        int left = 512;
        for (TrMessage* m = *(TrMessage**)(TR_MESSAGES + g_trHw); m && left--; m = m->next)
            for (auto& t : g_trMessages)
                if (m->fn && m->fn != t.ours && !_strnicmp(m->name, t.name, 16))
                {
                    t.game = m->fn;
                    m->fn = t.ours;
                }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// ---- the table
static void TrLoad(const std::string& json)
{
    auto* t = new TrTable();
    size_t i = json.find('{');
    auto* flat = ParseTexts(json.substr(i == std::string::npos ? 0 : i)); // (by the text in lower case)
    for (auto& kv : *flat)
    {
        std::string to(WideCharToMultiByte(CP_UTF8, 0, kv.second.c_str(), (int)kv.second.size(), nullptr, 0, nullptr, nullptr), '\0');
        WideCharToMultiByte(CP_UTF8, 0, kv.second.c_str(), (int)kv.second.size(), &to[0], (int)to.size(), nullptr, nullptr);
        if (kv.first == " record") // (no text begins with a space)
            InterlockedExchange(&g_trRecord, to == "1");
        else
            TrAdd(*t, kv.first, to);
    }
    delete flat;
    // the longest first: "%s has the flag" before "%s"
    std::stable_sort(t->patterns.begin(), t->patterns.end(), [](const TrPattern& a, const TrPattern& b) {
        size_t x = 0, y = 0;
        for (auto& p : a.parts) x += p.size();
        for (auto& p : b.parts) y += p.size();
        return x > y;
    });
    if (t->texts.empty() && t->patterns.empty() && !g_trRecord)
    {
        delete t;
        return;
    }
    Log("translation: %d texts, %d with something that changes%s", (int)t->texts.size(), (int)t->patterns.size(), g_trRecord ? "; those without one are written down" : "");
    g_trTable = t; // (kept as long as the game is open)
}

// from the watcher
static void TrTick()
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw || !GetModuleHandleA("client.dll"))
        return;
    static bool hooked = false;
    g_trHw = VcDelta(hw);
    if (!g_trTable)
    {
        TrTakeMessages();
        return;
    }
    if (!hooked)
    {
        hooked = true;
        static const unsigned char read[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 };
        if (!VcHook(TR_READ_STRING + g_trHw, read, sizeof(read), 10, (void*)HookedTrRead, (void**)&g_trRead))
            Log("translation: hw.dll isn't the expected one: what the server says in the lobby stays in English");
    }
    TrTakeMessages();
    static DWORD told = 0;
    if (!g_trRecord || GetTickCount() - told < 10000)
        return;
    told = GetTickCount();
    std::vector<std::string> fresh;
    AcquireSRWLockExclusive(&g_trLock);
    for (auto& s : g_trLack)
        if (g_trLackTold.insert(s).second)
            fresh.push_back(s);
    ReleaseSRWLockExclusive(&g_trLock);
    if (fresh.empty())
        return;
    std::string body = "[";
    for (auto& s : fresh)
    {
        body += body.size() > 1 ? ",\"" : "\"";
        for (char c : s)
            if (c == '"' || c == '\\')
                body += '\\', body += c;
            else if ((unsigned char)c >= ' ')
                body += c;
        body += '"';
    }
    HttpPost(L"/api/translation/missing", (body + "]").c_str());
}
