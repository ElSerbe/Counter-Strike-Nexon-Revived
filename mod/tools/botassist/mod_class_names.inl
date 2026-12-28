// ---------------------------------------------------------------- the mods' characters in the match's class menu (#272)
// A mod's character is on one of the game's classes, and the menu that chooses the class in a match only knows the class: it
// wrote GIGN on all of them. client.dll 0x029e99b0 (thiscall, CCSClassMenu) fills its ten buttons, asking hw.dll's list
// (this +0x27c) for the class number of each (vfunc 0x3c: page, button) and its name. Once it's done, the button of a class that
// would dress the player as a mod's character (mod_items.inl, MiDress: the one worn, else the first of the class order) gets
// that character's name, and the panel beside it (menu +0x258, one for each button) the character's picture: its "classimage" shows
// gfx/vgui/<class>.tga, 256x196, and the launcher makes gfx/vgui/csnzmod<item>.tga of the mod's or of its model (ModPictures.cs). A
// character with one of the game's models has that one's. Under the picture (+0x140), what the mod says about it.
// What the player has comes from the server, asked now and then, not here.
//
// That list has one row for a class, so of several characters on one class only one was there, and none when the class wasn't theirs or
// the list was made before the inventory was known (the user, 2026-12-28: "only the one I have on shows, and not always"). Now each
// of them has a row of its own in it, first after the player's favourites (MlApply), whose number says which it is: the button says
// "joinclass <100000 + item>", and the host's game takes it from there (mod_items.inl, MiJoin). The list (hw.dll, functions 0x02c01ac0) is
// numbers of rows of a table (0x02bfd488, 0x20 bytes: number, name, file, ..., item), [side][button 10][page 12] at +0x2c0: the favourites
// are page 0, nine a page after it. A row of ours is a number too, as far from the table as it is.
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
struct MnMine
{
    std::map<int, MnLook> byClass, byItem;
    int favourites[2][9] = {}; // the items in the player's own order, terrorists and counter-terrorists
};
typedef void(__fastcall* MnFillFn)(int* menu, void* edx);
static MnFillFn g_mnFill;
static std::mutex g_mnLock;
static std::map<std::string, MnMine> g_mnNames; // by player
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
    std::map<std::string, MnMine> names;
    for (auto& p : list->a)
    {
        MnMine& mine = names[p.str("name")];
        if (const Jv* sides = p.get("favourites"))
            for (size_t t = 0; t < 2 && t < sides->a.size(); t++)
                for (size_t i = 0; i < 9 && i < sides->a[t].a.size(); i++)
                    mine.favourites[t][i] = (int)sides->a[t].a[i].n;
        for (const char* where : { "items", "classes", "characters" }) // (the one worn goes first)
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
                    mine.byItem.emplace(m->item, look);
                    if (where[0] != 'c' || where[1] != 'h')
                        mine.byClass.emplace(m->cls, look);
                }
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

// ---- a row each in the list
static const DWORD ML_FUNCTIONS = 0x02c01ac0, ML_TABLE = 0x02bfd488, ML_ROWS = 0x02e28a90;
static const int ML_ROW = 8, ML_PAGES = 12, ML_ON_PAGE = 9; // (a row's size in numbers)
typedef int(__fastcall* MlAskFn)(int* list, void*, int number);
static MlAskFn g_mlState, g_mlItem; // 0 it can be chosen, 1 not owned, 2 not active, 3 the server says no; and the item of a number
static int __fastcall HookedMlState(int* list, void*, int number)
{
    if (number < MI_JOIN)
        return g_mlState(list, nullptr, number);
    const MiItem* m = MiFind(number - MI_JOIN);
    return m && g_mlState(list, nullptr, m->cls) == 3 ? 3 : 0;
}
static int __fastcall HookedMlItem(int* list, void*, int number)
{
    return number < MI_JOIN ? g_mlItem(list, nullptr, number) : number - MI_JOIN;
}

// the row of a class in the game's table, 0: none
static int MlRowOf(int cls)
{
    const int* t = (const int*)(ML_TABLE + g_mhHw);
    for (int i = 1, n = *(int*)(ML_ROWS + g_mhHw); i < n && i < 400; i++)
        if (t[i * ML_ROW] == cls)
            return i;
    return 0;
}

static int MlOurRow(const MiItem& m)
{
    static std::map<int, int> known;
    static int* room = nullptr;
    static int used = 0;
    const int most = 500;
    auto it = known.find(m.item);
    if (it != known.end())
        return it->second;
    int like = MlRowOf(m.cls);
    if (!like || used >= most)
        return 0;
    DWORD table = ML_TABLE + g_mhHw;
    if (!room)
    {
        DWORD p = (DWORD)calloc((most + 1) * ML_ROW, 4);
        room = (int*)(p + ((table - p) & 31)); // (a whole number of rows away)
    }
    int* row = room + used++ * ML_ROW;
    memcpy(row, (const int*)table + like * ML_ROW, ML_ROW * 4);
    row[0] = MI_JOIN + m.item;
    row[4] = m.item;
    return known[m.item] = (int)((DWORD)row - table) >> 5;
}

static void MlApply(int* list, const MnMine& mine)
{
    if (!g_mlState || !g_mlItem || !Readable(list, 0x684))
        return;
    const int* table = (const int*)(ML_TABLE + g_mhHw);
    for (int side = 0; side < 2; side++)
    {
        int* cells = list + 0x2c0 / 4 + side * 10 * ML_PAGES;
        auto cell = [&](int page, int i) -> int& { return cells[page + i * ML_PAGES]; };
        std::vector<int> ours, rows;
        std::set<int> under;
        for (auto& c : mine.byItem)
        {
            const MiItem* m = MiFind(c.first);
            int row = m && (m->team == 0 || m->team == 3 || m->team == side + 1) ? MlOurRow(*m) : 0;
            if (!row)
                continue;
            ours.push_back(row);
            under.insert(m->cls);
            for (int i = 0; i < ML_ON_PAGE; i++)
                if (mine.favourites[side][i] == m->item && table[cell(0, i) * ML_ROW] == m->cls)
                    cell(0, i) = row;
        }
        if (ours.empty())
            continue;
        // (the game put their classes in as well, once for each: they stay once, for who has the class itself)
        std::set<int> had;
        for (int i = 0; i < ML_ON_PAGE; i++) // (one of the favourites is on the first page already)
            if (int row = cell(0, i))
                if (under.count(table[row * ML_ROW]))
                    had.insert(table[row * ML_ROW]);
        for (int page = 1; page < ML_PAGES; page++)
            for (int i = 0; i < ML_ON_PAGE; i++)
            {
                int row = cell(page, i), number = row ? table[row * ML_ROW] : -1;
                if (number > 0 && number < MI_JOIN && had.insert(number).second && (!under.count(number) || g_mlState(list, nullptr, number) == 0))
                    rows.push_back(row);
            }
        rows.insert(rows.begin(), ours.begin(), ours.end());
        size_t n = (std::min)(rows.size(), (size_t)((ML_PAGES - 1) * ML_ON_PAGE));
        for (size_t at = 0; at < (size_t)((ML_PAGES - 1) * ML_ON_PAGE); at++)
            cell(1 + (int)at / ML_ON_PAGE, (int)at % ML_ON_PAGE) = at < n ? rows[at] : 0;
        list[0x2b8 / 4 + side] = (int)(n + ML_ON_PAGE - 1) / ML_ON_PAGE;
    }
}

static void __fastcall HookedMnFill(int* menu, void* edx)
{
    if (int who = g_mhHw ? MhHw<int>(MH_LOCAL) + 1 : 0)
        if (who > 0 && who <= 64 && menu[0x9f])
        {
            const char* name = (const char*)(0x0621acc0 + g_mhHw) + (who - 1) * MH_PLAYER_SIZE;
            std::lock_guard<std::mutex> hold(g_mnLock);
            auto mine = memchr(name, 0, 64) ? g_mnNames.find(name) : g_mnNames.end();
            if (mine != g_mnNames.end())
                MlApply((int*)menu[0x9f], mine->second);
        }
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
        bool own = cls >= MI_JOIN; // (without rows of their own, as before: the class has the character's name)
        const std::map<int, MnLook>& looks = own ? mine->second.byItem : mine->second.byClass;
        auto it = looks.find(own ? cls - MI_JOIN : cls);
        if (cls <= 0 || it == looks.end() || (!own && g_mlState && g_mlItem))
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
    if (ok && (!MiSlot(0x38, 0x0254e510, (void*)HookedMlState, (void**)&g_mlState, g_mhHw, ML_FUNCTIONS) || !MiSlot(0x40, 0x0254e130, (void*)HookedMlItem, (void**)&g_mlItem, g_mhHw, ML_FUNCTIONS)))
        Log("mod characters: hw.dll's list of classes isn't the expected one: only one of each class is in the menu");
    Log("mod characters' names and pictures in the class menu: %s", ok ? "ok" : "client.dll isn't the expected one");
}
