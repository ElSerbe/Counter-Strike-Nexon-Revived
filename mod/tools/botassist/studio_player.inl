// ---------------------------------------------------------------- Studio rooms: the players' health, armor and falls
// Room options for the maps made in Studio (the editor, their game rooms, and the other modes played on them), asked
// for by a map maker (2026-11-29): a tall map kills whoever tests it, and Zombie Escape maps count on nobody dying
// of a fall. Only on a Studio map (vxl_...): every other room is left as it was.
//  - playerHealth (0: the mode's own, else 100-1000): a human's health when it spawns. The game's Spawn puts pev
//    max_health (0x1dc) back to its own, so a max_health that isn't the room's on someone at full health, or on
//    someone who was dead a moment ago, is a spawn: health, max_health and the player's base health (+0x2e8c) are
//    set once, and nothing is touched again until the next one.
//  - playerArmor (0: the mode's own, else 1-1000): at the same moment, a vest and helmet (item_assaultsuit, for the
//    armor to count) and pev armorvalue (0x1e8).
//  - noFallDamage: DMG_FALL is dropped in weapon_balance.inl's TakeDamage hook on players, zombies too.
// Zombies (+0x2166) keep their class's health and armor.
static const int SP_BASE = 0x2e8c, SP_ZOMBIE = 0x2166, SP_EV_MAX = 0x1dc;

static bool StudioRoom()
{
    static int level = -1;
    static bool studio = false;
    if (level != g_nav.level)
    {
        level = g_nav.level;
        studio = StudioMapName(GameMapName());
    }
    return studio;
}

static bool SafeStudioNoFall(void* self, int bits)
{
    if (!(bits & 0x20 /* DMG_FALL */) || !g_roomOpts.noFallDamage)
        return false;
    __try
    {
        if (!StudioRoom())
            return false;
        unsigned char* p = (unsigned char*)self;
        unsigned char* pev = Readable(p, 0x2170) ? *(unsigned char**)(p + 8) : nullptr;
        if (!pev || !Readable(pev, 0x240) || !(F<int>(pev, EV_FLAGS) & FL_CLIENT))
            return false;
        static int reports = 0;
        if (reports++ < 10)
            Log("Studio room: '%s' lands without fall damage (the room's option)", String(F<int>(pev, EV_NETNAME)));
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void StudioPlayerApply(void* e, int health, int armor)
{
    unsigned char* pl = (unsigned char*)PrivateOf(e);
    unsigned char* v = (unsigned char*)Vars(e);
    if (!pl || !Readable(pl, 0x2e90))
        return;
    float hadHealth = F<float>(v, EV_HEALTH), hadArmor = F<float>(v, EV_ARMORVALUE);
    if (health)
    {
        *(float*)(pl + SP_BASE) = (float)health;
        *(float*)(v + SP_EV_MAX) = (float)health;
        *(float*)(v + EV_HEALTH) = (float)health;
    }
    if (armor)
    {
        ((GiveNamedItemFn)(MP_GIVENAMEDITEM + g_mpDelta))(pl, nullptr, "item_assaultsuit", 1);
        *(float*)(v + EV_ARMORVALUE) = (float)armor;
    }
    static int reports = 0, level = -1;
    if (level != g_nav.level)
        level = g_nav.level, reports = 0;
    if (reports++ < 16)
        Log("Studio room: '%s' spawns with health %.0f -> %.0f, armor %.0f -> %.0f (the room's options)", String(F<int>(v, EV_NETNAME)),
            hadHealth, F<float>(v, EV_HEALTH), hadArmor, F<float>(v, EV_ARMORVALUE));
}

// every frame (the frame hook)
// The Build Marker (weapon_vxlmarker) keeps its second marker within 9 blocks of the first on each axis (a 10x10x10
// area), or within 0x27 (40x40x40) in "1-person creation" (a room for one player with one player in it). The same
// clamp is twice in the game: mp.dll 0x11258cbd `mov ecx, 9` (the weapon, FUN_11258af0) and hw.dll 0x21508c5
// `mov eax, 9` (the area drawn while aiming, FUN_02150750). The room option markerSize (10-40) writes its reach into
// both; 40 is the most the game itself ever uses.
static void StudioMarkerFrame()
{
    static int applied = 9;
    static float nextAt = 0;
    float now = Now();
    if (now < nextAt && nextAt - now < 2.0f)
        return;
    nextAt = now + 1.0f;
    int reach = g_roomOpts.markerSize >= 10 ? (std::min)(40, g_roomOpts.markerSize) - 1 : 9;
    if (reach == applied)
        return;
    HMODULE hw = GetModuleHandleA("hw.dll");
    unsigned char* site[2] = { (unsigned char*)(0x11258cbd + g_mpDelta), hw ? (unsigned char*)hw + (0x21508c5 - 0x1d00000) : nullptr };
    const unsigned char op[2] = { 0xB9, 0xB8 };
    int done = 0;
    for (int i = 0; i < 2; i++)
    {
        unsigned char* s = site[i];
        DWORD old;
        if (!s || !Readable(s, 5) || s[0] != op[i] || *(int*)(s + 1) != applied || !VirtualProtect(s, 5, PAGE_EXECUTE_READWRITE, &old))
            continue;
        *(int*)(s + 1) = reach;
        VirtualProtect(s, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), s, 5);
        done++;
    }
    Log("Studio room: the Build Marker's area is %dx%dx%d blocks (%d of 2 places set)", reach + 1, reach + 1, reach + 1, done);
    applied = reach;
}

static void StudioPlayerFrame()
{
    StudioMarkerFrame();
    StudioHotspotFrame(); // studio_hotspots.inl
    int health = g_roomOpts.playerHealth, armor = g_roomOpts.playerArmor;
    if ((!health && !armor) || !g_FindEntityInSphere || !StudioRoom())
        return;
    struct Life { float seen = -100.0f; bool done = false; };
    static std::map<void*, Life> lives;
    static int level = -1;
    static float nextAt = 0;
    float now = Now();
    if (level != g_nav.level)
        level = g_nav.level, lives.clear(), nextAt = 0;
    if (now < nextAt && nextAt - now < 1.0f)
        return;
    nextAt = now + 0.1f;
    std::vector<void*> due;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || (TeamOf(e) != 1 && TeamOf(e) != 2))
            return;
        unsigned char* pl = (unsigned char*)PrivateOf(e);
        if (!pl || !Readable(pl, 0x2e90) || pl[SP_ZOMBIE])
            return;
        Life& l = lives[e];
        bool back = now - l.seen > 0.5f; // dead, or not there, a moment ago
        l.seen = now;
        float hp = F<float>(Vars(e), EV_HEALTH), max = F<float>(Vars(e), SP_EV_MAX);
        // the game's Spawn put max_health back: a new life (a round's survivors spawn again without dying)
        bool respawned = health && max != (float)health && hp >= max;
        if (back || respawned || !l.done)
            l.done = true, due.push_back(e);
    });
    for (void* e : due)
        StudioPlayerApply(e, health, armor);
}
