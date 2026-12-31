#include "../debug/bridge.h"

static volatile LONG g_debugStatus;
static volatile LONG g_debugPoll;
static SRWLOCK g_debugLock = SRWLOCK_INIT;
static int g_debugAction;
static int g_debugItem;
static bool g_debugGod;
static bool g_debugNoclip;
static bool g_debugShelter;

extern "C" __declspec(dllexport) long __cdecl RevivedDebugStatus()
{
    InterlockedExchange(&g_debugPoll, static_cast<LONG>(GetTickCount()));
    return InterlockedCompareExchange(&g_debugStatus, 0, 0);
}

extern "C" __declspec(dllexport) int __cdecl RevivedDebugSubmit(int action, int item)
{
    const long required = action >= Debug::HurtBot ? Debug::RosterAdmin : Debug::DebugEnabled;
    if (!(RevivedDebugStatus() & required) || action < Debug::God || action > Debug::KillAllBots ||
        (action == Debug::Give && item <= 0))
        return 0;
    AcquireSRWLockExclusive(&g_debugLock);
    const bool queued = g_debugAction == 0;
    if (queued)
    {
        g_debugAction = action;
        g_debugItem = item;
    }
    ReleaseSRWLockExclusive(&g_debugLock);
    return queued;
}


static bool DebugCheck(void* host);

// Debug controls are evaluated on the game thread after the local-only gate.
static Debug::Options g_debugOptions;
static Debug::Options g_debugPending;
static bool g_debugSettingsPending;

extern "C" __declspec(dllexport) void __cdecl RevivedDebugConfigure(unsigned bits, int fov, int smooth, int priority, int range, int color, int glow)
{
    constexpr unsigned allowed = Debug::ShotDirection | Debug::SilentDirection | Debug::Overlay | Debug::BotTint |
                                 Debug::Head | Debug::OnFire | Debug::Occluded | Debug::Names | Debug::AnyTeam | Debug::Box |
                                 Debug::Health | Debug::Skeleton | Debug::Snap | Debug::RecoilOverride | Debug::SpreadOverride | Debug::Stream | Debug::RapidReload |
                                 Debug::StableHits | Debug::AutoHop | Debug::NoJumpSlow |
                                 Debug::ShelterSkillPoints | Debug::ShelterInstantBuild;
    AcquireSRWLockExclusive(&g_debugLock);
    g_debugPending = {bits & allowed, (std::max)(2, (std::min)(60, fov)), (std::max)(1, (std::min)(10, smooth)),
                        (std::max)(0, (std::min)(2, priority)), (std::max)(5, (std::min)(100, range)),
                        (std::max)(0, (std::min)(3, color)), (std::max)(8, (std::min)(32, glow))};
    g_debugSettingsPending = true;
    ReleaseSRWLockExclusive(&g_debugLock);
}

static void DebugMarks(void* host)
{
    static DWORD next = 0;
    const DWORD now = GetTickCount();
    if (!host || !(g_debugOptions.bits & (Debug::Overlay | Debug::Head)))
    {
        if (next)
            for (auto& v : g_debugVisuals)
                v.until = 0;
        next = 0;
        return;
    }
    if (next && static_cast<LONG>(now - next) < 0)
        return;
    next = now + 30;
    int count = 0;
    const V3 eye = Eye(host);
    const int hostTeam = TeamOf(host);
    const bool includeFriendly = (g_debugOptions.bits & Debug::AnyTeam) != 0;
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    const int maxClients = (std::min)(64, *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS));
    for (int i = 1; i <= maxClients && count < _countof(g_debugVisuals); ++i)
    {
        void* bot = entOf(i);
        if (!bot || bot == host || !PrivateOf(bot) || !Alive(bot))
            continue;
        if (!(F<int>(Vars(bot), EV_FLAGS) & FL_FAKECLIENT) ||
            (!includeFriendly && TeamOf(bot) == hostTeam))
            continue;

        const bool seen = CanSee(host, eye, bot);

        const auto vars = Vars(bot);
        auto& visual = g_debugVisuals[count++];
        visual.slot = i;
        visual.low = F<V3>(vars, EV_ABSMIN);
        visual.high = F<V3>(vars, EV_ABSMAX);
        visual.health = (int)F<float>(vars, EV_HEALTH);
        visual.maximum = (int)F<float>(vars, WB_EV_MAX_HEALTH);
        visual.bits = g_debugOptions.bits;
        if (seen && (visual.bits & Debug::Occluded))
            visual.bits &= ~Debug::Overlay;
        visual.color[0] = seen ? 105 : 255;
        visual.color[1] = seen ? 245 : 158;
        visual.color[2] = seen ? 196 : 110;
        const char* name = g_debugOptions.bits & Debug::Names ? String(F<int>(vars, EV_NETNAME)) : nullptr;
        snprintf(visual.name, sizeof(visual.name), "%.44s", name ? name : "");
        visual.until = (now + 500) | 1;
    }
    for (int i = count; i < _countof(g_debugVisuals); ++i)
        g_debugVisuals[i].until = 0;
}

static bool DebugTraceHead(void* host, void* bot, V3 source, V3 candidate, float reach)
{
    const V3 d = candidate - source;
    const float length = Len(d);
    if (!std::isfinite(length) || length < 1.0f || length > reach)
        return false;
    const float end = (std::min)(reach, length + 12.0f);
    TraceResult trace{};
    Trace(source, source + d * (end / length), host, 0, trace);
    return !trace.fStartSolid && trace.pHit == bot && trace.iHitgroup == 1;
}

static bool DebugHeadPoint(void* host, void* bot, int slot, V3 source, float reach, V3& point)
{
    const V3 eye = Eye(bot);
    const auto& bones = g_debugBones[slot];
    if (static_cast<LONG>(bones.until - GetTickCount()) > 0)
    {
        for (int i = 0; i < bones.headPointCount; ++i)
        {
            const V3 sample = bones.headPoints[i];
            if (Len(sample - eye) <= 38.0f && DebugTraceHead(host, bot, source, sample, reach))
            {
                point = sample;
                return true;
            }
        }
        if (bones.head >= 0)
        {
            const V3 sample = bones.at[bones.head];
            if (Len(sample - eye) <= 38.0f && DebugTraceHead(host, bot, source, sample, reach))
            {
                point = sample;
                return true;
            }
        }
    }

    // A server trace can verify a head before the local renderer has drawn it.
    const V3 fromEye = source - eye;
    const float planar = sqrtf(fromEye.x * fromEye.x + fromEye.y * fromEye.y);
    const V3 side = planar >= 1.0f ? V3{-fromEye.y / planar, fromEye.x / planar, 0} : V3{1, 0, 0};
    const V3 checks[] = {eye, eye + V3{0, 0, 5}, eye - V3{0, 0, 4},
                         eye + side * 4, eye - side * 4, eye + V3{0, 0, 9},
                         eye + side * 4 + V3{0, 0, 5}, eye - side * 4 + V3{0, 0, 5}};
    for (V3 sample : checks)
    {
        if (DebugTraceHead(host, bot, source, sample, reach))
        {
            point = sample;
            return true;
        }
    }
    return false;
}

static bool DebugTarget(void* host, V3 eye, V3 view, V3& target, float weaponReach = 0.0f)
{
    const unsigned bits = g_debugOptions.bits;
    const bool headOnly = (bits & Debug::Head) != 0;
    const bool exactShot = headOnly && weaponReach > 0.0f;
    const float rangeLimit = exactShot ? weaponReach : (std::min)(weaponReach > 0.0f ? weaponReach : 8192.0f,
                                                                  40.0f * g_debugOptions.range);
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    const int maxClients = (std::min)(64, *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS));
    float best = 1e9f;
    bool found = false;
    for (int i = 1; i <= maxClients; ++i)
    {
        void* bot = entOf(i);
        if (!bot || bot == host || !PrivateOf(bot))
            continue;
        if (!(F<int>(Vars(bot), EV_FLAGS) & FL_FAKECLIENT))
            continue;

        V3 point = headOnly ? Eye(bot) : Center(bot);
        const V3 d = point - eye;
        const float range = Len(d);
        if (range < 1.0f || range > rangeLimit + (headOnly ? 38.0f : 0.0f))
            continue;
        const float pitch = -atan2f(d.z, sqrtf(d.x * d.x + d.y * d.y)) * RAD;
        const float yaw = atan2f(d.y, d.x) * RAD;
        const float dx = AngleDiff(pitch, view.x), dy = AngleDiff(yaw, view.y);
        const float distance = sqrtf(dx * dx + dy * dy);
        const float score = g_debugOptions.priority == 1 ? range :
            g_debugOptions.priority == 2 ? F<float>(Vars(bot), EV_HEALTH) : distance;
        if ((!exactShot && distance > g_debugOptions.fov) || score >= best)
            continue;
        if (headOnly)
        {
            if (!DebugHeadPoint(host, bot, i, eye, rangeLimit, point))
                continue;
        }
        else
        {
            TraceResult trace{};
            Trace(eye, point, host, 0, trace);
            if (trace.fStartSolid || (trace.pHit != bot && trace.flFraction < 0.995f))
                continue;
        }
        target = point;
        best = score;
        found = true;
    }
    return found;
}

static bool DebugShotAngles(void* host, V3& angles, bool& visibleAim)
{
    const unsigned bits = g_debugOptions.bits;
    if (!(bits & Debug::ShotDirection) || !DebugCheck(host) || !Alive(host))
        return false;
    auto v = Vars(host);
    if ((bits & Debug::OnFire) && !(F<int>(v, 0x1a4) & IN_ATTACK))
        return false;
    const V3 eye = Eye(host), view = F<V3>(v, EV_VANGLE), kick = F<V3>(v, EV_PUNCHANGLE);
    V3 point;
    if (!DebugTarget(host, eye, view, point))
        return false;
    const V3 d = point - eye;
    const float pitch = -atan2f(d.z, sqrtf(d.x * d.x + d.y * d.y)) * RAD - kick.x;
    const float yaw = atan2f(d.y, d.x) * RAD - kick.y;
    const float divisor = static_cast<float>(g_debugOptions.smooth);
    angles = {view.x + AngleDiff(pitch, view.x) / divisor, view.y + AngleDiff(yaw, view.y) / divisor, view.z};
    visibleAim = true;
    return true;
}

static void DebugApplyView(void* host, V3 angle)
{
    auto v = Vars(host);
    F<V3>(v, EV_ANGLES) = angle;
    F<int>(v, 0xb0) = 1; // pev->fixangle. Let the engine encode the view update.
}

static bool DebugShotOption(void* host, unsigned option)
{
    return (g_debugOptions.bits & option) && DebugCheck(host);
}

static bool DebugRecoilOverride(void* host)
{
    return DebugShotOption(host, Debug::RecoilOverride);
}

static bool DebugExactHeadShots()
{
    const unsigned bits = g_debugOptions.bits;
    return (bits & Debug::Head) && (bits & (Debug::ShotDirection | Debug::SilentDirection));
}

static bool DebugSolo(void* host)
{
    if (!host || !g_mpDelta || !g_pGlobals || !*g_pGlobals)
        return false;
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    const int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    if (!entOf || maxClients < 1 || maxClients > 64 || entOf(1) != host)
        return false;
    for (int slot = 2; slot <= maxClients; ++slot)
    {
        void* client = entOf(slot);
        if (client)
        {
            const int flags = F<int>(Vars(client), EV_FLAGS);
            if ((flags & FL_CLIENT) && !(flags & FL_FAKECLIENT))
                return false;
        }
    }
    return true;
}

static bool DebugMenuActive()
{
    const DWORD poll = static_cast<DWORD>(InterlockedCompareExchange(&g_debugPoll, 0, 0));
    return poll && GetTickCount() - poll <= 1500;
}

static long DebugMatchStatus(void* host)
{
    if (!host || !g_IndexOfEdict || g_IndexOfEdict(host) != 1 || host != YourEdict())
        return 0;
    long status = Debug::HostReady;
    if (g_CVarGetFloat && g_CVarGetFloat("sv_cheats") != 0.0f)
        status |= Debug::DebugCvarOn;
    if (DebugSolo(host))
        status |= Debug::BotsOnly;
    return status;
}

static constexpr long debugMatchRequirements = Debug::HostReady | Debug::DebugCvarOn | Debug::BotsOnly;

static bool DebugCheck(void* host)
{
    return DebugMenuActive() && DebugMatchStatus(host) == debugMatchRequirements;
}

static void* DebugShotHost(void* player)
{
    if (!(g_debugOptions.bits & (Debug::SilentDirection | Debug::SpreadOverride)) && !DebugExactHeadShots())
        return nullptr;
    void* host = YourEdict();
    return DebugCheck(host) && PrivateOf(host) == player && Alive(host) ? host : nullptr;
}

static bool DebugShotDirection(void* host, V3 source, float reach, float& dx, float& dy, float& dz)
{
    if (!(g_debugOptions.bits & Debug::SilentDirection) && !DebugExactHeadShots())
        return false;
    V3 point;
    if (!DebugTarget(host, source, F<V3>(Vars(host), EV_VANGLE), point, reach))
        return false;
    const V3 d = point - source;
    const float length = Len(d);
    if (length > 0.001f)
    {
        dx = d.x / length;
        dy = d.y / length;
        dz = d.z / length;
        return true;
    }
    return false;
}

static FireBullets3Fn g_debugFireBullets;
using DebugBuckshotFn = void (__fastcall*)(void*, void*, int, float, float, float, float, float, float,
    float, float, float, float, int, int, float, void*);
static DebugBuckshotFn g_debugBuckshot;

static float* __fastcall DebugFireBullets(void* player, void* edx, float* out, float sx, float sy, float sz,
    float dx, float dy, float dz, float spread, float distance, int penetration, int bulletType, int damage,
    float rangeMod, void* pevAttacker, int pistol, int sharedRand, int zero1, int zero2)
{
    if (void* host = DebugShotHost(player))
    {
        DebugShotDirection(host, {sx, sy, sz}, distance, dx, dy, dz);
        if (g_debugOptions.bits & Debug::SpreadOverride)
            spread = 0.0f;
    }
    return g_debugFireBullets(player, edx, out, sx, sy, sz, dx, dy, dz, spread,
                                distance, penetration, bulletType, damage, rangeMod,
                                pevAttacker, pistol, sharedRand, zero1, zero2);
}

static void __fastcall DebugBuckshot(void* player, void* edx, int pellets, float sx, float sy, float sz,
    float dx, float dy, float dz, float spreadX, float spreadY, float spreadZ, float distance,
    int bulletType, int tracerFreq, float damage, void* pevAttacker)
{
    if (void* host = DebugShotHost(player))
    {
        DebugShotDirection(host, {sx, sy, sz}, distance, dx, dy, dz);
        if (g_debugOptions.bits & Debug::SpreadOverride)
            spreadX = spreadY = spreadZ = 0.0f;
    }
    g_debugBuckshot(player, edx, pellets, sx, sy, sz, dx, dy, dz, spreadX, spreadY, spreadZ,
                      distance, bulletType, tracerFreq, damage, pevAttacker);
}

static bool DebugSpreadOverrideEvent(int who)
{
    void* host = YourEdict();
    return g_IndexOfEdict && DebugShotOption(host, Debug::SpreadOverride) && g_IndexOfEdict(host) == who;
}

static void DebugInstallShotHook()
{
    static bool attempted = false;
    if (attempted || (!(g_debugOptions.bits & (Debug::SilentDirection | Debug::SpreadOverride)) && !DebugExactHeadShots()))
        return;
    attempted = true;
    const unsigned char prologue[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8};
    g_debugFireBullets = (FireBullets3Fn)DetourChecked(
        MP_FIREBULLETS3, prologue, sizeof(prologue), (void*)DebugFireBullets, "debug bullet direction");
    g_debugBuckshot = (DebugBuckshotFn)DetourChecked(
        0x113fe080, prologue, sizeof(prologue), (void*)DebugBuckshot, "debug pellet direction");
}

static bool DebugTint(void* entity, void* host)
{
    return DebugShotOption(host, Debug::BotTint) && entity && entity != host &&
           (F<int>(Vars(entity), EV_FLAGS) & FL_FAKECLIENT);
}

static V3 DebugGlowColor()
{
    static const V3 colors[] = {{255, 115, 64}, {79, 237, 190}, {93, 163, 255}, {245, 119, 232}};
    return colors[g_debugOptions.color];
}

static float DebugGlowAmount()
{
    return static_cast<float>(g_debugOptions.glow);
}

static Debug::Player g_debugRoster[64];
static int g_debugRosterCount;

extern "C" __declspec(dllexport) int __cdecl RevivedDebugReadPlayers(Debug::Player* out, int limit)
{
    if (!out || limit < 1)
        return 0;
    AcquireSRWLockShared(&g_debugLock);
    const int count = (std::min)(limit, g_debugRosterCount);
    memcpy(out, g_debugRoster, count * sizeof(*out));
    ReleaseSRWLockShared(&g_debugLock);
    return count;
}

static void DebugRosterFrame(void* host, bool admin, int action, int wanted)
{
    static DWORD next = 0;
    static int token = 0;
    struct RosterIdentity
    {
        FvIdentity entity;
        int token = 0;
    };
    static RosterIdentity identities[65];
    const DWORD now = GetTickCount();
    if (!host && !next)
        return;
    const bool affect = admin && action >= Debug::HurtBot && action <= Debug::KillAllBots;
    if (host && !affect && next && static_cast<LONG>(now - next) < 0)
        return;
    next = host ? now + 250 : 0;
    Debug::Player snapshot[64]{};
    int count = 0;
    if (host)
    {
        auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
        const int maxClients = (std::min)(64, *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS));
        auto kill = reinterpret_cast<EdictFn>(MP_CLIENTKILL + g_mpDelta);
        const unsigned char prologue[] = {0x55, 0x8b, 0xec};
        const bool canKill = Readable((void*)kill, sizeof(prologue)) &&
                             !memcmp((void*)kill, prologue, sizeof(prologue));
        for (int slot = 1; slot <= maxClients; ++slot)
        {
            void* target = entOf(slot);
            auto& identity = identities[slot];
            if (!target || !PrivateOf(target) || !(F<int>(Vars(target), EV_FLAGS) & FL_CLIENT))
            {
                identity = {};
                continue;
            }

            if (identity.entity.edict != target || !FvValid(identity.entity))
                identity = {FvId(target), ++token};
            auto v = Vars(target);
            const bool bot = (F<int>(v, EV_FLAGS) & FL_FAKECLIENT) != 0;
            if (affect && bot && Alive(target) &&
                (action == Debug::KillAllBots || identity.token == wanted))
            {
                if (action == Debug::HurtBot)
                {
                    auto& hp = F<float>(v, EV_HEALTH);
                    hp = (std::min)(hp, (std::max)(1.0f, hp - 25.0f));
                }
                else if (canKill)
                    kill(target);
            }

            auto& row = snapshot[count++];
            row.slot = slot;
            row.health = Alive(target) ? (int)F<float>(v, EV_HEALTH) : 0;
            row.selection = identity.token;
            row.kind = bot ? Debug::BotPlayer : target == host ? Debug::HostPlayer : Debug::HumanPlayer;
            const char* name = String(F<int>(v, EV_NETNAME));
            snprintf(row.name, sizeof(row.name), "%.47s", name && *name ? name : bot ? "Bot" : "Player");
        }
    }
    else
        for (auto& identity : identities)
            identity = {};
    AcquireSRWLockExclusive(&g_debugLock);
    memcpy(g_debugRoster, snapshot, count * sizeof(*snapshot));
    g_debugRosterCount = count;
    ReleaseSRWLockExclusive(&g_debugLock);
}

static int DebugJumpFlags()
{
    if (!DebugCheck(YourEdict()))
        return 0;
    return (g_debugOptions.bits & Debug::AutoHop ? JR_HELD : 0) |
           (g_debugOptions.bits & Debug::NoJumpSlow ? JR_FAST | JR_UNTIRED : 0);
}

static bool DebugStableBulletHit(void* host, int damageBits)
{
    return (damageBits & 2) && DebugShotOption(host, Debug::StableHits);
}

static void DebugRapidReload(void* host)
{
    if (!(g_debugOptions.bits & Debug::RapidReload) || !host || !Alive(host))
        return;
    auto player = static_cast<unsigned char*>(PrivateOf(host));
    auto weapon = player ? CustomActiveItem(player) : nullptr;
    if (!weapon || !Readable(weapon + CG_WPN_IN_RELOAD, 4) || !F<int>(weapon, CG_WPN_IN_RELOAD))
        return;
    constexpr float readySoon = 0.15f;
    auto& playerTimer = F<float>(player, CG_PL_NEXT_ATTACK);
    if (playerTimer > readySoon && playerTimer < 10)
        playerTimer = readySoon;
    for (int field : {CW_WPN_NEXT_PRIMARY, CW_WPN_NEXT_SECONDARY, CW_WPN_IDLE})
    {
        auto& timer = F<float>(weapon, field);
        if (timer > readySoon && timer < 10)
            timer = readySoon;
    }
}

static unsigned char* DebugZombieZProgress(void* host)
{
    if (GameMode() != MODE_ZBZ)
        return nullptr;
    auto get = reinterpret_cast<void* (__cdecl*)(void*)>(0x108F6E90 + g_mpDelta);
    const unsigned char code[] = {0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08};
    if (!Readable((void*)get, sizeof(code)) || memcmp((void*)get, code, sizeof(code)))
        return nullptr;
    void* player = PrivateOf(host);
    auto progress = player ? static_cast<unsigned char*>(get(player)) : nullptr;
    if (!progress || !Readable(progress, 0x4c))
        return nullptr;
    const DWORD table = F<DWORD>(progress, 0) - g_mpDelta;
    return table == 0x117beb30 || table == 0x117bde5c ? progress : nullptr;
}

static void DebugMutation(void* host)
{
    auto progress = DebugZombieZProgress(host);
    if (!progress)
        return;
    auto& credits = F<int>(progress, 0x48);
    if (credits == 0)
        credits = 1;
    FakeCommand(host, "ZBZGainMut", "");
}

static void DebugLevelUp(void* host)
{
    // Use the Zombie Z XP routine to apply its cap, HUD update and unlocks.
    auto progress = DebugZombieZProgress(host);
    if (!progress)
        return;
    auto add = reinterpret_cast<void (__thiscall*)(void*, int, int, bool)>(0x108F49F0 + g_mpDelta);
    const unsigned char addCode[] = {0x55, 0x8b, 0xec, 0x51, 0xa1};
    if (!Readable((void*)add, sizeof(addCode)) || memcmp((void*)add, addCode, sizeof(addCode)))
        return;
    int& level = F<int>(progress, 0x14);
    int& xp = F<int>(progress, 0x18);
    const float threshold = *reinterpret_cast<const float*>(0x11D316B4 + g_mpDelta);
    if (level < 0 || level >= 40 || threshold < 1.0f || threshold > 1000000.0f || !std::isfinite(threshold))
        return;
    const int previousLevel = level, previousXp = xp;
    xp = (int)ceilf(threshold * (level + 1));
    auto& roundCap = *reinterpret_cast<int*>(0x11E62384 + g_mpDelta);
    const int savedCap = roundCap;
    __try
    {
        roundCap = 0;
        add(progress, 0, 0, true);
    }
    __finally
    {
        roundCap = savedCap;
    }
    if (level == previousLevel)
        xp = previousXp;
}

static void DebugShelterControls(void* host, unsigned char* rules, unsigned options)
{
    if (!rules || !Alive(host))
        return;
    auto player = static_cast<unsigned char*>(PrivateOf(host));
    if ((options & Debug::ShelterSkillPoints) && player && Readable(player + SHP_SKILL_POINTS, 2))
    {
        auto& points = F<short>(player, SHP_SKILL_POINTS);
        if (points < 99)
            points = 99;
    }
    if (!(options & Debug::ShelterInstantBuild))
        return;

    static DWORD next = 0;
    const DWORD now = GetTickCount();
    if (next && static_cast<LONG>(now - next) < 0)
        return;
    next = now + 100;
    const int team = TeamOf(host);
    if (team != 1 && team != 2)
        return;
    const auto work = reinterpret_cast<TakeDamageFn>(0x10894e40 + g_mpDelta);
    const unsigned char signature[] = {0x55, 0x8b, 0xec};
    if (!Readable((void*)work, sizeof(signature)) || memcmp((void*)work, signature, sizeof(signature)))
        return;

    std::vector<FvIdentity> pending;
    ForEntitiesNear(Origin(host), 30000.0f, [&](void* building) {
        if (!ShBuilding(building, team) || g_shDemolishing.count(building) || !ShUnfinished(building))
            return;
        auto id = FvId(building);
        auto table = *reinterpret_cast<void***>(id.priv);
        if (!table || !Readable(table + 17, 4))
            return;
        const auto hooked = g_wbOrig.find(table);
        if (table[17] == (void*)work || (hooked != g_wbOrig.end() && hooked->second == work))
            pending.push_back(id);
    });
    auto actor = Vars(host);
    for (const auto& id : pending)
    {
        if (!FvValid(id))
            continue;
        auto building = static_cast<unsigned char*>(id.priv);
        DWORD damageOptions[8]{};
        // Run the game's construction hit to retain its completion side effects.
        for (int i = 0; i < 32 && ShUnfinished(id.edict); ++i)
        {
            const int progress = F<int>(building, 0xe0);
            work(building, nullptr, actor, actor, 1.0f, 0x20000000, (int)damageOptions);
            if (!FvValid(id) || F<int>(building, 0xe0) == progress)
                break;
        }
    }
}

static void DebugFrame()
{
    void* host = YourEdict();
    AcquireSRWLockExclusive(&g_debugLock);
    const int action = g_debugAction;
    const int item = g_debugItem;
    if (g_debugSettingsPending)
    {
        g_debugOptions = g_debugPending;
        g_debugSettingsPending = false;
    }
    g_debugAction = 0;
    ReleaseSRWLockExclusive(&g_debugLock);

    const long matchStatus = DebugMenuActive() ? DebugMatchStatus(host) : 0;
    if (matchStatus != debugMatchRequirements)
    {
        InterlockedExchange(&g_debugStatus, matchStatus);
        DebugMarks(nullptr);
        DebugRosterFrame(nullptr, false, 0, 0);
        if (g_debugGod)
        {
            if (host && g_consoleDebug.god)
            {
                auto vars = Vars(host);
                F<int>(vars, EV_FLAGS) &= ~FL_GODMODE;
                if (F<float>(vars, EV_TAKEDAMAGE) == DAMAGE_NO)
                    F<float>(vars, EV_TAKEDAMAGE) = DAMAGE_AIM;
            }
            g_consoleDebug.god = g_debugGod = false;
        }
        if (g_debugNoclip)
        {
            g_consoleDebug.noclip = g_debugNoclip = false;
            if (host)
                SetMovetype(host);
        }
        g_debugShelter = false;
        return;
    }

    unsigned char* shelterRules = ShRules();
    if (!shelterRules)
        g_debugShelter = false;
    switch (action)
    {
        case Debug::God:
            CmdGod();
            g_debugGod = g_consoleDebug.god;
            break;
        case Debug::Noclip:
            CmdNoclip();
            g_debugNoclip = g_consoleDebug.noclip;
            break;
        case Debug::Shelter:
            if (shelterRules)
                g_debugShelter = !g_debugShelter;
            break;
        case Debug::Level:
            if (GameMode() == MODE_ZBZ)
                DebugLevelUp(host);
            break;
        case Debug::Mutation:
            DebugMutation(host);
            break;
        case Debug::Give:
            if (g_ServerCommand && cfg.weaponModel.count(item))
            {
                char command[32];
                snprintf(command, sizeof(command), "give %d\n", item);
                g_ServerCommand(command);
            }
            break;
    }

    DebugShelterControls(host, shelterRules, g_debugOptions.bits);
    if (g_debugShelter)
    {
        const int index = ShIndex(host);
        const int team = TeamOf(host);
        if (index && team > 0 && team < 3)
        {
            for (int type = 0; type < 3; ++type)
            {
                const int capacity = ShStorageMax(shelterRules, team, type);
                if (capacity > 0)
                    F<int>(shelterRules, SH_STORAGE + team * 0xc + type * 4) = capacity;
                if (type < 2)
                {
                    const int carry = ShCarryMax(shelterRules, host, type);
                    if (carry > 0)
                        F<int>(shelterRules, SH_CARRIED + index * 0xc + type * 4) = carry;
                }
            }
        }
    }
        DebugInstallShotHook();
        DebugRapidReload(host);
        if ((g_debugOptions.bits & Debug::StableHits) && PrivateOf(host))
            WbHookBossTrace(PrivateOf(host));

    DebugRosterFrame(host, true, action, item);
    DebugMarks(host);
    long state = matchStatus | Debug::Active | Debug::DebugEnabled | Debug::RosterAdmin;
    if (g_consoleDebug.god)
        state |= Debug::GodEnabled;
    if (g_consoleDebug.noclip)
        state |= Debug::NoclipEnabled;
    if (GameMode() == MODE_ZBZ)
        state |= Debug::ZombieZAvailable;
    if (shelterRules)
        state |= Debug::ShelterAvailable;
    if (g_debugShelter)
        state |= Debug::ShelterEnabled;
    InterlockedExchange(&g_debugStatus, state);
}
