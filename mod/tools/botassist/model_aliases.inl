// ---------------------------------------------------------------- weapons this client has no model for
// A few weapons of Item.csv name models the game files don't have (murasame5, sfboomerang1, y24s2mg3...): drawn, they
// were invisible (a player hit someone with an empty hand). (The weapon skins - Trans-Gear, Halloween, the "b"
// editions - have no model of their own either, but hw.dll's skin table shows them on the base model: not here.) The
// game opens every file through FileSystem_Nar.dll's IFileSystem ("VFileSystem009"). Nexon's has two more functions
// before Open than Valve's: Open(name, options, pathID) is vtable slot 12 (+0x30, thiscall, ret 0xc; nartool uses it
// too). botassist hooks only that one: a models/v_, p_ or w_<res>.mdl that isn't there, for a <res> of
// botassist_model_aliases.txt (gen_model_aliases.py), is opened as the alias's model instead. Only when the real file
// is missing: nothing changes for the others. (The first build hooked slots 8 and 10, Valve's FileExists and Open -
// other functions here: slot 8's result was cut to a bool and the game crashed on reaching the lobby.)
static const int FS_SLOT_OPEN = 12;
typedef void* (__fastcall* FsOpenFn)(void* self, void* edx, const char* name, const char* options, const char* pathID);
static FsOpenFn g_fsOpen = nullptr;
static std::unordered_map<std::string, std::string> g_modelAliases; // "y19s4hammer" -> "hammer"
// Files GameUI reads itself (its own CSV reader, not the hw.dll loaders of the table overrides): a file of
// botassist_tables/resource/clan next to botassist.asi is opened instead of the game's, by its full path (the Family
// Achievements' offline targets: tables/resource/clan/ClanAchieve.csv, gen_family_achievements.py)
static std::unordered_map<std::string, std::string> g_fileOverrides; // "resource/clan/clanachieve.csv" -> full path

static void LoadFileOverrides()
{
    const char* dirs[] = { "resource\\clan" };
    for (const char* d : dirs)
    {
        WIN32_FIND_DATAA fd;
        std::string base = std::string(g_dir) + "botassist_tables\\" + d + "\\";
        HANDLE h = FindFirstFileA((base + "*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE)
            continue;
        do
        {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                continue;
            std::string rel = std::string(d) + "/" + fd.cFileName;
            for (auto& ch : rel)
                ch = ch == '\\' ? '/' : (char)tolower((unsigned char)ch);
            g_fileOverrides[rel] = base + fd.cFileName;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
}

// The Gravity Repulsor's flat ring, sprites/ef_leapstrikegun_explo_h.spr (and the Abyss Repulsor's ex one), is the
// game's own ef_leapstrikegun_explo.spr with ONE byte different: the header's sprite type at offset 8, its 2 (always
// facing the viewer) made 3 (oriented: the sprite lies the way its entity is turned). The original drew it flat where
// a round lands (the horizontal blue line of the user's video). Serving it took three tries: writing the changed file
// into botassist_tables and opening it loose (the first builds' route, kept from the "fixtrike.nar" server) fails on
// this file system - an offline probe with the DLL's own vtable (fsprobe, 2026-12-01) showed it opens NOTHING loose:
// AddSearchPath's dir, no pathID and an absolute path all return null, while the pack's own sprite opens fine. v0.61
// serves it by NAME REMAPPING: a read-open of the _h name is passed to the real Open as the pack's own sprite (a file
// the FS always has) and the Read hook below flips the one byte as the header passes through - no loose file, no made
// copy, a native handle for the engine's own Seek/Tell/Size/Close. (Open slot 12, Close +0x34, Size +0x44, Read +0x5c
// - nartool.cpp.)
static void* g_fsSelf = nullptr;
static const char* ZtdModelAlias(const char* name); // modes/zombie_touchdown.inl: the flag's models, gone from the game
static void* HookedFsOpenForward(void* self, const char* name);
typedef void(__fastcall* FsCloseFn)(void* self, void* edx, void* h);
typedef unsigned int(__fastcall* FsSizeFn)(void* self, void* edx, void* h);
typedef int(__fastcall* FsReadFn)(void* self, void* edx, void* buf, int size, void* h);
static FsReadFn g_fsRead = nullptr;   // the FS's own Read, saved before the hook below
static FsCloseFn g_fsClose = nullptr; // its Close: a closed handle leaves the remap table
static const char* g_kDerivedSpr[][2] = {
    { "sprites/ef_leapstrikegun_explo_h.spr", "sprites/ef_leapstrikegun_explo.spr" },
    { "sprites/ef_leapstrikegunex_explo_h.spr", "sprites/ef_leapstrikegunex_explo.spr" } };

// a handle opened as a derived name -> how many bytes of it have been read. A sprite is read front to back
// and its header is the first read, so the running count tells whether a read covers the type byte (offset 8)
struct RemappedRead
{
    void* h;
    unsigned int at;
    const std::vector<unsigned char>* data; // a whole file served instead of the pack's (same size), or null
    bool asks;                              // it's read here and there, not front to back: where is asked of the file system
};
static RemappedRead g_remapped[16];

static void RemapRemember(void* h, const std::vector<unsigned char>* data = nullptr, bool asks = false)
{
    for (RemappedRead& r : g_remapped)
        if (!r.h)
        {
            r.h = h;
            r.at = 0;
            r.data = data;
            r.asks = asks;
            return;
        }
}

// every file the game reads passes here; only a remapped handle is touched: its sprite's type byte (8) is
// made 3 (oriented) on the read that covers it - the only byte the flat ring differs from the game's own
static int __fastcall HookedFsRead(void* self, void* edx, void* buf, int size, void* h)
{
    RemappedRead* r = nullptr;
    for (RemappedRead& e : g_remapped)
        if (e.h == h)
        {
            r = &e;
            break;
        }
    bool mine = HwGameThread(); // hitch_watch.inl: the time a long frame spent in files
    double since = mine ? PerfNow() : 0;
    if (r && r->asks)
        r->at = ((unsigned int(__fastcall*)(void*, void*, void*))(*(void***)self)[0x3c / 4])(self, nullptr, h); // Tell (hw.dll 0x023ef950)
    int got = g_fsRead(self, edx, buf, size, h);
    if (mine)
        HwFileTime(PerfNow() - since, nullptr, got);
    if (r && got > 0 && r->data)
    {
        // a made picture of the pack file's exact size: its bytes stand in for the ones just read
        if (r->at < r->data->size())
            memcpy(buf, r->data->data() + r->at, min((size_t)got, r->data->size() - r->at));
        r->at += got;
    }
    else if (r && got > 0)
    {
        if (r->at <= 8 && 8 < r->at + (unsigned int)got)
        {
            ((unsigned char*)buf)[8 - r->at] = 3; // SPR_ORIENTED (the pack's own file carries a 2)
            static int told = 0;
            if (told++ < 5)
                Log("file system: a flat ring sprite's type byte patched as it is read (2 -> 3)");
        }
        r->at += got;
    }
    return got;
}

static void __fastcall HookedFsClose(void* self, void* edx, void* h)
{
    for (RemappedRead& e : g_remapped)
        if (e.h == h)
        {
            e.h = nullptr; // the FS recycles handle slots: a stale entry would patch an innocent file
            break;
        }
    g_fsClose(self, edx, h);
}

// whether the game can open `name` (with botassist's additions - the flat rings open as their pack
// originals through HookedFsOpen's remap, so they count); the server must not precache what isn't there
static volatile DWORD g_fsAsking = 0;
static bool GameFileExists(const char* name)
{
    if (!g_fsSelf || !g_fsOpen)
        return false;
    g_fsAsking = GetCurrentThreadId(); // (the truth, not what missing_models.inl shows instead)
    void* h = HookedFsOpenForward(g_fsSelf, name);
    g_fsAsking = 0;
    if (h)
        ((FsCloseFn)(*(void***)g_fsSelf)[0x34 / 4])(g_fsSelf, nullptr, h);
    return h != nullptr;
}

#include "murasame_palette.inl"

static const std::vector<unsigned char>* MraPaletteData(void* self, const char* name, const char* pathID)
{
    struct Effect { const char* model; const char* texture; };
    static const Effect effects[] = {
        { "models/ef_murasame_Cmode_thiredhit1ks.mdl", "$0b_ef_murasameex_Cmode_thiredks.bmp" },
        { "models/ef_murasame_Cmode_thired_range.mdl", "$0a_ef_murasameexC3xi_1.bmp" },
        { "models/ef_murasame_Cmode_thiredhit1xx.mdl", "$0b_ef_murasameex_Cmode_thiredglizi1.bmp" }
    };
    static std::vector<unsigned char> cache[3];
    for (size_t i = 0; i < 3; ++i)
    {
        if (_stricmp(name, effects[i].model))
            continue;
        if (!cache[i].empty())
            return &cache[i];
        void* h = g_fsOpen(self, nullptr, name, "rb", pathID);
        if (!h)
            return nullptr;
        auto vt = *(void***)self;
        unsigned int size = ((FsSizeFn)vt[0x44 / 4])(self, nullptr, h);
        std::vector<unsigned char> file;
        if (size && size < (8u << 20))
            file.resize(size);
        int got = file.empty() ? 0 : g_fsRead(self, nullptr, file.data(), (int)size, h);
        g_fsClose(self, nullptr, h);
        if (file.empty() || got != (int)size || !MraOrangePalette(file, effects[i].texture))
            return nullptr;
        cache[i].swap(file);
        Log("Murasame: orange palette applied to %s from the game's own model", name);
        return &cache[i];
    }
    return nullptr;
}

// the alias path of a missing weapon model ("" when it isn't one)
static std::string ModelAlias(const char* name)
{
    if (!name || g_modelAliases.empty())
        return "";
    std::string n = name;
    for (auto& ch : n)
        ch = ch == '\\' ? '/' : (char)tolower((unsigned char)ch);
    size_t at = n.find("models/");
    if (at == std::string::npos || n.size() < at + 13 || n.compare(n.size() - 4, 4, ".mdl"))
        return "";
    size_t p = at + 7;
    char kind = n[p];
    if ((kind != 'v' && kind != 'p' && kind != 'w') || n[p + 1] != '_')
        return "";
    std::string res = n.substr(p + 2, n.size() - 4 - (p + 2));
    auto it = g_modelAliases.find(res);
    if (it == g_modelAliases.end())
        return "";
    return n.substr(0, p + 2) + it->second + ".mdl";
}

static std::string SgHudFile(void* self, const char* name, const char* pathID); // studio_guns.inl
static const std::vector<unsigned char>* UnionTextData(void* self, const char* name, const char* pathID); // modes/zombie_union_texts.inl

static bool NspIsOurs(const char* name); // new_sprays.inl: one of their archives
static const std::vector<unsigned char>* NspDrawn(const char* name); // new_sprays.inl: one made from the spray's drawing
static const char* const NSP_CARRIER = "spray/domshispray.wad";      // (a real one of the same size, opened in its place)
static std::vector<std::string> MiFile(const char* name); // mod_items.inl: the mods' items
static void BhListAsked(const char* name); // bullet_holes.inl: the engine is about to load its marks
static void* MissingModel(void* self, void* edx, const char* name, const char* options, const char* pathID); // missing_models.inl: the host's, in somebody else's match
static void* FsOpenRemapped(void* self, void* edx, const char* name, const char* options, const char* pathID)
{
    if (!g_lostMounted)
        MountLostContent(self); // lost_content.inl: Data/lostcso.nar, once
    if (!g_newMounted)
        MountNewContent(self); // new_content.inl: Data/newcso.nar and the voices, once
    if (!g_customMounted)
        MountCustomMods(self); // custom_files.inl: Data/custommods.nar, once
    BhListAsked(name);
    if (g_fileSwapsRead && !g_fileSwaps.empty() && name && options && options[0] == 'r')
    {
        std::string n = name;
        for (auto& ch : n)
            ch = ch == '\\' ? '/' : (char)tolower((unsigned char)ch);
        auto it = g_fileSwaps.find(n);
        for (const char* root : { "models/", "sprites/", "sound/", "gfx/" }) // (asked for with a folder before it)
        {
            size_t at = it == g_fileSwaps.end() ? n.rfind(root) : 0;
            if (at != std::string::npos && at > 0 && (n[at - 1] == '/' || n[at - 1] == '.'))
                it = g_fileSwaps.find(n.substr(at));
        }
        if (it != g_fileSwaps.end())
        {
            void* o = g_fsOpen(self, edx, it->second.c_str(), options, pathID);
            static int told = 0;
            if (told++ < 60)
                Log("mods: %s: %s %s", name, it->second.c_str(), o ? "in its place" : "couldn't be opened, the game's own is shown");
            if (o)
                return o;
        }
    }
    if (name && options && options[0] == 'r' && !_strnicmp(name, "sprites/weapon_vxl", 18))
    {
        std::string path = SgHudFile(self, name, pathID); // the Studio guns' HUD with an ammo line
        if (!path.empty())
            if (void* o = g_fsOpen(self, edx, path.c_str(), options, pathID))
                return o;
    }
    if (name && options && options[0] == 'r' && g_fsRead && (strstr(name, "zombi") || strstr(name, "Zombi") || strstr(name, "ZOMBI")))
    {
        // Zombie Union's pictures in English: the FS opens nothing loose (the remap note above), so the pack's
        // Korean picture is opened and HookedFsRead hands out the made picture's bytes (the same size) instead
        if (const std::vector<unsigned char>* data = UnionTextData(self, name, pathID))
        {
            void* o = g_fsOpen(self, edx, name, options, pathID);
            if (o)
                RemapRemember(o, data);
            return o;
        }
    }
    if (name && !g_fileOverrides.empty() && options && options[0] == 'r')
    {
        std::string n = name;
        for (auto& ch : n)
            ch = ch == '\\' ? '/' : (char)tolower((unsigned char)ch);
        auto it = g_fileOverrides.find(n);
        if (it != g_fileOverrides.end())
        {
            void* o = g_fsOpen(self, edx, it->second.c_str(), options, pathID);
            static int reports = 0;
            if (reports++ < 20)
                Log("file %s: %s", name, o ? "opened from botassist_tables" : "botassist_tables' copy couldn't be opened, the game's is used");
            if (o)
                return o;
        }
    }
    // the game's table of accessories with the mods' after it, and Nexon's last ones when they're here (launcher/ModItems.cs)
    size_t len = name ? strlen(name) : 0;
    if (len >= 11 && options && options[0] == 'r' && !_stricmp(name + len - 11, "costume.csv") && (len == 11 || name[len - 12] == '/' || name[len - 12] == '\\'))
        if (void* o = g_fsOpen(self, edx, "models/costume/csnzmod_costume.csv", options, pathID))
        {
            Log("mod items: %s is read with the mods' accessories in it", name);
            return o;
        }
    // the game's table of weapon paints with the mods' after it (launcher/ModPaints.cs)
    if (len >= 23 && options && options[0] == 'r' && !_stricmp(name + len - 23, "WeaponPaint_Texture.csv"))
        if (void* o = g_fsOpen(self, edx, "csnzmods/paint_textures.csv", options, pathID))
        {
            Log("mod paints: %s is read with the mods' paints in it", name);
            return o;
        }
    // which table of poses each character has in the inventory's 3D view, with the mods' characters (launcher/ModPlayers.cs)
    if (len >= 24 && options && options[0] == 'r' && !_stricmp(name + len - 24, "shop_class_animation.csv") && _strnicmp(name, "csnzmods", 8))
        if (void* o = g_fsOpen(self, edx, "csnzmods/shop_class_animation.csv", options, pathID))
        {
            Log("mod characters: %s is read with the mods' characters in it", name);
            return o;
        }
    // Nexon's last maps in the loading screens' tables, the voices of another language
    if (options && options[0] == 'r')
    {
        std::string other = NcFile(name);
        if (!other.empty())
            if (void* o = g_fsOpen(self, edx, other.c_str(), options, pathID))
            {
                static int told = 0;
                if (told++ < 12)
                    Log("new content: %s: %s", name, other.c_str());
                return o;
            }
    }
    if (const auto* made = NspDrawn(name))
    {
        void* o = g_fsOpen(self, edx, NSP_CARRIER, options, nullptr);
        if (o)
            RemapRemember(o, made, true);
        return o;
    }
    // (the game asks for them where it keeps its own)
    if (NspIsOurs(name))
    {
        void* o = g_fsOpen(self, edx, name, options, pathID);
        return o ? o : g_fsOpen(self, edx, name, options, nullptr);
    }
    if (name && options && options[0] == 'r' && g_fsRead && g_fsClose)
        if (const auto* data = MraPaletteData(self, name, pathID))
            if (void* model = g_fsOpen(self, edx, name, options, pathID))
            {
                RemapRemember(model, data);
                return model;
            }
    void* h = g_fsOpen(self, edx, name, options, pathID);
    if (h || !options || options[0] != 'r')
        return h;
    if (name)
        for (auto& other : MiFile(name))
            if (void* o = g_fsOpen(self, edx, other.c_str(), options, pathID))
            {
                static int told = 0;
                if (told++ < 40)
                    Log("mod items: %s: %s", name, other.c_str());
                return o;
            }
    if (name && strstr(name, "_explo_h") && g_fsRead)
    {
        // v0.61: the flat ring's name is opened as the pack's own sprite (the FS has no loose route, see
        // the remap note above) and HookedFsRead makes the one differing byte as it streams
        std::string n = name;
        for (auto& ch : n)
            ch = ch == '\\' ? '/' : (char)tolower((unsigned char)ch);
        for (auto& d : g_kDerivedSpr)
            if (n == d[0])
            {
                void* o = g_fsOpen(self, edx, d[1], options, pathID);
                static int told = 0;
                if (told++ < 5)
                    Log("file %s: served as the game's %s, its sprite type patched as it is read%s", name, d[1],
                        o ? "" : " (the pack's own file isn't there either)");
                if (o)
                    RemapRemember(o);
                return o;
            }
    }
    // the offline build's Inventory Expansion items (server Item.csv 9909-9912, resource invenexpand_<kind>) have no
    // pictures of their own: any of their files is the game's "Unlock Slot" material's (classmod_item_addslot)
    if (!h && name && options && options[0] == 'r')
        if (const char* at = strstr(name, "invenexpand_"))
        {
            const char* rest = at + 12;
            while (*rest && *rest != '.' && *rest != '_' && *rest != '/')
                rest++;
            std::string other = std::string(name, at - name) + "classmod_item_addslot" + rest;
            void* o = g_fsOpen(self, edx, other.c_str(), options, pathID);
            static int told = 0;
            if (told++ < 8)
                Log("inventory expansion picture: %s -> %s%s", name, other.c_str(), o ? "" : " (not there either)");
            if (o)
                return o;
        }
    // the Mod Decoder, the characters' (modchardecoder) and the Custom Paint Jobs decoder (custompaintdecoder) have the picture the launcher made (ModPaintWays.cs); any other file of its
    // own, and all of them while no mod has anything for it, is the game's plain or paint decoder's
    if (!h && name && options && options[0] == 'r')
    {
        const char* at = strstr(name, "moditemdecoder");
        if (at || (at = strstr(name, "modchardecoder")) != nullptr)
            if (void* o = g_fsOpen(self, edx, (std::string(name, at - name) + (at + 7)).c_str(), options, pathID))
                return o;
        if (const char* at = strstr(name, "custompaintdecoder"))
            if (void* o = g_fsOpen(self, edx, (std::string(name, at - name) + (at + 6)).c_str(), options, pathID))
                return o;
    }
    std::string alias = ModelAlias(name);
    if (alias.empty())
        alias = ZtdModelAlias(name);
    // the HUD's portrait is resource/Hud/Portrait/hud_<player model>, and the game has none for the VIP (model vip): an
    // empty corner (#241). The only VIP's picture it has is the Scenario VIP's, scvip.
    if (alias.empty() && name)
        if (const char* at = strstr(name, "Portrait/hud_vip."))
            alias = std::string(name, at - name) + "Portrait/hud_scvip." + (at + 17);
    // the Female Normal Zombie's: Nexon's has no number for the first stage (#340)
    if (alias.empty() && name)
        if (const char* at = strstr(name, "Portrait/hud_ladynormal_origin."))
            alias = std::string(name, at - name) + "Portrait/hud_ladynormal." + (at + 31);
    // the medal Rich King is in the game's title.csv without a picture (#234): the Gold medal's (gen_medals.py ICON_OF)
    if (alias.empty() && name)
        if (const char* at = strstr(name, "itle/richking"))
            alias = std::string(name, at - name) + "itle/gold" + (at + 13);
    if (alias.empty())
        return MissingModel(self, edx, name, options, pathID);
    h = g_fsOpen(self, edx, alias.c_str(), options, pathID);
    static int reports = 0;
    if (reports++ < 60)
        Log("model aliases: %s isn't in the game files: %s shown instead%s", name, alias.c_str(), h ? "" : " (not there either)");
    return h ? h : MissingModel(self, edx, name, options, pathID);
}

static void* __fastcall HookedFsOpen(void* self, void* edx, const char* name, const char* options, const char* pathID)
{
    if (!HwGameThread())
        return FsOpenRemapped(self, edx, name, options, pathID);
    double since = PerfNow();
    void* h = FsOpenRemapped(self, edx, name, options, pathID);
    HwFileTime(PerfNow() - since, name ? name : "?", 0);
    return h;
}

static void* HookedFsOpenForward(void* self, const char* name)
{
    return HookedFsOpen(self, nullptr, name, "rb", "GAME");
}

static void InstallModelAliases()
{
    static bool done = false;
    if (done)
        return;
    HMODULE fs = GetModuleHandleA("FileSystem_Nar.dll");
    if (!fs)
        return;
    done = true;
    LoadFileOverrides();
    if (FILE* f = fopen((std::string(g_dir) + "botassist_model_aliases.txt").c_str(), "r"))
    {
        char line[256], a[128], b[128];
        while (fgets(line, sizeof(line), f))
            if (line[0] != ';' && sscanf(line, "%127s %127s", a, b) == 2)
                g_modelAliases[a] = b;
        fclose(f);
    }
    typedef void*(__cdecl * CreateInterfaceFn)(const char*, int*);
    CreateInterfaceFn ci = (CreateInterfaceFn)GetProcAddress(fs, "CreateInterface");
    void* iface = ci ? ci("VFileSystem009", nullptr) : nullptr;
    void** vt = iface && Readable(iface, 4) ? *(void***)iface : nullptr;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)fs + ((IMAGE_DOS_HEADER*)fs)->e_lfanew);
    DWORD lo = (DWORD)fs, hi = lo + nt->OptionalHeader.SizeOfImage;
    if (!vt || !Readable(vt + FS_SLOT_OPEN, 4) || (DWORD)vt[FS_SLOT_OPEN] < lo || (DWORD)vt[FS_SLOT_OPEN] >= hi)
    {
        Log("model aliases: %d weapons, file system %s: not hooked", (int)g_modelAliases.size(), iface ? "unexpected" : "not found");
        return;
    }
    if (vt[FS_SLOT_OPEN] == (void*)HookedFsOpen)
        return;
    g_fsOpen = (FsOpenFn)vt[FS_SLOT_OPEN];
    g_fsSelf = iface;
    // v0.61: the Read and Close slots too, for the flat ring's type-byte patch (HookedFsOpen's remap);
    // the FS's own functions are kept and called through, every other read passes untouched
    g_fsRead = (FsReadFn)vt[0x5c / 4];
    g_fsClose = (FsCloseFn)vt[0x34 / 4];
    HookOwnMusic(vt, lo, hi); // custom_files.inl
    DWORD old;
    if(!VirtualProtect(vt + FS_SLOT_OPEN, sizeof(void*), PAGE_READWRITE, &old))return;
    vt[FS_SLOT_OPEN] = (void*)HookedFsOpen;
    VirtualProtect(vt + FS_SLOT_OPEN, sizeof(void*), old, &old);
    VirtualProtect(vt + 0x5c / 4, sizeof(void*), PAGE_READWRITE, &old);
    vt[0x5c / 4] = (void*)HookedFsRead;
    VirtualProtect(vt + 0x5c / 4, sizeof(void*), old, &old);
    VirtualProtect(vt + 0x34 / 4, sizeof(void*), PAGE_READWRITE, &old);
    vt[0x34 / 4] = (void*)HookedFsClose;
    VirtualProtect(vt + 0x34 / 4, sizeof(void*), old, &old);
    Log("model aliases: %d weapons without models of their own show their base weapon's; %d files of botassist_tables opened instead of the game's; the flat ring sprite served as the game's own with its type patched on read",
        (int)g_modelAliases.size(), (int)g_fileOverrides.size());
}
