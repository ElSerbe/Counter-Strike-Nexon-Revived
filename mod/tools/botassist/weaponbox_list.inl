// ---------------------------------------------------------------- the game's list of weapons on the ground, per map
// mp.dll keeps every CWeaponBox in a global std::list (0x12207240: its sentinel node, then its size). CWeaponBox::Spawn
// (0x1152f020) adds the new box and, past 100 boxes, kills and removes the oldest (0x11523ac0 + UTIL_Remove); a box
// leaves the list in its UpdateOnRemove (vtable +0x100, 0x11534230). A map change frees every entity without that, and
// nothing empties the list: CSO's rooms run on dedicated servers that start afresh for each match, but here the game
// is its own server and keeps going. On the next map, once 100 boxes were reached, the "oldest" was a box of the
// previous map, freed long ago, and killing it closed the game (mp.dll+0x1523ae6 / +0x1523b7e, called from
// +0x152f10a): issues #35 (Zombie Hero, Random Weapon) and #37 (Zombie Classic, shared loadouts), where rounds hand
// out many weapons at once. So the list is emptied at the start of every map (its old nodes are left, a few bytes).
static const DWORD MP_WEAPONBOX_LIST = 0x12207240;

static void WeaponBoxListFrame()
{
    static int level = -1;
    int lv = CheckClock();
    if (lv == level || !g_mpDelta)
        return;
    level = lv;
    size_t had = 0;
    bool ok = false;
    __try
    {
        DWORD* list = (DWORD*)(MP_WEAPONBOX_LIST + g_mpDelta);
        DWORD* head = (DWORD*)list[0];
        if (head)
        {
            had = list[1];
            head[0] = (DWORD)head; // next
            head[1] = (DWORD)head; // prev
            list[1] = 0;
            ok = true;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    if (had)
        Log("weapon boxes: the game's list emptied for the new map (%u left from the last one)%s", (unsigned)had,
            ok ? "" : " - FAILED");
}

// TDM / DM dropped kits & bags cleanup (issue #145):
// CItemThighPack::Spawn (0x11492cc0 -> CItem::Spawn 0x11492b00) sets no despawn timer and has no cap, and CWeaponBox
// allows up to 100 boxes for 300 s. In continuous-respawn TDM/DM modes (no round resets), dropped kits/bags pile up
// on the floor and hurt performance. Expire them after a short TTL and enforce a FIFO cap.
static const DWORD MP_UTIL_FIND_ENTITY_BY_CLASSNAME = 0x11515cc0;
static const DWORD MP_UTIL_REMOVE = 0x115192a0;
static const DWORD MP_WEAPONBOX_KILL = 0x11523ac0;
static const int FL_KILLME_FLAG = (1 << 30);
static const float TDM_DROP_TTL = 18.0f;
static const size_t TDM_KIT_MAX = 12;
static const size_t TDM_BOX_MAX = 24;

static bool IsTdmDropCleanupMode(int mode)
{
    return mode == 1 || mode == 2 || mode == 4 || mode == 5 || mode == 19 || mode == 24;
}

struct TdmDropEntry
{
    void* ent;
    float seenAt;
};

static int TdmCleanupClass(const char* classname, float ttl, size_t maxKeep, bool isWeaponBox, float now,
                           std::unordered_map<void*, float>& firstSeen)
{
    typedef void*(__cdecl * FindByClassFn)(void*, const char*);
    typedef void(__cdecl * UtilRemoveFn)(void*);
    typedef void(__thiscall * WeaponBoxKillFn)(void*);

    auto findByClass = (FindByClassFn)(MP_UTIL_FIND_ENTITY_BY_CLASSNAME + g_mpDelta);
    auto utilRemove = (UtilRemoveFn)(MP_UTIL_REMOVE + g_mpDelta);
    auto boxKill = (WeaponBoxKillFn)(MP_WEAPONBOX_KILL + g_mpDelta);

    std::vector<TdmDropEntry> active;
    std::set<void*> present;
    void* cur = nullptr;
    for (int guard = 0; guard < 512; ++guard)
    {
        cur = findByClass(cur, classname);
        if (!cur)
            break;
        if (!Readable(cur, 0x10))
            continue;
        unsigned char* pev = *(unsigned char**)((char*)cur + 8);
        if (!pev || !Readable(pev, 0x240))
            continue;
        if (F<int>(pev, EV_FLAGS) & FL_KILLME_FLAG)
            continue;
        present.insert(cur);
        auto it = firstSeen.find(cur);
        float seenAt = (it != firstSeen.end()) ? it->second : now;
        if (it == firstSeen.end())
            firstSeen[cur] = now;
        active.push_back({ cur, seenAt });
    }

    int removed = 0;
    std::vector<TdmDropEntry> survivors;
    survivors.reserve(active.size());
    for (const auto& e : active)
    {
        if (now - e.seenAt >= ttl)
        {
            if (isWeaponBox)
                boxKill(e.ent);
            utilRemove(e.ent);
            firstSeen.erase(e.ent);
            removed++;
        }
        else
        {
            survivors.push_back(e);
        }
    }

    if (survivors.size() > maxKeep)
    {
        std::sort(survivors.begin(), survivors.end(),
                  [](const TdmDropEntry& a, const TdmDropEntry& b) { return a.seenAt < b.seenAt; });
        size_t excess = survivors.size() - maxKeep;
        for (size_t i = 0; i < excess; ++i)
        {
            if (isWeaponBox)
                boxKill(survivors[i].ent);
            utilRemove(survivors[i].ent);
            firstSeen.erase(survivors[i].ent);
            removed++;
        }
    }

    for (auto it = firstSeen.begin(); it != firstSeen.end();)
    {
        if (present.find(it->first) == present.end())
            it = firstSeen.erase(it);
        else
            ++it;
    }
    return removed;
}

static std::unordered_map<void*, float> g_tdmSeenThighpack, g_tdmSeenHealthkit, g_tdmSeenWeaponbox;

static void TdmDropCleanupRun(float now)
{
    TdmCleanupClass("item_thighpack", TDM_DROP_TTL, TDM_KIT_MAX, false, now, g_tdmSeenThighpack);
    TdmCleanupClass("item_healthkit", TDM_DROP_TTL, TDM_KIT_MAX, false, now, g_tdmSeenHealthkit);
    TdmCleanupClass("weaponbox", TDM_DROP_TTL, TDM_BOX_MAX, true, now, g_tdmSeenWeaponbox);
}

static void TdmDropCleanupFrame()
{
    if (!g_mpDelta)
        return;
    static int s_lastLevel = -1;
    static float s_lastRun = -10.0f;

    int lv = CheckClock();
    float now = Now();
    if (lv != s_lastLevel || now < s_lastRun)
    {
        s_lastLevel = lv;
        s_lastRun = -10.0f;
        g_tdmSeenThighpack.clear();
        g_tdmSeenHealthkit.clear();
        g_tdmSeenWeaponbox.clear();
    }
    if (!IsTdmDropCleanupMode(GameMode()))
        return;
    if (now - s_lastRun < 0.5f)
        return;
    s_lastRun = now;

    __try
    {
        TdmDropCleanupRun(now);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}
