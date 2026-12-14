// botassist: Zombie Files (mode 33, "Stand Alone"; rules CSOGameRulesStandAlone, vtable 0x117a4904). Included by
// botassist.cpp (one translation unit). Only runs in its own mode.
//
// The mode (CSO_GameMode_PVE_Tooltip): Senior Researcher Soi's files, three maps (pve_standalone1-3) played as a
// stealth escape from a facility, up to 10 people in the same match racing for the best time. It runs on the Zombie
// Scenario system: the spawn points, waves, triggers and zombies come from maps/zbs_*_pve_standalone<n>.cso, so the
// people are on CT and the zombies are monsters (CStandAloneZombieImprov, FL_MONSTER) - like Zombie Scenario, it is a
// co-op mode for botassist (CoopModes), and the room's AI players come as companions (Drive: follow, fight).
// What the rules add (mp.dll 0x1084f6f0-0x108504f0): a player module per person (0x1089a0c0(index): stamina, the
// "sprintON"/"sprintOFF" commands 0x1084f820, "result", "reqprogress"), "makenoise <player> <radius> <x> <y> <z>"
// (0x108501e0: a thrown bottle or stone alerts the zombies within the radius, 0x1084fa20), and the spawn equipment
// (0x1084fce0: bare hands, knife type 0x23 at player +0x2194). Everything else is the map's own script: blue buttons
// (func_button, rendercolor 0 0 255) open locks (multisource), red walls (func_breakable 225 25 25) are broken to go
// on, counters (ze_counter: 45 s, 90 s), messages (ze_message) and the weapons lying around: weaponbox3 (pistols, a
// P90, fire extinguishers: itemid) and knifebox (crowbar, claw hammer, knife: item), picked up with E.
//
// First part (this file): the bots carry nothing but their hands at the start, so a bot without a gun (or with only
// its hands) fetches the nearest weapon box near its leader - one bot a box, a box it can't get in time is left for a
// minute - and presses E at it (ZfGoal from Drive, ZfUse after it). The rest of the time Drive plays them as
// companions. What happens is logged (the boxes taken, the bots' weapons), to build the map objectives on next.
static const int ZF_MODE = 33;
static const float ZF_BOX_RANGE = 1200.0f, ZF_LEADER_RANGE = 1400.0f, ZF_USE_RANGE = 70.0f, ZF_BOX_SPEED = 150.0f,
                   ZF_BOX_MARGIN = 5.0f, ZF_SKIP = 60.0f;
static const int ZF_HANDS = 0x23, ZF_KNIFE_TYPE = 0x2194, ZF_IN_USE = 0x20, ZF_EF_NODRAW = 128, ZF_EV_EFFECTS = 0x128;

struct ZFilesBot
{
    void* box = nullptr;
    V3 boxAt{ 0, 0, 0 };
    float until = 0, nextUse = 0;
    std::map<void*, float> skip;
};
static std::map<void*, ZFilesBot> g_zfBots;
static int g_zfLevel = -1;

static bool ZfActive() { return GameMode() == ZF_MODE; }

static bool ZfBoxClass(const char* c) { return c && (!strcmp(c, "weaponbox3") || !strcmp(c, "knifebox")); }

static bool ZfBoxThere(void* e)
{
    return e && Readable(Vars(e), 0x200) && ZfBoxClass(ClassName(e)) && !(F<int>(Vars(e), ZF_EV_EFFECTS) & ZF_EF_NODRAW);
}

static int ZfKnifeType(void* bot)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    return p && Readable(p + ZF_KNIFE_TYPE, 4) ? *(int*)(p + ZF_KNIFE_TYPE) : 0;
}

// has a gun (primary or pistol slot)
static bool ZfHasGun(void* bot)
{
    __try
    {
        unsigned char* p = (unsigned char*)PrivateOf(bot);
        if (!p || !Readable(p + PLAYER_ITEMS, 0x30))
            return true;
        return ItemHandle(p + PLAYER_ITEMS + 16) != nullptr || ItemHandle(p + PLAYER_ITEMS + 32) != nullptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return true;
    }
}

static void ZfNewLevel()
{
    if (g_zfLevel == g_nav.level)
        return;
    g_zfLevel = g_nav.level;
    g_zfBots.clear();
    int boxes = 0, knives = 0, buttons = 0, red = 0;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* c = ClassName(e);
        if (!c)
            return;
        if (!strcmp(c, "weaponbox3"))
            boxes++;
        else if (!strcmp(c, "knifebox"))
            knives++;
        else if (!strcmp(c, "func_button") || !strcmp(c, "func_rot_button"))
            buttons++;
        else if (!strcmp(c, "func_breakable"))
            red++;
    });
    Log("Zombie Files: map %s: %d weapon boxes, %d knife boxes, %d buttons, %d breakables (bots fetch the boxes, then follow)",
        String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME)), boxes, knives, buttons, red);
}

// Drive's goal (like ShelterGoal): a box to fetch, when the bot has no gun or only its hands
static bool ZfGoal(void* bot, BotState& st, V3 pos, V3& goal, float& arrive, bool& wantMove)
{
    if (!ZfActive())
        return false;
    ZfNewLevel();
    ZFilesBot& b = g_zfBots[bot];
    float now = Now();
    bool hands = ZfKnifeType(bot) == ZF_HANDS, gun = ZfHasGun(bot);
    if (b.box && (!ZfBoxThere(b.box) || Len(Origin(b.box) - b.boxAt) > 8.0f))
    {
        static int told = 0;
        if (told++ < 40)
            Log("Zombie Files: bot %d: its box is gone (taken%s); gun %d, knife type %d", st.slot,
                Len(pos - b.boxAt) < ZF_USE_RANGE * 2 ? " by it" : "", ZfHasGun(bot) ? 1 : 0, ZfKnifeType(bot));
        b.box = nullptr;
    }
    if (b.box && now > b.until)
    {
        b.skip[b.box] = now + ZF_SKIP;
        b.box = nullptr;
    }
    if (st.target && Len(Origin(st.target) - pos) < 500.0f)
        return false; // a zombie close: Drive fights
    if (!b.box && (!gun || hands))
    {
        void* leader = st.leader;
        V3 lp = leader ? Origin(leader) : pos;
        std::set<void*> claimed;
        for (auto& kv : g_zfBots)
            if (kv.first != bot && kv.second.box)
                claimed.insert(kv.second.box);
        float best = ZF_BOX_RANGE;
        void* pick = nullptr;
        ForEntitiesNear(pos, ZF_BOX_RANGE, [&](void* e) {
            if (!ZfBoxThere(e) || claimed.count(e))
                return;
            const char* c = ClassName(e);
            bool knife = !strcmp(c, "knifebox");
            if (knife ? !hands : gun)
                return; // (a knife only for bare hands, a gun only for a bot without one)
            auto s = b.skip.find(e);
            if (s != b.skip.end() && now < s->second)
                return;
            V3 at = Origin(e);
            float d = Len(at - pos);
            if (d < best && Len(at - lp) < ZF_LEADER_RANGE)
            {
                best = d;
                pick = e;
            }
        });
        if (pick)
        {
            b.box = pick;
            b.boxAt = Origin(pick);
            b.until = now + best / ZF_BOX_SPEED + ZF_BOX_MARGIN;
            static int told = 0;
            if (told++ < 40)
                Log("Zombie Files: bot %d (gun %d, knife type %d) goes for the %s at (%.0f %.0f %.0f), %.0f u away", st.slot,
                    gun ? 1 : 0, ZfKnifeType(bot), ClassName(pick), b.boxAt.x, b.boxAt.y, b.boxAt.z, best);
        }
    }
    if (!b.box)
        return false;
    goal = b.boxAt;
    arrive = 24.0f;
    wantMove = true;
    return true;
}

// after Drive: at its box the bot looks at it and presses E (now and then, a press is one press)
static bool ZfUse(void* bot, float* aim, float& fwd, float& side, unsigned short& buttons)
{
    if (!ZfActive())
        return false;
    auto it = g_zfBots.find(bot);
    if (it == g_zfBots.end() || !it->second.box || !ZfBoxThere(it->second.box))
        return false;
    ZFilesBot& b = it->second;
    V3 eye = Eye(bot), at = b.boxAt;
    V3 d = at - eye;
    if (Len(Origin(bot) - at) > ZF_USE_RANGE)
        return false;
    float flat = sqrtf(d.x * d.x + d.y * d.y);
    aim[1] = atan2f(d.y, d.x) * RAD;
    aim[0] = -atan2f(d.z, flat) * RAD;
    float now = Now();
    if (now >= b.nextUse)
    {
        buttons |= ZF_IN_USE;
        b.nextUse = now + 0.4f;
    }
    else
        buttons &= ~ZF_IN_USE;
    fwd = 60.0f; // (pressed against it: a box under the bot's feet is in reach too)
    side = 0;
    return true;
}
