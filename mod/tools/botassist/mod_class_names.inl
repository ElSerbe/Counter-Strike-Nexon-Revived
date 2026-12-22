// ---------------------------------------------------------------- the mods' characters in the match's class menu (#272)
// A mod's character is on one of the game's classes, and the menu that chooses the class in a match only knows the class: it
// wrote GIGN on all of them. client.dll 0x029e99b0 (thiscall, CCSClassMenu) fills its ten buttons, asking hw.dll's list
// (this +0x27c) for the class number of each (vfunc 0x3c: page, button) and its name. Once it's done, the button of a class that
// would dress the player as a mod's character (mod_items.inl, MiDress: the one worn, else the first of the class order) gets
// that character's name. The picture stays the class's. What the player has comes from the server, asked now and then, not here.
// Untested in game (2026-12-22).
#include <mutex>
static const DWORD MN_FILL = 0x029e99b0;
static const int MN_BUTTONS = 10;
typedef void(__fastcall* MnFillFn)(int* menu, void* edx);
static MnFillFn g_mnFill;
static std::mutex g_mnLock;
static std::map<std::string, std::map<int, std::wstring>> g_mnNames; // player -> class number -> what to write

// from the watcher
static void MnAsk()
{
    static DWORD next = 0;
    if (!g_mnFill || (int)(GetTickCount() - next) < 0 || g_miState != 2 || !MiAny()) // (read by the game's own thread, never here)
        return;
    next = GetTickCount() + 8000;
    static const bool any = std::any_of(g_miItems.begin(), g_miItems.end(), [](const std::pair<const int, MiItem>& i) { return i.second.kind == "character"; });
    if (!any)
        return;
    std::string text = HttpGet(L"/api/moditems");
    Jv root;
    const char* at = text.c_str();
    const Jv* list = JvParse(at, text.c_str() + text.size(), root, 0) ? root.get("players") : nullptr;
    if (!list)
        return;
    std::map<std::string, std::map<int, std::wstring>> names;
    for (auto& p : list->a)
        for (const char* where : { "items", "classes" }) // (the one worn goes first)
            if (const Jv* all = p.get(where))
                for (auto& n : all->a)
                {
                    const MiItem* m = MiFind((int)n.n);
                    if (!m || m->kind != "character" || m->title.empty())
                        continue;
                    wchar_t w[128] = {};
                    MultiByteToWideChar(CP_UTF8, 0, m->title.c_str(), -1, w, 127);
                    names[p.str("name")].emplace(m->cls, w);
                }
    std::lock_guard<std::mutex> hold(g_mnLock);
    g_mnNames.swap(names);
}

static void __fastcall HookedMnFill(int* menu, void* edx)
{
    g_mnFill(menu, edx);
    int who = g_mhHw ? MhHw<int>(MH_LOCAL) : -1;
    if (who < 0 || who >= 64)
        return;
    const char* name = (const char*)(0x0621acc0 + g_mhHw) + who * MH_PLAYER_SIZE; // cl.players[].name
    int* list = (int*)menu[0x9f];
    int** buttons = (int**)menu[0x7d];
    if (!list || !buttons || !memchr(name, 0, 64))
        return;
    std::lock_guard<std::mutex> hold(g_mnLock);
    auto mine = g_mnNames.find(name);
    if (mine == g_mnNames.end())
        return;
    for (int i = 0; i < MN_BUTTONS; i++)
    {
        int cls = (*(int(__thiscall***)(void*, int, int))list)[0x3c / 4](list, menu[0x9c], i);
        auto it = mine->second.find(cls);
        if (cls > 0 && it != mine->second.end() && buttons[i])
            (*(void(__thiscall***)(void*, const wchar_t*))buttons[i])[0x280 / 4](buttons[i], it->second.c_str()); // SetText
    }
}

static void InstallModClassNames(HMODULE client)
{
    if (g_mnFill)
        return;
    static const unsigned char fill[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 };
    bool ok = g_mhHw && VcHook(MN_FILL + VcDelta(client), fill, sizeof(fill), 10, (void*)HookedMnFill, (void**)&g_mnFill);
    Log("mod characters' names in the class menu: %s", ok ? "ok" : "client.dll isn't the expected one");
}
