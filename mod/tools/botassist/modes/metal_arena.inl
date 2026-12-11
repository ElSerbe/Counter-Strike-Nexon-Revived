// botassist: Metal Arena (mode 18, PVPVE). Included by botassist.cpp.
//
// The mode (cso.fandom.com/wiki/Metal_Arena): two teams, Blue and Red, each player one of three classes (Rifleman,
// Tanker, Alice) with a fixed set of weapons and four skills (B learns one with the SP of a level, F1-F4 use them).
// Bases are captured by standing near them (more players capture faster, as many of each side: nothing happens); a team
// scores by holding bases, by kills and by killing a Hector; its robots (minions) respawn at its bases. 0 goes back to
// the spawn (3 s, every 3 min), where health, ammo and armour are refilled.
//
// The buy menu (user, 2026-12-11: "when the buy menu opens you can't choose any option"):
// client.dll's CBuySubMenu_PVPVE (Resource/UI/CSO_BuySubMenu_PVPVE.res; "BuySubMenuPVPVEDlg") has four parts (primary,
// secondary, grenade, knife), nine weapon buttons each. Its "check_buyable" refresh (0x02951890, fastcall this) fills
// every part's list (part + 0x54..0x58, 12-byte entries: short weapon id (in-game id), byte "buyable", ...) from the
// class's weapon table (classes2/ma_<class>_wpn.cso: its "weapons" rows, e.g. 19 = MP5, 16 = USP, 2003 = HE grenade,
// 4000 = the default knife) and marks an entry buyable only when the inventory has it (vfunc 0x34) and, for some kinds,
// an item of it that a callback counts (0x02951e40: slot 1..6, active, value <= 6000). A button whose entry isn't
// buyable is disabled (grey, 0x029514e0), so with this server's inventory every button was grey and nothing could be
// chosen. botassist runs the refresh, logs what it got, marks every entry of the class's own table buyable and redraws
// the parts (0x029514e0, thiscall part, 0: the same page). The weapons are still only the class's (its table).
static const DWORD CL_PVPVE_CHECK = 0x02951890, CL_PVPVE_PAGE = 0x029514e0;
typedef void(__fastcall* ClPvpveCheckFn)(void* self);
typedef void(__fastcall* ClPvpvePageFn)(void* part, void* edx, int scroll);
static ClPvpveCheckFn g_clPvpveCheck = nullptr;
static DWORD g_clPvpveDelta = 0;

// Diagnosis (user, 2026-12-11: the menu shows as a dark panel with only the chosen weapon's picture, nothing can be
// clicked, after a while the game picks the MP5): what the menu's children really are. vgui's IPanel (client.dll's
// copy 0x03e3b390): SetPos +0x08 and SetSize +0x10 (0x02c84090), SetVisible +0x48 (0x02c84860), GetChildCount +0x54,
// GetChild +0x58, GetPanel +0x104 with the module name 0x03e3b3a0 (FindChildByName 0x02c7f2a0); Panel: vfunc 0 its
// VPANEL, +0x4c its name, +0xd0 its parent; Nexon's float rect at +0x74..+0x80. GetPos +0x0c, GetSize +0x14 and
// IsVisible +0x4c are guesses from those, so each is called with ESP put back after it (a wrong guess can't unbalance
// the stack).
static int MaSafeCall(void* fn, void* self, int a1, int a2, int a3)
{
    int r = 0;
    __asm {
        mov esi, esp
        push a3
        push a2
        push a1
        mov ecx, self
        call fn
        mov esp, esi
        mov r, eax
    }
    return r;
}

static void MaDumpPanel(void* panel, const char* what, int depth)
{
    void** ip = *(void***)(0x03e3b390 + g_clPvpveDelta);
    const char* module = (const char*)(0x03e3b3a0 + g_clPvpveDelta);
    if (!ip || !panel)
        return;
    void** ipvt = *(void***)ip;
    int vp = MaSafeCall((*(void***)panel)[0], panel, 0, 0, 0);
    int n = MaSafeCall(ipvt[0x54 / 4], ip, vp, 0, 0);
    const char* name = (const char*)MaSafeCall((*(void***)panel)[0x4c / 4], panel, 0, 0, 0);
    int x = -9999, y = -9999, w = -9999, h = -9999;
    MaSafeCall(ipvt[0x0c / 4], ip, vp, (int)&x, (int)&y);
    MaSafeCall(ipvt[0x14 / 4], ip, vp, (int)&w, (int)&h);
    int vis = MaSafeCall(ipvt[0x4c / 4], ip, vp, 0, 0) & 0xff;
    float* f = (float*)((unsigned char*)panel + 0x74);
    Log("Metal Arena buy menu %s%*s'%s' vis %d pos %d,%d size %dx%d rect %.0f,%.0f %.0fx%.0f children %d vt %08X", what,
        depth * 2, "", name && !IsBadStringPtrA(name, 64) ? name : "?", vis, x, y, w, h, f[0], f[1], f[2], f[3], n,
        (DWORD)*(void**)panel - g_clPvpveDelta);
    if (depth >= 2 || n <= 0 || n > 80)
        return;
    for (int i = 0; i < n; i++)
    {
        int cvp = MaSafeCall(ipvt[0x58 / 4], ip, vp, i, 0);
        void* c = (void*)MaSafeCall(ipvt[0x104 / 4], ip, cvp, (int)module, 0);
        if (c)
            MaDumpPanel(c, what, depth + 1);
        else
            Log("Metal Arena buy menu %s%*s(child %d of another module)", what, depth * 2 + 2, "", i);
    }
}

// The cause (dump of 2026-12-11): the .res's own entry "BuySubMenuPVPVEDlg" (ControlName Panel, 21,30 610x426) isn't
// applied to the menu: it is made a child panel of that name, and the menu itself keeps the defaults (vgui 0,0 64x24,
// Nexon rect 0,0 100x100). Nexon's panels draw and clip by that rect, so everything past 100 units was cut off - only
// a corner of the primary slot with the MP5 showed, and no button could be reached. botassist gives the menu the frame's
// size (rect 0,0 610x426, vgui size = rect x the frame's scale) and its code-made children (vgui still 0,0 64x24, rect
// set by the game) their vgui place from their rect.
static void MaSyncFromRect(void** ipvt, void* ip, void* panel, float scale, int depth, int& fixed)
{
    const char* module = (const char*)(0x03e3b3a0 + g_clPvpveDelta);
    int vp = MaSafeCall((*(void***)panel)[0], panel, 0, 0, 0);
    int n = MaSafeCall(ipvt[0x54 / 4], ip, vp, 0, 0);
    if (n <= 0 || n > 120)
        return;
    for (int i = 0; i < n; i++)
    {
        int cvp = MaSafeCall(ipvt[0x58 / 4], ip, vp, i, 0);
        void* c = (void*)MaSafeCall(ipvt[0x104 / 4], ip, cvp, (int)module, 0);
        if (!c)
            continue;
        float* r = (float*)((unsigned char*)c + 0x74);
        int x = -1, y = -1, w = -1, h = -1;
        MaSafeCall(ipvt[0x0c / 4], ip, cvp, (int)&x, (int)&y);
        MaSafeCall(ipvt[0x14 / 4], ip, cvp, (int)&w, (int)&h);
        bool defaultRect = r[0] == 0 && r[1] == 0 && r[2] == 100 && r[3] == 100;
        if (x == 0 && y == 0 && w == 64 && h == 24 && !defaultRect && r[2] > 0 && r[3] > 0)
        {
            MaSafeCall(ipvt[0x08 / 4], ip, cvp, (int)(r[0] * scale + 0.5f), (int)(r[1] * scale + 0.5f));
            MaSafeCall(ipvt[0x10 / 4], ip, cvp, (int)(r[2] * scale + 0.5f), (int)(r[3] * scale + 0.5f));
            fixed++;
        }
        if (depth < 2)
            MaSyncFromRect(ipvt, ip, c, scale, depth + 1, fixed);
    }
}

static void MaFixMenuSize(void* menu)
{
    __try
    {
        void** ip = *(void***)(0x03e3b390 + g_clPvpveDelta);
        if (!ip)
            return;
        void** ipvt = *(void***)ip;
        void* frame = (void*)MaSafeCall((*(void***)menu)[0xd0 / 4], menu, 0, 0, 0);
        if (!frame)
            return;
        float* fr = (float*)((unsigned char*)frame + 0x74);
        if (fr[2] < 1 || fr[3] < 1)
            return;
        // the scale from a control the .res placed (priBG: vgui width / rect width; the frame's own vgui size isn't
        // updated yet when the menu opens)
        void* bg = (void*)((int(__thiscall*)(void*, const char*, int))(0x02c7f2a0 + g_clPvpveDelta))(menu, "priBG", 0);
        if (!bg)
            return;
        int bvp = MaSafeCall((*(void***)bg)[0], bg, 0, 0, 0);
        int bw = 0, bh = 0;
        MaSafeCall(ipvt[0x14 / 4], ip, bvp, (int)&bw, (int)&bh);
        float* br = (float*)((unsigned char*)bg + 0x74);
        if (br[2] < 1 || bw < 1)
            return;
        float scale = bw / br[2];
        int fw = (int)(fr[2] * scale + 0.5f), fh = (int)(fr[3] * scale + 0.5f);
        float* mr = (float*)((unsigned char*)menu + 0x74);
        int mvp = MaSafeCall((*(void***)menu)[0], menu, 0, 0, 0);
        bool was = mr[2] == 100 && mr[3] == 100;
        mr[0] = 0, mr[1] = 0, mr[2] = fr[2], mr[3] = fr[3];
        MaSafeCall(ipvt[0x08 / 4], ip, mvp, 0, 0);
        MaSafeCall(ipvt[0x10 / 4], ip, mvp, fw, fh);
        int fixed = 0;
        MaSyncFromRect(ipvt, ip, menu, scale, 0, fixed);
        static int told = 0;
        if (told++ < 6)
            Log("Metal Arena buy menu: menu given the frame's size %.0fx%.0f (was %s), scale %.2f, %d controls placed from their rect",
                fr[2], fr[3], was ? "100x100" : "already set", scale, fixed);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("Metal Arena buy menu: fixing its size crashed (0x%08lX)", GetExceptionCode());
    }
}

static void MaDumpMenu(void* menu)
{
    static int dumps = 0;
    if (dumps >= 2)
        return;
    dumps++;
    __try
    {
        void* parent = (void*)MaSafeCall((*(void***)menu)[0xd0 / 4], menu, 0, 0, 0);
        if (parent)
            MaDumpPanel(parent, "[frame]", 0);
        else
            MaDumpPanel(menu, "[menu]", 0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("Metal Arena buy menu: listing its controls crashed (0x%08lX)", GetExceptionCode());
    }
}

static void __fastcall HookedClPvpveCheck(void* self)
{
    g_clPvpveCheck(self);
    __try
    {
        unsigned char* menu = (unsigned char*)self;
        if (!menu[0x154])
            return; // not built yet: the refresh did nothing
        static int reports = 0;
        bool tell = reports < 12;
        int total = 0, made = 0;
        for (int i = 0; i < 4; i++)
        {
            unsigned char* part = *(unsigned char**)(menu + 0x144 + i * 4);
            if (!part)
                continue;
            unsigned char* b = *(unsigned char**)(part + 0x54);
            unsigned char* e = *(unsigned char**)(part + 0x58);
            if (!b || e < b || (e - b) % 12 || e - b > 12 * 200)
                continue;
            char line[512];
            int len = 0;
            for (unsigned char* x = b; x < e; x += 12)
            {
                short id = *(short*)x;
                total++;
                if (!x[2])
                {
                    x[2] = 1;
                    made++;
                }
                if (tell && len < (int)sizeof(line) - 16)
                    len += sprintf_s(line + len, sizeof(line) - len, " %d", id);
            }
            line[len] = 0;
            if (tell)
                Log("Metal Arena buy menu: part %d (%s):%s", i, i == 0 ? "primary" : i == 1 ? "secondary" : i == 2 ? "grenade" : "knife",
                    len ? line : " (empty)");
            ((ClPvpvePageFn)(CL_PVPVE_PAGE + g_clPvpveDelta))(part, nullptr, 0);
        }
        if (tell)
        {
            reports++;
            Log("Metal Arena buy menu: %d weapons of the class, %d were not buyable (made buyable)", total, made);
        }
        MaFixMenuSize(self);
        MaDumpMenu(self);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static bool told = false;
        if (!told)
        {
            told = true;
            Log("Metal Arena buy menu: reading its lists crashed: left as the game made it");
        }
    }
}

// once client.dll is there: the refresh hooked if the code is the expected one
static void FixMetalArenaBuyMenu(HMODULE client)
{
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)client + ((IMAGE_DOS_HEADER*)client)->e_lfanew);
    g_clPvpveDelta = (DWORD)client - nt->OptionalHeader.ImageBase;
    unsigned char* fn = (unsigned char*)(CL_PVPVE_CHECK + g_clPvpveDelta);
    unsigned char* page = (unsigned char*)(CL_PVPVE_PAGE + g_clPvpveDelta);
    static const unsigned char want[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x48, 0x53, 0x8b, 0xd9 };
    static const unsigned char wantPage[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x28, 0x53, 0x8b, 0xd9 };
    if (!Readable(fn, sizeof(want)) || memcmp(fn, want, sizeof(want)) || !Readable(page, sizeof(wantPage)) ||
        memcmp(page, wantPage, sizeof(wantPage)))
    {
        Log("Metal Arena buy menu: client.dll isn't the expected one: left as it is");
        return;
    }
    g_clPvpveCheck = (ClPvpveCheckFn)DetourCdecl(fn, 6, (void*)HookedClPvpveCheck);
    Log("Metal Arena buy menu: %s", g_clPvpveCheck ? "every weapon of the class can be chosen" : "hook failed");
}

// ---------------------------------------------------------------- the bots
// mp.dll (CSOGameRulesPVPVE, the client command handler 0x11433090):
//   - "selpvpve n|h|m" picks the class (0x114305f0): n Rifleman (class 0), h Tanker (1), m Alice (2); player +0x200c.
//     The game then gives the class's character (+0xcd4, 0x23..0x28 by team) and its weapons (0x11430b40).
//   - "pvpveup <skill>" learns a skill with a skill point: skills 0-3 Rifleman's, 4-7 Tanker's, 8-11 Alice's (the class
//     tables' "skill" rows; the fourth one from level 6); player +0x2051 level, +0x2052 skill points left, +0x2064 + skill
//     its slot, +0x2070 + slot its level.
//   - "pvpvesk <skill>" uses a learned active skill (0x11435320: it checks the cooldown itself), "pvpveret" goes back to
//     the spawn (every 3 minutes). Active skills (its switch): 1 accuracy up and 3 nuclear missile (Rifleman), 6 tank and
//     7 charge (Tanker), 8 heal, 9 totem and 11 stealth (Alice); 0 critical, 2 explosion up, 4 absorb, 5 stun and 10
//     active defence are passive. The fourth skill of each class (3, 7, 11) from level 6 (then 11, 16), the others 0/2/4.
//   - The character: selpvpve calls HandleMenu_ChooseAppearance (0x113f2cb0) with 0x23 + class * 2 (+1 for CT); the
//     bots' own code gives them their profile's character again when they spawn (user, 2026-12-11: "the bots don't wear
//     the skins"), so botassist puts the class's one back whenever it isn't the one worn.
//   - The bases are "spawnmachine" entities (CSpawnMachine, MachineThink 0x11386040): private +0x6c the team holding
//     it (0 nobody, 1 Red/TER, 2 Blue/CT), +0xb0 its number, +0xbe/+0xbf the capture of CT/TER (0..100, taken at 70).
//     Players within 197 u count (sqrt of 38750), each side's count against the other's.
// botassist: each bot picks a class (by its personality, evening out its team), learns a skill whenever it has a point,
// uses its skills on enemies it sees, goes back to the spawn when hurt, takes one primary and one pistol of its class each
// life, shoots the other team's robots and Hector, and goes where MaAssign sends it: defending a base being taken, taking
// one the team doesn't hold (shared out over them), guarding; with nothing to do the game's AI hunts. On the way it
// fights the enemies it meets (the game's AI, outside a base's circle), helps teammates who see one nearby and now and
// then takes a detour instead of the straight road.
static const int MODE_MA = 18;
static const float MA_RADIUS = 150.0f; // inside the capture circle (197 u) with room to move
struct MaBase
{
    void* ent;
    V3 pos;
    int team, id, ct, ter;
};
struct MaBot
{
    int level = -1;     // g_nav.level the class was picked on
    char cls = 0;
    float nextSkill = 0, nextUse = 0, nextRet = 0, nextPick = 0, nextLook = 0;
    int skillTry = 0;
    float nextLookCheck = 0;
    void* base = nullptr;
    V3 spot{};
    float spotUntil = 0;
    GdmBot walk;
    // weapons (one primary and one secondary of the class's table, drawn when the class is picked) given once a life
    int primary = 0, secondary = 0;
    bool armed = false;
    float lastThink = -100, aliveSince = 0, armTries = 0;
    // a robot (minion) or Hector it shoots when no enemy player is in sight
    void* minion = nullptr;
    float nextMinionScan = 0, aimPitch = 0, aimYaw = 0, aimAt = 0;
    bool aimPitchSet = false, aimOn = false;
    int fireTick = 0;
    // the way to its base: now and then a detour point off the straight line (not every bot on the same road)
    void* viaFor = nullptr;
    V3 via{};
    bool hasVia = false;
    float viaUntil = 0, viaAt = -100;
    void* helping = nullptr; // the enemy a teammate saw that it goes for
    float enemyDist = 1e9f;  // the nearest enemy player in sight (MaEnemyInSight)
    float minionDist = 1e9f;
    float nextAmmo = 0, ammoRetAt = -100, nextDiag = 0;
    int armFails = 0;
    // the game's AI sent to the goal (MaGoTo): the last order, failed orders, botassist's own walk until
    float goAt = -100, ownWalkUntil = -100, goFailAt = -100;
    int goFails = 0;
    float deadSince = -1, nextSel = 0; // dead in the match (MaDeadWatch: its class picked again)
    // botassist's walk (MaMove): a lane of its own beside the path, a side step while it shoots a robot, a wall escape
    float lane = 0, laneUntil = -100, laneAt = -100, strafeUntil = 0;
    int strafeDir = 1;
    V3 wallPos{};
    float wallAt = -100, escUntil = -100;
    int wallHits = 0;
    V3 esc{};
    V3 minionAt{};                       // the robot it shoots (MaMove: kept at a distance)
    float waitSince = -1, waitDone = -100; // waiting for the teammate going to the same base (MaMove)
    float friendlySince = -1;          // aiming at its own side (MaFriendlyFire)
};
static std::map<void*, MaBot> g_maBots;
static std::map<void*, int> g_maTurretTeam; // a base turret (pvpve_turret) -> its team, by the nearest spawn point
static std::map<void*, int> g_maHector;     // Hector -> its side (the nearest spawn point's team)
static std::vector<MaBase> g_maBases;
static float g_maBasesAt = -100;
static int g_maLevel = -1;
static std::map<void*, void*> g_maTask;     // bot -> its base (MaAssign)
static std::map<void*, int> g_maTaskPrio;   // bot -> 0 defending, 1 taking, 2 guarding
// enemies a bot of the team sees (for its teammates nearby to come and help)
struct MaContact
{
    V3 pos;
    int team; // the team that saw it
    float at;
    void* enemy;
};
static std::vector<MaContact> g_maContacts;
static void MaUpdateMonsters();

static void MaUpdateBases()
{
    float now = Now();
    if (g_maLevel != g_nav.level)
    {
        g_maLevel = g_nav.level;
        g_maBots.clear();
        g_maBasesAt = -100;
        g_maTask.clear();
        g_maTaskPrio.clear();
        g_maContacts.clear();
        g_maTurretTeam.clear();
        g_maHector.clear();
    }
    if (now - g_maBasesAt < 0.5f && now >= g_maBasesAt)
        return;
    g_maBasesAt = now;
    g_maBases.clear();
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (strcmp(ClassName(e), "spawnmachine"))
            return;
        unsigned char* m = (unsigned char*)PrivateOf(e);
        if (!m || !Readable(m, 0xc0))
            return;
        MaBase b;
        b.ent = e;
        b.pos = Origin(e);
        b.team = *(int*)(m + 0x6c);
        b.id = (char)m[0xb0];
        b.ct = (char)m[0xbe];
        b.ter = (char)m[0xbf];
        g_maBases.push_back(b);
    });
    static int reports = 0;
    static float nextLog = 0;
    if (reports < 40 && now >= nextLog)
    {
        reports++;
        nextLog = now + 20.0f;
        char line[256];
        int len = 0;
        line[0] = 0;
        for (auto& b : g_maBases)
            if (len < (int)sizeof(line) - 40)
                len += sprintf_s(line + len, sizeof(line) - len, " #%d %s (Red %d, Blue %d)", b.id,
                                 b.team == 1 ? "Red" : b.team == 2 ? "Blue" : "free", b.ter, b.ct);
        Log("Metal Arena: %d bases:%s", (int)g_maBases.size(), len ? line : "");
    }
    MaUpdateMonsters();
}

// The robots (minions) and Hector: monsters (FL_MONSTER) the bases spawn (MachineThink 0x11386040: the monster
// manager's spawn 0x113631a0 with the base's team, then the base's number written at private +0x1341). The log of the
// first test (2026-12-11): the robots are "monster_entity" (models/monster/minion1.mdl) with pev->team 1 (Red) or 2
// (Blue), the team of the base that made them; the bases' guns "pvpve_turret" (models/guardian.mdl, team 0) aren't
// robots and are left alone. The team is read every time: the game reuses a dead robot's entity for a new one, maybe of
// the other team (keeping the first one seen made bots spare enemy robots and shoot their own). Hector: see
// MaUpdateMonsters.
struct MaMonster
{
    void* ent;
    int team;
    bool hector;
};
// the team of the spawn point nearest to a place (info_player_start: Blue/CT, info_player_deathmatch: Red/T), 0 if none
// within the range
static int MaSpawnSide(V3 at, float range)
{
    int team = 0;
    float best = range;
    ForEntitiesNear(at, range, [&](void* s) {
        const char* c = ClassName(s);
        int t = !strcmp(c, "info_player_start") ? 2 : !strcmp(c, "info_player_deathmatch") ? 1 : 0;
        float d = Len(Origin(s) - at);
        if (t && d < best)
            best = d, team = t;
    });
    return team;
}
static std::vector<MaMonster> g_maMonsters;
// Hector (user, tests of a762a50 and 65817e5): one stands by each side's spawn, a defender for the players coming out
// (killing it doesn't win the match): its side is the nearest spawn point's (its pev->team is 0), so its own side's bots
// leave it alone; its health is the game's (x0.45 was far too little). The other side's Hector is only shot when near.
static void MaUpdateMonsters()
{
    g_maMonsters.clear();
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!IsLivingMonster(e) || strcmp(ClassName(e), "monster_entity"))
            return;
        unsigned char* v = Vars(e);
        const char* model = Str(F<int>(v, 0xc8));
        int evTeam = F<int>(v, EV_TEAM), team = 0;
        bool hector = model && strstr(model, "hector");
        if (hector)
        {
            auto h = g_maHector.find(e);
            if (h == g_maHector.end())
            {
                team = evTeam == 1 || evTeam == 2 ? evTeam : MaSpawnSide(Origin(e), 1e5f);
                g_maHector[e] = team;
                static int told = 0;
                if (told++ < 6)
                    Log("Metal Arena: Hector at (%.0f %.0f %.0f), health %.0f, stands for %s", Origin(e).x, Origin(e).y,
                        Origin(e).z, F<float>(v, EV_HEALTH), team == 1 ? "Red" : team == 2 ? "Blue" : "nobody known");
            }
            else
                team = h->second;
            if (!team)
                return; // a side not known: never shot
        }
        else if (evTeam == 1 || evTeam == 2)
            team = evTeam;
        else
            return; // a robot with no team: not shot
        g_maMonsters.push_back({ e, team, hector });
    });
}

// Who goes where (user, 2026-12-11: "they all go to the same objective at once instead of spreading over the map";
// "when a base is being taken, someone should go and defend it"), every second for each team: first the team's bases
// the enemy is taking or standing at (as many defenders as enemies there + 1, at least 2, at most 4), then the bases it
// doesn't hold (2 each, 3 with enemies there), each to the nearest free bots (its current one counts 600 u nearer, so
// bots don't swap back and forth); the rest spread over the bases it doesn't hold, one more each in turn, and with
// every base held and quiet: one bot guarding each base, the others hunting (the game's AI).
static float g_maTaskAt = -100;
static void MaAssign()
{
    float now = Now();
    if (now - g_maTaskAt < 1.0f && now >= g_maTaskAt)
        return;
    g_maTaskAt = now;
    std::map<void*, void*> prev;
    prev.swap(g_maTask);
    g_maTaskPrio.clear();
    for (int team = 1; team <= 2; team++)
    {
        std::vector<void*> bots;
        for (auto& kv : g_maBots)
            if (kv.second.cls && Alive(kv.first) && TeamOf(kv.first) == team)
                bots.push_back(kv.first);
        if (bots.empty())
            continue;
        struct Task
        {
            const MaBase* b;
            int need, prio;
        };
        std::vector<Task> tasks;
        for (auto& b : g_maBases)
        {
            int enemies = 0;
            ForEntitiesNear(b.pos, 500.0f, [&](void* e) {
                if ((F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && Alive(e) && TeamOf(e) && TeamOf(e) != team)
                    enemies++;
            });
            int enemyTaking = team == 2 ? b.ter : b.ct;
            if (b.team == team && (enemyTaking > 0 || enemies > 0))
                tasks.push_back({ &b, max(2, min(4, enemies + 1)), 0 });
            else if (b.team != team)
                tasks.push_back({ &b, enemies ? 4 : 3, 1 });
        }
        // In groups (user, test of 65817e5: "push together, they go one alone, two alone"): at most one base to take for
        // every 4 bots of the team (at least one), the nearest to the team's bots; 3 bots each, 4 with enemies there.
        {
            size_t keep = bots.size() >= 8 ? bots.size() / 4 : 1, takes = 0;
            for (auto& t : tasks)
                takes += t.prio == 1;
            if (takes > keep)
            {
                auto spread = [&](const Task& t) {
                    float sum = 0;
                    for (void* bot : bots)
                        sum += Len(Origin(bot) - t.b->pos);
                    return sum;
                };
                std::vector<std::pair<float, const MaBase*>> order;
                for (auto& t : tasks)
                    if (t.prio == 1)
                        order.push_back({ spread(t), t.b });
                std::sort(order.begin(), order.end(),
                          [](const std::pair<float, const MaBase*>& a, const std::pair<float, const MaBase*>& c) { return a.first < c.first; });
                std::set<const MaBase*> kept;
                for (size_t k = 0; k < keep; k++)
                    kept.insert(order[k].second);
                tasks.erase(std::remove_if(tasks.begin(), tasks.end(), [&](const Task& t) { return t.prio == 1 && !kept.count(t.b); }),
                            tasks.end());
            }
        }
        std::set<void*> idle(bots.begin(), bots.end());
        auto cost = [&](void* bot, const MaBase* b) {
            float d = Len(Origin(bot) - b->pos);
            auto it = prev.find(bot);
            if (it != prev.end() && it->second == b->ent)
                d -= 600.0f;
            return d;
        };
        auto fill = [&](Task& t, int want) {
            for (int k = 0; k < want && !idle.empty(); k++)
            {
                void* best = nullptr;
                float bestC = 1e30f;
                for (void* bot : idle)
                {
                    float c = cost(bot, t.b);
                    if (c < bestC)
                        bestC = c, best = bot;
                }
                g_maTask[best] = t.b->ent;
                g_maTaskPrio[best] = t.prio;
                idle.erase(best);
            }
        };
        for (int prio = 0; prio <= 1; prio++)
            for (auto& t : tasks)
                if (t.prio == prio)
                    fill(t, t.need);
        // the rest: one more on each base to take, in turn
        bool any = false;
        for (auto& t : tasks)
            any |= t.prio == 1;
        while (any && !idle.empty())
            for (auto& t : tasks)
                if (t.prio == 1 && !idle.empty())
                    fill(t, 1);
        if (!any)
            for (auto& b : g_maBases)
            {
                if (idle.empty())
                    break;
                bool taken = false;
                for (auto& kv : g_maTask)
                    taken |= kv.second == b.ent;
                if (!taken)
                {
                    Task t{ &b, 1, 2 };
                    fill(t, 1);
                }
            }
    }
    static float nextLog = 0;
    static int reports = 0;
    if (now >= nextLog && reports < 30 && !g_maTask.empty())
    {
        nextLog = now + 30.0f;
        reports++;
        std::map<int, int> per;
        for (auto& kv : g_maTask)
            for (auto& b : g_maBases)
                if (b.ent == kv.second)
                    per[b.id * 10 + TeamOf(kv.first)]++;
        char line[256];
        int len = 0;
        line[0] = 0;
        for (auto& kv : per)
            if (len < (int)sizeof(line) - 30)
                len += sprintf_s(line + len, sizeof(line) - len, " #%d: %d %s", kv.first / 10, kv.second, kv.first % 10 == 1 ? "Red" : "Blue");
        Log("Metal Arena: bots sent to bases:%s (the others hunt)", line);
    }
}

// the class's weapons (classes2/ma_<class>_wpn.cso, "weapons" rows: in-game weapon ids, primaries then pistols then
// grenades and knives; the Tanker has no pistol)
static const int MA_PRI[3][17] = {
    { 19, 104, 116, 82, 31, 42, 22, 69, 80, 28, 55, 81, 87, 128, 101, 133, 75 },
    { 19, 104, 82, 5, 39, 88, 111, 59, 125, 76 },
    { 19, 104, 82, 20, 52, 41, 73, 45, 109, 77, 79, 129, 96, 106, 115, 134 },
};
static const int MA_SND[3][17] = {
    { 1, 10, 11, 16, 17, 26, 46, 56, 67, 70, 78, 84, 85, 86, 97, 99, 114 },
    { 0 },
    { 1, 11, 16, 17, 26, 46, 56, 84, 85, 86, 97, 99, 114, 130 },
};
static int MaDraw(const int* list, int n)
{
    int count = 0;
    while (count < n && list[count])
        count++;
    return count ? list[rand() % count] : 0;
}
// the weapon's entity class from its in-game id: mp.dll's weapon table (the getter 0x121d3d18; vfunc +4 by id, +0xc
// its "weapon_<name>"; GiveNamedItem gives that, as the game's own code does)
static const char* MaWeaponClass(int id)
{
    if (id <= 0)
        return nullptr;
    __try
    {
        typedef void*(__cdecl * MgrFn)();
        MgrFn get = *(MgrFn*)(0x121d3d18 + g_mpDelta);
        void* mgr = get ? get() : nullptr;
        if (!mgr)
            return nullptr;
        typedef unsigned char*(__fastcall * InfoFn)(void*, void*, int);
        unsigned char* info = ((InfoFn)(*(void***)mgr)[1])(mgr, nullptr, id);
        if (!info)
            return nullptr;
        const char* name = *(const char**)(info + 0xc);
        if (!name || IsBadStringPtrA(name, 64) || strncmp(name, "weapon_", 7))
            return nullptr;
        return name;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
}
// a new life: the drawn primary and secondary instead of what the game gave (the class's defaults: MP5, USP)
static void MaArm(void* bot, MaBot& z)
{
    void* pl = PrivateOf(bot);
    if (!pl)
        return;
    const char* pri = MaWeaponClass(z.primary);
    const char* snd = MaWeaponClass(z.secondary);
    std::string had1 = SlotClass(bot, 1), had2 = SlotClass(bot, 2);
    if (pri && had1 != pri && FreeSlot(bot, 1))
        ((GiveNamedItemFn)(MP_GIVENAMEDITEM + g_mpDelta))(pl, nullptr, pri, 1);
    if (snd && had2 != snd && FreeSlot(bot, 2))
        ((GiveNamedItemFn)(MP_GIVENAMEDITEM + g_mpDelta))(pl, nullptr, snd, 1);
    FakeCommand(bot, "slot1");
    static int reports = 0;
    if (reports++ < 40)
        Log("Metal Arena: bot '%s' takes %s (%d) and %s (%d): now %s / %s", String(F<int>(Vars(bot), EV_NETNAME)),
            pri ? pri : "-", z.primary, snd ? snd : "-", z.secondary, SlotClass(bot, 1).c_str(), SlotClass(bot, 2).c_str());
}

// A gun of the bot's inventory slot (1 primary, 2 pistol): its class, the rounds in it and in reserve (the item's ammo
// type +0x158, clip +0x160; the player's reserve per type at +0x1034); null when the slot is empty.
static const char* MaGun(void* bot, int slot, int* clip, int* reserve, int* type)
{
    __try
    {
        unsigned char* pl = (unsigned char*)PrivateOf(bot);
        unsigned char* it = pl ? ItemHandle(pl + PLAYER_ITEMS + 16 * slot) : nullptr;
        if (!it)
            return nullptr;
        *type = *(int*)(it + 0x158);
        *clip = *(int*)(it + 0x160);
        *reserve = *type > 0 && *type < 0x102 ? *(int*)(pl + PLAYER_AMMO + 4 * *type) : 0;
        unsigned char* pev = *(unsigned char**)(it + 8);
        const char* cls = pev && Readable(pev, 4) ? String(*(int*)pev) : nullptr;
        return cls && !strncmp(cls, "weapon_", 7) ? cls : nullptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
}

// Ammo (user, 2026-12-11: "some of them go with the knife"): in Metal Arena ammo isn't refilled ("#CSO_PVPVE_AmmoEmpty",
// "#CSO_PVPVE_GoBackAmmo": a player goes back to the spawn with 0), so the bots ran dry and the game's AI took the knife.
// Once a second: both guns empty (or the primary empty and no pistol): back to the spawn ("pvpveret", every 3 minutes);
// still empty 4 s later (the return was cooling down): the primary's reserve filled again, as the spawn would. A gun
// with rounds while the knife is in hand and no enemy close: drawn again. A primary the game didn't give (the first
// test: weapon_m79 gave nothing, the bot had only its knife): another one of the class's table, at most 3 tries.
static void MaAmmo(void* bot, MaBot& z, float now)
{
    if (now < z.nextAmmo)
        return;
    z.nextAmmo = now + 1.0f;
    int c1 = 0, r1 = 0, t1 = 0, c2 = 0, r2 = 0, t2 = 0;
    const char* g1 = MaGun(bot, 1, &c1, &r1, &t1);
    const char* g2 = MaGun(bot, 2, &c2, &r2, &t2);
    if (!g1 && z.armed && z.armFails < 3 && now - z.aliveSince > 2.0f)
    {
        static std::set<int> broken;
        broken.insert(z.primary);
        int ci = z.cls == 'n' ? 0 : z.cls == 'h' ? 1 : 2;
        for (int k = 0; k < 10 && broken.count(z.primary); k++)
            z.primary = MaDraw(MA_PRI[ci], 17);
        if (broken.count(z.primary))
            z.primary = 19; // the MP5 every class has
        z.armFails++;
        MaArm(bot, z);
        return;
    }
    bool dry1 = !g1 || c1 + r1 <= 0, dry2 = !g2 || c2 + r2 <= 0;
    if (dry1 && dry2 && g1)
    {
        if (now - z.ammoRetAt > 30.0f)
        {
            z.ammoRetAt = now;
            FakeCommand(bot, "pvpveret");
        }
        else if (now - z.ammoRetAt > 4.0f && t1 > 0 && t1 < 0x102)
        {
            unsigned char* pl = (unsigned char*)PrivateOf(bot);
            *(int*)(pl + PLAYER_AMMO + 4 * t1) = 120;
            FakeCommand(bot, g1);
            static int told = 0;
            if (told++ < 20)
                Log("Metal Arena: bot '%s' out of ammo and its return cooling down: %s refilled",
                    String(F<int>(Vars(bot), EV_NETNAME)), g1);
        }
        return;
    }
    const char* m = String(F<int>(Vars(bot), EV_WEAPONMODEL));
    bool knife = m && (strstr(m, "knife") || strstr(m, "axe") || strstr(m, "machete") || strstr(m, "hammer") || strstr(m, "sword"));
    if (knife && z.enemyDist > 250.0f)
    {
        const char* draw = !dry1 ? g1 : !dry2 ? g2 : nullptr;
        if (draw)
            FakeCommand(bot, draw);
    }
}

// the class: Tanker for the careful, Alice for team players, Rifleman for the rest, evening out the team (no more than
// half of it in one class)
static char MaPickClass(void* bot)
{
    const Personality& ps = PersonalityOf(bot);
    int team = TeamOf(bot);
    int count[3] = { 0, 0, 0 }, mates = 0;
    for (auto& kv : g_maBots)
        if (kv.first != bot && kv.second.cls && TeamOf(kv.first) == team)
        {
            mates++;
            count[kv.second.cls == 'n' ? 0 : kv.second.cls == 'h' ? 1 : 2]++;
        }
    float score[3] = { 0.5f + ps.aggression, 0.3f + ps.caution, 0.3f + ps.teamwork };
    for (int i = 0; i < 3; i++)
    {
        score[i] += Rnd() * 0.4f - count[i] * 0.35f;
        if (mates >= 2 && count[i] * 2 > mates)
            score[i] -= 5.0f;
    }
    int best = 0;
    for (int i = 1; i < 3; i++)
        if (score[i] > score[best])
            best = i;
    return "nhm"[best];
}

// UpdateBuying for Metal Arena (each frame of a living bot): the class, the skills; no room weapons (the class's own)
static void MaBotThink(void* bot)
{
    MaUpdateBases();
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x20b0))
        return;
    MaBot& z = g_maBots[bot];
    float now = Now();
    if (z.level != g_nav.level)
    {
        z.level = g_nav.level;
        z.cls = MaPickClass(bot);
        char a[2] = { z.cls, 0 };
        FakeCommand(bot, "selpvpve", a);
        Log("Metal Arena: bot '%s' plays %s", String(F<int>(Vars(bot), EV_NETNAME)),
            z.cls == 'n' ? "Rifleman" : z.cls == 'h' ? "Tanker" : "Alice");
        z.nextSkill = now + 2.0f;
        int ci = z.cls == 'n' ? 0 : z.cls == 'h' ? 1 : 2;
        z.primary = MaDraw(MA_PRI[ci], 17);
        z.secondary = MaDraw(MA_SND[ci], 17);
        z.armed = false;
    }
    // a new life (no frame for a second: it was dead): its weapons once it has stood a moment
    if (now - z.lastThink > 1.0f || now < z.lastThink)
    {
        z.armed = false;
        z.aliveSince = now;
        z.armTries = 0;
    }
    z.lastThink = now;
    if (!z.armed && z.cls && now - z.aliveSince > 0.6f && now >= z.armTries)
    {
        MaArm(bot, z);
        z.armed = true;
    }
    int base = z.cls == 'n' ? 0 : z.cls == 'h' ? 4 : 8;
    int clsIndex = z.cls == 'n' ? 0 : z.cls == 'h' ? 1 : 2;
    // the class's character, put back when the game gave the bot another one (its spawn)
    if (now >= z.nextLookCheck && Alive(bot))
    {
        z.nextLookCheck = now + 1.0f;
        int want = 0x23 + clsIndex * 2 + (*(int*)(p + PLAYER_TEAM) == 2 ? 1 : 0);
        int had = *(int*)(p + 0xcd4);
        if (had != want)
        {
            p[0x200c] = (unsigned char)clsIndex;
            *(int*)(p + 0xcd4) = want;
            ((int (*)(void*, int))(0x113f2cb0 + g_mpDelta))(p, want);
            static int told = 0;
            if (told++ < 40)
                Log("Metal Arena: bot '%s' wore character %d, given its class's %d", String(F<int>(Vars(bot), EV_NETNAME)), had, want);
        }
    }
    // a skill point: learn, the active skills first, the fourth one (3, 7, 11) once the level allows it (6, 11, 16)
    if (now >= z.nextSkill && (char)p[0x2052] > 0)
    {
        z.nextSkill = now + 0.5f;
        static const int orders[3][4] = { { 1, 0, 2, 3 }, { 6, 4, 5, 7 }, { 8, 9, 10, 11 } };
        int level = (char)p[0x2051];
        int fourth = base + 3, fourthHas = (char)p[0x2070 + (char)p[0x2064 + fourth]];
        int fourthNeeds = fourthHas == 0 ? 6 : fourthHas == 1 ? 11 : 16;
        int skill = level >= fourthNeeds && fourthHas < 3 ? fourth : orders[clsIndex][z.skillTry++ % 3];
        char a[8];
        sprintf_s(a, "%d", skill);
        int before = (char)p[0x2052];
        FakeCommand(bot, "pvpveup", a);
        static int reports = 0;
        if ((char)p[0x2052] < before && reports++ < 60)
            Log("Metal Arena: bot '%s' (level %d) learns skill %d", String(F<int>(Vars(bot), EV_NETNAME)), level, skill);
    }
    if (z.cls && z.armed && Alive(bot))
        MaAmmo(bot, z, now);
    // hurt (a third of its health or less) and no enemy close: back to the spawn (the game allows it every 3 minutes)
    float hp = F<float>(Vars(bot), EV_HEALTH), maxHp = F<float>(Vars(bot), 0x1dc);
    if (now >= z.nextRet && maxHp > 0 && hp < maxHp * 0.33f)
    {
        z.nextRet = now + 20.0f;
        FakeCommand(bot, "pvpveret");
    }
}

// a visible enemy player within range (nearest), or null
static void* MaEnemyInSight(void* bot, V3 eye, float range)
{
    int team = TeamOf(bot);
    void* best = nullptr;
    float bestD = range;
    ForEntitiesNear(eye, range, [&](void* e) {
        if (e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || TeamOf(e) == team)
            return;
        float d = Len(Origin(e) - eye);
        if (d < bestD && CanSee(bot, eye, e))
        {
            bestD = d;
            best = e;
        }
    });
    return best;
}

// The game's own AI to a goal (user, test of 99d2708: "too linear, they don't take cover; give them a goal and let them
// path and do their things like the normal AI, with our fixes"). CCSBot::MoveTo (0x1130f020, thiscall bot, Vector*,
// route type; mp.dll: the goal into its MoveTo state +0x3890 (+0x3894 goal, +0x38a0 route), then SetState 0x1130f070,
// whose "SetState: %s -> %s" names it): the bot walks there on the game's paths and fights, takes cover and retreats as
// the game's AI does; when it's done with a fight (Idle or Hunt) it's sent again. Not while it attacks (+0x3960). Only
// for the game's bots (CCSBot's vtable); a bot the order doesn't take (no path) walks botassist's way for 5 s.
static const DWORD MP_BOT_MOVETO = 0x1130f020, MP_CCSBOT_VTABLE = 0x1193dcc8;
static bool g_maMoveToBroken = false;
// The game's MoveTo (a762a50) made them worse (user, 2026-12-11: "the AI is much worse than before"): left off,
// botassist walks them again (MaMove), with lanes and a wall escape. Kept for a later try.
static const bool MA_GAME_MOVETO = false;
static bool MaGoTo(void* bot, MaBot& z, V3 goal, float now)
{
    if (!MA_GAME_MOVETO || g_maMoveToBroken || (now < z.ownWalkUntil && now >= z.ownWalkUntil - 10.0f))
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x3970) || *(DWORD*)p != MP_CCSBOT_VTABLE + g_mpDelta)
        return false;
    if (p[0x3960])
        return true; // fighting: the game's AI
    unsigned char* state = *(unsigned char**)(p + 0x3958);
    V3 cur = *(V3*)(p + 0x3894);
    if (state == p + 0x3890 && Len(cur - goal) < 64.0f)
        return true;
    if (now - z.goAt < 0.4f && now >= z.goAt)
        return true;
    z.goAt = now;
    float pos[3] = { goal.x, goal.y, goal.z };
    typedef void(__fastcall * MoveToFn)(void* bot, void* edx, const float* pos, int route);
    __try
    {
        ((MoveToFn)(MP_BOT_MOVETO + g_mpDelta))(p, nullptr, pos, rand() % 3 == 0 ? 1 : 0); // a third the safest way
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_maMoveToBroken = true;
        Log("Metal Arena: the game's MoveTo faulted: botassist walks the bots");
        return false;
    }
    if (*(unsigned char**)(p + 0x3958) != p + 0x3890)
    {
        if (now - z.goFailAt > 6.0f || now < z.goFailAt)
            z.goFails = 0;
        z.goFailAt = now;
        if (++z.goFails >= 3)
        {
            z.goFails = 0;
            z.ownWalkUntil = now + 5.0f;
            static int told = 0;
            if (told++ < 20)
                Log("Metal Arena: bot '%s' can't be sent to (%.0f %.0f %.0f) by the game's AI: botassist walks it 5 s",
                    String(F<int>(Vars(bot), EV_NETNAME)), goal.x, goal.y, goal.z);
            return false;
        }
    }
    return true;
}

// the movement (botassist's frame for the bot): to its base and inside its circle; skills on enemies in sight
static bool MaMove(void* bot, BotState& st, float& viewYaw, bool& setView, float& fwd, float& side, unsigned short& buttons)
{
    setView = false;
    if (st.ordered && st.order != ORDER_INDEPENDENT)
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x20b0) || !g_nav.ok)
        return false;
    MaUpdateBases();
    MaBot& z = g_maBots[bot];
    float now = Now();
    V3 me = Origin(bot), eye = Eye(bot);
    int team = *(int*)(p + 0x6c);
    if (F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f || (F<int>(Vars(bot), EV_FLAGS) & FL_FROZEN))
    {
        if (now >= z.nextDiag)
        {
            z.nextDiag = now + 15.0f;
            static int waits = 0;
            unsigned char* cso = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
            if (waits++ < 20)
                Log("Metal Arena: bot '%s' held still by the game: maxspeed %.0f, %s, round freeze %d (%d s from %.0f, now %.0f)",
                    String(F<int>(Vars(bot), EV_NETNAME)), F<float>(Vars(bot), EV_MAXSPEED),
                    (F<int>(Vars(bot), EV_FLAGS) & FL_FROZEN) ? "frozen" : "not frozen", cso ? *(int*)(cso + 4) : -1,
                    cso ? *(int*)(cso + 0x250) : -1, cso ? *(float*)(cso + 0x248) : 0.0f, now);
        }
        st.lastPos = me;
        st.lastProgress = now;
        return false;
    }
    // an enemy in sight (looked for 3 times a second): its skills now and then (the game's AI aims and shoots)
    if (now >= z.nextLook)
    {
        z.nextLook = now + 0.33f;
        void* enemy = MaEnemyInSight(bot, eye, 1500.0f);
        z.enemyDist = enemy ? Len(Origin(enemy) - eye) : 1e9f;
        if (enemy)
        {
            z.walk.lastSeen = now;
            bool known = false;
            for (auto& c : g_maContacts)
                if (c.enemy == enemy && c.team == team)
                {
                    c.pos = Origin(enemy);
                    c.at = now;
                    known = true;
                }
            if (!known)
                g_maContacts.push_back({ Origin(enemy), team, now, enemy });
            if (now >= z.nextUse && z.cls)
            {
                z.nextUse = now + 4.0f + Rnd() * 4.0f;
                // an active skill it has learned (the game checks the cooldown)
                static const int actives[3][3] = { { 1, 3, -1 }, { 6, 7, -1 }, { 8, 9, 11 } };
                int ci = z.cls == 'n' ? 0 : z.cls == 'h' ? 1 : 2;
                unsigned char* pp = (unsigned char*)PrivateOf(bot);
                int have[3], n = 0;
                for (int k = 0; k < 3; k++)
                {
                    int sk = actives[ci][k];
                    if (sk >= 0 && pp && (char)pp[0x2070 + (char)pp[0x2064 + sk]] > 0)
                        have[n++] = sk;
                }
                if (n)
                {
                    char a[8];
                    sprintf_s(a, "%d", have[rand() % n]);
                    FakeCommand(bot, "pvpvesk", a);
                }
            }
        }
    }
    MaAssign();
    {
        auto it = g_maTask.find(bot);
        z.base = it != g_maTask.end() ? it->second : nullptr;
    }
    int prio = 1;
    {
        auto it = g_maTaskPrio.find(bot);
        if (it != g_maTaskPrio.end())
            prio = it->second;
    }
    for (size_t k = 0; k < g_maContacts.size();)
        if (now - g_maContacts[k].at > 4.0f || now < g_maContacts[k].at || !Alive(g_maContacts[k].enemy))
            g_maContacts.erase(g_maContacts.begin() + k);
        else
            k++;
    const MaBase* b = nullptr;
    for (auto& x : g_maBases)
        if (x.ent == z.base)
            b = &x;
    bool inCircle = b && Len2D(b->pos - me) < MA_RADIUS + 40.0f && fabsf(b->pos.z - me.z) < 120.0f;
    // A fight (user, 2026-12-11: "when they find an enemy they keep walking straight to their objective instead of
    // fighting it"): an enemy player seen in the last moment and the bot not holding its base's circle: the game's AI
    // has it (it moves, strafes, takes cover and chases, as in the other modes); back to its job 1.2 s after losing sight.
    // Inside the circle it stays there (the capture needs it), dodging from spot to spot while the game's AI shoots.
    bool fighting = now - z.walk.lastSeen < 1.2f;
    // The robots (user, 2026-12-11, second test: "they still don't shoot the androids... queues where neither team ever
    // moves on"): the robots walk the lanes in front of their players, so an enemy player is nearly always in sight
    // behind them and the first build only looked for robots with no player in sight. Now they are looked for all the
    // time (3 times a second, within 1800 u, the line of sight may end on any enemy robot: they stand in rows) and one
    // is shot first when it is near (600 u) and nearer than the enemy players in sight, or when no player is in sight.
    // The game shoots where the bot looks (pev->v_angle, the bots run with fixangle), so the aim is turned there (MaAim,
    // botassist.cpp), at most 540 degrees a second, and the trigger pulled once it is on the robot.
    if (now >= z.nextMinionScan || (z.minion && !IsLivingMonster(z.minion)))
    {
        z.nextMinionScan = now + 0.3f;
        void* best = nullptr;
        float bestD = 1800.0f, bestReal = 1e9f;
        for (auto& m : g_maMonsters)
        {
            if (m.team == team || !IsLivingMonster(m.ent))
                continue;
            float real = Len(Center(m.ent) - eye), d2 = real;
            if (m.hector && real > 900.0f)
                continue; // the other side's Hector, at its spawn: only when it is near
            if (m.ent == z.minion)
                d2 -= 300.0f; // keeps its target
            if (d2 >= bestD)
                continue;
            TraceResult tr;
            bool seen = Trace(eye, AimPoint(m.ent), bot, 0, tr) || tr.pHit == m.ent;
            if (!seen && tr.pHit && tr.pHit != bot)
                for (auto& o : g_maMonsters)
                    if (o.ent == tr.pHit && o.team != team)
                        seen = true; // another enemy robot in front of it: that one is hit
            if (seen)
                bestD = d2, best = m.ent, bestReal = real;
        }
        z.minion = best;
        z.minionDist = best ? bestReal : 1e9f;
    }
    // Players first (user, test of 65817e5: "they should put the player entities first in this mode, though they also
    // shoot the robots, there are many"): a robot is shot when no enemy player is in sight, or when it is close enough to
    // hit the bot (350 u) and nearer than the player.
    bool minionFirst = z.minion && IsLivingMonster(z.minion) &&
                       (!fighting || (z.minionDist < 350.0f && z.minionDist < z.enemyDist));
    if (!minionFirst)
        z.minion = fighting ? nullptr : z.minion;
    if (fighting && !minionFirst && !inCircle)
    {
        // a fight with players: the game's AI (see above)
        z.aimOn = false;
        z.aimPitchSet = false;
        z.helping = nullptr;
        st.lastPos = me;
        st.lastProgress = now;
        return false;
    }
    z.aimPitchSet = false;
    bool shooting = false;
    if (now >= z.nextDiag)
    {
        z.nextDiag = now + 15.0f;
        static int diags = 0;
        if (diags++ < 40)
        {
            int enemies = 0, nearby = 0;
            for (auto& m : g_maMonsters)
                if (m.team != team)
                {
                    enemies++;
                    nearby += Len(Center(m.ent) - eye) < 1800.0f;
                }
            Log("Metal Arena: bot '%s' (team %d): %d enemy robots, %d within 1800 u, %s (%.0f u), enemy player %s (%.0f u), "
                "base %s%s",
                String(F<int>(Vars(bot), EV_NETNAME)), team, enemies, nearby, z.minion ? "shooting one" : "none in sight",
                z.minion ? z.minionDist : 0.0f, fighting ? "seen" : "not seen", fighting ? z.enemyDist : 0.0f,
                b ? (inCircle ? "inside" : "on the way") : "none", fighting && !minionFirst ? " (the game's AI fights)" : "");
        }
    }
    float* va = (float*)(Vars(bot) + EV_VANGLE);
    if (z.minion && IsLivingMonster(z.minion))
    {
        z.minionAt = Origin(z.minion);
        V3 to = AimPoint(z.minion) - eye;
        float ty = YawOf(to), tp = PitchOf(to);
        if (!z.aimOn)
        {
            z.aimYaw = va[1];
            z.aimPitch = va[0];
            z.aimAt = now;
        }
        float dt = now - z.aimAt;
        dt = dt < 0 ? 0 : dt > 0.1f ? 0.1f : dt;
        float step = 540.0f * dt + 1.0f;
        z.aimYaw = Approach(z.aimYaw, ty, step);
        z.aimPitch = Approach(z.aimPitch, tp, step * 0.6f);
        z.aimOn = true;
        z.aimPitchSet = true;
        shooting = true;
        if (fabsf(AngleDiff(z.aimYaw, ty)) < 5.0f && fabsf(tp - z.aimPitch) < 6.0f && (++z.fireTick & 1))
            buttons |= IN_ATTACK;
    }
    else
        z.aimOn = false;
    z.aimAt = now;
    if (!b && !shooting)
        return false; // every base held and quiet: the game's AI hunts
    // Helping (user: "work as a team"): an enemy a teammate sees within 1100 u, the bot not defending and not in its
    // circle yet: it goes there, at most 2 bots for one enemy (3 made a crowd).
    V3 goal = b ? b->pos : me;
    bool helping = false;
    if (prio != 0 && !inCircle)
    {
        const MaContact* best = nullptr;
        float bestD = 1100.0f;
        for (auto& c : g_maContacts)
        {
            if (c.team != team)
                continue;
            float dc = Len(c.pos - me);
            if (dc < 150.0f || dc >= bestD)
                continue;
            int others = 0;
            for (auto& kv : g_maBots)
                if (kv.first != bot && kv.second.helping == c.enemy)
                    others++;
            if (others >= 2 && z.helping != c.enemy)
                continue;
            bestD = dc;
            best = &c;
        }
        z.helping = best ? best->enemy : nullptr;
        if (best)
        {
            goal = best->pos;
            helping = true;
        }
    }
    else
        z.helping = nullptr;
    if (!b && !helping)
        return false; // nothing to go to but a robot to shoot: the game's AI moves, botassist aims (MaAim)
    if (!helping && b)
    {
        // The way there (user: "they don't go different ways"): a new base, or a new life, far enough: 6 times in 10 a
        // detour point off the straight line first (halfway, 30-70% of the length off to a side), dropped once reached,
        // after 20 s or when stuck.
        if (z.viaFor != b->ent || z.aliveSince > z.viaAt)
        {
            z.viaFor = b->ent;
            z.viaAt = now;
            z.hasVia = false;
            if (Len2D(b->pos - me) > 700.0f && Rnd() < 0.8f && ZheDetour(me, b->pos, z.via))
            {
                z.hasVia = true;
                z.viaUntil = now + 20.0f;
            }
        }
        if (z.hasVia && (Len2D(z.via - me) < 160.0f || now > z.viaUntil))
            z.hasVia = false;
        if (z.hasVia)
            goal = z.via;
        else if (inCircle)
        {
            // inside: a spot in the circle every few seconds (more often under fire), so it doesn't stand still
            if (now >= z.spotUntil || Len2D(z.spot - b->pos) > MA_RADIUS)
            {
                float a = Rnd() * 360.0f, r = Rnd() * MA_RADIUS * 0.8f;
                z.spot = b->pos + V3{ cosf(a / RAD) * r, sinf(a / RAD) * r, 0 };
                z.spotUntil = now + (fighting ? 0.8f + Rnd() : 2.0f + Rnd() * 2.0f);
            }
            goal = z.spot;
        }
    }
    if (MaGoTo(bot, z, goal, now))
    {
        // the game's AI walks there; a robot is aimed at over it (botassist.cpp: MaAim, its moves turned to the new view)
        st.lastPos = me;
        st.lastProgress = now;
        return false;
    }
    // Together (user, test of 65817e5: "pushing together, because they go one alone, two alone"): on the way to a base
    // to take, a bot well ahead (500 u nearer the base) of a teammate going to the same base waits for it, up to 6 s, then
    // not again for 10 s; it waits where it is, shooting what it sees.
    bool waiting = false;
    if (b && !helping && !inCircle && prio == 1 && !fighting && now - z.waitDone > 10.0f)
    {
        float mine = Len2D(b->pos - me);
        for (auto& kv : g_maTask)
        {
            if (kv.first == bot || kv.second != b->ent || !Alive(kv.first) || TeamOf(kv.first) != team)
                continue;
            V3 o = Origin(kv.first);
            float theirs = Len2D(b->pos - o);
            if (theirs > mine + 500.0f && Len(o - me) < 2500.0f)
                waiting = true;
        }
        if (waiting)
        {
            if (z.waitSince < 0 || now < z.waitSince)
                z.waitSince = now;
            if (now - z.waitSince > 6.0f)
                waiting = false, z.waitDone = now, z.waitSince = -1;
        }
        else
            z.waitSince = -1;
    }
    else
        z.waitSince = -1;
    // Stuck against a wall (user, 2026-12-11: "people stuck against the wall, turning left and right all the time on the
    // same wall without moving from there"): GdmWalk's own unsticking steps left, back, right, back, which on a long wall
    // goes nowhere. Moved less than 40 u in 1.5 s while walking: a hit; at the second one it walks back to where its path
    // came from (the waypoint before, or 160 u back) for 1.2 s, the path found again from there, its detour and lane
    // dropped; at the fourth its base is picked again.
    if (now >= z.escUntil)
    {
        if (now - z.wallAt > 1.5f || now < z.wallAt)
        {
            bool still = Len2D(me - z.wallPos) < 40.0f && Len2D(goal - me) > 80.0f && now - z.wallAt < 3.0f && !waiting &&
                         !(shooting && z.minionDist < 550.0f);
            z.wallHits = still ? z.wallHits + 1 : 0;
            z.wallPos = me;
            z.wallAt = now;
            if (z.wallHits >= 2)
            {
                bool got = false;
                if (st.pathIndex > 0 && st.pathIndex < st.path.size())
                {
                    V3 back = st.path[st.pathIndex - 1];
                    if (Len2D(back - me) > 60.0f && BodyClear(bot, me, V3{ back.x, back.y, me.z }))
                        z.esc = back, got = true;
                }
                for (int k = 0; k < 6 && !got; k++)
                {
                    float y = YawOf(goal - me) + 180.0f + (k / 2) * 50.0f * (k & 1 ? -1 : 1);
                    V3 to = me + V3{ cosf(y / RAD) * 160.0f, sinf(y / RAD) * 160.0f, 0 };
                    if (BodyClear(bot, me, to) && FloorAlong(bot, me, to))
                        z.esc = to, got = true;
                }
                if (got)
                {
                    z.escUntil = now + 1.2f;
                    static int told = 0;
                    if (told++ < 40)
                        Log("Metal Arena: bot '%s' stuck at (%.0f %.0f %.0f) on its way to (%.0f %.0f %.0f): backs off to (%.0f %.0f)",
                            String(F<int>(Vars(bot), EV_NETNAME)), me.x, me.y, me.z, goal.x, goal.y, goal.z, z.esc.x, z.esc.y);
                }
                st.path.clear();
                st.nextRepath = 0;
                z.hasVia = false;
                z.lane = -z.lane * 0.5f;
                z.laneUntil = now + 6.0f;
                if (z.wallHits >= 4)
                {
                    g_maTask.erase(bot);
                    z.wallHits = 0;
                }
            }
        }
    }
    V3 wp;
    bool escaping = now < z.escUntil && Len2D(z.esc - me) > 30.0f;
    if (escaping)
        wp = z.esc;
    else if (!NextWaypoint(bot, st, me, goal, 32.0f, wp))
    {
        if (Len2D(goal - me) < 40.0f)
        {
            fwd = side = 0;
            st.lastProgress = now;
            if (shooting)
            {
                viewYaw = z.aimYaw;
                setView = true;
            }
            return true;
        }
        wp = goal;
    }
    // A lane of its own (user, 2026-12-11: "not all in the same line... varied paths, an offset in the pathing"): each
    // bot walks up to 130 u to one side of its path, its side and width drawn every life and every 7-15 s. The offset
    // shrinks as the waypoint comes near (none within 60 u), so it still reaches each waypoint, and it is only taken where
    // its body fits and the floor goes on (else half, else none). None near its goal or inside its circle.
    if (now >= z.laneUntil || z.aliveSince > z.laneAt)
    {
        z.lane = Rnd() * 2.0f - 1.0f;
        z.laneUntil = now + 7.0f + Rnd() * 8.0f;
        z.laneAt = now;
    }
    if (!escaping && !inCircle && Len2D(goal - me) > 250.0f)
    {
        float d = Len2D(wp - me);
        float off = z.lane * min(130.0f, max(0.0f, (d - 60.0f) * 0.5f));
        if (fabsf(off) > 16.0f)
        {
            float py = (YawOf(wp - me) + 90.0f) / RAD;
            for (int k = 0; k < 2; k++, off *= 0.5f)
            {
                V3 to = wp + V3{ cosf(py) * off, sinf(py) * off, 0 };
                V3 flat{ to.x, to.y, me.z };
                if (BodyClear(bot, me, flat) && FloorAlong(bot, me, flat))
                {
                    wp = to;
                    break;
                }
            }
        }
    }
    float wayYaw = YawOf(wp - me), wantYaw = wayYaw;
    float maxDrop = ZCON_FREE_DROP;
    if (me.z - 36.0f - wp.z + 32.0f > maxDrop)
        maxDrop = min(me.z - 36.0f - wp.z + 32.0f, HURT_DROP_MAX);
    if (shooting)
    {
        viewYaw = z.aimYaw; // walks on while looking at the robot (GdmWalk moves relative to the view)
        z.walk.lastSeen = now - 0.7f;
        // a side step now and then while it shoots (not a straight walk into the robots' fire)
        if (now >= z.strafeUntil)
        {
            z.strafeDir = rand() % 3 == 0 ? 0 : (rand() & 1 ? 1 : -1);
            z.strafeUntil = now + 0.6f + Rnd();
        }
        if (!escaping)
            wantYaw = wayYaw + z.strafeDir * 45.0f;
        // Not into the robots (user, test of 65817e5: "they go straight at the robots, which hit them when close, so they
        // take damage and die"): within 350 u of the one it shoots it backs off (a little to a side); within 550 u, when its
        // way goes towards it, it holds that distance and steps from side to side instead of walking on.
        float dm = Len2D(z.minionAt - me);
        float toMinion = YawOf(z.minionAt - me);
        int sd = z.strafeDir ? z.strafeDir : 1;
        if (!escaping && dm < 350.0f)
            wantYaw = toMinion + 180.0f + sd * 30.0f;
        else if (!escaping && dm < 550.0f && fabsf(AngleDiff(wayYaw, toMinion)) < 70.0f)
            wantYaw = toMinion + sd * 90.0f;
    }
    if (waiting && !escaping)
    {
        fwd = side = 0;
        if (shooting)
        {
            viewYaw = z.aimYaw;
            setView = true;
        }
        st.lastPos = me;
        st.lastProgress = now;
        static int told = 0;
        if (z.waitSince == now && told++ < 30)
            Log("Metal Arena: bot '%s' waits for a teammate going to base #%d", String(F<int>(Vars(bot), EV_NETNAME)), b->id);
        return true;
    }
    bool walked = GdmWalk(bot, st, z.walk, me, now, wantYaw, wayYaw, maxDrop, viewYaw, setView, fwd, side, buttons);
    if (shooting)
    {
        viewYaw = z.aimYaw;
        setView = true;
    }
    if (z.walk.stuckNow && z.walk.stuck >= 6)
    {
        g_maTask.erase(bot); // stuck on the way: picked again on the next sharing out
        z.hasVia = false;
        z.walk.stuck = 0;
    }
    return walked;
}

// the view for the robot it shoots (botassist.cpp after MaMove writes it to pev->v_angle: where the game shoots)
static bool MaAim(void* bot, float& yaw, float& pitch)
{
    auto it = g_maBots.find(bot);
    if (it == g_maBots.end() || !it->second.aimPitchSet)
        return false;
    yaw = AngleDiff(it->second.aimYaw, 0.0f);
    pitch = it->second.aimPitch < -89.0f ? -89.0f : it->second.aimPitch > 89.0f ? 89.0f : it->second.aimPitch;
    return true;
}

// A base turret's team (pvpve_turret, models/guardian.mdl: pev->team 0): the team of the spawn point nearest to it
// (info_player_start: Blue/CT, info_player_deathmatch: Red/T); 0 when none is within 2500 u.
static int MaTurretTeam(void* e)
{
    auto it = g_maTurretTeam.find(e);
    if (it != g_maTurretTeam.end())
        return it->second;
    V3 at = Origin(e);
    int team = 0;
    float best = 2500.0f;
    ForEntitiesNear(at, 2500.0f, [&](void* s) {
        const char* c = ClassName(s);
        int t = !strcmp(c, "info_player_start") ? 2 : !strcmp(c, "info_player_deathmatch") ? 1 : 0;
        float d = Len(Origin(s) - at);
        if (t && d < best)
            best = d, team = t;
    });
    g_maTurretTeam[e] = team;
    static int told = 0;
    if (told++ < 6)
        Log("Metal Arena: base turret at (%.0f %.0f %.0f) belongs to %s", at.x, at.y, at.z,
            team == 1 ? "Red" : team == 2 ? "Blue" : "nobody known (never shot)");
    return team;
}

// Not at its own side (user, test of 99d2708: "a giant turret, the nexus of each side: the bots don't tell whether it's
// theirs, so our bots keep shooting our base's"): the trigger let go when the line of fire (the view written last)
// meets the bot's own team's robot or its base turret (or a turret of no known team); the game's AI still attacking it
// after half a second is sent back to Idle (CCSBot::Idle 0x1130ef60: the enemy dropped), and MaMove sends it on.
static const DWORD MP_BOT_IDLE = 0x1130ef60;
static void MaFriendlyFire(void* bot, unsigned short& buttons)
{
    if (!(buttons & IN_ATTACK))
        return;
    auto it = g_maBots.find(bot);
    if (it == g_maBots.end())
        return;
    MaBot& z = it->second;
    unsigned char* v = Vars(bot);
    float* va = (float*)(v + EV_VANGLE);
    V3 eye = Eye(bot);
    TraceResult tr;
    Trace(eye, eye + Forward(va[0], va[1]) * 4000.0f, bot, 0, tr);
    void* e = tr.pHit;
    if (!e || e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_MONSTER) || (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
    {
        z.friendlySince = -1;
        return;
    }
    int team = TeamOf(bot);
    const char* c = ClassName(e);
    bool own = false;
    if (!strcmp(c, "pvpve_turret"))
    {
        int t = MaTurretTeam(e);
        own = t == 0 || t == team;
    }
    else
    {
        int t = F<int>(Vars(e), EV_TEAM);
        auto h = g_maHector.find(e);
        if (h != g_maHector.end())
            t = h->second ? h->second : team; // (a Hector of no known side counts as its own)
        own = (t == 1 || t == 2) && t == team;
    }
    if (!own)
    {
        z.friendlySince = -1;
        return;
    }
    buttons &= ~IN_ATTACK;
    float now = Now();
    if (z.friendlySince < 0 || now < z.friendlySince)
        z.friendlySince = now;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (now - z.friendlySince > 0.5f && p && Readable(p, 0x3970) && *(DWORD*)p == MP_CCSBOT_VTABLE + g_mpDelta && p[0x3960])
    {
        z.friendlySince = now;
        __try
        {
            ((void(__fastcall*)(void*))(MP_BOT_IDLE + g_mpDelta))(p);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
        static int told = 0;
        if (told++ < 20)
            Log("Metal Arena: bot '%s' was shooting its own side's %s: told to stop", String(F<int>(v, EV_NETNAME)), c);
    }
}

// Bots dead at the start for a minute (user, test of 99d2708 again: the round's wait was 22 s and cut, the bots still
// stood ~60 s, with no frame of theirs in the log: dead, not held still). A bot that picked its class when it joined and
// died with the round's restart may need to pick it again to come back (the game's own pick comes after a minute):
// dead 10 s, its class is sent again every 5 s ("selpvpve"), and the dead are counted in the log.
static void MaDeadWatch(float now)
{
    static float nextLog = 0;
    static int logs = 0;
    int dead = 0, alive = 0;
    for (auto& kv : g_maBots)
    {
        void* bot = kv.first;
        MaBot& z = kv.second;
        unsigned char* v = Vars(bot);
        if (!z.cls || !(F<int>(v, EV_FLAGS) & FL_FAKECLIENT))
            continue;
        if (Alive(bot))
        {
            alive++;
            z.deadSince = -1;
            continue;
        }
        dead++;
        if (z.deadSince < 0 || now < z.deadSince)
        {
            z.deadSince = now;
            z.nextSel = now + 10.0f; // (a respawn of the game's own comes sooner)
        }
        if (now >= z.nextSel)
        {
            z.nextSel = now + 5.0f;
            char a[2] = { z.cls, 0 };
            FakeCommand(bot, "selpvpve", a);
            static int told = 0;
            unsigned char* p = (unsigned char*)PrivateOf(bot);
            if (told++ < 30)
                Log("Metal Arena: bot '%s' dead %.0f s (dead flag %d, +0xf74 %.1f, now %.1f): its class picked again",
                    String(F<int>(v, EV_NETNAME)), now - z.deadSince, F<int>(v, EV_DEADFLAG),
                    p ? *(float*)(p + 0xf74) : -1.0f, now);
        }
    }
    if (dead && now >= nextLog && logs < 30)
    {
        nextLog = now + 10.0f;
        logs++;
        Log("Metal Arena: %d bots dead, %d alive", dead, alive);
    }
}

// The wait at the start (user, test of b68d6bf: "the bots don't move until a minute has passed; they should move after
// 20 seconds at most"): the log showed no frame of botassist's for any bot during the match's first ~63 s (held still:
// maxspeed 1 or FL_FROZEN). The round's freeze time (CHalfLifeMultiplay +0x250, s, from the round start +0x248; the
// freeze flag +4, as the ZS Rift probe read them) is cut to MA_FREEZE seconds while it runs.
static const int MA_FREEZE = 20;
static void MaFreezeWatch()
{
    unsigned char* cso = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
    if (!cso || !Readable(cso, 0x260))
        return;
    int& freeze = *(int*)(cso + 0x250);
    static float told = -1000;
    if (*(int*)(cso + 4) == 1 && freeze > MA_FREEZE && freeze < 600)
    {
        float now = Now();
        if (now - told > 30.0f || now < told)
        {
            told = now;
            Log("Metal Arena: the round's start wait cut from %d to %d s (round start %.0f, now %.0f)", freeze, MA_FREEZE,
                *(float*)(cso + 0x248), now);
        }
        freeze = MA_FREEZE;
    }
}

// ---------------------------------------------------------------- the robots' sounds
// User, 2026-12-11: "the androids make no sound when they hit or move: are the files missing? if so, find them". Not
// missing: models/monster/minion1.mdl (the Metal Arena robot) has no sound events at all - the packs' copy and the old
// .nar's are the same file - and mp.dll's robot type table (0x11d10738: name, model, box, speed) names no sounds; only
// Hector's model plays its own (metalarena/hector/*.wav, events 5009). Studio's robot, vxl_monster_minion.mdl, is the
// same robot (the same 17 sequences, the same frame counts) and its events (5012) play sound/studio/monster/
// minion_*.wav, which every copy of the game has. botassist plays those for the Metal Arena robots from the server, at
// the frames Studio's model plays them, by each robot's sequence (pev +0x138) and time in it (30 frames a second x its
// framerate, +0x148). The sounds are precached with the HE grenade's (grenade_fixes.inl) on Metal Arena maps only, and
// played only when that happened on this map (a sound not precached stops the server).
struct MaSoundEvent
{
    int seq, frame, channel;
    const char* wav;
    float vol;
};
// minion1.mdl's sequences: 1 idle, 2 walk (29 frames), 3 run (19), 4 jump, 5-7 attack1-3 (21, 21, 26), 8-10 flinches,
// 11-16 deaths (head, gutshot, front, back, left, right); Studio's events for the same ones. The deaths aren't played from
// the sequence (user, test of b68d6bf: steps heard, hits and deaths not): MaWatch plays one when the robot dies, and a
// hit sound (Studio plays minion_hit1/2 from its code, not its model) when its health drops.
static const MaSoundEvent kMaSounds[] = {
    { 2, 1, 4, "studio/monster/minion_wark1.wav", 0.7f },  { 2, 15, 4, "studio/monster/minion_wark2.wav", 0.7f },
    { 3, 2, 4, "studio/monster/minion_wark1.wav", 0.8f },  { 3, 11, 4, "studio/monster/minion_wark2.wav", 0.8f },
    { 9, 2, 4, "studio/monster/minion_wark1.wav", 0.8f },  { 9, 11, 4, "studio/monster/minion_wark2.wav", 0.8f },
    { 10, 1, 4, "studio/monster/minion_wark1.wav", 0.7f }, { 10, 15, 4, "studio/monster/minion_wark2.wav", 0.7f },
    { 4, 1, 4, "studio/monster/minion_jump_start.wav", 1 },
    { 5, 3, 1, "studio/monster/minion_attack1.wav", 1 },   { 6, 3, 1, "studio/monster/minion_attack2.wav", 1 },
    { 7, 3, 1, "studio/monster/minion_attack3.wav", 1 },
};
static const char* const kMaDeathSounds[] = { "studio/monster/minion_head.wav", "studio/monster/minion_gutshot.wav",
                                              "studio/monster/minion_back.wav" };
static const char* const kMaHitSounds[] = { "studio/monster/minion_hit1.wav", "studio/monster/minion_hit2.wav" };
static const int kMaSeqFrames[17] = { 25, 141, 29, 19, 31, 21, 21, 26, 16, 19, 29, 101, 101, 41, 51, 61, 61 };
static std::string g_maSoundsMap; // the map the sounds were precached for
struct MaRobotAnim
{
    int seq;
    float start;
    int lastFrame;
    float hp = -1;      // its health the frame before (a drop: hit)
    float hitAt = -100; // the last hit sound
    bool dead = false;  // its death sound played
    float frame = 0;    // pev->frame the frame before (a restart of the same sequence: an attack again)
};
static std::map<void*, MaRobotAnim> g_maRobotAnim;

static void MaPrecache(PrecacheFn sound)
{
    if (GameMode() != MODE_MA)
    {
        g_maSoundsMap.clear();
        return;
    }
    std::set<std::string> done;
    for (auto& e : kMaSounds)
        if (done.insert(e.wav).second)
            sound(e.wav);
    for (const char* w : kMaDeathSounds)
        sound(w);
    for (const char* w : kMaHitSounds)
        sound(w);
    std::string map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    if (map != g_maSoundsMap) // (the HE grenade's precache runs again in the match: told once a map)
        Log("Metal Arena: the robots' sounds (Studio's robot's) precached for %s", map.c_str());
    g_maSoundsMap = map;
}

static void MaRobotSound(void* e, int channel, const char* wav, float vol)
{
    __try
    {
        ((EmitSoundFn)(MP_EMIT_SOUND + g_mpDelta))(e, channel, wav, vol, 0.8f, 0, 95 + rand() % 11);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void MaWatch()
{
    if (GameMode() != MODE_MA)
        return;
    MaUpdateBases(); // the bases and the robots (twice a second), with or without bots
    MaFreezeWatch();
    MaDeadWatch(Now());
    if (g_maSoundsMap.empty() || g_maSoundsMap != String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME)))
        return;
    float now = Now();
    // the robots seen lately, living or dying (a dying one plays its death)
    for (auto& m : g_maMonsters)
        if (m.team != 0 && !g_maRobotAnim.count(m.ent))
            g_maRobotAnim[m.ent] = { -1, now, -1 };
    static int seqLogs = 0;
    for (auto it = g_maRobotAnim.begin(); it != g_maRobotAnim.end();)
    {
        void* e = it->first;
        unsigned char* v = Vars(e);
        const char* model = Str(F<int>(v, 0xc8));
        MaRobotAnim& a = it->second;
        if (strcmp(ClassName(e), "monster_entity") || !model || !strstr(model, "minion"))
        {
            if (seqLogs < 30 && !a.dead)
            {
                seqLogs++;
                Log("Metal Arena sounds: a robot gone without dying seen (now '%s', model %s, last sequence %d)", ClassName(e),
                    model ? model : "-", a.seq);
            }
            it = g_maRobotAnim.erase(it);
            continue;
        }
        float hp = F<float>(v, EV_HEALTH);
        bool living = IsLivingMonster(e) && hp > 0;
        int seq = F<int>(v, 0x138);
        float frame = F<float>(v, 0x140);
        if (seq != a.seq && seqLogs < 30)
        {
            seqLogs++;
            Log("Metal Arena sounds: robot sequence %d -> %d (health %.0f, %s, frame %.0f, framerate %.2f)", a.seq, seq, hp,
                living ? "living" : "dead", frame, F<float>(v, 0x148));
        }
        // its death: once, when it stops living
        if (!living)
        {
            if (!a.dead)
            {
                a.dead = true;
                MaRobotSound(e, 2, kMaDeathSounds[rand() % 3], 1.0f);
            }
            if (now - a.start > 6.0f || now < a.start)
            {
                it = g_maRobotAnim.erase(it);
                continue;
            }
            if (seq != a.seq)
                a.seq = seq, a.start = now;
            ++it;
            continue;
        }
        if (a.dead) // the entity reused for a new robot
        {
            a.dead = false;
            a.hp = -1;
        }
        // a hit: its health dropped (one sound in 0.35 s at most)
        if (a.hp > 0 && hp < a.hp - 0.5f && (now - a.hitAt > 0.35f || now < a.hitAt))
        {
            a.hitAt = now;
            MaRobotSound(e, 3, kMaHitSounds[rand() % 2], 0.9f);
        }
        a.hp = hp;
        float rate = F<float>(v, 0x148);
        if (rate <= 0.01f || rate > 5.0f)
            rate = 1.0f;
        // the same sequence started again (an attack after an attack): pev->frame went back
        bool restart = seq == a.seq && seq >= 5 && seq <= 7 && frame + 40.0f < a.frame;
        a.frame = frame;
        if (seq != a.seq || restart)
        {
            a.seq = seq;
            a.start = now;
            a.lastFrame = -1;
        }
        if (seq < 0 || seq >= 17)
        {
            ++it;
            continue;
        }
        int frames = kMaSeqFrames[seq];
        bool loops = seq >= 1 && seq <= 10;
        int f = (int)((now - a.start) * 30.0f * rate);
        int cur = loops ? f % frames : f, last = a.lastFrame;
        bool wrapped = loops && last >= 0 && cur < last;
        for (auto& ev : kMaSounds)
            if (ev.seq == seq && (wrapped ? (ev.frame > last || ev.frame <= cur) : (ev.frame > last && ev.frame <= cur)))
                MaRobotSound(e, ev.channel, ev.wav, ev.vol);
        a.lastFrame = cur;
        ++it;
    }
}
