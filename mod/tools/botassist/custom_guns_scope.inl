// ---------------------------------------------------------------- custom guns: what a weapon fires through its scope (mods)
// The AK-47 Paladin (carrier "buffak") fires through its scope a ball that flies: its class' vfunc 0x348 (mp.dll 0x10bde4a0: where from,
// which way, who) makes a buffak47ammo, seen as sprites/muzzleflash19.spr, blue. A mod's gun on it with a "scopeShot" (custom_shots.inl:
// a "beam" or a "burst") fires that instead, in the same moment, so the ball is never made. Its hits set off the script's rules,
// as a bullet's (user, 2026-12-23: the AK47 Blood Lord showed the blue ball, and Nexon's hits at once with a red line).
// With "healthAbove" it doesn't fire with that part of the health or less: the trigger is held back here and in this PC's prediction.
// Its sound: client.dll plays the carrier's by names that aren't its item's (g_cgVoices); "scopeSounds" are the ones through the scope.
// Only the Paladin's class has it: on any other carrier a "scopeShot" is left out, with a line in the log.
static const DWORD MP_BUFFAK_VTABLE = 0x11825a8c, MP_BUFFAK_BALL = 0x10bde4a0;
static const int CG_VT_BALL = 0x348 / 4;
typedef void(__fastcall* CgBallFn)(void* weapon, void* edx, void* start, void* dir, void* player);
static CgBallFn g_cgBall;

static bool CgScopeBlocked(void* e, const CgDef& g)
{
    if (!g.scope || g.scopeAbove <= 0 || !CgScoped(e))
        return false;
    float most = F<float>(Vars(e), WB_EV_MAX_HEALTH);
    return F<float>(Vars(e), EV_HEALTH) <= (most < 1 ? 100 : most) * g.scopeAbove / 100;
}

static bool CgScopeFire(unsigned char* w)
{
    unsigned char* p = CgOn() && Readable(w, 0x180) ? *(unsigned char**)(w + WPN_PLAYER) : nullptr;
    unsigned char* pev = p && Readable(p + 8, 4) ? *(unsigned char**)(p + 8) : nullptr;
    void* e = pev && Readable(pev + EV_CONTAINING_ENTITY, 4) ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    int i = e ? CwIndex(e) : 0, d = i ? CgDefOf(i, w) : -1;
    if (d < 0 || !g_cgDefs[d].scope)
        return false;
    if (!CgScopeBlocked(e, g_cgDefs[d]))
        CsFire(e, g_cgDefs[d].scope, Eye(e), SfAim(e), false);
    return true;
}

static bool SafeCgScopeFire(void* w)
{
    __try
    {
        return CgScopeFire((unsigned char*)w);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("custom guns: exception 0x%08lX in a scope's shot (the carrier's is fired)", GetExceptionCode());
        return false;
    }
}

static void __fastcall HookedCgBall(void* weapon, void* edx, void* start, void* dir, void* player)
{
    if (!SafeCgScopeFire(weapon))
        g_cgBall(weapon, edx, start, dir, player);
}

// goes in with the first of those guns, once for each mp.dll
static void CgHookScope()
{
    static DWORD done = 0;
    if (done == g_mpDelta + 1)
        return;
    bool any = false;
    for (auto& g : g_cgDefs)
        any |= g.scope != nullptr;
    if (!any)
        return;
    done = g_mpDelta + 1;
    void** slot = (void**)(MP_BUFFAK_VTABLE + g_mpDelta) + CG_VT_BALL;
    DWORD old;
    bool ok = Readable(slot, 4) && (DWORD)*slot == MP_BUFFAK_BALL + g_mpDelta && VirtualProtect(slot, 4, PAGE_READWRITE, &old);
    if (ok)
    {
        g_cgBall = (CgBallFn)*slot;
        *slot = (void*)HookedCgBall;
        VirtualProtect(slot, 4, old, &old);
    }
    Log("custom guns: the AK-47 Paladin's shot through the scope is %s", ok ? "the mod's, for its guns with a \"scopeShot\"" : "still the game's: mp.dll isn't the expected one");
}

static int CgReserveOf(const CgDef& g, unsigned char* w, int& own); // custom_guns_ammo.inl

// each frame of whoever holds one
static void CgScopeFrame(void* e, const CgDef& g, unsigned char* w)
{
    if (CgScopeBlocked(e, g))
    {
        float* next = (float*)(w + WPN_NEXT_PRIMARY);
        next[0] = (std::max)(next[0], 0.1f);
    }
    // the ammunition it takes besides its magazine, more than its carrier's: a new one brings it all (what's bought later: CgShotFrame)
    if (g.reserve > 0 || g.magazines > 0)
    {
        int own = 0, most = CgReserveOf(g, w, own);
        int type = *(int*)(w + WPN_AMMO_TYPE);
        int* have = type > 0 && type < 0x100 ? (int*)((unsigned char*)PrivateOf(e) + PL_AMMO + type * 4) : nullptr;
        CgTag* tag = have ? CgTagOf(CgEdict(w)) : nullptr;
        if (tag && !tag->stocked)
        {
            tag->stocked = true;
            if (!most && g.magazines > 0) // (its first magazine, as the game gives it)
                most = tag->reserve = (std::min)(999, g.magazines * *(int*)(w + WPN_CLIP));
            if (own > 0 && *have >= own && *have < most)
                *have = most;
            static int told = 0;
            if (!g.reserveOwn && told++ < 20)
                Log("custom guns: '%s' takes %d bullets besides its magazine, its carrier %d (it has %d)", g.base.id.c_str(), most, own, *have);
        }
        if (tag && most > 0 && most < own && *have > most && !(CgModeNow() & 4)) // (fewer: not in the scenarios, where supplies are found)
            *have = most;
    }
}

// the names client.dll's sounds have for the carriers whose item is called otherwise
static const char* const g_cgVoices[][2] = { { "buffak", "ak47buff" }, { "buffawp", "awpbuff" }, { "buffm4", "m4a1buff" } };
static const char* CgVoiceOf(const char* carrier)
{
    for (auto& v : g_cgVoices)
        if (!strcmp(v[0], carrier))
            return v[1];
    return carrier;
}

// a "rage" that is over, by its time or because its weapon was put away
static void CgRageFrame(void* e, int i, unsigned char* w)
{
    CgPlayer& s = g_cgPlayers[i];
    int was = s.rageDef;
    if (was < 0)
    {
        if (CpRaging(i) && s.def >= 0 && g_cgDefs[s.def].shot[2])
            s.rageDef = s.def, s.rageWeapon = w;
        return;
    }
    const CsShot* power = was < (int)g_cgDefs.size() ? g_cgDefs[was].shot[2].get() : nullptr;
    if (!Alive(e) || !power)
    {
        CpRageEnd(i);
        s.rageDef = -1;
        return;
    }
    if (CpRaging(i) && power->rageKeep >= 0 && w != s.rageWeapon)
    {
        float left = CpRageEnd(i);
        CgTag* tag = Readable(s.rageWeapon, 0x180) ? CgTagOf(CgEdict((unsigned char*)s.rageWeapon)) : nullptr;
        if (tag && tag->rounds >= 0 && power->rage > 0)
            tag->rounds = (std::max)(tag->rounds, (int)(left / power->rage * power->rageKeep * power->maxRounds));
    }
    if (!CpRaging(i))
    {
        CwSound(e, power->endSounds);
        s.rageDef = -1;
    }
}
