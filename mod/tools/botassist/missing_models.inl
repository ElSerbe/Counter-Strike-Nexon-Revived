// ---------------------------------------------------------------- a match whose host has files this PC doesn't
// Everything the host's server loads is asked of whoever enters: hw.dll 0x023bc390 (CL_PrecacheResources) goes through the list
// (0x0576b8a8: name, +0x84 type, +0x88 number, +0x90 flags, +0xc4 the next one; 0x0576b7e4 is its end) and without one of the models
// it disconnects ("Cannot continue without model"). A sprite it doesn't have closes the game later, when it's drawn. So a player without
// Nexon's last updates (Data/newcso.nar: not downloaded, or not whole), or who enters a room without its mods, couldn't play with
// somebody who has them. In somebody else's match, a model or a sprite of that list that this PC doesn't have is read from another of
// the game's: Nexon's weapons, from the weapon each rides on; any other weapon, from the AK-47; a character, from the GIGN or the
// Elite Crew; the rest (accessories, effects), from the game's empty ones. Maps are left alone: without the map there's no match.
// Untested in game (2026-12-23).
#include <mutex>
#include <unordered_set>
static const DWORD MM_PRECACHE = 0x023bc390, MM_LIST = 0x0576b8a8, MM_LIST_END = 0x0576b7e4, MM_HOSTING = 0x03fb5ee0; // sv.active
static const int MM_TYPE = 0x84, MM_NEXT = 0xc4, MM_MODEL = 2;
typedef int(__cdecl* MmPrecacheFn)();
static MmPrecacheFn g_mmPrecache;
static DWORD g_mmHw = 0;
static std::mutex g_mmLock;
static std::unordered_set<std::string> g_mmAsked;          // the host's models and sprites, empty in a match of one's own
static std::map<std::string, std::string> g_mmNexon;       // Nexon's last weapons: their files -> their carrier's
static volatile LONG g_mmGuest = 0, g_mmTold = 0;

static std::string MmName(const char* name)
{
    std::string n = name;
    for (auto& c : n)
        c = c == '\\' ? '/' : (char)tolower((unsigned char)c);
    return n.compare(0, 2, "./") ? n : n.substr(2);
}

static bool MmEnds(const std::string& n, const char* end)
{
    size_t len = strlen(end);
    return n.size() >= len && !n.compare(n.size() - len, len, end);
}

static void MmReadNexon()
{
    FILE* f = fopen((std::string(g_dir) + "botassist_mods\\nexon_weapons\\mod.json").c_str(), "rb");
    if (!f)
        return;
    std::string text;
    char buf[4096];
    for (size_t got; (got = fread(buf, 1, sizeof(buf), f)) > 0;)
        text.append(buf, got);
    fclose(f);
    Jv root;
    const char* p = text.c_str();
    const Jv* list = JvParse(p, text.c_str() + text.size(), root, 0) ? root.get("weapons") : nullptr;
    for (size_t k = 0; list && k < list->a.size(); k++)
    {
        static const char* const files[3][2] = { { "viewModel", "v_" }, { "playerModel", "p_" }, { "worldModel", "w_" } };
        std::string carrier = list->a[k].str("carrier");
        for (auto& what : files)
        {
            std::string file = MmName(list->a[k].str(what[0]).c_str());
            if (!file.empty() && !carrier.empty())
                g_mmNexon.emplace(file, std::string("models/") + what[1] + carrier + ".mdl");
        }
    }
}

// what to read instead, best first
static std::vector<std::string> MmOthers(const std::string& n)
{
    if (MmEnds(n, ".spr"))
        return { "sprites/null.spr" };
    if (!n.compare(0, 14, "models/player/"))
    {
        size_t end = n.find('/', 14);
        std::string who = n.substr(14, end == std::string::npos ? end : end - 14);
        bool terrorist = MmEnds(who, "tr") || MmEnds(who, "_t");
        return { terrorist ? "models/player/leet/leet.mdl" : "models/player/gign/gign.mdl" };
    }
    std::vector<std::string> out;
    auto it = g_mmNexon.find(n);
    if (it != g_mmNexon.end())
        out.push_back(it->second);
    size_t at = n.rfind('/') + 1;
    if (n.size() > at + 2 && n[at + 1] == '_' && strchr("vpw", n[at]))
        out.push_back(std::string("models/") + n[at] + "_ak47.mdl");
    out.push_back("models/null.mdl");
    return out;
}

// An accessory the game's tables have and its files don't (8892 Sephiroth and 8893 CS Devil, given by our boxes and the Rift Exchange
// until 2.0.8): "Mod_NumForName: models/costume/eventmatchcup2_costume2_head.mdl not found" closed the game for whoever wore it, in
// their own match too (#343). It's an empty model now: nothing is worn.
static void* MissingAccessory(void* self, void* edx, const std::string& n, const char* options, const char* pathID)
{
    if (n.compare(0, 15, "models/costume/") || !MmEnds(n, ".mdl"))
        return nullptr;
    void* o = g_fsOpen(self, edx, "models/null.mdl", options, pathID);
    static volatile LONG told = 0;
    if (o && InterlockedIncrement(&told) <= 20)
        Log("missing files: the game has no %s: the accessory isn't shown", n.c_str());
    return o;
}

// the game opens a file and there's none (model_aliases.inl, after everything else)
static void* MissingModel(void* self, void* edx, const char* name, const char* options, const char* pathID)
{
    if (!name || !options || options[0] != 'r' || g_fsAsking == GetCurrentThreadId())
        return nullptr;
    std::string n = MmName(name);
    if (void* o = MissingAccessory(self, edx, n, options, pathID))
        return o;
    if (!g_mmGuest)
        return nullptr;
    if (!MmEnds(n, ".mdl") && !MmEnds(n, ".spr"))
        return nullptr;
    std::vector<std::string> others;
    {
        std::lock_guard<std::mutex> hold(g_mmLock);
        if (!g_mmAsked.count(n) && n.compare(0, 14, "models/player/"))
            return nullptr;
        others = MmOthers(n);
    }
    for (auto& other : others)
        if (void* o = g_fsOpen(self, edx, other.c_str(), options, pathID))
        {
            if (InterlockedIncrement(&g_mmTold) <= 60)
                Log("missing files: the host has %s and this PC doesn't: %s is shown", name, other.c_str());
            return o;
        }
    return nullptr;
}

static void FmGuestForget(); // weapon_filter_menu.inl
static void MmReadList()
{
    std::unordered_set<std::string> asked;
    bool guest = !*(int*)(MM_HOSTING + g_mmHw);
    unsigned char* end = (unsigned char*)(MM_LIST_END + g_mmHw);
    int n = 0;
    if (guest)
        for (unsigned char* r = *(unsigned char**)(MM_LIST + g_mmHw); r && r != end && n < 20000; r = *(unsigned char**)(r + MM_NEXT), n++)
            if (*(int*)(r + MM_TYPE) == MM_MODEL && *r != '*' && memchr(r, 0, 128))
            {
                std::string name = MmName((const char*)r);
                if (name.compare(0, 5, "maps/"))
                    asked.insert(name);
            }
    if (guest && g_mmNexon.empty())
        MmReadNexon();
    std::lock_guard<std::mutex> hold(g_mmLock);
    g_mmAsked.swap(asked);
    InterlockedExchange(&g_mmTold, 0);
    InterlockedExchange(&g_mmGuest, guest);
    if (guest)
        FmGuestForget(); // (what the last host said its room doesn't sell)
    if (guest)
        Log("missing files: somebody else's match, %d models and sprites of the host's", (int)g_mmAsked.size());
}

static void SafeMmReadList()
{
    __try
    {
        MmReadList();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("missing files: exception 0x%08lX in the host's list (ignored)", GetExceptionCode());
    }
}

static int __cdecl HookedMmPrecache()
{
    SafeMmReadList();
    return g_mmPrecache();
}

static void InstallMissingModels()
{
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08, 0x53, 0x56, 0x57, 0x68 };
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw || g_mmPrecache)
        return;
    g_mmHw = VcDelta(hw);
    bool ok = VcHook(MM_PRECACHE + g_mmHw, code, sizeof(code), 6, (void*)HookedMmPrecache, (void**)&g_mmPrecache);
    Log("missing files: %s", ok ? "a match goes on without some of the host's models" : "hw.dll isn't the expected one: without one of the host's models there's no match");
}
