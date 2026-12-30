// ---------------------------------------------------------------- the dead who wait watch the living
// In the modes with a respawn (Metal Arena, Deathmatch, Zombie Union...) the game leaves a dead player looking at their own body until
// they come back (pev->iuser1 set, iuser2 themselves): some seconds in most, 20 in Metal Arena (user, 2026-12-30). Only who is out for
// the round sees the others. Three seconds after dying a person starts to see through somebody alive, with the game's own code and keys
// (attack: another one, jump: from behind or through their eyes): SetObserverMode 0x114a0840 and FindNextPlayer 0x114a01a0, the two
// "specmode" and "follownext" call. The room's rule on whom the dead may watch (mp_forcecamera) stays: team mates first, and in the
// modes without teams anybody. CBasePlayer::Spawn (0x114d1a90) puts iuser1 back to 0. The "other" modes do the same from their
// plugins (csnz_modes.inc, watch_another).
static const DWORD MP_OBSERVER_MODE = 0x114a0840, MP_OBSERVER_NEXT = 0x114a01a0;
static const int DW_CAN_SWITCH = 0x1f71, DW_NEXT_FOLLOW = 0x1cf0, DW_IUSER1 = 0x274, DW_IUSER2 = 0x278;

// the first person alive this one may watch: their own team's, else (in a mode without teams, or with nobody of theirs left) anybody
static bool DwAnybody(void* e, int team, bool mates)
{
    for (int i = 1; i <= 32; i++)
    {
        void* o = SfPlayerAt(i);
        unsigned char* p = o && o != e ? (unsigned char*)PrivateOf(o) : nullptr;
        if (p && Alive(o) && Readable(p + 0x6c, 4) && (!mates || *(int*)(p + 0x6c) == team))
            return true;
    }
    return false;
}

static void DwFrameBody()
{
    static float deadAt[33], next = 0;
    float now = Now();
    if (now < next && next - now < 1.0f)
        return;
    next = now + 0.25f;
    static int seen = 0;
    static bool ok = false, looked = false;
    if (!looked)
    {
        looked = true;
        static const unsigned char mode[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 }, who[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c, 0x53 };
        ok = !memcmp((void*)(MP_OBSERVER_MODE + g_mpDelta), mode, 6) && !memcmp((void*)(MP_OBSERVER_NEXT + g_mpDelta), who, 7);
        if (!ok)
            Log("dead players: unexpected code in mp.dll, they wait looking at their body");
    }
    if (!ok)
        return;
    for (int i = 1; i <= 32; i++)
    {
        void* e = SfPlayerAt(i);
        auto v = e ? Vars(e) : nullptr;
        if (!v || !(F<int>(v, EV_FLAGS) & FL_CLIENT) || !IsHuman(e) || Alive(e))
        {
            deadAt[i] = 0;
            continue;
        }
        unsigned char* p = (unsigned char*)PrivateOf(e);
        if (!p || !Readable(p, 0x2200) || F<float>(v, EV_DEADFLAG) == 0.0f)
            continue;
        int team = *(int*)(p + 0x6c);
        if (team != 1 && team != 2)
            continue; // (still choosing, or a spectator already)
        if (!deadAt[i] || deadAt[i] > now)
            deadAt[i] = now;
        int how = F<int>(v, DW_IUSER1), whom = F<int>(v, DW_IUSER2);
        void* target = whom >= 1 && whom <= 32 && whom != i ? SfPlayerAt(whom) : nullptr;
        if (now - deadAt[i] < 3.0f || !GetPrivateProfileIntA("BotAssist", "DeadWatch", 1, (std::string(g_dir) + "botassist.ini").c_str()) || how == 3 || (how && target && Alive(target)))
            continue; // (3: flying around, their choice)
        if (!DwAnybody(e, team, true) && !DwAnybody(e, team, false))
            continue;
        p[DW_CAN_SWITCH] = 1;
        *(float*)(p + DW_NEXT_FOLLOW) = 0;
        F<int>(v, DW_IUSER1) = 2; // (another than the one asked for below, which does nothing for the same)
        ((void(__fastcall*)(void*, void*, int, const char*))(MP_OBSERVER_NEXT + g_mpDelta))(p, nullptr, 0, nullptr);
        ((void(__fastcall*)(void*, void*, int))(MP_OBSERVER_MODE + g_mpDelta))(p, nullptr, 4);
        if (seen++ < 20)
            Log("dead players: player %d watches player %d until they come back (mode %d, view %d)", i, F<int>(v, DW_IUSER2), GameMode(), F<int>(v, DW_IUSER1));
    }
}

static void DeadWatchFrame()
{
    static bool off = false;
    if (off)
        return;
    __try
    {
        DwFrameBody();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        off = true;
        Log("dead players: exception 0x%08lX, they wait looking at their body", GetExceptionCode());
    }
}
