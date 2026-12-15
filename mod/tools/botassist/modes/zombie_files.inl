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
// companions. What happens is logged (the boxes taken, the bots' weapons).
//
// Second part: the map's objectives, near the leader only (the story stays with the person playing): a blue button
// (a key lying around - lip -512, it flies away when taken - or a lock with a master) is pressed once, a red wall is
// broken (shot from up to 280 u, or hit with what the bot holds), and a blue door that opens with E (func_door,
// "use only") is opened when a bot stands against it closed. A button is done when it has moved or turned, a wall when
// it is gone or has no health left. The colours are pev->rendercolor; its offset in CSO's entvars is found on the map
// (the offset where the red walls read 225 25 25 and the blue things 0 0 255), and logged.
static const int ZF_MODE = 33;
static const float ZF_BOX_RANGE = 1200.0f, ZF_LEADER_RANGE = 1400.0f, ZF_USE_RANGE = 70.0f, ZF_BOX_SPEED = 150.0f,
                   ZF_BOX_MARGIN = 5.0f, ZF_SKIP = 60.0f, ZF_OBJ_RANGE = 900.0f, ZF_SHOOT_RANGE = 280.0f,
                   ZF_PRESS_RANGE = 56.0f, ZF_DOOR_RANGE = 50.0f;
static const int ZF_HANDS = 0x23, ZF_KNIFE_TYPE = 0x2194, ZF_IN_USE = 0x20, ZF_EF_NODRAW = 128, ZF_EV_EFFECTS = 0x128;

// an objective of the map: a blue button (key or lock), a red wall, a blue door that opens with E
enum ZfKind { ZF_BOX, ZF_BUTTON, ZF_WALL, ZF_DOOR };
struct ZfObj
{
    void* e = nullptr;
    ZfKind kind = ZF_BUTTON;
    V3 at{ 0, 0, 0 }, angles{ 0, 0, 0 }; // where it was at the map start (center of its box, its angles)
    std::string cls;
    bool done = false;
};
static std::vector<ZfObj> g_zfObjs;
static int g_zfColor = -1; // offset of pev->rendercolor (found on the map)

struct ZFilesBot
{
    void* box = nullptr; // what it goes for: a box, or an objective's entity
    ZfKind kind = ZF_BOX;
    V3 boxAt{ 0, 0, 0 };
    float until = 0, nextUse = 0, doorUse = 0;
    bool fight = false;  // a zombie close: Drive fights, ZfUse lets it
    bool fire = false;   // the trigger, pressed every other frame (pistols fire once a press)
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

static V3 ZfAbsLo(void* e) { return Vec((float*)(Vars(e) + EV_ABSMIN)); }
static V3 ZfAbsHi(void* e) { return Vec((float*)(Vars(e) + EV_ABSMAX)); }
static V3 ZfAngles(void* e) { return Vec((float*)(Vars(e) + EV_ANGLES)); }

// distance from p to the entity's box
static float ZfBoxDist(V3 p, void* e)
{
    V3 lo = ZfAbsLo(e), hi = ZfAbsHi(e);
    V3 q{ p.x < lo.x ? lo.x : (p.x > hi.x ? hi.x : p.x), p.y < lo.y ? lo.y : (p.y > hi.y ? hi.y : p.y),
          p.z < lo.z ? lo.z : (p.z > hi.z ? hi.z : p.z) };
    return Len(q - p);
}

static bool ZfColorIs(void* e, int off, float r, float g, float b)
{
    unsigned char* v = Vars(e);
    if (off < 0 || !Readable(v + off, 12))
        return false;
    float* c = (float*)(v + off);
    return c[0] == r && c[1] == g && c[2] == b;
}
static bool ZfBlue(void* e) { return ZfColorIs(e, g_zfColor, 0, 0, 255); }
static bool ZfRed(void* e) { return ZfColorIs(e, g_zfColor, 225, 25, 25); }

static bool ZfIsButton(const char* c) { return c && (!strcmp(c, "func_button") || !strcmp(c, "func_rot_button")); }
static bool ZfIsDoor(const char* c) { return c && (!strcmp(c, "func_door") || !strcmp(c, "func_door_rotating")); }

// pev->rendercolor's offset: where the most of the map's buttons, walls and doors read red (225 25 25) or blue (0 0 255)
static void ZfFindColor(const std::vector<void*>& ents)
{
    int best = 0;
    g_zfColor = -1;
    for (int off = 0x140; off <= 0x1a0; off += 4)
    {
        int n = 0;
        for (void* e : ents)
            if (ZfColorIs(e, off, 225, 25, 25) || ZfColorIs(e, off, 0, 0, 255))
                n++;
        if (n > best)
            best = n, g_zfColor = off;
    }
    Log("Zombie Files: rendercolor at pev+0x%x (%d red or blue things)", g_zfColor, best);
}

static void ZfNewLevel()
{
    if (g_zfLevel == g_nav.level)
        return;
    g_zfLevel = g_nav.level;
    g_zfBots.clear();
    g_zfObjs.clear();
    int boxes = 0, knives = 0, buttons = 0, red = 0;
    std::vector<void*> things;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* c = ClassName(e);
        if (!c)
            return;
        if (!strcmp(c, "weaponbox3"))
            boxes++;
        else if (!strcmp(c, "knifebox"))
            knives++;
        else if (ZfIsButton(c))
            buttons++, things.push_back(e);
        else if (!strcmp(c, "func_breakable"))
            red++, things.push_back(e);
        else if (ZfIsDoor(c))
            things.push_back(e);
    });
    ZfFindColor(things);
    int keys = 0, walls = 0, doors = 0;
    for (void* e : things)
    {
        const char* c = ClassName(e);
        ZfObj o;
        o.e = e;
        o.cls = c;
        o.at = Center(e);
        o.angles = ZfAngles(e);
        if (ZfIsButton(c) && ZfBlue(e))
            o.kind = ZF_BUTTON, keys++;
        else if (!strcmp(c, "func_breakable") && ZfRed(e))
            o.kind = ZF_WALL, walls++;
        else if (ZfIsDoor(c) && ZfBlue(e))
            o.kind = ZF_DOOR, doors++;
        else
            continue;
        g_zfObjs.push_back(o);
    }
    Log("Zombie Files: map %s: %d weapon boxes, %d knife boxes, %d buttons, %d breakables; objectives: %d blue buttons, "
        "%d red walls, %d blue doors (bots fetch the boxes, press the buttons and break the walls near their leader)",
        String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME)), boxes, knives, buttons, red, keys, walls, doors);
}

// an objective still to do (a button not pressed, a wall standing); a door: closed
static bool ZfObjOpen(ZfObj& o)
{
    if (o.done)
        return false;
    const char* c = o.e ? ClassName(o.e) : nullptr;
    if (!c || o.cls != c || (F<int>(Vars(o.e), ZF_EV_EFFECTS) & ZF_EF_NODRAW))
        return o.kind == ZF_DOOR ? false : !(o.done = true);
    V3 an = ZfAngles(o.e);
    bool moved = Len(Center(o.e) - o.at) > 2.0f || Len(an - o.angles) > 1.0f;
    if (o.kind == ZF_BUTTON && moved)
        return !(o.done = true);
    if (o.kind == ZF_WALL && F<float>(Vars(o.e), EV_HEALTH) <= 0)
        return !(o.done = true);
    if (o.kind == ZF_DOOR)
        return !moved;
    return true;
}

static ZfObj* ZfObjOf(void* e)
{
    for (auto& o : g_zfObjs)
        if (o.e == e)
            return &o;
    return nullptr;
}

// Drive's goal (like ShelterGoal): a box to fetch, when the bot has no gun or only its hands; else an objective of the
// map near its leader (a blue button, a red wall)
static bool ZfGoal(void* bot, BotState& st, V3 pos, V3& goal, float& arrive, bool& wantMove)
{
    if (!ZfActive())
        return false;
    ZfNewLevel();
    ZFilesBot& b = g_zfBots[bot];
    float now = Now();
    bool hands = ZfKnifeType(bot) == ZF_HANDS, gun = ZfHasGun(bot);
    if (b.box && b.kind == ZF_BOX && (!ZfBoxThere(b.box) || Len(Origin(b.box) - b.boxAt) > 8.0f))
    {
        static int told = 0;
        if (told++ < 40)
            Log("Zombie Files: bot %d: its box is gone (taken%s); gun %d, knife type %d", st.slot,
                Len(pos - b.boxAt) < ZF_USE_RANGE * 2 ? " by it" : "", ZfHasGun(bot) ? 1 : 0, ZfKnifeType(bot));
        b.box = nullptr;
    }
    if (b.box && b.kind != ZF_BOX)
    {
        ZfObj* o = ZfObjOf(b.box);
        if (!o || !ZfObjOpen(*o))
        {
            static int told = 0;
            if (told++ < 60)
                Log("Zombie Files: bot %d: the %s %s is done", st.slot, b.kind == ZF_WALL ? "red wall" : "blue button",
                    o ? o->cls.c_str() : "?");
            b.box = nullptr;
        }
    }
    if (b.box && now > b.until)
    {
        static int told = 0;
        if (told++ < 40)
            Log("Zombie Files: bot %d: gave up on the %s at (%.0f %.0f %.0f) for a minute", st.slot,
                b.kind == ZF_BOX ? "box" : b.kind == ZF_WALL ? "red wall" : "blue button", b.boxAt.x, b.boxAt.y, b.boxAt.z);
        b.skip[b.box] = now + ZF_SKIP;
        b.box = nullptr;
    }
    b.fight = st.target && Len(Origin(st.target) - pos) < 500.0f;
    if (b.fight)
        return false; // a zombie close: Drive fights
    void* leader = st.leader;
    V3 lp = leader ? Origin(leader) : pos;
    std::map<void*, int> claimed;
    for (auto& kv : g_zfBots)
        if (kv.first != bot && kv.second.box)
            claimed[kv.second.box]++;
    auto skipped = [&](void* e) {
        auto s = b.skip.find(e);
        return s != b.skip.end() && now < s->second;
    };
    if (!b.box && (!gun || hands))
    {
        float best = ZF_BOX_RANGE;
        void* pick = nullptr;
        ForEntitiesNear(pos, ZF_BOX_RANGE, [&](void* e) {
            if (!ZfBoxThere(e) || claimed.count(e))
                return;
            const char* c = ClassName(e);
            bool knife = !strcmp(c, "knifebox");
            if (knife ? !hands : gun)
                return; // (a knife only for bare hands, a gun only for a bot without one)
            if (skipped(e))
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
            b.kind = ZF_BOX;
            b.boxAt = Origin(pick);
            b.until = now + best / ZF_BOX_SPEED + ZF_BOX_MARGIN;
            static int told = 0;
            if (told++ < 40)
                Log("Zombie Files: bot %d (gun %d, knife type %d) goes for the %s at (%.0f %.0f %.0f), %.0f u away", st.slot,
                    gun ? 1 : 0, ZfKnifeType(bot), ClassName(pick), b.boxAt.x, b.boxAt.y, b.boxAt.z, best);
        }
    }
    if (!b.box)
    {
        // an objective near the leader: one bot a button, two a wall
        float best = ZF_OBJ_RANGE;
        ZfObj* pick = nullptr;
        for (auto& o : g_zfObjs)
        {
            if (o.kind == ZF_DOOR || !ZfObjOpen(o) || skipped(o.e))
                continue;
            auto c = claimed.find(o.e);
            if (c != claimed.end() && c->second >= (o.kind == ZF_WALL ? 2 : 1))
                continue;
            float d = Len(o.at - pos);
            if (d < best && Len(o.at - lp) < ZF_OBJ_RANGE)
                best = d, pick = &o;
        }
        if (pick)
        {
            b.box = pick->e;
            b.kind = pick->kind;
            b.boxAt = pick->at;
            b.until = now + best / ZF_BOX_SPEED + ZF_BOX_MARGIN + (pick->kind == ZF_WALL ? 10.0f : 0.0f);
            static int told = 0;
            if (told++ < 60)
                Log("Zombie Files: bot %d (gun %d) goes for the %s (%s) at (%.0f %.0f %.0f), %.0f u away", st.slot,
                    gun ? 1 : 0, pick->kind == ZF_WALL ? "red wall" : "blue button", pick->cls.c_str(), b.boxAt.x,
                    b.boxAt.y, b.boxAt.z, best);
        }
    }
    if (!b.box)
        return false;
    goal = b.boxAt;
    arrive = b.kind == ZF_BOX ? 24.0f : 40.0f;
    if (b.kind == ZF_WALL && gun && Len(b.boxAt - pos) < ZF_SHOOT_RANGE && CanSee(bot, Eye(bot), b.box))
        wantMove = false; // in range with a gun: it shoots from here (ZfUse)
    else
        wantMove = true;
    return true;
}

static void ZfAimAt(void* bot, V3 at, float* aim)
{
    V3 d = at - Eye(bot);
    float flat = sqrtf(d.x * d.x + d.y * d.y);
    aim[1] = atan2f(d.y, d.x) * RAD;
    aim[0] = -atan2f(d.z, flat) * RAD;
}

// after Drive: at its box or button the bot looks at it and presses E (now and then, a press is one press); at a red
// wall it shoots or hits it; against a closed blue door it opens it
static bool ZfUse(void* bot, float* aim, float& fwd, float& side, unsigned short& buttons)
{
    if (!ZfActive())
        return false;
    auto it = g_zfBots.find(bot);
    if (it == g_zfBots.end() || it->second.fight)
        return false;
    ZFilesBot& b = it->second;
    float now = Now();
    V3 pos = Origin(bot);
    if (b.box && b.kind == ZF_WALL)
    {
        ZfObj* o = ZfObjOf(b.box);
        if (!o || !ZfObjOpen(*o))
            return false;
        bool gun = ZfHasGun(bot);
        float d = ZfBoxDist(pos, b.box);
        if (gun ? (d > ZF_SHOOT_RANGE || !CanSee(bot, Eye(bot), b.box)) : d > ZF_USE_RANGE)
            return false;
        ZfAimAt(bot, Center(b.box), aim);
        b.fire = !b.fire;
        if (b.fire)
            buttons |= IN_ATTACK;
        else
            buttons &= ~IN_ATTACK;
        buttons &= ~ZF_IN_USE;
        fwd = gun ? 0.0f : 40.0f;
        side = 0;
        return true;
    }
    if (b.box && (b.kind == ZF_BOX ? ZfBoxThere(b.box) : true))
    {
        V3 at = b.kind == ZF_BOX ? b.boxAt : Center(b.box);
        float d = b.kind == ZF_BOX ? Len(pos - at) : ZfBoxDist(Eye(bot), b.box);
        if (d <= (b.kind == ZF_BOX ? ZF_USE_RANGE : ZF_PRESS_RANGE))
        {
            ZfAimAt(bot, at, aim);
            if (now >= b.nextUse)
            {
                buttons |= ZF_IN_USE;
                b.nextUse = now + 0.4f;
            }
            else
                buttons &= ~ZF_IN_USE;
            fwd = b.kind == ZF_BOX ? 60.0f : 0.0f; // (pressed against a box: one under the bot's feet is in reach too)
            side = 0;
            return true;
        }
    }
    // against a closed blue door, hardly moving: E at it
    float speed = Len2D(Vec((float*)(Vars(bot) + EV_VELOCITY)));
    if (speed > 40.0f || now < b.doorUse)
        return false;
    for (auto& o : g_zfObjs)
    {
        if (o.kind != ZF_DOOR || ZfBoxDist(pos, o.e) > ZF_DOOR_RANGE || !ZfObjOpen(o))
            continue;
        ZfAimAt(bot, Center(o.e), aim);
        buttons |= ZF_IN_USE;
        b.doorUse = now + 1.0f;
        static int told = 0;
        if (told++ < 30)
            Log("Zombie Files: a bot opens the blue door at (%.0f %.0f %.0f)", o.at.x, o.at.y, o.at.z);
        return true;
    }
    return false;
}
