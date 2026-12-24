// botassist: mistakes of Condition Zero's own bots, still in mp.dll, put right. Included by botassist.cpp.
//
// Found by jamesontucker for Loner-Strike (https://github.com/jamesontucker/Loner-Strike; its bot brain is a fork of ReGameDLL_CS,
// MIT), who fixed them in the source of the 2004 bots. Nexon's mp.dll has the same ones; the code here is ours, for its binary.
//
//  1. Hunting (HuntState::OnUpdate 0x112f7700): it looks for the area nobody of the team has been to for longest, and then always
//     writes one drawn from all of them over it. Bots wandered over the same places. Here each one gets a place long unseen, away from
//     the ones its teammates are on their way to; and one it can't get to isn't asked for again for a while.
//  2. Backing off (TryToRetreat 0x1130f330) and going away to reload (0x11315237) told the bot to ignore every enemy for 10 s: it got
//     there blind, or was shot in the back without an answer. 0.8 s.
//  3. Attack (0x1130e960) did nothing while the gun was being reloaded: the bot stood there without aiming or moving.
//  4. A hiding place already taken (HideState 0x112f6b90): another was taken for the usual 30 to 60 s, and not for what was left of
//     its time (a step out of the way became a camp).
//  5. A bomb dropped by a wall or on an edge isn't over any area: the bot gave up at once. The nearest area, as people go.
static const DWORD MP_HUNT_PICK = 0x112f7ac3, MP_HUNT_PICKED = 0x112f7af9, MP_RETREAT_IGNORE = 0x1130f356, MP_RELOAD_IGNORE = 0x1131523a,
                   MP_ATTACK_RELOADING = 0x1130e9c5, MP_ATTACK_SHELLS = 0x1130e9d2, MP_HIDE_AGAIN_CALL = 0x112f7316, MP_HIDE = 0x1130ed00,
                   MP_BOMB_AREA_CALL = 0x112f582a, MP_AREA_AT = 0x11326860, MP_NEAREST_AREA = 0x11326da0;
static const int BOT_TEAM = 0x6c, BOT_STATE = 0x3958, BOT_STATE_SINCE = 0x395c, HIDE_DURATION = 0x38d0; // CCSBot
static const int NAVAREA_LO = 0x8, NAVAREA_HI = 0x14, NAVAREA_CLEARED = 0x38;                          // (+ 4 x team, 1 or 2)
static const float SB_IGNORE = 0.8f, HUNT_ROOM = 150.0f, HUNT_OLDEST = 120.0f, HUNT_APART = 700.0f, HUNT_NO_WAY = 1.5f;

struct SbHunt { void *me, *area; float at; };
static SbHunt g_sbHunts[64];
static int g_sbHidden, g_sbBombs;

static float SbNow() { return *(float*)*g_pGlobals; }
static float SbRnd(float lo, float hi) { return lo + (hi - lo) * (float)(rand() & 0x7fff) / 32767.0f; }

// where a bot that hunts goes next (state: its HuntState, whose +4 is the area)
static void* SbHuntPickArea(unsigned char* state, unsigned char* me)
{
    MsList* list = (MsList*)(MP_NAV_AREA_LIST + g_mpDelta);
    int team = *(int*)(me + BOT_TEAM);
    if (!list->head || !list->size || team < 1 || team > 2)
        return nullptr;
    float now = SbNow();
    SbHunt* mine = nullptr;
    for (auto& h : g_sbHunts)
        if (h.me == me || (!mine && (!h.me || h.at > now)))
        {
            mine = &h;
            if (h.me == me)
                break;
        }
    if (!mine)
        mine = &g_sbHunts[rand() % 64];
    void* failed = mine->me == me && now >= mine->at && now - mine->at < HUNT_NO_WAY ? mine->area : nullptr;

    V3 taken[32]; // where the teammates that hunt are going
    int mates = 0;
    for (int i = 1; i <= 32 && mates < 32; i++)
    {
        unsigned char* o = McPlayer(i);
        if (!o || o == me || *(void**)o != *(void**)me || *(int*)(o + BOT_TEAM) != team)
            continue;
        unsigned char* s = o + (state - me);
        unsigned char* a = *(unsigned char**)(o + BOT_STATE) == s ? *(unsigned char**)(s + 4) : nullptr;
        if (a && Readable(a, NAVAREA_CONNECT))
            taken[mates++] = V3{ F<float>(a, NAVAREA_CENTER), F<float>(a, NAVAREA_CENTER + 4), F<float>(a, NAVAREA_CENTER + 8) };
    }

    unsigned char *best = nullptr, *any = nullptr;
    float top = 0;
    unsigned seen = 0;
    for (MsNode* n = list->head->next; n && n != list->head && seen < list->size; n = n->next)
    {
        unsigned char* a = (unsigned char*)n->value;
        if (rand() % (int)++seen == 0)
            any = a;
        float& cleared = F<float>(a, NAVAREA_CLEARED + 4 * team);
        if (a == failed)
        {
            cleared = now; // (there was no way there)
            continue;
        }
        if (F<float>(a, NAVAREA_HI) - F<float>(a, NAVAREA_LO) < HUNT_ROOM || F<float>(a, NAVAREA_HI + 4) - F<float>(a, NAVAREA_LO + 4) < HUNT_ROOM)
            continue;
        float score = min(now - cleared, HUNT_OLDEST) * SbRnd(0.6f, 1.0f); // (at the start of a round they're all as old)
        for (int i = 0; i < mates; i++)
        {
            float dx = F<float>(a, NAVAREA_CENTER) - taken[i].x, dy = F<float>(a, NAVAREA_CENTER + 4) - taken[i].y;
            if (dx * dx + dy * dy < HUNT_APART * HUNT_APART)
            {
                score *= 0.3f;
                break;
            }
        }
        if (score > top)
        {
            top = score;
            best = a;
        }
    }
    if (!best)
        best = any;
    *mine = SbHunt{ me, best, now };
    return best;
}

static void* __cdecl SbHuntPick(unsigned char* state, unsigned char* me)
{
    __try { return SbHuntPickArea(state, me); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

static DWORD g_sbHuntPicked;
static __declspec(naked) void SbHuntStub() // in the middle of the function: ebx its HuntState, esi the bot
{
    __asm {
        push esi
        push ebx
        call SbHuntPick
        add esp, 8
        mov [ebx + 4], eax
        jmp [g_sbHuntPicked]
    }
}

typedef void(__fastcall* SbHideFn)(unsigned char* me, void* edx, void* area, float duration, float range, int hold);
static void __fastcall SbHideAgain(unsigned char* me, void* edx, void* area, float, float range, int hold)
{
    float meant = *(float*)(me + HIDE_DURATION), left = meant > 0 ? meant - (SbNow() - *(float*)(me + BOT_STATE_SINCE)) : -1.0f;
    g_sbHidden++;
    ((SbHideFn)(MP_HIDE + g_mpDelta))(me, edx, area, meant > 0 ? max(1.5f, left) : -1.0f, range, hold);
}

typedef void*(__fastcall* SbAreaAtFn)(void* grid, void* edx, const float* at, float below);
typedef void*(__fastcall* SbNearestAreaFn)(void* grid, void* edx, const float* at, int throughWalls, int);
static void* __fastcall SbBombArea(void* grid, void* edx, const float* at, float below)
{
    void* area = ((SbAreaAtFn)(MP_AREA_AT + g_mpDelta))(grid, edx, at, below);
    if (area)
        return area;
    area = ((SbNearestAreaFn)(MP_NEAREST_AREA + g_mpDelta))(grid, edx, at, 0, 0);
    if (area && g_sbBombs++ < 5)
        Log("bots: the bomb isn't over the mesh, they go to the area nearest to it");
    return area;
}

static bool SbWrite(DWORD at, const unsigned char* was, const unsigned char* now, int len) // "was" null: checked by the caller
{
    unsigned char* p = (unsigned char*)(at + g_mpDelta);
    DWORD old;
    if (!Readable(p, len) || (was && memcmp(p, was, len)) || !VirtualProtect(p, len, PAGE_EXECUTE_READWRITE, &old))
        return false;
    memcpy(p, now, len);
    VirtualProtect(p, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
    return true;
}
static bool SbCall(DWORD at, DWORD was, void* hook) // a call to another function
{
    unsigned char* p = (unsigned char*)(at + g_mpDelta);
    if (!Readable(p, 5) || p[0] != 0xe8 || *(int*)(p + 1) != (int)(was - (at + 5)))
        return false;
    int to = (int)((unsigned char*)hook - (p + 5));
    return SbWrite(at + 1, nullptr, (const unsigned char*)&to, 4);
}

static void FixStockBots()
{
    bool ok[5] = {};
    unsigned char* p = (unsigned char*)(MP_HUNT_PICK + g_mpDelta);
    // mov ecx, [RandomLong]; lea eax, [edx - 1]; push eax; push 0; call ecx ... and "call IsVoxelMap" where it goes on
    if (Readable(p, 0x3c) && p[0] == 0x8b && p[1] == 0x0d && !memcmp(p + 6, "\x8d\x42\xff\x50\x6a\x00\xff\xd1", 8) && p[0x36] == 0xe8)
    {
        unsigned char jump[6] = { 0xe9, 0, 0, 0, 0, 0x90 };
        *(int*)(jump + 1) = (int)((unsigned char*)SbHuntStub - (p + 5));
        g_sbHuntPicked = MP_HUNT_PICKED + g_mpDelta;
        ok[0] = SbWrite(MP_HUNT_PICK, nullptr, jump, 6);
    }
    const unsigned char tenSeconds[7] = { 0xc7, 0x04, 0x24, 0x00, 0x00, 0x20, 0x41 }; // mov [esp], 10.0
    unsigned char less[7] = { 0xc7, 0x04, 0x24 };
    memcpy(less + 3, &SB_IGNORE, 4);
    ok[1] = SbWrite(MP_RETREAT_IGNORE, tenSeconds, less, 7) & SbWrite(MP_RELOAD_IGNORE, tenSeconds, less, 7);
    const unsigned char out1[6] = { 0x0f, 0x85, 0x0c, 0x02, 0x00, 0x00 }, out2[6] = { 0x0f, 0x85, 0xff, 0x01, 0x00, 0x00 }, // jne: out
        nops[6] = { 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 };
    ok[2] = SbWrite(MP_ATTACK_RELOADING, out1, nops, 6) & SbWrite(MP_ATTACK_SHELLS, out2, nops, 6);
    ok[3] = SbCall(MP_HIDE_AGAIN_CALL, MP_HIDE, (void*)SbHideAgain);
    ok[4] = SbCall(MP_BOMB_AREA_CALL, MP_AREA_AT, (void*)SbBombArea);
    Log("bots: the game's own mistakes put right (after Loner-Strike's fixes): hunting %s, backing off %s, aiming while reloading %s, "
        "hiding again %s, dropped bomb %s", ok[0] ? "ok" : "no", ok[1] ? "ok" : "no", ok[2] ? "ok" : "no", ok[3] ? "ok" : "no", ok[4] ? "ok" : "no");
}
