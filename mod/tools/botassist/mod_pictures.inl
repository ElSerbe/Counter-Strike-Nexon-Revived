// ---------------------------------------------------------------- the pictures of the mods' weapons in a match
// A mod's weapon is one of the game's in the match, and its silhouette on the HUD and its sign when it kills somebody were that one's.
//  - The silhouette. client.dll keeps, for each weapon (CL_WEAPONS), the sprite and the rectangle (left, right, top, bottom) to draw when
//    it's in hand (+0xbc) and when it isn't (+0xd0), then the bullets' icon (+0xe4) and the second ammunition's (+0xf8). They're filled
//    from sprites/weapon_<name>.txt at each map; a melee weapon's again with each knife (0x02a590f0). While this PC's player carries a
//    mod's weapon its carrier's entry has the mod's, and the game's own are back when it's gone.
//  - The sign. The death message (0x02a2f900: killer, victim, assist, headshot, type, weapon) makes a notice (0x03b63978, 0xf8 bytes each)
//    with the place of the sign (+0xcc; +0xd0 a knife's or a grenade's own, which goes over it) in the HUD's list of sprites (gHUD +0x20). Ours are added to that list (0x02a51040), which the
//    game loads again at each map, and the newest notice gets ours when whoever killed holds a mod's weapon.
// The pictures: sprites/csnzmods/h_<id>.spr, made by the launcher (ModPictures.cs, MatchSprite): in hand 170x45 at (0, 45), not in hand at
// (0, 0), the sign 48x16 at (0, 96). Nexon's last weapons have the game's own kind of file, sprites/weapon_<name>.txt. A weapon with none
// that says which of the game's it looks like ("like") has that one's.
// The engine holds 512 of these sprites at a time (hw.dll 0x02f472a0: the list, 12 bytes each, the model first; 0x02f472a4: its length),
// empties the list at each map, and the game's own need a place too: with fewer than 48 left, no more of ours are loaded.
// Who carries what: hosting, the server's own data; in somebody else's match, the model in the hands, when it's the mod's own.
// Untested in game (2026-12-23).
static const DWORD MP_AMMO_HUD = 0x03b46588, MP_DEATH = 0x02a2f900, MP_NOTICES = 0x03b63978, MP_NOTICES_MAX = 0x03564100, MP_HUD = 0x03a83d70,
                   MP_ADD_SPRITE = 0x02a51040, MP_FIND_SPRITE = 0x02a52860, MP_LOCAL = 0x3a83a68, MP_ENTITY = 0x3a83a70, MP_EVENT_API = 0x3a83aec;
static const int MP_BLOCKS[4] = { 0xbc, 0xd0, 0xe4, 0xf8 }, MP_NOTICE_SIZE = 0xf8, MP_ID_HE = 4;
typedef int(__fastcall* MpDeathFn)(void* self, void* edx, const char* name, int size, void* data);
typedef int(__fastcall* MpAddSpriteFn)(void* hud, void* edx, const char* path, const int rect[4], const char* name);
typedef int(__fastcall* MpFindSpriteFn)(void* hud, void* edx, const char* name);
static MpDeathFn g_mpDeath;
static DWORD g_mpClient = 0;

struct MpArt
{
    bool any = false;
    std::string file[4];    // by MP_BLOCKS
    int rect[4][4] = {};
    std::string sign;       // when it kills
    int signRect[4] = {};
    int like = 0;           // the game's weapon whose silhouette it has
    std::string likeSign;
};
struct MpEntry
{
    int item = 0;
    bool set[4] = {};
    int was[4][5] = {}, ours[4][5] = {};
};
static std::map<int, MpArt> g_mpArt;       // item -> its pictures, looked for once
static std::map<int, MpEntry> g_mpEntries; // weapon of the client -> what's put there now
static std::map<int, int> g_mpCarried;     // in somebody else's match: weapon of the client -> the item last seen in the hands

// "weapon_s  640 640hud275  0 45 170 45" of the game's weapon_*.txt
static bool MpReadText(const std::string& id, MpArt& a)
{
    std::string text;
    if (!GameFileRead(("sprites/weapon_" + id + ".txt").c_str(), text) && !GameFileRead(("sprites/weapon_knife_" + id + ".txt").c_str(), text))
        return false;
    for (size_t at = 0; at < text.size();)
    {
        size_t end = (std::min)(text.find('\n', at), text.size());
        std::string line = text.substr(at, end - at);
        at = end + 1;
        char what[32], sheet[64];
        int res, x, y, w, h;
        if (sscanf_s(line.c_str(), "%31s %d %63s %d %d %d %d", what, 32, &res, sheet, 64, &x, &y, &w, &h) != 7 || res != 640 || w <= 0 || h <= 0)
            continue;
        std::string file = std::string("sprites/") + sheet + ".spr";
        int rect[4] = { x, x + w, y, y + h };
        static const char* names[4] = { "weapon_s", "weapon", "ammo", "ammo2" };
        for (int k = 0; k < 4; k++)
            if (!_stricmp(what, names[k]))
            {
                a.file[k] = file;
                memcpy(a.rect[k], rect, sizeof(rect));
            }
        if (!_stricmp(what, "kill"))
        {
            a.sign = file;
            memcpy(a.signRect, rect, sizeof(rect));
        }
    }
    return true;
}

// a sprite for the HUD, 0: there's none, -1: no room in this map
static int MpLoad(const std::string& file)
{
    static DWORD hw = 0;
    static bool told = false;
    if (!hw)
        if (HMODULE m = GetModuleHandleA("hw.dll"))
            hw = 0x02f472a0 + VcDelta(m);
    ClSprLoadFn load = *(ClSprLoadFn*)(CL_SPR_LOAD + g_mpClient);
    unsigned char* list = hw ? *(unsigned char**)hw : nullptr;
    int size = hw ? *(int*)(hw + 4) : 0, room = 0;
    if (!load || !list || size < 1 || size > 4096 || !Readable(list, size * 12))
        return 0;
    for (int i = 0; i < size; i++)
        room += !*(int*)(list + i * 12);
    if (!told)
        Log("mod pictures: %d of the HUD's %d sprites are in use", size - room, size);
    told = true;
    return room < 48 ? -1 : load(file.c_str());
}

static MpArt& MpArtOf(const MiItem& m)
{
    auto it = g_mpArt.find(m.item);
    if (it != g_mpArt.end())
        return it->second;
    MpArt& a = g_mpArt[m.item];
    std::string own = "sprites/csnzmods/h_" + m.id + ".spr";
    if (GameFileExists(own.c_str()))
    {
        static const int in[4] = { 0, 170, 45, 90 }, out[4] = { 0, 170, 0, 45 }, sign[4] = { 0, 48, 96, 112 };
        a.file[0] = a.file[1] = a.sign = own;
        memcpy(a.rect[0], in, sizeof(in));
        memcpy(a.rect[1], out, sizeof(out));
        memcpy(a.signRect, sign, sizeof(sign));
    }
    else if (m.nexon)
    {
        MpReadText(m.id, a);
        for (std::string* f : { &a.file[0], &a.file[1], &a.file[2], &a.file[3], &a.sign })
            if (!f->empty() && !GameFileExists(f->c_str()))
                f->clear();
    }
    else if (m.likeWeapon > 0 && m.likeWeapon < CL_WEAPONS_MAX)
    {
        a.like = m.likeWeapon;
        a.likeSign = "d_" + m.like;
        for (auto& c : a.likeSign)
            c = (char)tolower((unsigned char)c);
    }
    a.any = a.like || !a.file[0].empty() || !a.file[1].empty() || !a.sign.empty();
    Log("mod pictures: %s: %s", m.title.c_str(), a.like ? "the silhouette of the weapon it looks like" : a.any ? "its own silhouette and sign" : "its carrier's");
    return a;
}

static const MiItem* MpItem(const std::string& id, bool gun)
{
    if (MiAny())
        for (auto& m : g_miItems)
            if (m.second.kind == (gun ? "gun" : "knife") && !_stricmp(m.second.id.c_str(), id.c_str()))
                return &m.second;
    return nullptr;
}

// ---- who has what
// hosting: every weapon of a mod the player carries, by the number the client gives its carrier
static bool MpHosted()
{
    return g_pGlobals && *g_pGlobals && CwMapIsCurrent() && YourEdict();
}

static void MpCarriedBy(int player, std::map<int, const MiItem*>& out)
{
    void* e = CgPerson(player);
    unsigned char* p = e ? (unsigned char*)PrivateOf(e) : nullptr;
    if (!p || !Readable(p, 0x2170))
        return;
    if (g_cw[player].def >= 0 && g_cw[player].def < (int)g_cwDefs.size() && g_cwDefs[g_cw[player].def].hudSprite.empty())
        if (const MiItem* m = MpItem(g_cwDefs[g_cw[player].def].id, false))
            out[CL_ID_KNIFE] = m;
    for (int slot = 1; slot < 5; slot++)
    {
        unsigned char* w = ItemHandle(p + PLAYER_ITEMS + 16 * slot);
        for (int n = 0; w && n < 16; n++, w = ItemHandle(w + ITEM_NEXT))
        {
            int d = CgDefOf(player, w), id = d >= 0 ? *(int*)(w + CG_WPN_ID) : 0;
            if (id > 0 && id < CL_WEAPONS_MAX)
                if (const MiItem* m = MpItem(g_cgDefs[d].base.id, true))
                    out[id] = m;
        }
    }
}

// in somebody else's match: the mod's weapon somebody has in the hands (nullptr: none, or not known)
static const MiItem* MpInHands(int player)
{
    unsigned char*(__cdecl * get)(int) = *(unsigned char*(__cdecl**)(int))(MP_ENTITY + g_mpClient);
    unsigned char* e = get && player > 0 && player < 65 ? get(player) : nullptr;
    int model = e && Readable(e + 0x394, 4) ? *(int*)(e + 0x394) : 0; // curstate.weaponmodel
    unsigned char* api = *(unsigned char**)(MP_EVENT_API + g_mpClient);
    int(__cdecl * find)(const char*) = api ? *(int(__cdecl**)(const char*))(api + 0xc) : nullptr;
    if (model <= 0 || !find || !MiAny())
        return nullptr;
    static int last = 0, lastModel = 0; // (the same one, most of the time)
    static DWORD lastAt = 0;
    if (model == lastModel && GetTickCount() - lastAt < 2000)
        return last ? MiFind(last) : nullptr;
    lastModel = model;
    lastAt = GetTickCount();
    last = 0;
    for (auto& m : g_miItems)
        if (m.second.ownModel && !m.second.player.empty() && (m.second.kind == "gun" || m.second.kind == "knife") && find(m.second.player.c_str()) == model)
        {
            last = m.first;
            return &m.second;
        }
    return nullptr;
}

// the client's number of a weapon of Item.csv: grenades are 2000 and more there, melee weapons 4000 and more
static int MpClientId(const MiItem& m)
{
    return m.kind == "knife" || m.weapon >= 4000 ? CL_ID_KNIFE : m.weapon == 2003 ? MP_ID_HE : m.weapon > 0 && m.weapon < CL_WEAPONS_MAX ? m.weapon : 0;
}

// ---- the silhouettes
static unsigned char* MpEntryOf(int weapon)
{
    return (unsigned char*)(CL_WEAPONS + g_mpClient) + weapon * CL_WEAPON_SIZE;
}

static void MpUndo(int weapon, MpEntry& e)
{
    unsigned char* w = MpEntryOf(weapon);
    for (int k = 0; k < 4; k++)
        if (e.set[k] && !memcmp(w + MP_BLOCKS[k], e.ours[k], sizeof(e.ours[k]))) // (a new map or another knife has put the game's back already)
            memcpy(w + MP_BLOCKS[k], e.was[k], sizeof(e.was[k]));
}

static void MpShow(int weapon, const MiItem& m)
{
    MpArt& a = MpArtOf(m);
    auto at = g_mpEntries.find(weapon);
    if (at != g_mpEntries.end() && at->second.item != m.item)
    {
        MpUndo(weapon, at->second);
        g_mpEntries.erase(at);
    }
    if (!a.any)
        return;
    MpEntry& e = g_mpEntries[weapon];
    e.item = m.item;
    unsigned char* w = MpEntryOf(weapon);
    for (int k = 0; k < 4; k++)
    {
        int* now = (int*)(w + MP_BLOCKS[k]);
        if (e.set[k] && !memcmp(now, e.ours[k], sizeof(e.ours[k])))
            continue;
        e.set[k] = false;
        if (now[0] <= 0) // (the game's not loaded yet: nothing to put back later)
            continue;
        int ours[5] = {};
        if (a.like && k < 2)
            memcpy(ours, MpEntryOf(a.like) + MP_BLOCKS[k], sizeof(ours));
        else if (!a.file[k].empty())
        {
            ours[0] = MpLoad(a.file[k]); // (asked again whenever the game has loaded its own: the number may be another)
            memcpy(ours + 1, a.rect[k], sizeof(a.rect[k]));
            if (!ours[0])
                a.file[k].clear();
        }
        if (ours[0] <= 0)
            continue;
        memcpy(e.was[k], now, sizeof(e.was[k]));
        memcpy(e.ours[k], ours, sizeof(ours));
        memcpy(now, ours, sizeof(ours));
        e.set[k] = true;
    }
}

static std::map<int, const MiItem*> g_mpMine; // what this PC's player carries of the mods (kill_panel.inl), or carried when they died
static void InstallKillPanel(DWORD delta);

// each frame of the client
static void MpHudFrame()
{
    if (!g_mpClient || !MiAny())
        return;
    std::map<int, const MiItem*> carried;
    unsigned char*(__cdecl * local)() = *(unsigned char*(__cdecl**)())(MP_LOCAL + g_mpClient);
    unsigned char* me = local ? local() : nullptr;
    int player = me && Readable(me, 4) ? *(int*)me : 0;
    if (MpHosted())
    {
        g_mpCarried.clear();
        if (void* you = YourEdict())
            MpCarriedBy(CwIndex(you), carried);
    }
    else if (player > 0)
    {
        unsigned char* held = *(unsigned char**)(MP_AMMO_HUD + g_mpClient + 0x1c); // the weapon the HUD shows
        int id = held && Readable(held + CL_WEAPON_ID, 4) ? *(int*)(held + CL_WEAPON_ID) : 0;
        const MiItem* m = MpInHands(player);
        if (m && id > 0 && id == MpClientId(*m))
            g_mpCarried[id] = m->item;
        else if (!m && id > 0)
        {
            // the game's own weapon in hand, for a while (the model comes a little later than the number)
            static int other = 0;
            static DWORD since = 0;
            if (other != id)
                other = id, since = GetTickCount();
            else if (GetTickCount() - since > 700)
                g_mpCarried.erase(id);
        }
        for (auto& c : g_mpCarried)
            if (const MiItem* item = MiFind(c.second))
                carried[c.first] = item;
    }
    if (!carried.empty() || !MpHosted() || Alive(YourEdict()))
        g_mpMine = carried;
    for (auto it = g_mpEntries.begin(); it != g_mpEntries.end();)
        if (carried.count(it->first))
            ++it;
        else
        {
            MpUndo(it->first, it->second);
            it = g_mpEntries.erase(it);
        }
    for (auto& c : carried)
        MpShow(c.first, *c.second);
}

static void SafeMpHudFrame()
{
    static int faults = 0;
    if (faults > 3)
        return;
    __try
    {
        MpHudFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        faults++;
        Log("mod pictures: exception 0x%08lX on the HUD (ignored)", GetExceptionCode());
    }
}

// ---- the signs
static int MpSignOf(const MiItem& m)
{
    const MpArt& a = MpArtOf(m);
    void* hud = (void*)(MP_HUD + g_mpClient);
    if (!a.likeSign.empty())
        return ((MpFindSpriteFn)(MP_FIND_SPRITE + g_mpClient))(hud, nullptr, a.likeSign.c_str());
    if (a.sign.empty() || MpLoad(a.sign) <= 0)
        return -1;
    std::string name = "csnzmod_" + std::to_string(m.item); // (31 letters at most)
    return ((MpAddSpriteFn)(MP_ADD_SPRITE + g_mpClient))(hud, nullptr, a.sign.c_str(), a.signRect, name.c_str()); // (the one there is, the next times)
}

static void MpKilled(int killer, int victim, int weapon)
{
    const MiItem* m = nullptr;
    if (MpHosted())
    {
        std::map<int, const MiItem*> carried;
        MpCarriedBy(killer, carried);
        auto it = carried.find(weapon);
        m = it == carried.end() ? nullptr : it->second;
    }
    else if ((m = MpInHands(killer)) && MpClientId(*m) != weapon)
        m = nullptr;
    int sign = m ? MpSignOf(*m) : -1;
    if (sign < 0)
        return;
    int most = *(int*)(MP_NOTICES_MAX + g_mpClient);
    for (int k = (std::min)(most, 8) - 1; k >= 0; k--)
    {
        unsigned char* n = (unsigned char*)(MP_NOTICES + g_mpClient) + k * MP_NOTICE_SIZE;
        if (!*(int*)(n + 0xcc)) // (free)
            continue;
        if (*(int*)(n + 0xc4) == victim)
        {
            *(int*)(n + 0xcc) = sign;
            *(int*)(n + 0xd0) = -1; // the one of that knife or grenade, which the game draws instead when there is one (0x02a2dcd0)
        }
        return; // the newest only
    }
}

static void SafeMpKilled(int killer, int victim, int weapon)
{
    static int faults = 0;
    if (faults > 3)
        return;
    __try
    {
        MpKilled(killer, victim, weapon);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        faults++;
        Log("mod pictures: exception 0x%08lX in a kill's sign (ignored)", GetExceptionCode());
    }
}

static int __fastcall HookedMpDeath(void* self, void* edx, const char* name, int size, void* data)
{
    int got = g_mpDeath(self, edx, name, size, data);
    const unsigned char* b = (const unsigned char*)data;
    if (b && size >= 7 && b[0] > 0 && b[0] < 65 && b[0] != b[1] && MiAny())
        SafeMpKilled(b[0], b[1], *(const short*)(b + 5));
    return got;
}

static void InstallModPictures(HMODULE client)
{
    if (g_mpDeath)
        return;
    DWORD delta = VcDelta(client);
    static const unsigned char death[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x7c, 0xa1 }, add[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0xd0, 0, 0, 0 }, find[] = { 0x55, 0x8b, 0xec, 0x51, 0x53, 0x56, 0x8b, 0x71, 0x24 },
        refresh[] = { 0x55, 0x8b, 0xec, 0x8b, 0x4d, 0x08, 0x8b, 0x04, 0x8d };
    auto same = [&](DWORD at, const unsigned char* code, int n) { return Readable((void*)(at + delta), n) && !memcmp((void*)(at + delta), code, n); };
    // the call of the ammunition's message says where that part of the HUD is
    bool ammo = Readable((void*)(0x02a23df6 + delta), 5) && *(unsigned char*)(0x02a23df6 + delta) == 0xb9 && *(DWORD*)(0x02a23df7 + delta) == MP_AMMO_HUD + delta;
    bool ok = ammo && same(MP_ADD_SPRITE, add, sizeof(add)) && same(MP_FIND_SPRITE, find, sizeof(find)) && same(CL_HUD_REFRESH, refresh, sizeof(refresh)) &&
              VcHook(MP_DEATH + delta, death, sizeof(death), 6, (void*)HookedMpDeath, (void**)&g_mpDeath);
    if (ok)
    {
        g_mpClient = delta;
        InstallKillPanel(delta);
    }
    Log("mod pictures: %s", ok ? "silhouettes and kill signs of the mods' weapons" : "client.dll isn't the expected one: they have their carrier's");
}
