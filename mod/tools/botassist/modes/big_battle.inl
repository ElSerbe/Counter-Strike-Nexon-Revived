// botassist: Big Battle, up to 32 people against as many soldiers of the game's own: Human Scenario (mode 17) on a map that isn't one of its
// "hs_" ones. The engine holds 32 players and not one more; the soldiers are monsters, which take none of those places, so all 32 can be
// people. Where everybody starts, the waves and the ways come from tables of ours (mod/tools/gen_big_battle.py: maps/zbs_<kind>_<map>, as
// the mode's own maps have). Here:
//   - The places: the game reads zbs_sp only when the map has no starting points at all, and a classic map has the ordinary ones. With a table
//     there, it's read (HookedBbPlaces).
//   - How many soldiers at once: 30, 4 heavies and a boss is what the mode's maker answers (vtable 0x11944738, +8 all of them, +0xc each kind).
//     The list is made for BB_SOLDIERS and BB_HEAVIES (the game's has room for 100), and each second the limit is as many as people play.
//   - How many have to fall: the tables are for 32 people. What each one is worth goes by how many people play (BbBorn).
//   - How hard they are: people with pistols and people with a laser gun, AI players who never miss... with one number for all, a round was
//     over in 45 s without anybody falling: with strong weapons 27 of 30 soldiers fell at the first hit, without a shot. It goes by itself
//     (BbPace), from a first guess by how many play: they should hold some 2.5 s under fire and each player fall once every 75 s, more or less; the soldiers who come out next
//     have more or less health and damage as it's going.
//   - The soldiers open no doors and break nothing on their way (Nuke's crowd stood before one): the doors and what breaks with a shot or two
//     (glass, vents' grilles) are away in this mode (BbOpenWays).
//   - The room's AI players fight by themselves, not around whoever leads (BbHunts). Going for the nearest soldier took them all to the door the
//     soldiers come out of, where 32 of them brought down 110 in 20 s: each takes a post among the places the soldiers go for (half way
//     and nearer to the people's base), another one after a while, and goes no further than what comes near it (BbGoal).
//   - Inferno, Piranesi, Survivor and Estate have no buy zones and the mode doesn't make up for it: nobody could buy, with $7500 in hand. The
//     people's base is one in every map (BbBuying).
//   - They got in each other's way: in a corridor where two don't fit, one who stands and shoots stopped all those behind (Inferno: 9 of 30
//     walking). One who hasn't moved for BB_STUCK seconds goes through his own side for a moment (HookedShouldCollide).
//   - Human Scenario takes the map's path_tracks for its helicopters and removes them. A func_tracktrain on them (de_survivor's) was left
//     going round and round points that were gone, without end: the game hung as the first round began. Trains take no step in this mode and
//     aren't seen (HookedTrainNext); none of the mode's own maps has one.
//   - One who sees somebody stands and shoots until it falls: ten on the same step, where the first player came into sight (Airstrip,
//     Vertigo's ramp). They take turns at going on: some seconds shooting, then BB_STEP units blind to whoever is farther than BB_CLOSE, so they
//     follow their way (BbWatch, HookedHsSees). Whoever gets nowhere like that, because it has arrived, goes back to shooting.
//   - And after shooting the game's soldier only walks again if its route has another step (up to three, zbs_move's columns): with one, 29 of 29
//     stood still on Vertigo, a third of them half way. Our routes have the three, the last one the people's base, and after that they go for a
//     player ("propensity" 1); whoever was stopped half way takes up its way again as its turn to go on comes (BbGoOn).
//   - Human Scenario with 32, on its own maps too: the air strikes' table (0x121843f0) has 32 rows counted from 0 and uses the player's number,
//     from 1, so the 32nd wrote over what comes after it. It's a table of ours now, with one row more. And as a round begins the game puts
//     each row's next missile out of reach (99999 s, 0x11372830), but not the 32nd's: "now", with a count and places that were anything, and
//     the game closed. All 33 now.
static const DWORD MP_SCEN_PLACES = 0x11379da0, MP_SCEN_PLACES_TABLE = 0x1137a7d0, MP_VT_SOLDIER_MAKER = 0x11944738, MP_SOLDIERS_ALL = 0x10889740,
                   MP_SOLDIERS_OF = 0x113504a0;
static const DWORD MP_SOLDIERS_LIMITS = 0x12184298; // of the side with the monsters: common, heavy, boss
static const DWORD MP_AIR_STRIKES_RESET = 0x11372830, MP_AIR_STRIKES = 0x121843f0, MP_AIR_STRIKES_USES[] = { 0x11358fc4, 0x1135d1a7, 0x1135f1d1, 0x1135fc77, 0x113604a7, 0x11360587, 0x11365d97 };
static const int BB_SOLDIERS = 40, BB_HEAVIES = 8, BB_BOSSES = 1, BB_FEWEST = 8, BB_TABLES_FOR = 32;
static const float BB_HELD = 2.5f, BB_KILL_EVERY = 25.0f, BB_FALL_EVERY = 75.0f, BB_WINDOW = 10.0f; // seconds
static const int BB_MOST_DAMAGE = 400; // of one shot (people have 900 of health)
static const int BB_ROW_DAMAGE = 6, BB_ROW_HEALTH = 0x10, BB_ROW_WORTH = 0x34, AIR_STRIKES_SIZE = 0x1280, AIR_STRIKES_ROW = 0x80, AIR_STRIKES_NEXT = 0x80;
static int g_bbPeople = BB_TABLES_FOR, g_bbFell = 0;
static bool g_bbCommon = true; // the one who comes out now is a common soldier
static float g_bbTough = 1, g_bbHard = 1; // the soldiers' health and damage, against the table's

static bool BigBattle()
{
    static char map[64];
    static bool on = false;
    if (GameMode() != MODE_HS)
        return false;
    const char* now = CeMapName();
    if (strncmp(map, now, sizeof(map) - 1))
    {
        strncpy(map, now, sizeof(map) - 1);
        on = _strnicmp(map, "hs_", 3) && GameFileExists((std::string("maps/zbs_sp_") + map + ".cso").c_str());
        Log("big battle on %s: %s", map, on ? "yes" : "no, it's a map of the mode or it has no table of places");
    }
    return on;
}

typedef void(__fastcall* BbPlacesFn)(void* places, void* edx, int again);
static BbPlacesFn g_bbPlaces = nullptr;
static void __fastcall HookedBbPlaces(void* places, void* edx, int again)
{
    g_bbPlaces(places, edx, again);
    if (!(again & 255) && BigBattle())
        ((void(__fastcall*)(void*, void*))(MP_SCEN_PLACES_TABLE + g_mpDelta))(places, nullptr);
}

static int __fastcall BbSoldiersAll(void* maker, void* edx)
{
    int most = ((int(__fastcall*)(void*, void*))(MP_SOLDIERS_ALL + g_mpDelta))(maker, edx);
    return BigBattle() ? BB_SOLDIERS + BB_HEAVIES + BB_BOSSES : most;
}

static int __fastcall BbSoldiersOf(void* maker, void* edx, int kind)
{
    static const int most[3] = { BB_SOLDIERS, BB_HEAVIES, BB_BOSSES };
    return kind >= 0 && kind < 3 && BigBattle() ? most[kind] : ((int(__fastcall*)(void*, void*, int))(MP_SOLDIERS_OF + g_mpDelta))(maker, edx, kind);
}

static bool BbHunts() { return BigBattle(); }

// the places of the map's zbs_ap, as the launcher leaves the tables next to the game
static const std::vector<V3>& BbPlaces()
{
    static std::vector<V3> places;
    static std::string map;
    if (map == CeMapName())
        return places;
    map = CeMapName();
    places.clear();
    if (FILE* f = fopen((std::string(g_dir) + "botassist_battles\\zbs_ap_" + map + ".csv").c_str(), "r"))
    {
        char line[200];
        while (fgets(line, sizeof(line), f))
        {
            int id = 0;
            V3 p{};
            if (sscanf(line, "%d,%f,%f,%f", &id, &p.x, &p.y, &p.z) == 4)
                places.push_back(p);
        }
        fclose(f);
    }
    Log("big battle: %d posts for the AI players on %s", (int)places.size(), map.c_str());
    return places;
}

static bool BbGoal(void* bot, BotState& st, V3 pos, V3& goal, float& arrive, bool& wantMove)
{
    static const float NEAR_POST = 650.0f;
    if (!BigBattle() || BbPlaces().empty())
        return false;
    (void)bot;
    const std::vector<V3>& places = BbPlaces();
    struct Post { int at = -1; float until = 0; };
    static std::unordered_map<int, Post> posts; // by the bot's place in the formation
    float now = Now();
    Post& mine = posts[st.slot];
    if (mine.at < 0 || mine.at >= (int)places.size() || now >= mine.until || mine.until - now > 100.0f)
    {
        std::vector<int> open;
        for (int i = 0; i < (int)places.size(); i++)
        {
            bool taken = false;
            for (auto& p : posts)
                taken = taken || (p.first != st.slot && p.second.at == i && p.second.until > now && p.second.until - now <= 100.0f);
            if (!taken)
                open.push_back(i);
        }
        mine.at = open.empty() ? rand() % (int)places.size() : open[rand() % open.size()];
        mine.until = now + 50.0f + rand() % 40;
    }
    goal = places[mine.at];
    arrive = 50.0f;
    bool there = Len(goal - pos) < NEAR_POST;
    wantMove = !(there && st.target); // (in a fight near its post, the moves of a fight)
    if (there && !st.target && st.threat && Len(Origin(st.threat) - goal) < NEAR_POST)
        goal = Origin(st.threat);
    return true;
}

// a soldier comes out: what it's worth, of the 100 that end the round, and its health. row: its line of zbs_zt
static void BbBorn(unsigned char* row)
{
    if (!BigBattle() || !Readable(row, BB_ROW_WORTH + 4))
        return;
    struct Said { float worth, toldWorth; int health, toldHealth; short damage, toldDamage; };
    static std::map<unsigned char*, Said> said; // what the table says of each row, and what was put instead: any other number is a table
                                                // just read, and what's there is its own
    float& worth = *(float*)(row + BB_ROW_WORTH);
    int& health = *(int*)(row + BB_ROW_HEALTH);
    short& damage = *(short*)(row + BB_ROW_DAMAGE);
    Said& s = said[row];
    if (worth != s.toldWorth || health != s.toldHealth || damage != s.toldDamage)
        s.worth = worth, s.health = health, s.damage = damage;
    worth = s.toldWorth = s.worth * BB_TABLES_FOR / (std::max)(g_bbPeople, BB_FEWEST);
    g_bbCommon = s.health < 1000;
    health = s.toldHealth = (int)(s.health * g_bbTough);
    damage = s.toldDamage = (short)(std::min)((float)(std::max)(BB_MOST_DAMAGE, (int)s.damage), s.damage * g_bbHard);
}

static void BbOpenWays()
{
    int opened = 0;
    for (int i = 33; i < 1800; i++)
    {
        void* e = SfEdictOf(i);
        unsigned char* v = e ? Vars(e) : nullptr;
        const char* cls = v ? String(F<int>(v, EV_CLASSNAME)) : nullptr;
        if (!cls || strncmp(cls, "func_", 5) || !F<int>(v, EV_SOLID))
            continue;
        bool door = !strncmp(cls, "func_door", 9);
        float health = F<float>(v, EV_HEALTH);
        if (!door && (strcmp(cls, "func_breakable") || health <= 0 || health > 100 || F<float>(v, EV_TAKEDAMAGE) <= 0))
            continue;
        F<int>(v, EV_SOLID) = 0;
        *(int*)(v + 0x128) |= 0x80; // effects: EF_NODRAW
        opened++;
    }
    if (opened)
        Log("big battle: %d doors and glasses out of the way", opened);
}

// the soldiers alive, and how long the last ones held from the first hit on: 20 looks a second, enough for "at the first hit" or not
struct BbSoldier { void* monster; unsigned char* v; float health, hit, tough, hard; bool common; V3 at; float since; V3 from; float turn; bool goes; int nowhere; };
// those who go through their own side now, by the entity's number
static unsigned char g_bbThrough[4096], g_bbGoes[4096]; // (g_bbGoes: those who go on, blind to who is far)
static unsigned char* g_bbEdicts = nullptr; // nullptr = nobody does
static const float BB_STUCK = 0.8f, BB_THROUGH = 1.5f, BB_CLOSE = 400.0f, BB_GOES = 4.0f, BB_STEP = 300.0f, BB_SHOOTS = 5.0f, BB_ARRIVED = 10.0f;
static int BbNumber(void* e) { return (int)(((unsigned char*)e - g_bbEdicts) / 0x374); }
static std::vector<BbSoldier> g_bbAlive;
static float g_bbHeld = 0, g_bbTheirTough = 0, g_bbTheirHard = 0; // sums, of those who fell
static int g_bbHeldOf = 0, g_bbOut = 0; // (g_bbOut: fallen in this match)
static void BbCameOut(int monster) // (custom_enemies.inl, HookedMonsterBorn)
{
    if (!monster || !BigBattle())
        return;
    unsigned char* v = *(unsigned char**)(monster + 8);
    if (Readable(v, 0x240))
        g_bbAlive.push_back({ (void*)monster, v, F<float>(v, EV_HEALTH), 0, g_bbTough, g_bbHard, g_bbCommon, F<V3>(v, EV_ORIGIN), Now(), F<V3>(v, EV_ORIGIN), Now() + BB_SHOOTS + rand() % 30 * 0.1f, false, 0 });
}

// its turn to go on: the way it was on when it saw somebody, or the next step of its route when it's there (or can't get there)
static const DWORD MP_HS_STATE = 0x1134f480, MP_HS_NEXT_STEP = 0x11352d70;
static const int HS_MIND = 0x1294, HS_MACHINE = 0x1d5c, HS_GOAL = 0x132c, HS_WALKS = 2, HS_IDLE = 4, HS_DECIDES = 6, HS_SHOOTS = 7;
static void BbGoOn(void* monster, bool nowhere)
{
    unsigned char* m = (unsigned char*)monster;
    unsigned char* mind = Readable(m + HS_MIND, 0xb0) ? *(unsigned char**)(m + HS_MIND) : nullptr;
    void** machine = mind && Readable(mind + HS_MACHINE, 4) && *(void**)(mind + 0x1d60) == monster ? *(void***)(mind + HS_MACHINE) : nullptr;
    void* state = machine && Readable(machine, 0x44) ? machine[1] : nullptr;
    if (!state || !Readable(state, 4) || !Readable(*(void**)state, 0x20))
        return;
    int is = ((int(__fastcall*)(void*))(*(void***)state)[3])(state);
    if (is != HS_IDLE && is != HS_DECIDES && is != HS_SHOOTS) // (throwing a grenade, falling back, on its way already)
        return;
    V3 goal = *(V3*)(m + HS_GOAL), at = F<V3>(*(unsigned char**)(m + 8), EV_ORIGIN);
    bool way = !nowhere && (goal.x || goal.y) && Len(goal - at) > 60;
    if (!way && !(((int(__fastcall*)(void*))(MP_HS_NEXT_STEP + g_mpDelta))(mind) & 255))
        return; // (its route is over: from idle it goes for a player)
    ((void(__fastcall*)(void*, void*, int))(MP_HS_STATE + g_mpDelta))(machine, nullptr, HS_WALKS);
}

static void BbWatch()
{
    float now = Now(), held = 0, tough = 0, hard = 0;
    int of = 0;
    static float last = 0;
    if (now < last) // (another match: those entities are gone)
        g_bbAlive.clear(), g_bbOut = 0;
    last = now;
    g_bbEdicts = (unsigned char*)SfEdictOf(0);
    memset(g_bbThrough, 0, sizeof(g_bbThrough)), memset(g_bbGoes, 0, sizeof(g_bbGoes));
    for (size_t i = 0; i < g_bbAlive.size();)
    {
        BbSoldier& s = g_bbAlive[i];
        void* e = *(void**)(s.v + 0x238);
        bool here = e && Readable(e, 0x84) && !*(int*)e && *(void**)((unsigned char*)e + 0x80) == s.monster;
        float health = here ? F<float>(s.v, EV_HEALTH) : 0;
        if (health < s.health && !s.hit)
            s.hit = now;
        if (health > 0 && !F<int>(s.v, EV_DEADFLAG) && now >= s.hit)
        {
            if (Len2D(F<V3>(s.v, EV_ORIGIN) - s.at) > 30 || now < s.since)
            {
                s.at = F<V3>(s.v, EV_ORIGIN), s.since = now;
                if (!s.goes) // (its seconds of shooting are counted from where it stops: it went on as soon as it saw somebody)
                    s.turn = (std::max)(s.turn, now + BB_SHOOTS + rand() % 30 * 0.1f);
            }
            int n = now - s.since > BB_STUCK && now - s.since < BB_STUCK + BB_THROUGH ? BbNumber(e) : 0;
            if (n > 0 && n < (int)sizeof(g_bbThrough))
                g_bbThrough[n] = 1;
            else if (now - s.since > 2 * BB_THROUGH + BB_STUCK) // (another try)
                s.since = now;
            float gone = s.goes ? Len2D(F<V3>(s.v, EV_ORIGIN) - s.from) : 0;
            if (now >= s.turn || gone > BB_STEP) // (it takes up to a second to give up whom it was shooting at)
            {
                bool far_ = !s.goes || gone > 60;
                if (s.goes)
                    s.nowhere = far_ ? 0 : s.nowhere + 1;
                s.goes = !s.goes, s.from = F<V3>(s.v, EV_ORIGIN);
                if (s.goes)
                    BbGoOn(s.monster, s.nowhere % 3 == 2);
                s.turn = now + (s.goes ? BB_GOES : far_ ? BB_SHOOTS + rand() % 30 * 0.1f : BB_ARRIVED);
            }
            n = BbNumber(e);
            if (s.goes && n > 0 && n < (int)sizeof(g_bbGoes))
                g_bbGoes[n] = 1;
            i++;
            continue;
        }
        if (here && s.common) // (gone without a body: the round is over)
            held += (std::max)(0.0f, (std::min)(now - s.hit, 6.0f)), tough += s.tough, hard += s.hard, of++, g_bbOut++;
        g_bbAlive.erase(g_bbAlive.begin() + i);
    }
    if (of < 6) // (all of them in one go: the game, as the round ends)
        g_bbHeld += held, g_bbTheirTough += tough, g_bbTheirHard += hard, g_bbHeldOf += of;
}

// how it has gone in the last BB_WINDOW seconds, against how it should
typedef int(__cdecl* ShouldCollideFn)(void*, void*);
static ShouldCollideFn g_shouldCollide = nullptr;
static int __cdecl HookedShouldCollide(void* a, void* b) // (the engine asks it of every two whose boxes meet, in every trace)
{
    if (g_bbEdicts && a && b)
    {
        int m = BbNumber(a), n = BbNumber(b);
        if (m > 32 && n > 32 && m < (int)sizeof(g_bbThrough) && n < (int)sizeof(g_bbThrough) && (g_bbThrough[m] || g_bbThrough[n]))
        {
            unsigned char *v = Vars(a), *w = Vars(b);
            if (v && w && (F<int>(v, EV_FLAGS) & 0x20) && (F<int>(w, EV_FLAGS) & 0x20)) // (FL_MONSTER)
                return 0;
        }
    }
    return g_shouldCollide(a, b);
}

// can a soldier see this one, within that distance? (asked before it shoots, while it does, and as it looks around)
typedef int(__fastcall* HsSeesFn)(void* mind, void* edx, void* target, float range, int through);
static HsSeesFn g_hsSees = nullptr;
static int __fastcall HookedHsSees(void* mind, void* edx, void* target, float range, int through)
{
    if (g_bbEdicts && target)
    {
        unsigned char* me = *(unsigned char**)((unsigned char*)mind + 0x1d60);
        unsigned char *v = me ? *(unsigned char**)(me + 8) : nullptr, *w = *(unsigned char**)((unsigned char*)target + 8);
        int n = v && w ? BbNumber(*(void**)(v + 0x238)) : 0;
        if (n > 0 && n < (int)sizeof(g_bbGoes) && g_bbGoes[n] && Len(F<V3>(v, EV_ORIGIN) - F<V3>(w, EV_ORIGIN)) > BB_CLOSE)
            return 0;
    }
    return g_hsSees(mind, edx, target, range, through);
}

static void BbPace(int down)
{
    static float from = 0;
    static int fell = 0;
    float now = Now();
    auto again = [&]() { from = now, fell = g_bbFell, g_bbHeld = g_bbTheirTough = g_bbTheirHard = 0, g_bbHeldOf = 0; };
    if (from <= 0 || now < from)
        again();
    if (now - from < BB_WINDOW || g_bbHeldOf < (std::max)(2, (std::min)(g_bbPeople, 5)))
    {
        if (now - from > 3 * BB_WINDOW && !g_bbHeldOf) // (between rounds)
            from = 0;
        return;
    }
    float held = g_bbHeld / g_bbHeldOf, falls = (g_bbFell - fell) / (g_bbPeople * (now - from) / BB_FALL_EVERY);
    const bool few = g_bbHeldOf < 0.45f * g_bbPeople * (now - from) / BB_KILL_EVERY; // (a round would never end)
    // from what those who fell had, not from what the next ones would get: a change is seen some 20 s later, and by then it had been made
    // five times (50 times the table's health, with 2.5 times enough)
    const bool weak = falls < 0.5f && !few && held < BB_HELD * 1.8f; // (they fall as they should and hurt nobody: they need longer to)
    g_bbTough = g_bbTheirTough / g_bbHeldOf * (held < 0.3f ? 2.5f : held < 0.8f ? 1.7f : held < BB_HELD * 0.6f || weak ? 1.3f : few || held > BB_HELD * 1.8f ? 0.75f : 1.0f);
    float hard = g_bbTheirHard / g_bbHeldOf;
    if (falls > 1.4f || held > 0.8f) // (one who falls at the first hit doesn't shoot, whatever its shots are worth)
        g_bbHard = hard * (falls > 2.5f ? 0.6f : falls > 1.4f ? 0.8f : falls < 0.3f ? 1.4f : falls < 0.7f ? 1.2f : 1.0f);
    g_bbTough = (std::max)(0.5f, (std::min)(60.0f, g_bbTough)), g_bbHard = (std::max)(0.3f, (std::min)(4.0f, g_bbHard));
    Log("big battle: in %.0f s %d soldiers fell, %.1f s after the first hit, and %d of %d people did (%d down now): health x%.2f, damage x%.2f", now - from,
        g_bbHeldOf, held, g_bbFell - fell, g_bbPeople, down, g_bbTough, g_bbHard);
    again();
}

// buying at the base: the signal a buy zone gives while it's touched (player +0xe84 bit 0), again in every frame
static void BbBuying()
{
    static std::string map;
    static V3 lo, hi;
    static int places = 0;
    if (map != CeMapName())
    {
        map = CeMapName(), places = 0, lo = { 1e6f, 1e6f, 1e6f }, hi = { -1e6f, -1e6f, -1e6f };
        if (FILE* f = fopen((std::string(g_dir) + "botassist_battles\\zbs_sp_" + map + ".csv").c_str(), "r"))
        {
            char line[200];
            while (fgets(line, sizeof(line), f))
            {
                V3 p{};
                if (sscanf(line, "P,%*d,%f,%f,%f", &p.x, &p.y, &p.z) != 3)
                    continue;
                lo = { (std::min)(lo.x, p.x), (std::min)(lo.y, p.y), (std::min)(lo.z, p.z) }, hi = { (std::max)(hi.x, p.x), (std::max)(hi.y, p.y), (std::max)(hi.z, p.z) };
                places++;
            }
            fclose(f);
        }
        lo = lo - V3{ 150, 150, 80 }, hi = hi + V3{ 150, 150, 80 };
        Log("big battle: the base is a buy zone (%d places)", places);
    }
    for (int i = 1; places && i <= 32; i++)
    {
        void* e = SfEdictOf(i);
        unsigned char *v = e ? Vars(e) : nullptr, *q = v ? (unsigned char*)PrivateOf(e) : nullptr;
        if (!q || !(F<int>(v, EV_FLAGS) & 0x2008) || !Alive(e) || !Readable(q + 0xe84, 4))
            continue;
        V3 o = F<V3>(v, EV_ORIGIN);
        if (o.x > lo.x && o.x < hi.x && o.y > lo.y && o.y < hi.y && o.z > lo.z && o.z < hi.z)
            *(unsigned*)(q + 0xe84) |= 1;
    }
}

static void BigBattleFrame()
{
    if (BigBattle())
        BbBuying();
    static DWORD next = 0, look = 0;
    if ((int)(GetTickCount() - look) < 0)
        return;
    look = GetTickCount() + 50;
    if (!BigBattle())
    {
        g_bbAlive.clear(), g_bbEdicts = nullptr;
        return;
    }
    BbWatch();
    if ((int)(GetTickCount() - next) < 0)
        return;
    next = GetTickCount() + 1000;
    BbOpenWays();
    int people = 0, down = 0;
    for (int i = 1; i <= 32; i++)
    {
        void* e = SfEdictOf(i);
        unsigned char* v = e ? Vars(e) : nullptr;
        bool plays = v && (F<int>(v, EV_FLAGS) & 0x2008) && TeamOf(e) == 2; // (people and AI players)
        people += plays, down += plays && F<int>(v, EV_DEADFLAG) != 0;
    }
    static int before = 0;
    g_bbFell += (std::max)(0, down - before), before = down;
    BbPace(down);
    int* limits = (int*)(MP_SOLDIERS_LIMITS + g_mpDelta);
    if (!people || !Readable(limits, 12) || (people == g_bbPeople && limits[0] == (std::max)(BB_FEWEST, (std::min)(people, BB_SOLDIERS))))
        return;
    g_bbPeople = people;
    if (!g_bbOut) // where the tests ended after two minutes, to begin near it: 32 people shoot at the same one
        g_bbTough = 1 + people * 0.35f, g_bbHard = 1 + people / 16.0f; // (where most battles end up is some 8 to 30 and 3 to 4)
    limits[0] = (std::max)(BB_FEWEST, (std::min)(people, BB_SOLDIERS)), limits[1] = (std::max)(1, (std::min)(people / 4, BB_HEAVIES)), limits[2] = BB_BOSSES;
    Log("big battle: %d play: up to %d soldiers and %d heavies at once", people, limits[0], limits[1]);
}
static void SafeBigBattleFrame()
{
    __try { BigBattleFrame(); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static void __fastcall HookedAirStrikesReset(void* strikes, void*)
{
    for (int i = 0; i <= 32; i++)
        ((float*)((unsigned char*)strikes + AIR_STRIKES_NEXT))[i] = 99999.0f;
}

// How high a strike's missiles come from: 1000 units over whoever calls it (0x11371670), which on nine of our ten maps is beyond the sky, in
// the solid outside the map, and nothing fell. From there down to the first place that is inside: under the sky, or under the roof.
typedef void(__fastcall* AirStrikeFn)(void* strikes, void* edx, unsigned char* player);
static AirStrikeFn g_airStrike;
static const int AIR_STRIKES_PLACE = 0x100; // x, y, z of each player's
static void BbLowerStrike(unsigned char* strikes, unsigned char* player)
{
    typedef int(__cdecl * PointContentsFn)(const float* at);
    auto inside = (PointContentsFn)((void**)(MP_ENGFUNCS + g_mpDelta))[48];
    unsigned char* vars = *(unsigned char**)(player + 8);
    int i = g_IndexOfEdict && vars ? g_IndexOfEdict(*(void**)(vars + 0x238)) : 0;
    if (!inside || i < 1 || i > 32)
        return;
    float* at = (float*)(strikes + AIR_STRIKES_PLACE) + 3 * i;
    float p[3] = { at[0], at[1], at[2] }, floor = at[2] - 1000.0f;
    while (p[2] > floor && inside(p) != -1)
        p[2] -= 16.0f;
    if (p[2] <= floor || p[2] == at[2]) // (nowhere, or it was right)
        return;
    p[2] -= 32.0f;
    if (inside(p) != -1)
        p[2] += 32.0f;
    static bool told = false;
    if (!told)
        Log("big battle: an air strike from %.0f, not %.0f: the sky is lower here", p[2], at[2]);
    told = true;
    at[2] = p[2];
}
static void __fastcall HookedAirStrike(void* strikes, void* edx, unsigned char* player)
{
    g_airStrike(strikes, edx, player);
    __try
    {
        if (BigBattle())
            BbLowerStrike((unsigned char*)strikes, player);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static bool MoveAirStrikes()
{
    // movaps xmm0, [99999.0 x 4]
    unsigned char code[7] = { 0x0f, 0x28, 0x05 };
    *(DWORD*)(code + 3) = 0x11945930 + g_mpDelta;
    static unsigned char table[AIR_STRIKES_SIZE + AIR_STRIKES_ROW + 16];
    for (DWORD at : MP_AIR_STRIKES_USES)
        if (!Readable((void*)(at + g_mpDelta), 4) || *(DWORD*)(at + g_mpDelta) != MP_AIR_STRIKES + g_mpDelta)
            return false;
    if (!DetourChecked(MP_AIR_STRIKES_RESET, code, sizeof(code), (void*)HookedAirStrikesReset, "Human Scenario, 32 players' air strikes"))
        return false;
    memcpy(table, (void*)(MP_AIR_STRIKES + g_mpDelta), AIR_STRIKES_SIZE);
    HookedAirStrikesReset(table, nullptr);
    for (DWORD at : MP_AIR_STRIKES_USES)
    {
        DWORD old, *p = (DWORD*)(at + g_mpDelta);
        if (!VirtualProtect(p, 4, PAGE_EXECUTE_READWRITE, &old))
            return false;
        *p = (DWORD)table;
        VirtualProtect(p, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p, 4);
    }
    return true;
}

// A soldier looks for somebody to shoot one player a turn, 20 turns a second, and every other turn goes to a list of ten other things: with
// 32 players it needs up to 3 s to see who is in front of it, and falls before shooting (one hit in 15 s from 32 soldiers). With more players
// than the mode was made for it looks at more of them each turn, so it needs as long as always.
typedef int(__fastcall* HsLookFn)(void* self, void* edx, float range, unsigned char* all);
static HsLookFn g_hsLook;
static int __fastcall HookedHsLook(void* self, void* edx, float range, unsigned char* all)
{
    int found = 0;
    for (int n = (std::max)(1, *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS) / 8); n > 0; n--)
    {
        found = g_hsLook(self, edx, range, all);
        if (found || *all)
            break;
    }
    return found;
}

typedef void(__fastcall* TrainNextFn)(void*, void*);
static TrainNextFn g_trainNext = nullptr;
static bool HsTrainStays(void* train)
{
    __try
    {
        if (GameMode() != MODE_HS)
            return false;
        unsigned char* v = *(unsigned char**)((unsigned char*)train + 8);
        static float told = -1;
        if (told < 0 || Now() < told)
            Log("Human Scenario: the map's train stays where it is, out of sight (the mode takes the points it goes by)"), told = Now();
        F<V3>(v, EV_VELOCITY) = V3{ 0, 0, 0 };
        F<float>(v, 0x114) = 0;   // nextthink
        F<int>(v, 0x128) |= 0x80; // effects: EF_NODRAW
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}
static void __fastcall HookedTrainNext(void* train, void* edx)
{
    if (!HsTrainStays(train))
        g_trainNext(train, edx);
}

static void InstallBigBattle()
{
    static const unsigned char next[] = { 0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8 };
    g_trainNext = (TrainNextFn)DetourChecked(0x114a66b0, next, sizeof(next), (void*)HookedTrainNext, "Human Scenario, the map's trains");
    static const unsigned char look[] = { 0x55, 0x8b, 0xec, 0x53, 0x8b, 0x5d, 0x0c };
    g_hsLook = (HsLookFn)DetourChecked(0x11351ec0, look, sizeof(look), (void*)HookedHsLook, "Human Scenario, soldiers' look around");
    static const unsigned char places[] = { 0x53, 0x8b, 0xdc, 0x83, 0xec, 0x08 };
    g_bbPlaces = (BbPlacesFn)DetourChecked(MP_SCEN_PLACES, places, sizeof(places), (void*)HookedBbPlaces, "big battle, places");
    static const unsigned char sees[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x50 };
    g_hsSees = (HsSeesFn)DetourChecked(0x113518a0, sees, sizeof(sees), (void*)HookedHsSees, "big battle, what a soldier sees");
    static const unsigned char meet[] = { 0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08 };
    g_shouldCollide = (ShouldCollideFn)DetourChecked(0x113e61f0, meet, sizeof(meet), (void*)HookedShouldCollide, "big battle, soldiers through each other");
    DWORD* vt = (DWORD*)(MP_VT_SOLDIER_MAKER + g_mpDelta);
    bool most = Readable(vt, 16) && vt[2] == MP_SOLDIERS_ALL + g_mpDelta && vt[3] == MP_SOLDIERS_OF + g_mpDelta;
    DWORD old;
    if (g_bbPlaces && most && VirtualProtect(vt + 2, 8, PAGE_READWRITE, &old))
    {
        vt[2] = (DWORD)BbSoldiersAll, vt[3] = (DWORD)BbSoldiersOf;
        VirtualProtect(vt + 2, 8, old, &old);
    }
    bool strikes = MoveAirStrikes();
    static const unsigned char strike[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
    g_airStrike = (AirStrikeFn)DetourChecked(0x11371670, strike, sizeof(strike), (void*)HookedAirStrike, "big battle, how high air strikes come from");
    Log("Human Scenario: the 32nd player's air strikes %s", strikes ? "ok" : "NOT given a place");
    Log("big battle: places %s, how many soldiers %s", g_bbPlaces ? "ok" : "NOT hooked", g_bbPlaces && most ? "ok" : "as they were");
}
