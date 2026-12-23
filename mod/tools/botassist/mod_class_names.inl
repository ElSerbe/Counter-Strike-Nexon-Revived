// ---------------------------------------------------------------- the mods' characters in the match's class menu (#272)
// A mod's character is on one of the game's classes, and the menu that chooses the class in a match only knows the class: it
// wrote GIGN on all of them. client.dll 0x029e99b0 (thiscall, CCSClassMenu) fills its ten buttons, asking hw.dll's list
// (this +0x27c) for the class number of each (vfunc 0x3c: page, button) and its name. Once it's done, the button of a class that
// would dress the player as a mod's character (mod_items.inl, MiDress: the one worn, else the first of the class order) gets
// that character's name, and the panel beside it (menu +0x258, one for each button) the character's picture: its "classimage" shows
// gfx/vgui/<class>.tga, 256x196, and the launcher makes gfx/vgui/csnzmod<item>.tga of the mod's or of its model (ModPictures.cs). A
// character with one of the game's models has that one's. Under the picture (+0x140), what the mod says about it.
// What the player has comes from the server, asked now and then, not here.
// Untested in game (2026-12-23).
#include <mutex>
static const DWORD MN_FILL = 0x029e99b0;
static const DWORD MN_CHILD = 0x02c7f2a0; // Panel::FindChildByName(name, whole tree)
static const int MN_BUTTONS = 10;
struct MnLook
{
    std::wstring title, about;
    int item;
    std::string like; // the game's character whose model it has, "": its own model
};
typedef void(__fastcall* MnFillFn)(int* menu, void* edx);
static MnFillFn g_mnFill;
static std::mutex g_mnLock;
static std::map<std::string, std::map<int, MnLook>> g_mnNames; // player -> class number -> what to show
static DWORD g_mnClient = 0;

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
    std::map<std::string, std::map<int, MnLook>> names;
    for (auto& p : list->a)
        for (const char* where : { "items", "classes" }) // (the one worn goes first)
            if (const Jv* all = p.get(where))
                for (auto& n : all->a)
                {
                    const MiItem* m = MiFind((int)n.n);
                    if (!m || m->kind != "character" || m->title.empty())
                        continue;
                    auto wide = [](const std::string& s) {
                        wchar_t w[512] = {};
                        MultiByteToWideChar(CP_UTF8, 0, s.substr(0, 400).c_str(), -1, w, 511);
                        return std::wstring(w);
                    };
                    MnLook look = { wide(m->title), wide(m->about.empty() ? m->title : m->title + "\n\n" + m->about), m->item, m->like != m->res ? m->like : "" };
                    names[p.str("name")].emplace(m->cls, look);
                }
    std::lock_guard<std::mutex> hold(g_mnLock);
    g_mnNames.swap(names);
}

// gfx/vgui/<name>, "": the class's. (From the game's own thread: its files are read)
static const std::string& MnPicture(const MnLook& look)
{
    static std::map<int, std::string> known;
    auto it = known.find(look.item);
    if (it != known.end())
        return it->second;
    std::string& got = known[look.item];
    for (const std::string& name : { "csnzmod" + std::to_string(look.item), look.like })
        if (got.empty() && !name.empty() && GameFileExists(("gfx/vgui/" + name + ".tga").c_str()))
            got = "gfx/vgui/" + name;
    return got;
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
    int** panels = (int**)menu[0x96];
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
        if (cls <= 0 || it == mine->second.end())
            continue;
        const MnLook& look = it->second;
        if (buttons[i])
            (*(void(__thiscall***)(void*, const wchar_t*))buttons[i])[0x280 / 4](buttons[i], look.title.c_str()); // SetText
        int* panel = panels && Readable(panels + i, 4) ? panels[i] : nullptr;
        if (!panel || !Readable(panel, 0x144))
            continue;
        const std::string& picture = MnPicture(look);
        if (!picture.empty())
            if (int* image = ((int*(__thiscall*)(void*, const char*, int))(MN_CHILD + g_mnClient))(panel, "classimage", 0))
                (*(void(__thiscall***)(void*, const char*, int))image)[0x280 / 4](image, picture.c_str(), (int)picture.size()); // SetImage
        if (int* label = *(int**)((char*)panel + 0x140))
            if (Readable(label, 4))
                (*(void(__thiscall***)(void*, const wchar_t*))label)[0x280 / 4](label, look.about.c_str()); // SetText
    }
}

static void InstallModClassNames(HMODULE client)
{
    if (g_mnFill)
        return;
    static const unsigned char fill[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 };
    static const unsigned char child[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x10, 0x53, 0x56, 0x8b, 0xd9 };
    g_mnClient = VcDelta(client);
    bool ok = g_mhHw && Readable((void*)(MN_CHILD + g_mnClient), sizeof(child)) && !memcmp((void*)(MN_CHILD + g_mnClient), child, sizeof(child)) && VcHook(MN_FILL + VcDelta(client), fill, sizeof(fill), 10, (void*)HookedMnFill, (void**)&g_mnFill);
    Log("mod characters' names and pictures in the class menu: %s", ok ? "ok" : "client.dll isn't the expected one");
}
