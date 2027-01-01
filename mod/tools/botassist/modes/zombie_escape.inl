// botassist: Zombie Escape (mode 20). Included by botassist.cpp at this point (one translation unit: it uses the shared
// helpers defined before it, Zombie Conquest's ZConSafeYaw among them). Only runs in its own mode: ZeMove isn't called unless
// GameMode() == MODE_ZE.
//
// The mode (cso.fandom.com/wiki/Zombie_Escape and the maps' entities): one player becomes the origin zombie, the humans run
// from the start along a scripted route to an escape vehicle, holding at defence points while a countdown opens the way
// (ze_counter, "#CSO_ZE_DEFENSE<n>"), pressing buttons (func_button / ze_button) and breaking barriers (ze_breakable). Humans
// win when they reach the exit (ze_exit) and the vehicle leaves; zombies win by infecting everyone or reaching it first.
// The route is measured by 20 boxes, ze_status "id" 1..20, in order: the game's progress bar ("spaces" on the wiki).
// Venice has no ze_status: three escape points (ze_exit, ze_hotspot, ze_button for the radio).
//
// The maps' own .nav files are all the same placeholder (another map's mesh), so the game's bots had no way around. The
// meshes come from tools/botassist/gen_nav.py (the map's clip hulls, doors and breakables open) and live in
// Bin\botassist_nav, where nav_tools.inl's HookedLoadFile serves them to the game and to botassist.
//
// What botassist does (the stock AI keeps aiming and shooting at zombies; ZeMove replaces the movement, like Zombie War):
//   - Humans go from route box to route box (the next one after the highest they reached), then into the exit. A button near
//     the box they are on or the next one, still where the map put it (not pressed), is pressed by one bot. A barrier in the
//     way is shot (when no zombie is in sight). Pushing on a closed door, they turn round and hold: a defence countdown opens
//     it. With no way on the mesh to the next box (a lift, a train, a jump the mesh lacks), they follow the human furthest
//     along the route, and failing that walk as close as the mesh goes.
//   - A wall or door in the way that a breakable somewhere else opens (the map fires it: Hitchhiking's start wall goes when
//     the pipe above it is shot, through a multi_manager): they shoot that breakable, backing off until they see it.
//   - A low passage (no room to stand ahead, room crouching): they crouch. A ledge to jump onto is walked at straight (no
//     steering round what the body bumps), and a barrier low enough to clear (a rail, a fence: up to 46 u above the feet)
//     is jumped over instead of shot.
//   - A button counts as pressed when it moved, turned, went away (Hitchhiking's gate button drops 288 u, out of reach of
//     the look-up), or a bot used it for 2 s (one that doesn't move: "don't move" buttons, valves whose bounds don't change
//     as they turn). Before that, every bot near the gate went on trying to reach it, under the walkway, jumping.
//   - A bot that gets no closer to its button in 20 s gives it up; nobody tries that one for 60 s (the steam valves under
//     Hitchhiking's floor held two bots for minutes).
//   - A new round (a human back in the first box with a later one reached): everyone's progress and the buttons start over.
//   - Zombie modes' backing off and regrouping (zombie_humans.inl) don't run here: the way out is forward.
//   - A barrier is shot even with zombies in sight when none is close (ZE_BARRIER_SAFE) or the bot has been held at it a
//     while: Hitchhiking's rail on the truck (1500 HP) was never shot because some zombie was always in sight.
//   - Progress counts box by box: the next box or the one after (a route passing the corner of a later box, Hitchhiking's
//     box 6 beside the way from 2 to 3, made the leader "on box 6" at box 3).
//   - Only what stands in the body's way is a barrier: a breakable under the feet (the planks over Hitchhiking's pool) is
//     floor, never shot. In water a bot swims up and climbs out (jump held). Jumps and crouches cost more on the way
//     (ZeRouteCost): flat ground round a car beats climbing over it.
//   - Zombies chase a human they see or hear, else go where the humans are furthest along.
//   - Defences and running (ideas from E-BOT, github.com/EfeDursun125/CS-EBOT by EfeDursun125, MPL-2.0: its human camp
//     points held in groups and its escape paths scored by the danger; written anew here for our meshes, no code of it):
//     * A human held at a closed door starts a defence: the humans within ZE_DEF_JOIN spread over spots on this side of
//       the door, in the open between them and it, 80 u apart, facing the way the zombies come (away from the door). The
//       careful take the spots nearest the door, the bold the furthest out. It ends when the door moves or goes (opened),
//       or after 100 s.
//     * The humans' ways cost more near a zombie (ZE_DANGER, the nearer the more), so with a way round they take it.
//     * A zombie close and in the way (or right on them): they run for 0.7 s the way that scores best, far from the
//       zombies, towards the other humans, a little forward; never off a drop or into a wall.
// The map's boxes come from its .bsp (the entity lump and the model bounds), read through the engine's file system.
static const int MODE_ZE = 20;

// how far a bot may drop where a floor went (gone_floors.inl): Zombie Escape's humans have 1000 health, a fall of 1200 u
// costs them about 180 (Skyline's broken bridge: 513 u, 83). Other modes: HURT_DROP_MAX.
static float GoneDropMax() { return GameMode() == MODE_ZE ? 1200.0f : HURT_DROP_MAX; }
static const float ZE_HEAR = 600.0f, ZE_BUTTON_NEAR = 700.0f, ZE_BUTTON_ZONE_PAD = 350.0f, ZE_BREAK_AHEAD = 140.0f;
static const float ZE_ZOMBIE_SEEN = 1500.0f, ZE_TRIGGER_NEAR = 260.0f, ZE_TRIGGER_BACK = 520.0f, ZE_BARRIER_SAFE = 600.0f;

struct ZeBox
{
    V3 lo, hi;
    V3 spot;          // a point of the nav mesh inside it
    bool hasSpot = false;
};
// a breakable that opens the way when it breaks: what it fires (through multi_managers and relays) turns off walls or
// opens doors, the blockers
struct ZeBlock
{
    V3 lo, hi;
    std::string cls;
};
struct ZeButton
{
    V3 lo, hi;        // where the map puts it
    std::string cls;
    void* claimedBy = nullptr;
    float claimUntil = 0;
    bool pressed = false;
    bool seen = false;    // its entity's bounds at the start (an engine's bounds differ a little from the .bsp's)
    V3 ang{};             // and its angles (a valve turns in place)
    float usedSince = 0;  // a bot first used it (0: nobody yet); 2 s of use: pressed
    float skipUntil = 0;  // given up (no way closer): nobody goes for it until then
    float leftFrom = 0;   // and how close that one had got
    int box = 0;          // the route's box its players stood in (0: none near; ZeOrderPresses)
    int ent = -1;         // its place in the map's list of entities (ZeLoad)
    std::vector<ZeBlock> shuts; // walls it turns on: it shuts the way behind (ze_shut_behind.inl)
    bool optional = false;      // and it does nothing else: nobody needs it to go on
    float waitFrom = 0;   // somebody waits at it for those still to pass, since when
    V3 beyond{};          // and where those have to get to
    bool waitTold = false;
    // pressed by recorded players (ZeLearnPresses): from where (their origin), looking how, in how many rounds, which
    // in the round's order of presses
    bool learned = false;
    V3 from{};
    float fromYaw = 0, fromPitch = 0;
    int rounds = 0, order = -1;
};
// a breakable that takes a ladder with it (Hitchhiking's gate): shot "because it was in the way" of the one who was about to climb it,
// and with a strong weapon it was gone at once: nobody else could go up, and its button is the only way on
struct ZeLadderBars
{
    V3 lo, hi, ladder; // ladder: its lowest corner
};
struct ZeTrigger
{
    V3 lo, hi;
    std::vector<ZeBlock> blocks;
    float retryAt = 0;    // not there (broken this round): look again later (a new round brings it back)
    bool told = false;
};
struct ZeBot
{
    int leapFlag = 0; // ze_leap_turn.inl
    float leapDist = 0, leapSeen = 0, leapSince = 0, leapOut = 0;
    int zone = 0;     // the highest route box reached in this life
    float lastMoveAt = -100;
    V3 lastMovePos{};
    int task = 0;     // 0 route, 1 button, 2 barrier, 3 hold at a door, 4 follow, 5 exit
    int stuck = 0;
    float stuckAt = 0, holdUntil = 0, jumpAt = -100, dodgeUntil = 0, dodgeYaw = 0, nextLog = 0;
    V3 holdAt{};          // where it came to the door it holds, and the way to it (phase 6: careful ones hang back)
    float holdYaw = 0;
    float barrierSince = 0;   // held at a barrier since (0: not at one)
    const void* toldButton = nullptr;
    const void* toldPress = nullptr;
    const void *runFor = nullptr, *runTold = nullptr; // the button whose wall is about to fall (ZeRunThrough), looked at till
    float runLook = 0;
    bool runs = false;
    std::map<const void*, std::pair<float, int>> noWay; // buttons behind something shut: until when, how many times in a row
    float wayAt = 0; // when its way to the button is looked at
    const void* buttonFor = nullptr; // the button it goes for: the closest it got and when
    float buttonBest = 1e9f, buttonBestAt = 0;
    float buttonWay = 1e9f; // and the least that was left of its way there
    float yaw = 0;
    bool yawSet = false;
    int passSide = 1;
    float fleeUntil = 0, fleeYaw = 0, fleeCheck = 0;
    bool toldFlee = false;
    // the knife to run (ZeKnifeRun)
    float calmSince = 0, knifeAt = 0, knifedAt = -100;
    bool knifeOurs = false;
    int knifeUndone = 0, gunTries = 0;
    // what it sees, kept ZE_SIGHT_KEEP: humans asked "a zombie in sight?" up to 3 times a move and zombies looked for
    // their prey every move, a sight line for each player in range each time (up to 200 ms a second with a full room,
    // frame drops on slower PCs; reports 2026-11-27)
    float sightAt = -100, preyAt = -100;
    float closeAt = -100, closeFor = 0; // ZeZombieClose's last answer, and the range it was for
    bool close = false;
    bool sight = false;
    void* prey = nullptr;
};
static const float ZE_SIGHT_KEEP = 0.25f, ZE_BUTTONS_BACK = 5.0f, ZE_BEHIND_THICK = 4.0f, ZE_HARD_JUMP = 300.0f, ZE_RIDE_COVER = 1600.0f;
static std::map<void*, ZeBot> g_zeBots;
static std::map<void*, int> g_zeZone; // every player's highest route box in this life
static struct
{
    int level = -1;
    std::string map;
    bool loaded = false;
    std::vector<ZeBox> zones, exits;
    std::vector<V3> counters;
    std::vector<ZeButton> buttons;
    int learnedButtons = 0;  // of them pressed by recorded players (on a map with some, only those are pressed)
    std::vector<ZeTrigger> triggers;
    std::vector<ZeLadderBars> ladderBars;
    int leadZone = 0;
    int furthest = 0; // the furthest box a human reached this round
    V3 leadPos{};
    void* leader = nullptr;
    float nextUpdate = 0, nextLog = 0;
    float buttonsFrom = 0; // not looked at before (a new round's map isn't back yet)
    int humans = 0, zombies = 0;
} g_ze;

// a defence (see the header): one at a time, the spots claimed by one bot each (2 s, renewed while it keeps it)
struct ZeDefSpot
{
    V3 pos;
    void* by = nullptr;
    float until = 0;
};
static struct
{
    bool on = false;
    V3 at{};            // where the first bot came to the door
    float yaw = 0;      // the way through the door
    void* door = nullptr;
    V3 doorLo{}, doorMid{}; // the door's place when it began: moved or gone, the door is open
    float since = 0, nextCheck = 0;
    std::vector<ZeDefSpot> spots;
    std::vector<void*> given; // this round's doors nobody opened in ZE_DEF_MAX: no guard at them again
} g_zeDef;
static const float ZE_DEF_JOIN = 900.0f, ZE_DEF_RING = 380.0f, ZE_DEF_GAP = 80.0f, ZE_DEF_MAX = 100.0f;
static const float ZE_DANGER = 450.0f;
static std::vector<float> g_zeCostHuman; // ZeRouteCost plus the zombies' pressure, every half second (ZeUpdate)
static std::vector<float> g_zeCostZombie; // ZeRouteCost
#include "ze_shut_doors.inl" // the doors that are shut now cost more
static void ZeDefEnd(const char* why)
{
    if (g_zeDef.on)
        Log("ZE: the defence at (%.0f %.0f %.0f) ends after %.0f s: %s", g_zeDef.at.x, g_zeDef.at.y, g_zeDef.at.z,
            Now() - g_zeDef.since, why);
    g_zeDef.on = false;
    g_zeDef.door = nullptr;
    g_zeDef.spots.clear();
}
static const std::vector<float>* ZeRouteCost();
static void ZePoolReset(); // ze_pool_way.inl

// ---- the map's boxes, from its .bsp
static std::vector<std::map<std::string, std::string>> ZeEntities(const char* text, int len)
{
    std::vector<std::map<std::string, std::string>> out;
    std::map<std::string, std::string> cur;
    bool in = false;
    int i = 0;
    auto quoted = [&](std::string& s) {
        s.clear();
        while (i < len && text[i] != '"')
            i++;
        if (i >= len)
            return false;
        i++;
        while (i < len && text[i] != '"')
            s += text[i++];
        i++;
        return true;
    };
    while (i < len)
    {
        char c = text[i];
        if (c == '{')
        {
            in = true;
            cur.clear();
            i++;
        }
        else if (c == '}')
        {
            if (in)
                out.push_back(cur);
            in = false;
            i++;
        }
        else if (c == '"' && in)
        {
            std::string k, v;
            if (!quoted(k) || !quoted(v))
                break;
            cur[k] = v;
        }
        else
            i++;
    }
    return out;
}

static V3 ZeParseV3(const std::string& s)
{
    V3 v{ 0, 0, 0 };
    sscanf(s.c_str(), "%f %f %f", &v.x, &v.y, &v.z);
    return v;
}

// a nav point inside the box: the area nearest its middle (the box's floor, not its centre, which may be in the air)
static bool ZeSpotIn(const V3& lo, const V3& hi, V3& out)
{
    V3 mid = (lo + hi) * 0.5f;
    float best = 1e30f;
    bool found = false;
    for (size_t i = 0; i < g_nav.areas.size(); i++)
    {
        const NavArea& a = g_nav.areas[i];
        V3 c = a.center;
        float x = c.x < lo.x ? lo.x : c.x > hi.x ? hi.x : c.x, y = c.y < lo.y ? lo.y : c.y > hi.y ? hi.y : c.y;
        if (a.hi[0] < lo.x || a.lo[0] > hi.x || a.hi[1] < lo.y || a.lo[1] > hi.y || c.z < lo.z - 48.0f || c.z > hi.z ||
            NavAreaHurts((int)i))
            continue;
        V3 p{ x, y, AreaZ(a, x, y) };
        float d = Len2D(p - mid);
        if (d < best)
        {
            best = d;
            out = p;
            found = true;
        }
    }
    return found;
}

// The players' buttons (2026-12-14, from the play data: the user played ze_skyline 5 rounds, "there are buttons to press
// for things that need waiting, and I always press the same ones, so they can be found"; with the shared recordings
// the same 7 buttons came up in 10 to 12 of 12 rounds, always in the same order). Bin\botassist_nav\<map>.spots has a
// "press x y z yaw pitch rounds seconds" line for each place recorded humans pressed the use key, in the order of the
// round (tools/botassist/gen_trails.py). Each is matched to the map's button the player's view ray ran into (or the
// nearest within ZE_PRESS_REACH of the eyes). Those buttons are pressed from where the player stood, the next one in
// the players' order is gone for wherever the route is, and a button no player pressed is left alone (a map with none
// keeps the old way: buttons by the route boxes).
// The raised things the room's bots got stuck on in the recordings while the players walked past (2026-12-14,
// Sandallama's ze_hitchhiking hour: 15 bots stood 2 hours in all on a police car's bonnet at (1282 1072), 28 u up, the
// road around it free): "avoid x y feet radius seconds bots" lines of the .spots (gen_trails.py). The mesh's areas on it
// (within the radius, their floor from 12 u under the feet to 48 u over them: not the road beside it) get no way into
// them (GoneArea), so the paths go round. A bot's own goal in one is still reached (FindPath's goal is never skipped).
static void ZeLoadAvoid()
{
    g_areaAvoid.assign(g_nav.areas.size(), 0);
    g_areaAvoidLevel = g_nav.level;
    std::string path = NavToolsDir() + g_nav.map + ".spots";
    FILE* f = fopen(path.c_str(), "r");
    if (!f)
        return;
    char line[160];
    int places = 0, areas = 0;
    while (fgets(line, sizeof(line), f))
    {
        V3 at;
        float r, secs;
        int bots;
        if (sscanf(line, "avoid %f %f %f %f %f %d", &at.x, &at.y, &at.z, &r, &secs, &bots) != 6)
            continue;
        places++;
        AreasNear(at, r, [&](int i) {
            if (i < 0 || i >= (int)g_areaAvoid.size() || g_areaAvoid[i])
                return;
            const NavArea& a = g_nav.areas[i];
            float px = at.x < a.lo[0] ? a.lo[0] : at.x > a.hi[0] ? a.hi[0] : at.x;
            float py = at.y < a.lo[1] ? a.lo[1] : at.y > a.hi[1] ? a.hi[1] : at.y;
            if (Len2D(V3{ px - at.x, py - at.y, 0 }) > r)
                return;
            float z = AreaZ(a, px, py);
            if (z < at.z - 12.0f || z > at.z + 48.0f)
                return;
            g_areaAvoid[i] = 1;
            areas++;
        });
    }
    fclose(f);
    if (places)
        Log("ZE: %s: %d places the recorded bots got stuck on: %d mesh areas on them kept out of the paths", g_nav.map.c_str(),
            places, areas);
}

static const float ZE_PRESS_REACH = 80.0f, ZE_PRESS_FROM = 28.0f, ZE_PRESS_NEXT = 2500.0f;
static float ZeBoxDist(V3 p, V3 lo, V3 hi);

// something the use key works on. ze_bloodcastle's snowfall is one func_conveyor as big as the map: every place was
// "inside" it, so 11 of the 15 places where players pressed a button counted as its own, and the bots neither knew those
// buttons nor their order (#361)
static bool ZeUsable(void* e, const char* c)
{
    if (!strcmp(c, "func_door") || !strcmp(c, "func_door_rotating"))
        return (F<int>(Vars(e), DOOR_SPAWNFLAGS) & DOOR_USE_ONLY) != 0;
    return !strcmp(c, "func_button") || !strcmp(c, "func_rot_button") || !strncmp(c, "momentary_", 10) || !strcmp(c, "ze_button");
}

#include "ze_press_order.inl" // the list's beginning that belongs at its end
static void ZeLearnPresses()
{
    g_ze.learnedButtons = 0;
    std::string path = NavToolsDir() + g_nav.map + ".spots";
    FILE* f = fopen(path.c_str(), "r");
    if (!f)
        return;
    char line[160];
    int lines = 0, matched = 0, order = 0;
    while (fgets(line, sizeof(line), f))
    {
        V3 o;
        float yaw, pitch, secs;
        int rounds;
        if (sscanf(line, "press %f %f %f %f %f %d %f", &o.x, &o.y, &o.z, &yaw, &pitch, &rounds, &secs) != 7)
            continue;
        lines++;
        V3 eye = o + V3{ 0, 0, 17.0f };
        V3 dir{ cosf(yaw / RAD) * cosf(pitch / RAD), sinf(yaw / RAD) * cosf(pitch / RAD), -sinf(pitch / RAD) };
        ZeButton* best = nullptr;
        float bestD = 1e9f;
        for (auto& b : g_ze.buttons)
        {
            // along the view ray first (a little off it counts), else the nearest to the eyes
            float d = 1e9f;
            for (float t = 0; t <= ZE_PRESS_REACH; t += 4.0f)
                d = (std::min)(d, ZeBoxDist(eye + dir * t, b.lo, b.hi));
            d = d < 16.0f ? d : 16.0f + ZeBoxDist(eye, b.lo, b.hi);
            if (d < bestD)
                bestD = d, best = &b;
        }
        if (!best || bestD > 16.0f)
        {
            // none on the view ray: whatever else is used there (a door opened with the use key, a lever), the entity
            // with a box the ray runs into
            void* hit = nullptr;
            float hitT = 1e9f;
            ForEntitiesNear(eye, ZE_PRESS_REACH + 64.0f, [&](void* e) {
                const char* c = ClassName(e);
                if (!c || !ZeUsable(e, c))
                    return;
                V3 lo = Vec((float*)(Vars(e) + EV_ABSMIN)), hi = Vec((float*)(Vars(e) + EV_ABSMAX));
                for (float t = 0; t <= ZE_PRESS_REACH; t += 4.0f)
                    if (ZeBoxDist(eye + dir * t, lo, hi) < 4.0f)
                    {
                        if (t < hitT)
                            hitT = t, hit = e;
                        break;
                    }
            });
            if (hit)
            {
                ZeButton b;
                b.lo = Vec((float*)(Vars(hit) + EV_ABSMIN));
                b.hi = Vec((float*)(Vars(hit) + EV_ABSMAX));
                b.cls = ClassName(hit);
                g_ze.buttons.push_back(b);
                best = &g_ze.buttons.back();
                bestD = 0;
            }
            else if (best && bestD <= 16.0f + ZE_PRESS_REACH)
                ; // the nearest button to the eyes, off the ray
            else
            {
                Log("ZE: players pressed at (%.0f %.0f %.0f) in %d rounds: nothing to use there", o.x, o.y, o.z, rounds);
                continue;
            }
        }
        matched++;
        if (!best->learned)
        {
            g_ze.learnedButtons++;
            best->order = order++;
        }
        if (rounds > best->rounds)
        {
            best->from = o;
            best->fromYaw = yaw, best->fromPitch = pitch;
        }
        best->rounds += rounds;
        best->learned = true;
    }
    fclose(f);
    ZeOrderPresses();
    Log("ZE: %s: %d places where players pressed the use key, %d at a button: %d buttons the bots press, in the players' order",
        path.c_str(), lines, matched, g_ze.learnedButtons);
    for (auto& b : g_ze.buttons)
        if (b.learned)
        {
            V3 m = (b.lo + b.hi) * 0.5f;
            Log("ZE:   %d. the %s at (%.0f %.0f %.0f), pressed from (%.0f %.0f %.0f) in %d rounds", b.order + 1, b.cls.c_str(), m.x,
                m.y, m.z, b.from.x, b.from.y, b.from.z, b.rounds);
        }
}

static void ZeLoad()
{
    g_ze.level = g_nav.level;
    g_ze.map = g_nav.map;
    g_ze.loaded = false;
    g_ze.zones.clear();
    g_ze.exits.clear();
    g_ze.counters.clear();
    g_ze.buttons.clear();
    g_ze.triggers.clear();
    g_ze.ladderBars.clear();
    g_zeZone.clear();
    g_ze.furthest = 0;
    g_zeBots.clear();
    ZePoolReset();
    g_zeDef.on = false;
    g_zeDef.spots.clear();
    g_zeCostHuman.clear();
    std::string path = "maps/" + g_nav.map + ".bsp";
    int len = 0;
    unsigned char* d = g_LoadFile(path.c_str(), &len);
    if (!d || len < 4 + 15 * 8 || *(int*)d != 30)
    {
        Log("ZE: couldn't read %s for the escape route", path.c_str());
        if (d)
            g_FreeFile(d);
        return;
    }
    int* lumps = (int*)(d + 4);
    int entOff = lumps[0], entLen = lumps[1], modOff = lumps[28], modLen = lumps[29];
    if (entOff < 0 || entOff + entLen > len || modOff < 0 || modOff + modLen > len)
    {
        g_FreeFile(d);
        return;
    }
    auto ents = ZeEntities((const char*)d + entOff, entLen);
    int models = modLen / 64;
    auto box = [&](const std::map<std::string, std::string>& e, V3& lo, V3& hi) {
        auto m = e.find("model");
        if (m == e.end() || m->second.size() < 2 || m->second[0] != '*')
            return false;
        int idx = atoi(m->second.c_str() + 1);
        if (idx <= 0 || idx >= models)
            return false;
        float* f = (float*)(d + modOff + idx * 64);
        V3 org{ 0, 0, 0 };
        auto o = e.find("origin");
        if (o != e.end())
            org = ZeParseV3(o->second);
        lo = V3{ f[0], f[1], f[2] } + org;
        hi = V3{ f[3], f[4], f[5] } + org;
        return true;
    };
    std::map<int, ZeBox> byId;
    for (auto& e : ents)
    {
        auto c = e.find("classname");
        if (c == e.end())
            continue;
        const std::string& cls = c->second;
        V3 lo, hi;
        if (cls == "ze_status" && box(e, lo, hi))
        {
            auto id = e.find("id");
            ZeBox b;
            b.lo = lo;
            b.hi = hi;
            byId[id != e.end() ? atoi(id->second.c_str()) : (int)byId.size() + 1] = b;
        }
        else if ((cls == "ze_exit" || cls == "ze_hotspot") && box(e, lo, hi))
        {
            ZeBox b;
            b.lo = lo;
            b.hi = hi;
            g_ze.exits.push_back(b);
        }
        else if ((cls == "func_button" || cls == "func_rot_button" || cls == "ze_button") && box(e, lo, hi))
        {
            ZeButton b;
            b.lo = lo;
            b.hi = hi;
            b.cls = cls;
            b.ent = (int)(&e - &ents[0]);
            g_ze.buttons.push_back(b);
        }
        else if (cls == "ze_counter")
        {
            auto o = e.find("origin");
            if (o != e.end())
                g_ze.counters.push_back(ZeParseV3(o->second));
        }
    }
    // the breakables that open the way: follow what they fire to the walls and doors it turns off or opens
    std::map<std::string, std::vector<size_t>> named;
    for (size_t i = 0; i < ents.size(); i++)
    {
        auto t = ents[i].find("targetname");
        if (t != ents[i].end())
            named[t->second].push_back(i);
    }
    static const char* notTargets[] = { "classname", "targetname", "origin", "spawnflags", "wait", "angles", "angle", "delay",
                                        "master", "target", "killtarget" };
    typedef std::map<std::string, std::string> Keys;
    auto chain = [&](const Keys& e, const std::function<void(const Keys&, const std::string&)>& each) {
        std::vector<std::string> todo;
        std::set<std::string> done;
        auto fires = [&](const Keys& n) {
            for (const char* k : { "target", "killtarget" })
            {
                auto f = n.find(k);
                if (f != n.end() && !f->second.empty())
                    todo.push_back(f->second);
            }
        };
        fires(e);
        while (!todo.empty() && done.size() < 64)
        {
            std::string name = todo.back();
            todo.pop_back();
            if (!done.insert(name).second)
                continue;
            for (size_t idx : named[name])
            {
                auto& n = ents[idx];
                const std::string& cls = n.count("classname") ? n.at("classname") : std::string();
                each(n, cls);
                if (cls == "multi_manager")
                {
                    for (auto& kv : n)
                    {
                        bool skip = false;
                        for (const char* k : notTargets)
                            skip = skip || kv.first == k;
                        if (!skip)
                            todo.push_back(kv.first.substr(0, kv.first.find('#'))); // "name#2": the same target again
                    }
                }
                else
                    fires(n);
            }
        }
    };
    for (auto& e : ents)
    {
        auto c = e.find("classname");
        if (c == e.end() || (c->second != "ze_breakable" && c->second != "func_breakable"))
            continue;
        auto sf = e.find("spawnflags");
        if (sf != e.end() && (atoi(sf->second.c_str()) & 1))
            continue; // "only trigger": it can't be shot
        ZeTrigger trig;
        if (!box(e, trig.lo, trig.hi))
            continue;
        chain(e, [&](const Keys& n, const std::string& cls) {
            V3 lo, hi;
            if ((cls == "func_wall_toggle" || cls == "func_door" || cls == "func_door_rotating" || cls == "func_wall") &&
                box(n, lo, hi))
                trig.blocks.push_back({ lo, hi, cls });
            if (cls == "func_ladder" && box(n, lo, hi))
                g_ze.ladderBars.push_back({ trig.lo, trig.hi, lo });
        });
        if (!trig.blocks.empty())
            g_ze.triggers.push_back(trig);
    }
    // the buttons that shut the way behind: a wall that isn't there till they're pressed (not the arrows, a unit thick)
    for (auto& b : g_ze.buttons)
        chain(ents[b.ent], [&](const Keys& n, const std::string& cls) {
            auto sf = n.find("spawnflags");
            V3 lo, hi;
            if (cls == "func_wall_toggle" && sf != n.end() && (atoi(sf->second.c_str()) & 1) && box(n, lo, hi) &&
                hi.x - lo.x > ZE_BEHIND_THICK && hi.y - lo.y > ZE_BEHIND_THICK)
                b.shuts.push_back({ lo, hi, cls });
        });
    for (auto& b : g_ze.buttons)
    {
        b.optional = !b.shuts.empty();
        if (b.optional)
            chain(ents[b.ent], [&](const Keys& n, const std::string& cls) { // (a rock that comes down where it shuts opens nothing)
                V3 lo, hi;
                auto sf = n.find("spawnflags");
                if (cls == "ze_counter" || cls == "func_train" || cls == "func_tracktrain" ||
                    (cls == "func_wall_toggle" && (sf == n.end() || !(atoi(sf->second.c_str()) & 1))))
                    b.optional = false;
                else if (cls == "func_door" || cls == "func_door_rotating")
                {
                    bool there = false;
                    if (box(n, lo, hi))
                        for (auto& s : b.shuts)
                            there = there || (lo.x > s.lo.x - 24.0f && hi.x < s.hi.x + 24.0f && lo.y > s.lo.y - 24.0f && hi.y < s.hi.y + 24.0f);
                    b.optional = b.optional && there;
                }
            });
    }
    g_FreeFile(d);
    for (auto& kv : byId)
        g_ze.zones.push_back(kv.second);
    int spots = 0;
    for (auto& z : g_ze.zones)
        spots += (z.hasSpot = ZeSpotIn(z.lo, z.hi, z.spot)) ? 1 : 0;
    for (auto& x : g_ze.exits)
        spots += (x.hasSpot = ZeSpotIn(x.lo, x.hi, x.spot)) ? 1 : 0;
    ZeLearnPresses();
    ZeLoadAvoid();
    g_ze.loaded = true;
    Log("ZE: %s: %d route boxes, %d exits, %d buttons, %d breakables that open the way, %d defence counters; %d of them on "
        "the navigation mesh (%d areas)", g_nav.map.c_str(), (int)g_ze.zones.size(), (int)g_ze.exits.size(),
        (int)g_ze.buttons.size(), (int)g_ze.triggers.size(), (int)g_ze.counters.size(), spots, (int)g_nav.areas.size());
}

static bool ZeInBox(V3 p, const ZeBox& b, float pad)
{
    return p.x >= b.lo.x - pad && p.x <= b.hi.x + pad && p.y >= b.lo.y - pad && p.y <= b.hi.y + pad && p.z >= b.lo.z - 40.0f &&
           p.z <= b.hi.z + pad;
}

static float ZeBoxDist(V3 p, V3 lo, V3 hi)
{
    float dx = p.x < lo.x ? lo.x - p.x : p.x > hi.x ? p.x - hi.x : 0;
    float dy = p.y < lo.y ? lo.y - p.y : p.y > hi.y ? p.y - hi.y : 0;
    float dz = p.z < lo.z ? lo.z - p.z : p.z > hi.z ? p.z - hi.z : 0;
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

static bool ZeIsZombie(void* e)
{
    unsigned char* q = (unsigned char*)PrivateOf(e);
    return q && Readable(q, 0x2170) && q[0x2166];
}

// every player's progress, the leading human, the buttons' state: twice a second
// The box of the route one who has just appeared is at. A life began at box 0 and gets on from box to box, at most two at a time: one who died
// and came back further on (Hitchhiking's train gives a new life every few seconds) stayed at 0 and went for the map's first box, which
// can't be reached from there: off the wagon's side and under the train, over and over, for minutes, and nobody at the last buttons.
static int ZeZoneAt(V3 p)
{
    int in = 0;
    const int most = (std::min)(g_ze.furthest, (int)g_ze.zones.size());
    for (int i = 0; i < most; i++)
        if (ZeInBox(p, g_ze.zones[i], 8.0f))
            in = i + 1;
    if (in)
        return in;
    // in none: the one with the shortest way there is its next
    std::vector<std::pair<float, int>> byAir;
    for (int i = 0; i < most; i++)
        if (g_ze.zones[i].hasSpot)
            byAir.push_back({ Len(g_ze.zones[i].spot - p), i });
    std::sort(byAir.begin(), byAir.end());
    float best = 1e30f;
    std::vector<V3> way;
    for (size_t k = 0; k < byAir.size() && k < 5 && byAir[k].first < best; k++)
    {
        way.clear();
        if (!FindPath(p, g_ze.zones[byAir[k].second].spot, way))
            continue;
        float length = 0;
        V3 at = p;
        for (V3& w : way)
            length += Len(w - at), at = w;
        if (length < best)
            best = length, in = byAir[k].second;
    }
    return in;
}

static void ZeUpdate()
{
    if (g_ze.level != g_nav.level || g_ze.map != g_nav.map)
        ZeLoad();
    float now = Now();
    if (now < g_ze.nextUpdate && now > g_ze.nextUpdate - 5.0f)
        return;
    g_ze.nextUpdate = now + 0.5f;
    g_ze.leadZone = 0;
    g_ze.leader = nullptr;
    g_ze.humans = g_ze.zombies = 0;
    // a new round: the players are back at the start (in the first box) with a later box reached; everyone starts over,
    // and the buttons are back where the map puts them
    bool restart = false;
    if (!g_ze.zones.empty())
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            if (!restart && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && Alive(e) && g_zeZone.count(e) && g_zeZone[e] > 2 &&
                ZeInBox(Origin(e), g_ze.zones[0], 0.0f))
                restart = true;
        });
    if (restart)
    {
        g_zeZone.clear();
        g_ze.furthest = 0;
        g_zeBots.clear();
        ZePoolReset();
        ZeDefEnd("a new round");
        g_zeDef.given.clear();
        for (auto& b : g_ze.buttons)
            b.pressed = b.waitTold = false, b.claimedBy = nullptr, b.usedSince = b.skipUntil = b.waitFrom = 0;
        // (the players are put back a second before the map is: looked at in between, a button pressed in the round before had
        // its pressed place taken for its own, and "was pressed" when it went back. Nobody went for it all round)
        g_ze.buttonsFrom = now + ZE_BUTTONS_BACK;
        for (auto& t : g_ze.triggers)
            t.retryAt = 0;
        Log("ZE: a new round: the route starts over");
    }
    static std::vector<V3> zombieAt;
    zombieAt.clear();
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
            return;
        if (!Alive(e))
        {
            g_zeZone.erase(e);
            return;
        }
        bool zombie = ZeIsZombie(e);
        (zombie ? g_ze.zombies : g_ze.humans)++;
        V3 p = Origin(e);
        if (zombie)
            zombieAt.push_back(p);
        const bool appeared = !g_zeZone.count(e);
        int& z = g_zeZone[e];
        if (appeared && !zombie && g_ze.furthest > 2 && (z = ZeZoneAt(p)))
        {
            static int reports = 0;
            if (reports++ < 40)
                Log("ZE: '%s' appears at (%.0f %.0f %.0f): on from box %d (the furthest: %d)", String(F<int>(Vars(e), EV_NETNAME)), p.x, p.y, p.z, z, g_ze.furthest);
        }
        for (size_t i = 0; i < g_ze.zones.size(); i++)
            if ((int)i + 1 > z && (int)i + 1 <= z + 2 && ZeInBox(p, g_ze.zones[i], 8.0f))
                z = (int)i + 1;
        if (!zombie && (z > g_ze.leadZone || !g_ze.leader))
        {
            g_ze.leadZone = z;
            g_ze.leadPos = p;
            g_ze.leader = e;
        }
    });
    g_ze.furthest = (std::max)(g_ze.furthest, g_ze.leadZone);
    // the zombies' pressure on the humans' ways: an area near one costs more, the nearer the more
    g_zeCostHuman = *ZeRouteCost();
    ZeShutDoors();
    g_zeCostZombie = g_zeCostHuman;
    for (size_t i = 0; i < g_zeCostHuman.size(); i++)
        for (auto& zp : zombieAt)
        {
            float d = Len(g_nav.areas[i].center - zp);
            if (d < ZE_DANGER)
                g_zeCostHuman[i] += (ZE_DANGER - d) * 2.0f;
        }
    // the defence's door: moved or gone, it's open
    if (g_zeDef.on && now >= g_zeDef.nextCheck)
    {
        g_zeDef.nextCheck = now + 0.5f;
        bool there = false;
        ForEntitiesNear(g_zeDef.doorMid, 96.0f, [&](void* e) {
            if (e == g_zeDef.door)
                there = true;
        });
        if (!there)
            ZeDefEnd("the door is open (gone)");
        else if (!F<int>(Vars(g_zeDef.door), EV_SOLID) || Len(Vec((float*)(Vars(g_zeDef.door) + EV_ABSMIN)) - g_zeDef.doorLo) > 3.0f)
            ZeDefEnd("the door is open");
        else if (now - g_zeDef.since > ZE_DEF_MAX)
        {
            g_zeDef.given.push_back(g_zeDef.door);
            ZeDefEnd("too long");
        }
        else if (!g_ze.humans)
            ZeDefEnd("no humans left");
    }
    // a button has moved off its place once pressed (they don't come back: "wait" -1), or its entity is gone
    const bool settled = now >= g_ze.buttonsFrom || g_ze.buttonsFrom > now + ZE_BUTTONS_BACK;
    for (auto& b : g_ze.buttons)
    {
        if (b.pressed || !settled)
            continue;
        V3 mid = (b.lo + b.hi) * 0.5f;
        void* ent = nullptr;
        ForEntitiesNear(mid, 48.0f, [&](void* e) {
            if (!ent && b.cls == ClassName(e))
                ent = e;
        });
        if (!ent)
        {
            if (b.seen)
            {
                b.pressed = true; // moved off its place, out of reach of the look-up (or removed)
                Log("ZE: the %s at (%.0f %.0f %.0f) was pressed (it moved away)", b.cls.c_str(), mid.x, mid.y, mid.z);
            }
            continue;
        }
        V3 lo = Vec((float*)(Vars(ent) + EV_ABSMIN)), hi = Vec((float*)(Vars(ent) + EV_ABSMAX));
        V3 ang = Vec((float*)(Vars(ent) + EV_ANGLES));
        if (!b.seen)
        {
            // its place as the engine has it (a rotating button's box is grown to its turning radius, every box by a unit)
            b.seen = true;
            b.lo = lo;
            b.hi = hi;
            b.ang = ang;
            continue;
        }
        if (Len(lo - b.lo) > 3.0f || Len(hi - b.hi) > 3.0f || Len(ang - b.ang) > 5.0f)
        {
            b.pressed = true;
            Log("ZE: the %s at (%.0f %.0f %.0f) was pressed", b.cls.c_str(), mid.x, mid.y, mid.z);
        }
        else if (b.usedSince > 0 && now - b.usedSince > 2.0f)
        {
            b.pressed = true; // used for a while and it doesn't move: done
            Log("ZE: the %s at (%.0f %.0f %.0f) was used for 2 s: taken as pressed", b.cls.c_str(), mid.x, mid.y, mid.z);
        }
    }
    if (now >= g_ze.nextLog)
    {
        g_ze.nextLog = now + 15.0f;
        static int reports = 0;
        if (reports++ < 80)
            Log("ZE: %d humans, %d zombies; the leading human is on route box %d of %d", g_ze.humans, g_ze.zombies,
                g_ze.leadZone, (int)g_ze.zones.size());
    }
}

// a barrier in the way: a breakable that can be damaged, where the body goes next (along the line to `toward`, the
// body's width either side, from a step above the feet to the head). One under the feet is floor: the planks of a bridge.
static bool ZeHoldsLadder(V3 lo, V3 hi)
{
    for (const ZeLadderBars& b : g_ze.ladderBars)
        if (Len(b.lo - lo) < 4.0f && Len(b.hi - hi) < 4.0f)
            for (const NavLadder& l : g_ladders)
                if (Len(l.lo - b.ladder) < 4.0f && LadderStands(l))
                    return true;
    return false;
}
// the map's things to break, looked for once a second: going through every entity of the map for each bot in each frame was a tenth of the mode's time
static const std::vector<void*>& ZeBreakables()
{
    static std::vector<void*> list;
    static float at = -100;
    static int level = -1;
    float now = Now();
    if (level != g_nav.level || now < at || now - at > 1.0f)
    {
        level = g_nav.level;
        at = now;
        list.clear();
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            const char* cls = ClassName(e);
            if (!strcmp(cls, "ze_breakable") || !strcmp(cls, "func_breakable"))
                list.push_back(e);
        });
    }
    return list;
}

static void* ZeBarrierAhead(void* bot, V3 me, V3 toward)
{
    V3 dir = toward - me;
    dir.z = 0;
    float l = Len2D(dir);
    if (l < 1.0f)
        return nullptr;
    dir = dir * (1.0f / l);
    float reach = l < ZE_BREAK_AHEAD ? l + 24.0f : ZE_BREAK_AHEAD;
    float feet = me.z - ((F<int>(Vars(bot), EV_FLAGS) & 0x4000 /* FL_DUCKING */) ? 18.0f : 36.0f);
    void* found = nullptr;
    float best = 1e9f;
    for (void* e : ZeBreakables())
    {
        unsigned char* v = Vars(e);
        if (F<float>(v, EV_HEALTH) <= 0 || F<float>(v, EV_TAKEDAMAGE) == 0.0f || !F<int>(v, EV_SOLID))
            continue; // (one gone since the list was made has none of the three)
        V3 lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
        if (hi.z <= feet + 18.0f || lo.z >= feet + 72.0f || ZeBoxDist(me, lo, hi) > reach + 48.0f)
            continue; // under the feet (walked over), above the head or further than it looks
        const char* cls = ClassName(e);
        if ((strcmp(cls, "ze_breakable") && strcmp(cls, "func_breakable")) || ZeHoldsLadder(lo, hi))
            continue;
        for (float s = 0; s <= reach; s += 8.0f)
        {
            V3 p = me + dir * s;
            if (p.x >= lo.x - 16.0f && p.x <= hi.x + 16.0f && p.y >= lo.y - 16.0f && p.y <= hi.y + 16.0f)
            {
                if (s < best)
                {
                    best = s;
                    found = e;
                }
                break;
            }
        }
    }
    return found;
}

// what a way costs more on Zombie Escape's meshes: jumping up (a car, a crate) and crouching, so flat ground round them wins
// The players' way (2026-12-14, from the play data shared in the project's thread): Bin\botassist_nav\<map>.trail holds
// where recorded players walked on the map, a point every 64 u (tools/botassist/gen_trails.py). Mesh further than
// ZE_TRAIL_NEAR from all of it costs more, the further the more (up to ZE_TRAIL_COST an area), so of two ways the bots
// take the one people take: a report of Rhyzome said they went over the bridge at the start and got stuck there, where
// players go round. Nothing is forbidden: with no other way they still leave the trail. The ways the mesh lacked and
// players took (jumps, drops) come as drawn links in <map>.links, from the same tool.
static const float ZE_TRAIL_NEAR = 200.0f, ZE_TRAIL_COST = 90.0f, ZE_TRAIL_FLOOR = 120.0f;
static std::vector<float> g_zeCost;
static int g_zeCostLevel = -1;
static std::vector<V3> g_zeTrail;
static int g_zeTrailLevel = -1;
static const std::vector<float>* ZeRouteCost()
{
    if (g_zeTrailLevel != g_nav.level)
    {
        g_zeTrailLevel = g_nav.level;
        g_zeTrail.clear();
        std::string path = NavToolsDir() + g_nav.map + ".trail";
        if (FILE* f = fopen(path.c_str(), "r"))
        {
            char line[128];
            V3 p;
            while (fgets(line, sizeof(line), f))
                if (sscanf(line, "p %f %f %f", &p.x, &p.y, &p.z) == 3)
                    g_zeTrail.push_back(p);
            fclose(f);
            Log("ZE: %s: the players' way, %d points (the bots prefer the mesh near it)", path.c_str(), (int)g_zeTrail.size());
        }
    }
    if (g_zeCost.size() != g_nav.areas.size() || g_zeCostLevel != g_nav.level)
    {
        g_zeCostLevel = g_nav.level;
        g_zeCost.assign(g_nav.areas.size(), 0.0f);
        int off = 0;
        for (size_t i = 0; i < g_nav.areas.size(); i++)
        {
            g_zeCost[i] = ((g_nav.areas[i].attr & NAV_JUMP) ? 150.0f : 0.0f) + ((g_nav.areas[i].attr & NAV_CROUCH) ? 80.0f : 0.0f);
            if (g_zeTrail.empty())
                continue;
            V3 c = g_nav.areas[i].center;
            float best = 1e9f;
            for (auto& p : g_zeTrail)
            {
                if (fabsf(p.z - c.z) > ZE_TRAIL_FLOOR)
                    continue;
                float d = Len2D(p - c);
                if (d < best)
                    best = d;
            }
            if (best > ZE_TRAIL_NEAR)
            {
                g_zeCost[i] += (std::min)(ZE_TRAIL_COST, (best - ZE_TRAIL_NEAR) * 0.5f);
                off++;
            }
        }
        if (!g_zeTrail.empty())
            Log("ZE: %d of %d areas are off the players' way", off, (int)g_nav.areas.size());
    }
    return &g_zeCost;
}

// a closed door right ahead: still at its place, solid, between the bot and where it goes, and at the height of its body
// (`low` its half: a crouched body passes under what hangs over a window)
static void* ZeDoorAt(V3 me, float yaw, float low = 36.0f)
{
    void* found = nullptr;
    V3 ahead = me + V3{ cosf(yaw / RAD) * 64.0f, sinf(yaw / RAD) * 64.0f, 0 };
    ForEntitiesNear(ahead, 120.0f, [&](void* e) {
        const char* cls = ClassName(e);
        if (strcmp(cls, "func_door") && strcmp(cls, "func_door_rotating") && strcmp(cls, "func_wall_toggle"))
            return;
        unsigned char* v = Vars(e);
        if (!F<int>(v, EV_SOLID))
            return;
        if (((float*)(v + EV_ABSMIN))[2] > me.z + low || ((float*)(v + EV_ABSMAX))[2] < me.z - low + 18.0f)
            return;
        unsigned char* p = (unsigned char*)PrivateOf(e);
        if (strcmp(cls, "func_wall_toggle") && p && Readable(p, DOOR_TOGGLE_STATE + 4) && F<int>(p, DOOR_TOGGLE_STATE) == DOOR_AT_TOP)
            return; // open already, and standing there (Blood Castle's fallen block): waiting won't move it
        if (std::find(g_zeDef.given.begin(), g_zeDef.given.end(), e) != g_zeDef.given.end())
            return;
        if (!found && ZeBoxDist(ahead, Vec((float*)(v + EV_ABSMIN)), Vec((float*)(v + EV_ABSMAX))) < 40.0f)
            found = e;
    });
    return found;
}
static float ZeHalfBody(void* bot)
{
    return F<int>(Vars(bot), EV_FLAGS) & 0x4000 /* FL_DUCKING */ ? 18.0f : 36.0f;
}
static bool ZeDoorAhead(void* bot, V3 me, float yaw)
{
    return ZeDoorAt(me, yaw, ZeHalfBody(bot)) != nullptr;
}

// a defence begins at a closed door (a human held at it): the spots to hold, on this side of it, points on a 96 u grid
// over the mesh near it (no jumps or crawls), in the open between them and the door, ZE_DEF_GAP apart, nearest first
static void ZeDefBegin(V3 at, float yaw, float low)
{
    if (g_zeDef.on && Len(g_zeDef.at - at) < 400.0f)
        return; // the same defence
    void* door = ZeDoorAt(at, yaw, low);
    if (!door)
        return;
    g_zeDef.on = true;
    g_zeDef.at = at;
    g_zeDef.yaw = yaw;
    g_zeDef.door = door;
    g_zeDef.doorLo = Vec((float*)(Vars(door) + EV_ABSMIN));
    g_zeDef.doorMid = (g_zeDef.doorLo + Vec((float*)(Vars(door) + EV_ABSMAX))) * 0.5f;
    g_zeDef.since = Now();
    g_zeDef.nextCheck = 0;
    g_zeDef.spots.clear();
    V3 fw{ cosf(yaw / RAD), sinf(yaw / RAD), 0 };
    float feet = at.z - 36.0f;
    static std::vector<std::pair<float, V3>> cands;
    cands.clear();
    for (auto& a : g_nav.areas)
    {
        if (a.hi[0] < at.x - ZE_DEF_RING || a.lo[0] > at.x + ZE_DEF_RING || a.hi[1] < at.y - ZE_DEF_RING ||
            a.lo[1] > at.y + ZE_DEF_RING || fabsf(a.center.z - feet) > 100.0f || (a.attr & (NAV_JUMP | NAV_CROUCH)))
            continue;
        float x0 = a.hi[0] - a.lo[0] < 48.0f ? a.center.x : a.lo[0] + 24.0f;
        float y0 = a.hi[1] - a.lo[1] < 48.0f ? a.center.y : a.lo[1] + 24.0f;
        float x1 = a.hi[0] - a.lo[0] < 48.0f ? a.center.x : a.hi[0] - 24.0f;
        float y1 = a.hi[1] - a.lo[1] < 48.0f ? a.center.y : a.hi[1] - 24.0f;
        for (float x = x0; x <= x1 + 0.1f; x += 96.0f)
            for (float y = y0; y <= y1 + 0.1f; y += 96.0f)
            {
                V3 p{ x, y, a.center.z };
                V3 d = p - at;
                d.z = 0;
                float dist = Len2D(d);
                if (dist < 60.0f || dist > ZE_DEF_RING || d.x * fw.x + d.y * fw.y > -24.0f)
                    continue;
                cands.push_back({ dist, p });
            }
    }
    std::sort(cands.begin(), cands.end(), [](const std::pair<float, V3>& a, const std::pair<float, V3>& b) { return a.first < b.first; });
    int traces = 0;
    for (auto& c : cands)
    {
        if (g_zeDef.spots.size() >= 18 || traces > 300)
            break;
        bool apart = true;
        for (auto& s : g_zeDef.spots)
            if (Len2D(s.pos - c.second) < ZE_DEF_GAP)
                apart = false;
        if (!apart)
            continue;
        TraceResult tr;
        traces++;
        if (!Trace(c.second + V3{ 0, 0, 48.0f }, at + V3{ 0, 0, 12.0f }, nullptr, 1, tr))
            continue; // a wall between it and the door: another room
        ZeDefSpot s;
        s.pos = c.second;
        g_zeDef.spots.push_back(s);
    }
    Log("ZE: a defence at the %s at (%.0f %.0f %.0f): %d spots to hold", ClassName(door), at.x, at.y, at.z,
        (int)g_zeDef.spots.size());
    if (g_zeDef.spots.empty())
        g_zeDef.on = false;
}

// the defence spot of a bot: the one it holds, else the free one nearest its liking (careful: by the door, bold: out
// towards the zombies) and near it
static ZeDefSpot* ZeDefSpotFor(void* bot, V3 me)
{
    float now = Now();
    ZeDefSpot* mine = nullptr;
    for (auto& s : g_zeDef.spots)
        if (s.by == bot && now < s.until)
            mine = &s;
    if (!mine)
    {
        const Personality& ps = PersonalityOf(bot);
        float like = ps.caution > 0.55f ? 90.0f : PsBold(ps) > 0.3f ? 320.0f : 200.0f;
        float best = 1e30f;
        for (auto& s : g_zeDef.spots)
        {
            if (s.by && s.by != bot && now < s.until)
                continue;
            float score = fabsf(Len2D(s.pos - g_zeDef.at) - like) + 0.4f * Len(s.pos - me);
            if (score < best)
            {
                best = score;
                mine = &s;
            }
        }
    }
    if (mine)
    {
        mine->by = bot;
        mine->until = now + 2.0f;
    }
    return mine;
}

// a zombie close and in the way (or right on it): the way to run, scored like E-BOT's escape paths (far from the
// zombies, towards the other humans, a little forward), never off a drop or into a wall. False: no need.
static bool ZeFleeYaw(void* bot, V3 me, V3 eye, float wayYaw, float& out)
{
    const Personality& ps = PersonalityOf(bot);
    float range = ps.caution > 0.55f ? 380.0f : PsBold(ps) > 0.3f ? 200.0f : 290.0f;
    static std::vector<V3> zs;
    zs.clear();
    V3 allies{};
    int nAllies = 0;
    bool trigger = false;
    ForEntitiesNear(me, 700.0f, [&](void* e) {
        if (e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
            return;
        V3 p = Origin(e);
        if (!ZeIsZombie(e))
        {
            allies = allies + p;
            nAllies++;
            return;
        }
        zs.push_back(p);
        float d = Len(p - me);
        if (trigger || d > range)
            return;
        float off = fabsf(AngleDiff(YawOf(p - me), wayYaw));
        if ((d < 160.0f || off < 70.0f) && (d < 160.0f || CanSee(bot, eye, e)))
            trigger = true;
    });
    if (!trigger)
        return false;
    V3 toAllies{};
    if (nAllies)
        toAllies = allies * (1.0f / nAllies) - me;
    float best = -1e30f;
    bool found = false;
    for (int i = 0; i < 12; i++)
    {
        float yaw = wayYaw + i * 30.0f, safe;
        if (!ZConSafeYaw(bot, me, yaw, ZCON_FREE_DROP, safe) || fabsf(AngleDiff(safe, yaw)) > 35.0f)
            continue;
        V3 dir{ cosf(safe / RAD), sinf(safe / RAD), 0 };
        V3 p = me + dir * 200.0f;
        TraceResult tr;
        bool open = Trace(me, p, bot, 1, tr);
        float nearest = 1e9f;
        for (auto& z : zs)
            nearest = min(nearest, Len2D(p - z));
        float score = min(nearest, 600.0f) + (open ? 0.0f : -250.0f) + 60.0f * cosf((safe - wayYaw) / RAD);
        if (nAllies && Len2D(toAllies) > 80.0f)
            score += 120.0f * cosf((safe - YawOf(toAllies)) / RAD);
        if (score > best)
        {
            best = score;
            out = safe;
            found = true;
        }
    }
    return found;
}

// a zombie within `range` (seen, or close enough to be heard): the barrier can wait
static bool ZeZombieClose(void* bot, V3 eye, float range)
{
    // (asked every frame by every human on the move: with 32 it was the most expensive thing of the mode together with the paths, #403, #405.
    // The answer lasts as long as what it sees)
    ZeBot& z = g_zeBots[bot];
    float now = Now();
    if (z.closeFor == range && now >= z.closeAt && now - z.closeAt < ZE_SIGHT_KEEP)
        return z.close;
    z.closeAt = now;
    z.closeFor = range;
    z.close = false;
    for (const ZfPlayer& pl : ZfPlayers())
    {
        if (pl.e == bot || !pl.zombie)
            continue;
        float d = Len(pl.at - eye);
        if (d < 250.0f || (d < range && CanSee(bot, eye, pl.e)))
        {
            z.close = true;
            break;
        }
    }
    return z.close;
}

// a nearby visible zombie (for a human): the stock AI has it, botassist leaves the aim alone
static bool ZeZombieInSight(void* bot, V3 eye)
{
    ZeBot& z = g_zeBots[bot];
    float now = Now();
    if (now >= z.sightAt && now - z.sightAt < ZE_SIGHT_KEEP)
        return z.sight;
    // nearest first: the closest are the likeliest to be in sight
    static std::vector<std::pair<float, void*>> cands;
    cands.clear();
    for (const ZfPlayer& pl : ZfPlayers())
        if (pl.e != bot && pl.zombie && Len(pl.at - eye) < ZE_ZOMBIE_SEEN)
            cands.push_back({ Len(pl.at - eye), pl.e });
    std::sort(cands.begin(), cands.end(), [](const std::pair<float, void*>& a, const std::pair<float, void*>& b) { return a.first < b.first; });
    bool seen = false;
    for (auto& n : cands)
        if (CanSee(bot, eye, n.second))
        {
            seen = true;
            break;
        }
    z.sightAt = now;
    z.sight = seen;
    return seen;
}

// the entity of a class at a .bsp model's place (its middle; the engine's sphere search goes by the middle too)
static void* ZeEntityAt(V3 lo, V3 hi, const char* cls, const char* cls2 = nullptr)
{
    V3 c = (lo + hi) * 0.5f;
    void* found = nullptr;
    ForEntitiesNear(c, 48.0f, [&](void* e) {
        const char* k = ClassName(e);
        if (found || (strcmp(k, cls) && (!cls2 || strcmp(k, cls2))))
            return;
        V3 a = Vec((float*)(Vars(e) + EV_ABSMIN)), b = Vec((float*)(Vars(e) + EV_ABSMAX));
        if (Len((a + b) * 0.5f - c) < 8.0f)
            found = e;
    });
    return found;
}

// a breakable to shoot because a wall or door it opens is close by and still shut; blockAt: that blocker's middle
static void* ZeTriggerNear(V3 me, V3& blockAt)
{
    float now = Now();
    for (auto& t : g_ze.triggers)
    {
        if (now < t.retryAt && t.retryAt - now < 10.0f)
            continue;
        const ZeBlock* blocker = nullptr;
        for (auto& b : t.blocks)
            if (ZeBoxDist(me, b.lo, b.hi) < ZE_TRIGGER_NEAR)
            {
                void* be = ZeEntityAt(b.lo, b.hi, b.cls.c_str());
                if (be && (b.cls != "func_wall_toggle" || F<int>(Vars(be), EV_SOLID)))
                {
                    blocker = &b;
                    break;
                }
            }
        if (!blocker)
            continue;
        void* e = ZeEntityAt(t.lo, t.hi, "ze_breakable", "func_breakable");
        if (!e || F<float>(Vars(e), EV_HEALTH) <= 0 || F<float>(Vars(e), EV_TAKEDAMAGE) == 0.0f)
        {
            t.retryAt = now + 5.0f;
            continue;
        }
        blockAt = (blocker->lo + blocker->hi) * 0.5f;
        if (!t.told)
        {
            t.told = true;
            V3 c = (t.lo + t.hi) * 0.5f;
            Log("ZE: humans shoot the %s at (%.0f %.0f %.0f): it opens the %s at (%.0f %.0f %.0f)", ClassName(e), c.x, c.y, c.z,
                blocker->cls.c_str(), blockAt.x, blockAt.y, blockAt.z);
        }
        return e;
    }
    return nullptr;
}

// no room to stand towards yaw but room crouching: a low passage
static bool ZeLowAhead(void* bot, V3 me, float yaw)
{
    if (!g_TraceHull)
        return false;
    float feet = me.z - ((F<int>(Vars(bot), EV_FLAGS) & 0x4000) /* FL_DUCKING */ ? 18.0f : 36.0f);
    V3 dir = YawDir(yaw) * 40.0f;
    TraceResult tr;
    float a[3] = { me.x, me.y, feet + 37.0f }, b[3] = { me.x + dir.x, me.y + dir.y, feet + 37.0f };
    memset(&tr, 0, sizeof(tr));
    g_TraceHull(a, b, 1, 1, bot, &tr); // standing
    if (!tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 0.99f)
        return false;
    float c[3] = { me.x, me.y, feet + 19.0f }, d[3] = { me.x + dir.x, me.y + dir.y, feet + 19.0f };
    memset(&tr, 0, sizeof(tr));
    g_TraceHull(c, d, 1, HULL_DUCK, bot, &tr); // crouching
    return !tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 0.99f;
}

// The knife in hand to run (2026-12-14, the user: "a method for Zombie Escape so they behave like people: copy what the
// player does with his movement, like going with the knife whenever they can"; a player with the knife out runs at the
// game's top speed, a heavy gun slows him). A human bot on its way (the route, following, the exit, a button) with no
// zombie in sight nor within ZE_KNIFE_CLEAR for ZE_KNIFE_AFTER takes its knife out; a zombie in sight or near, or work
// for its gun (a barrier, a breakable, holding a door), and it takes the gun back ("lastinv", then "slot1"). Where the
// game's AI puts the gun back by itself each time with nothing to shoot, the bot stops trying after 3 times.
static const float ZE_KNIFE_CLEAR = 900.0f, ZE_KNIFE_AFTER = 2.5f;
static void ZeKnifeRun(void* bot, ZeBot& z, V3 eye, float now, bool respawned)
{
    if (respawned)
    {
        z.calmSince = now;
        z.knifeOurs = false;
        z.knifeUndone = 0;
    }
    bool danger = ZeZombieInSight(bot, eye) || ZeZombieClose(bot, eye, ZE_KNIFE_CLEAR);
    bool busy = z.task == 2 || z.task == 3 || z.task == 6 || z.task == 7;
    if (danger || busy)
        z.calmSince = now;
    const char* m = String(F<int>(Vars(bot), EV_WEAPONMODEL));
    bool knife = m && strstr(m, "knife");
    if (!knife && z.knifeOurs)
    {
        // its gun again: by our hand, or the game's AI's with nothing to shoot
        z.knifeOurs = false;
        if (!danger && !busy && now - z.knifedAt < 4.0f && ++z.knifeUndone == 3)
            Log("ZE: bot %d: the game's AI keeps taking its gun back: no more knife runs this life", g_IndexOfEdict ? g_IndexOfEdict(bot) : 0);
    }
    if (now < z.knifeAt)
        return;
    if (!knife && !danger && !busy && now - z.calmSince > ZE_KNIFE_AFTER && z.knifeUndone < 3)
    {
        FakeCommand(bot, "weapon_knife");
        z.knifeAt = now + 1.0f;
        z.knifedAt = now;
        z.knifeOurs = true;
        z.gunTries = 0;
        static int told = 0;
        if (told++ < 20)
            Log("ZE: bot %d runs with its knife out (no zombie near)", g_IndexOfEdict ? g_IndexOfEdict(bot) : 0);
    }
    else if (knife && z.knifeOurs && (danger || busy))
    {
        FakeCommand(bot, (z.gunTries++ & 1) ? "slot1" : "lastinv");
        z.knifeAt = now + 0.4f;
    }
}

#include "ze_exit_bots.inl" // the last button pressed by an AI player counts
#include "ze_shut_behind.inl" // buttons that shut the way behind, buttons behind a shut door
#include "ze_swim.inl"      // out from under a boat
#include "ze_pool_way.inl"  // out of a pool whose water has risen
#include "ze_apart.inl"     // not one inside the other when they shoot a barrier down
#include "ze_leap_turn.inl" // one at a time over the rails

static bool ZeMove(void* bot, BotState& st, float& viewYaw, float& viewPitch, bool& setView, float& fwd, float& side,
                   unsigned short& buttons)
{
    setView = false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2170) || !g_nav.ok || (st.ordered && st.order != ORDER_INDEPENDENT))
        return false;
    ZeUpdate();
    if (!g_ze.loaded)
        return false;
    HookZeExit();
    ZeBot& z = g_zeBots[bot];
    float now = Now();
    V3 me = Origin(bot), eye = Eye(bot);
    bool zombie = p[0x2166] != 0;
    bool respawned = now - z.lastMoveAt > 0.5f || Len(me - z.lastMovePos) > 300.0f;
    z.lastMoveAt = now;
    z.lastMovePos = me;
    if (respawned)
    {
        z.stuck = 0;
        z.holdUntil = 0;
        z.yawSet = false;
        z.passSide = rand() % 2 ? 1 : -1;
        z.fleeUntil = 0;
    }
    // frozen (the start of a round, the zombies' wait): nobody is stuck
    if (F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f || (F<int>(Vars(bot), EV_FLAGS) & FL_FROZEN))
    {
        st.lastPos = me;
        st.lastProgress = now;
        return false;
    }
    z.zone = g_zeZone.count(bot) ? g_zeZone[bot] : 0;
    if (!zombie)
        ZeKnifeRun(bot, z, eye, now, respawned); // (z.task: what it was doing a moment ago)

    V3 goal{};
    float arrive = 40.0f;
    void* aimAt = nullptr;   // a barrier to shoot or a button to press
    bool press = false;
    z.task = 0;
    if (zombie)
    {
        // a human seen or heard: on it; else where the humans are furthest along
        // (the nearest heard or seen, looked for every ZE_SIGHT_KEEP; nearest first, so the first that qualifies)
        void* prey = z.prey;
        bool fresh = now >= z.preyAt && now - z.preyAt < ZE_SIGHT_KEEP;
        if (prey && (!Alive(prey) || ZeIsZombie(prey)))
            prey = nullptr, fresh = false; // (caught or dead: another one now)
        if (!fresh)
        {
            static std::vector<std::pair<float, void*>> cands;
            cands.clear();
            for (const ZfPlayer& pl : ZfPlayers())
                if (pl.e != bot && !pl.zombie && Len(pl.at - me) < ZE_ZOMBIE_SEEN)
                    cands.push_back({ Len(pl.at - me), pl.e });
            std::sort(cands.begin(), cands.end(), [](const std::pair<float, void*>& a, const std::pair<float, void*>& b) { return a.first < b.first; });
            prey = nullptr;
            for (auto& n : cands)
                if (n.first < ZE_HEAR || CanSee(bot, eye, n.second))
                {
                    prey = n.second;
                    break;
                }
            z.prey = prey;
            z.preyAt = now;
        }
        if (prey)
            goal = Origin(prey), arrive = 16.0f;
        else if (g_ze.leader)
            goal = g_ze.leadPos, arrive = 48.0f;
        else
            return false; // no humans left: the round is over
    }
    else
    {
        // the route: the next box after the highest one reached, then an exit
        int next = z.zone + 1;
        const ZeBox* target = nullptr;
        if (next <= (int)g_ze.zones.size())
            target = &g_ze.zones[next - 1];
        else if (!g_ze.exits.empty())
        {
            float best = 1e30f;
            for (auto& x : g_ze.exits)
                if (x.hasSpot && Len(x.spot - me) < best)
                {
                    best = Len(x.spot - me);
                    target = &x;
                }
            z.task = 5;
        }
        // skip a box the mesh doesn't reach inside: the one after it
        while (target && !target->hasSpot && next < (int)g_ze.zones.size())
            target = &g_ze.zones[next++];
        if (target && target->hasSpot)
        {
            goal = target->spot;
            arrive = 32.0f;
            // (not in the water beside the boat: that isn't aboard. Nor while the exit's own button waits: Blood Castle's boat
            // leaves when somebody presses the one on its bridge, and everybody stood on it waiting, #361)
            bool swims = (F<int>(Vars(bot), EV_FLAGS) & FL_INWATER) && target->spot.z > me.z - 12.0f;
            bool last = false;
            for (auto& b : g_ze.buttons)
                last |= b.learned && !b.pressed && now >= b.skipUntil && (!b.claimedBy || b.claimedBy == bot || now >= b.claimUntil) &&
                        ZeBoxDist((b.lo + b.hi) * 0.5f, target->lo, target->hi) < 64.0f;
            if (z.task == 5 && !swims && !last && ZeInBox(me, *target, -16.0f))
            {
                // inside the exit: wait for the vehicle, out of the way of the others
                fwd = side = 0;
                st.lastProgress = now;
                return true;
            }
        }
        else if (g_ze.leader && g_ze.leader != bot)
            goal = g_ze.leadPos, z.task = 4;
        else
            return false;
        // a button by this box or the next one, not pressed yet: one bot goes and presses it
        const ZeBox* here = z.zone > 0 && z.zone <= (int)g_ze.zones.size() ? &g_ze.zones[z.zone - 1] : nullptr;
        ZeButton* button = nullptr;
        float bestButton = ZE_BUTTON_NEAR;
        // the players' next button: the first in their order after the last one pressed (ZeLearnPresses)
        int pressedOrder = -1, nextOrder = -1, pressedMain = -1; // (main: not one that only shuts the way behind)
        bool nextLeft = false; // nobody got to it a moment ago
        if (g_ze.learnedButtons)
        {
            for (auto& b : g_ze.buttons)
                if (b.learned && b.pressed)
                {
                    pressedOrder = (std::max)(pressedOrder, b.order);
                    if (!b.optional)
                        pressedMain = (std::max)(pressedMain, b.order);
                }
            for (auto& b : g_ze.buttons)
                if (b.learned && !b.pressed && !b.optional && b.order > pressedOrder && (nextOrder < 0 || b.order < nextOrder))
                    nextOrder = b.order, nextLeft = now < b.skipUntil;
        }
        V3 past;
        const bool runs = ZeRunThrough(bot, z, me, now, past);
        for (auto& b : g_ze.buttons)
        {
            if (runs)
                break;
            if (b.pressed || ((now < b.skipUntil || (b.claimedBy && b.claimedBy != bot && now < b.claimUntil)) && !ZeMuchNearer(bot, b, me)))
                continue;
            if (g_ze.learnedButtons && !b.learned)
                continue; // no player pressed it
            if (b.optional && ((b.learned && b.order < pressedMain) || Len((b.lo + b.hi) * 0.5f - me) > ZE_OPTIONAL_WAY))
                continue; // they're past it, or it's not in passing
            auto shutOut = z.noWay.find(&b);
            if (shutOut != z.noWay.end() && now < shutOut->second.first && shutOut->second.first < now + ZE_NOWAY_AGAIN + 1.0f)
                continue; // something shut before it, seen a moment ago: for the others
            // the later ones wait for it: they're behind it, or on the other side of a wall (#361: from the fifth box to the last door's)
            if (b.learned && nextOrder >= 0 && b.order > nextOrder && (!nextLeft || b.box > g_ze.leadZone + 1))
                continue; // (nor, with the next one left for a moment, those of boxes nobody has got near yet)
            V3 mid = (b.lo + b.hi) * 0.5f;
            bool byRoute = (target && ZeBoxDist(mid, target->lo, target->hi) < ZE_BUTTON_ZONE_PAD) ||
                           (here && ZeBoxDist(mid, here->lo, here->hi) < ZE_BUTTON_ZONE_PAD) || z.task == 5;
            float d = Len(mid - me);
            if (b.learned && b.order == nextOrder && d < ZE_PRESS_NEXT)
                byRoute = true, d = (std::min)(d, ZE_BUTTON_NEAR - 1.0f); // the players' next: wherever the route is
            if (byRoute && d < bestButton)
            {
                bestButton = d;
                button = &b;
            }
        }
        if (button)
        {
            // no closer in 20 s: given up (no way there on the mesh, a valve below the floor), for everyone for a while
            float dist = Len((button->lo + button->hi) * 0.5f - me);
            if (z.buttonFor != button)
            {
                z.buttonFor = button;
                z.buttonBest = dist;
                z.buttonWay = 1e9f;
                z.buttonBestAt = now;
                z.wayAt = now + 0.5f;
            }
            else if (dist < z.buttonBest - 32.0f)
            {
                z.buttonBest = dist;
                z.buttonBestAt = now;
            }
            // (the way round a wall takes it further off before it comes closer: what's left of that way counts too)
            if (st.path.size() > 1)
            {
                float left = 0;
                V3 at = me;
                for (size_t k = (std::max)(0, (int)st.pathIndex); k < st.path.size(); k++)
                    left += Len(st.path[k] - at), at = st.path[k];
                if (Len2D(at - (button->learned ? button->from : (button->lo + button->hi) * 0.5f)) < 100.0f && left < z.buttonWay - 32.0f)
                {
                    z.buttonWay = left;
                    z.buttonBestAt = now;
                }
            }
            if (now >= z.wayAt)
            {
                z.wayAt = now + 1.0f;
                auto& shut = z.noWay[button];
                if (ZeFarOptional(st, me, *button))
                {
                    shut.first = now + 3.0f;
                    button->claimedBy = nullptr;
                    z.buttonFor = nullptr;
                    button = nullptr;
                }
                else if (!ZeWayShut(st, me, *button))
                    shut.second = 0;
                else if (++shut.second % ZE_NOWAY_TIMES)
                {
                    shut.first = now + ZE_NOWAY_AGAIN;
                    static int reports = 0;
                    V3 m = (button->lo + button->hi) * 0.5f;
                    if (reports++ < 40)
                        Log("ZE: '%s' leaves the %s at (%.0f %.0f %.0f) to the others: something shut before it, from (%.0f %.0f %.0f)",
                            String(F<int>(Vars(bot), EV_NETNAME)), button->cls.c_str(), m.x, m.y, m.z, me.x, me.y, me.z);
                    button->claimedBy = nullptr;
                    z.buttonFor = nullptr;
                    button = nullptr;
                }
                else
                    z.wayAt = now + 20.0f; // (looked at often enough: it goes all the same)
            }
        }
        if (button)
        {
            if (now - z.buttonBestAt > 20.0f)
            {
                button->skipUntil = now + (button->learned ? 15.0f : 60.0f); // (people get to that one: there is a way)
                button->leftFrom = z.buttonBest;
                button->claimedBy = nullptr;
                z.buttonFor = nullptr;
                V3 m = (button->lo + button->hi) * 0.5f;
                Log("ZE: '%s' gives up the %s at (%.0f %.0f %.0f): no closer than %.0f in 20 s", String(F<int>(Vars(bot), EV_NETNAME)),
                    button->cls.c_str(), m.x, m.y, m.z, z.buttonBest);
                button = nullptr;
            }
        }
        if (button)
        {
            if (z.toldButton != button)
            {
                z.toldButton = button;
                V3 m = (button->lo + button->hi) * 0.5f;
                static int reports = 0;
                if (reports++ < 60)
                    Log("ZE: '%s' goes to press the %s at (%.0f %.0f %.0f), from (%.0f %.0f %.0f)",
                        String(F<int>(Vars(bot), EV_NETNAME)), button->cls.c_str(), m.x, m.y, m.z, me.x, me.y, me.z);
            }
            button->claimedBy = bot;
            button->claimUntil = now + 3.0f;
            V3 mid = (button->lo + button->hi) * 0.5f;
            z.task = 1;
            bool atFrom = button->learned && Len2D(me - button->from) < ZE_PRESS_FROM && fabsf(me.z - button->from.z) < 40.0f;
            if (atFrom || ZeBoxDist(eye, button->lo, button->hi) < 56.0f || ZeBoxDist(me, button->lo, button->hi) < 56.0f)
            {
                // close enough: aim at it and use it
                if (ZeWaitBehind(bot, me, *button, target ? target->spot : me, target && target->hasSpot, now))
                {
                    fwd = side = 0;
                    st.lastPos = me;
                    st.lastProgress = now;
                    z.buttonBestAt = now;
                    return true;
                }
                V3 d = mid - eye;
                viewYaw = YawOf(d);
                viewPitch = PitchOf(d);
                setView = true;
                fwd = side = 0;
                if (fmodf(now, 0.4f) < 0.2f)
                    buttons |= IN_USE;
                if (button->usedSince == 0)
                    button->usedSince = now;
                st.lastProgress = now;
                z.buttonBestAt = now;
                static int reports = 0;
                if (z.toldPress != button && reports++ < 60 && (z.toldPress = button))
                    Log("ZE: '%s' presses the %s at (%.0f %.0f %.0f)", String(F<int>(Vars(bot), EV_NETNAME)), button->cls.c_str(),
                        mid.x, mid.y, mid.z);
                return true;
            }
            goal = mid;
            goal.z = button->lo.z;
            arrive = 24.0f;
            if (button->learned)
            {
                goal = button->from; // where the players stood to press it
                arrive = 16.0f;
            }
        }
        // somebody waits at a button that shuts the way behind: through there first, all of them
        bool through = runs || (!button && z.task != 5 && ZeGoThrough(bot, me, now, goal));
        if (runs)
            goal = past;
        if (through)
            z.task = 4, arrive = 48.0f;
        // a defence on near it: to its spot, and there facing the way the zombies come (the stock AI shoots them)
        if (z.task != 1 && !through && g_zeDef.on && Len(me - g_zeDef.at) < ZE_DEF_JOIN)
        {
            ZeDefSpot* s = ZeDefSpotFor(bot, me);
            if (s)
            {
                z.task = 3;
                if (Len2D(s->pos - me) < 36.0f)
                {
                    fwd = side = 0;
                    st.lastPos = me;
                    st.lastProgress = now;
                    if (!ZeZombieInSight(bot, eye))
                    {
                        V3 outw = s->pos - g_zeDef.at;
                        float look = Len2D(outw) > 40.0f ? YawOf(outw) : g_zeDef.yaw + 180.0f;
                        z.yaw = z.yawSet ? Approach(z.yaw, look, 6.0f) : viewYaw;
                        z.yawSet = true;
                        viewYaw = z.yaw;
                        viewPitch = 0;
                        setView = true;
                    }
                    else
                        z.yawSet = false;
                    return true;
                }
                goal = s->pos;
                arrive = 24.0f;
            }
        }
    }

    V3 wp;
    const std::vector<float>& mine = zombie ? g_zeCostZombie : g_zeCostHuman;
    g_navRouteCost = mine.size() == g_nav.areas.size() ? &mine : ZeRouteCost();
    g_navShutOf = &g_zeShut, g_navShutCost = ZE_SHUT_COST;
    g_navHardJump = ZE_HARD_JUMP; // (Hitchhiking's truck: up its front in three steps, as people do, and not from the side in one)
    g_navSwimStart = ZePoolFloor(bot, me, now);
    bool there = !NextWaypoint(bot, st, me, goal, arrive, wp, true);
    g_navSwimStart = -1;
    bool pathed = there || st.path.size() > 1 || AreaAt(me) == AreaAt(goal);
    if (!pathed && !zombie && z.task == 0 && g_ze.leader && g_ze.leader != bot && Len(g_ze.leadPos - me) > 200.0f)
    {
        // no way on the mesh to the next box: after the one who got furthest
        z.task = 4;
        there = !NextWaypoint(bot, st, me, g_ze.leadPos, 120.0f, wp, true);
    }
    float swimYaw = 0, swimGo = 0;
    bool swimsOut = !there && ZePoolMove(bot, st, me, goal, z.stuck, now, swimYaw, swimGo, buttons);
    g_navRouteCost = nullptr;
    g_navShutOf = nullptr;
    g_navHardJump = 0;
    if (swimsOut)
    {
        z.yaw = viewYaw = swimYaw; // (the engine lifts a body out of the water towards where it looks)
        z.yawSet = true;
        viewPitch = 0;
        setView = true;
        fwd = swimGo;
        side = 0;
        st.lastPos = me;
        st.lastProgress = now;
        return true;
    }
    if (there)
    {
        fwd = side = 0;
        z.yawSet = false;
        st.lastProgress = now;
        return true;
    }
    int ride = RideFlagAhead(st.pathFlags, st.pathIndex);
    if (ride && (st.pathFlags[st.pathIndex] == ride || Len2D(wp - me) < 300.0f))
    {
        // a lift, a train or a teleport: NavTraverse (NavRideStep) gets it on and keeps it there
        z.task = 6;
        fwd = side = 0;
        st.lastProgress = now;
        // meanwhile they cover: with nothing in sight yet, towards the zombie that's nearest, each a little to one side. (Blood Castle's lift, where
        // most of them die: 8 of 100 looked the way the zombies came from, and began to shoot with them already there)
        // (one already in plain sight but behind its back isn't noticed by the game's AI either: it turns to that one as well)
        if (!zombie)
        {
            const bool sees = ZeZombieInSight(bot, eye);
            float nearest = ZE_RIDE_COVER;
            V3 from{};
            for (const ZfPlayer& pl : ZfPlayers())
                if (pl.zombie && pl.e != bot && Len(pl.at - me) < nearest)
                    nearest = Len(pl.at - me), from = pl.at;
            if (nearest < ZE_RIDE_COVER && (!sees || fabsf(AngleDiff(YawOf(from - me), viewYaw)) > 40.0f))
            {
                float look = YawOf(from - me) + (sees ? 0.0f : (float)(st.slot * 37 % 50 - 25));
                z.yaw = z.yawSet ? Approach(z.yaw, look, 5.0f) : viewYaw;
                z.yawSet = true;
                viewYaw = z.yaw;
                viewPitch = 0;
                setView = true;
            }
            else
                z.yawSet = false;
        }
        else
            z.yawSet = false;
        return true;
    }
    float wayYaw = YawOf(wp - me);

    // a low passage: crouch through it
    if (ZeLowAhead(bot, me, wayYaw))
        st.duckUntil = now + 0.4f;

    // a wall or door in the way that a breakable elsewhere opens (Hitchhiking's pipe): shoot it, from where it can be seen
    if (!zombie && !ZeZombieInSight(bot, eye))
    {
        V3 blockAt;
        void* trigger = ZeTriggerNear(me, blockAt);
        if (trigger)
        {
            V3 d = Center(trigger) - eye;
            viewYaw = YawOf(d);
            viewPitch = PitchOf(d);
            setView = true;
            z.task = 7;
            st.lastProgress = now;
            st.lastPos = me;
            if (CanSee(bot, eye, trigger))
            {
                if (fmodf(now, 0.2f) < 0.1f)
                    buttons |= IN_ATTACK;
                fwd = side = 0;
                return true;
            }
            // hidden behind the wall it opens: back off until it shows over it
            V3 away = me - blockAt;
            away.z = 0;
            if (Len2D(away) > ZE_TRIGGER_BACK)
            {
                fwd = side = 0;
                return true;
            }
            float moveYaw = YawOf(away);
            ZConSafeYaw(bot, me, WalkYaw(bot, me, moveYaw, 40.0f), ZCON_FREE_DROP, moveYaw);
            float rel = (moveYaw - viewYaw) / RAD;
            fwd = cosf(rel) * 250.0f;
            side = -sinf(rel) * 250.0f;
            return true;
        }
    }

    int bodyFlags = F<int>(Vars(bot), EV_FLAGS);
    float feetZ = me.z - ((bodyFlags & 0x4000 /* FL_DUCKING */) ? 18.0f : 36.0f);
    // a barrier between it and where it goes: a low one (a rail, a fence) jumped over, else shot down (a human with no
    // zombie to shoot at)
    if (!zombie)
    {
        void* barrier = ZeBarrierAhead(bot, me, wp);
        if (!barrier && st.pathIndex < st.path.size() && Len2D(st.path[st.pathIndex] - wp) > 32.0f)
            barrier = ZeBarrierAhead(bot, me, st.path[st.pathIndex]); // backing off: the barrier is still where the way goes
        if (!barrier)
            barrier = ZePaneBelow(bot, st, me);
        if (!barrier)
            z.barrierSince = 0;
        else if (z.barrierSince == 0)
            z.barrierSince = now;
        if (barrier)
        {
            V3 blo = Vec((float*)(Vars(barrier) + EV_ABSMIN)), bhi = Vec((float*)(Vars(barrier) + EV_ABSMAX));
            float over = bhi.z - feetZ;
            if (over > 0.0f && over <= 46.0f)
            {
                z.task = 2;
                st.lastProgress = now;
                st.lastPos = me;
                float rel = (wayYaw - viewYaw) / RAD;
                fwd = cosf(rel) * 250.0f;
                side = -sinf(rel) * 250.0f;
                if (ZeBoxDist(me, blo, bhi) < 40.0f && (bodyFlags & 0x200 /* FL_ONGROUND */) && now - z.jumpAt > 0.7f)
                {
                    z.jumpAt = now;
                    buttons |= IN_JUMP;
                }
                if (now - z.jumpAt > 0.1f && now - z.jumpAt < 0.5f)
                    buttons |= IN_DUCK;
                return true;
            }
        }
        bool heldLong = barrier && now - z.barrierSince > 2.5f;
        if (barrier && (!ZeZombieInSight(bot, eye) || !ZeZombieClose(bot, eye, ZE_BARRIER_SAFE) || heldLong))
        {
            static int reports = 0;
            if (reports < 40 && now - z.barrierSince < 0.05f)
            {
                reports++;
                V3 c = Center(barrier);
                Log("ZE: '%s' shoots the %s at (%.0f %.0f %.0f) in its way (health %.0f)", String(F<int>(Vars(bot), EV_NETNAME)),
                    ClassName(barrier), c.x, c.y, c.z, F<float>(Vars(barrier), EV_HEALTH));
            }
            V3 c;
            float step;
            bool clear = ZeShootAt(bot, me, eye, barrier, now, c, step);
            V3 d = c - eye;
            viewYaw = YawOf(d);
            viewPitch = PitchOf(d);
            setView = true;
            if (clear && fmodf(now, 0.2f) < 0.1f)
                buttons |= IN_ATTACK;
            z.task = 2;
            st.lastProgress = now;
            float safe = step;
            if (step > -999.0f && ZConSafeYaw(bot, me, step, ZCON_FREE_DROP, safe))
            {
                float off = (safe - viewYaw) / RAD;
                fwd = cosf(off) * 200.0f;
                side = -sinf(off) * 200.0f;
                return true;
            }
            float rel = (wayYaw - viewYaw) / RAD;
            float push = ZeBoxDist(me, Vec((float*)(Vars(barrier) + EV_ABSMIN)), Vec((float*)(Vars(barrier) + EV_ABSMAX))) > 48.0f ? 250.0f : 0.0f;
            fwd = cosf(rel) * push;
            side = -sinf(rel) * push;
            return true;
        }
    }
    // holding at a closed door (the defence countdowns open them): back to it, the stock AI shoots what comes
    if (!zombie && now < z.holdUntil && !g_zeDef.on)
    {
        // (by personality, AI_ROADMAP.md phase 6: careful bots hang back 220 u from the door, middling ones 90, the bold
        // hold the front)
        const Personality& ps = PersonalityOf(bot);
        float back = !g_roomOpts.advancedPvp ? 0.0f : ps.caution > 0.55f ? 220.0f : PsBold(ps) > 0.3f ? 0.0f : 90.0f;
        if (back > 0 && Len2D(me - z.holdAt) < back)
        {
            float rel = (WalkYaw(bot, me, z.holdYaw + 180.0f, 40.0f) - viewYaw) / RAD;
            fwd = cosf(rel) * 180.0f;
            side = -sinf(rel) * 180.0f;
        }
        else
            fwd = side = 0;
        st.lastProgress = now;
        z.task = 3;
        return true;
    }

    // a ledge to jump onto (the waypoint up to a jump above the feet, close): straight at it. Steering round what the body
    // bumps (the ledge's own face, a rail on it) sent the jump sideways, off it (Hitchhiking's truck)
    bool climb = now >= st.navBackUntil && wp.z > feetZ + 14.0f && wp.z < feetZ + 64.0f && Len2D(wp - me) < 96.0f;
    float wantYaw = climb ? wayYaw : WalkYaw(bot, me, wayYaw, 40.0f);
    // in water (Hitchhiking's pool, below its edge): jump held swims up, and at the surface against the edge climbs out
    bool inWater = (bodyFlags & 0x10 /* FL_INWATER */) != 0;
    ZeSwimWay swim = ZE_SWIM_FREE;
    if (inWater)
    {
        st.lastProgress = now;
        st.lastPos = me;
        wantYaw = wayYaw;
        swim = ZeSwimUnder(bot, me, wp, wayYaw, now, wantYaw); // under a boat's hull: out from under it first; a flooded passage: down into it
        if (swim != ZE_SWIM_OUT && swim != ZE_SWIM_DIVE)
            buttons |= IN_JUMP;
        if (swim == ZE_SWIM_RISE)
        {
            fwd = side = 0;
            return true;
        }
    }
    const ZeLeap leapTurn = zombie || inWater || !pathed ? ZE_LEAP_NONE : ZeLeapTurn(bot, st, z, me, now);
    if (now < z.dodgeUntil && !climb && swim == ZE_SWIM_FREE && leapTurn != ZE_LEAP_MINE)
        wantYaw = WalkYaw(bot, me, z.dodgeYaw, 40.0f);
    // a zombie close and in the way: run (looked at 5 times a second; not while holding a defence spot or pressing)
    if (!zombie && !inWater && !climb && z.task != 3 && z.task != 1 && now >= z.fleeCheck)
    {
        z.fleeCheck = now + 0.2f;
        float fy;
        if (ZeFleeYaw(bot, me, eye, wayYaw, fy))
        {
            z.fleeYaw = fy;
            z.fleeUntil = now + 0.7f;
            static int reports = 0;
            if (!z.toldFlee && reports++ < 40)
                Log("ZE: '%s' runs from a zombie at (%.0f %.0f %.0f), towards yaw %.0f (its way %.0f)",
                    String(F<int>(Vars(bot), EV_NETNAME)), me.x, me.y, me.z, fy, wayYaw);
            z.toldFlee = true;
        }
    }
    if (!zombie && now < z.fleeUntil && !climb && !inWater)
        wantYaw = WalkYaw(bot, me, z.fleeYaw, 40.0f);
    else if (leapTurn == ZE_LEAP_WAIT)
    {
        st.lastPos = me;
        st.lastProgress = now;
        z.stuck = 0;
        fwd = side = 0;
        if (LeapSwept(me, me, LT_CROSS)) // a lamp of the tunnel comes by here: a step back from the edge
        {
            const NavLink& k = g_links[(z.leapFlag - NAV_LINK_FLAG) / 2];
            const float rel = (YawOf(me - g_linkPoints[((z.leapFlag - NAV_LINK_FLAG) & 1) ? k.b : k.a].pos) - viewYaw) / RAD;
            fwd = cosf(rel) * 250.0f;
            side = -sinf(rel) * 250.0f;
        }
        return true;
    }
    float maxDrop = ZCON_FREE_DROP;
    if (pathed && me.z - 36.0f - wp.z + 32.0f > maxDrop)
        maxDrop = min(me.z - 36.0f - wp.z + 32.0f, HURT_DROP_MAX);
    float moveYaw = wantYaw;
    bool stand = false;
    if (leapTurn == ZE_LEAP_MINE && now >= z.fleeUntil && !climb && st.pathFlags[st.pathIndex] < NAV_LINK_FLAG &&
        ZeLeapGo(bot, st, z, me, wp, maxDrop, now, moveYaw, buttons, stand))
    {
        z.yaw = z.yawSet ? Approach(z.yaw, moveYaw, 9.0f) : viewYaw;
        z.yawSet = true;
        viewYaw = z.yaw;
        viewPitch = 0;
        setView = true;
        float rel = (moveYaw - viewYaw) / RAD;
        fwd = stand ? 0.0f : cosf(rel) * 400.0f;
        side = stand ? 0.0f : -sinf(rel) * 400.0f;
        return true;
    }
    // its waypoint is where a leap begins, at the edge: it looks no further than that. (Hitchhiking's two trains: from the door
    // of the first the look reached the rails beyond the leap, and all eight stood in the doorway)
    const float toLeap = Len2D(wp - me);
    const bool leapNext = pathed && toLeap < (leapTurn == ZE_LEAP_MINE ? LT_NEAR : 72.0f) &&
                          fabsf(AngleDiff(wantYaw, wayYaw)) < (leapTurn == ZE_LEAP_MINE ? 75.0f : 1.0f) && st.pathIndex + 1 < st.pathFlags.size() &&
                          st.pathFlags[st.pathIndex + 1] >= NAV_LINK_FLAG &&
                          !DropAhead(bot, me, wantYaw, (std::min)((std::max)(toLeap, 24.0f), 72.0f), maxDrop);
    bool canMove = swim == ZE_SWIM_OUT || swim == ZE_SWIM_DIVE || leapNext || ZConSafeYaw(bot, me, wantYaw, maxDrop, moveYaw);
    JumpRoom jumpSafe{ bot, me, moveYaw, ZCON_FREE_DROP };
    bool jump = canMove && swim != ZE_SWIM_DIVE && LedgeAhead(bot, me, moveYaw) && jumpSafe();
    if (Len2D(me - st.lastPos) > 24.0f)
    {
        st.lastPos = me;
        st.lastProgress = now;
        if (now - z.stuckAt > 5.0f)
            z.stuck = 0;
    }
    else if (now - st.lastProgress > 0.8f)
    {
        st.lastProgress = now;
        st.nextRepath = 0;
        z.stuck++;
        z.stuckAt = now;
        if (!zombie && ZeDoorAhead(bot, me, wayYaw))
        {
            z.holdUntil = now + 4.0f; // a door that hasn't opened yet: wait, then try again
            z.holdAt = me;
            z.holdYaw = wayYaw;
            ZeDefBegin(me, wayYaw, ZeHalfBody(bot)); // and the humans near hold it together
            z.stuck = 0;
        }
        else if ((bodyFlags & 0x4000 /* FL_DUCKING */) || now < st.duckUntil)
        {
            // crouched in a low passage (Hitchhiking's diagonal duct, hardly wider than the body): turning round or jumping
            // throws it off its line; a slight turn to one side, then the other, slides it along the wall
            z.passSide = -z.passSide;
            z.dodgeYaw = wayYaw + 25.0f * z.passSide;
            z.dodgeUntil = now + 0.4f;
            st.duckUntil = now + 0.6f;
        }
        else
        {
            z.passSide = -z.passSide;
            z.dodgeYaw = z.stuck % 2 ? wayYaw + 90.0f * z.passSide : wayYaw + 180.0f;
            z.dodgeUntil = now + 0.5f;
            jump = canMove && jumpSafe();
        }
        static int reports = 0;
        if (z.stuck >= 3 && now >= z.nextLog && reports < 400)
        {
            reports++;
            z.nextLog = now + 6.0f;
            Log("ZE: %s '%s' stuck at (%.0f %.0f %.0f) on box %d, going to (%.0f %.0f %.0f), task %d", zombie ? "zombie" : "human",
                String(F<int>(Vars(bot), EV_NETNAME)), me.x, me.y, me.z, z.zone, wp.x, wp.y, wp.z, z.task);
        }
    }
    if (jump && now - z.jumpAt > 0.7f)
    {
        z.jumpAt = now;
        buttons |= IN_JUMP;
    }
    if (now - z.jumpAt > 0.1f && now - z.jumpAt < 0.5f)
        buttons |= IN_DUCK;
    if (!canMove)
    {
        fwd = side = 0;
        return true;
    }
    // nothing to shoot: it looks where it walks (a zombie always does)
    if (zombie || !ZeZombieInSight(bot, eye))
    {
        z.yaw = z.yawSet ? Approach(z.yaw, moveYaw, 9.0f) : viewYaw;
        z.yawSet = true;
        viewYaw = z.yaw;
        viewPitch = 0;
        setView = true;
    }
    else
        z.yawSet = false;
    float rel = (moveYaw - viewYaw) / RAD;
    fwd = cosf(rel) * 400.0f;
    side = -sinf(rel) * 400.0f;
    return true;
}
