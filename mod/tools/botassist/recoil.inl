// ---------------------------------------------------------------- how much the weapons kick (a room option)
// The Extra Settings page's "Recoil": what every shot moves the weapon, in percent of the weapon's own (100), for people and bots
// alike, as a way to even out weapons besides their damage (players' complaints, 2026-12-24). 0: none.
// The recoil is the host's: client.dll has no copy of it and gets the punchangle with the rest of the player, so the people who join
// have it too without knowing about the option. mp.dll does it in two ways:
//   - KickBack (0x11529eb0, thiscall on the weapon, "ret 0x1c": up and sideways for the first shot, the same for each one more, the
//     most of both, how often it changes sides): the rifles, submachine guns and machine guns. Its numbers are scaled, the limits too;
//   - the pistols, shotguns and snipers add to the punchangle by themselves: what it grew in the frame with the shot is scaled. The
//     blows and falls that shake the view too aren't touched (no shot in that frame).
// The mods' guns with a recoil of their own keep it, on top of this.
static const DWORD MP_KICKBACK = 0x11529eb0;
static const unsigned char RC_KICKBACK_CODE[] = { 0x55, 0x8b, 0xec, 0x56, 0x8b, 0xf1 }; // push ebp; mov ebp,esp; push esi; mov esi,ecx
typedef void(__fastcall* RcKickBackFn)(unsigned char* weapon, void* edx, float up, float side, float upMore, float sideMore,
                                       float upMost, float sideMost, int turn);
static RcKickBackFn g_rcKickBack = nullptr;

struct RcPlayer
{
    unsigned char* weapon = nullptr;
    int clip = -1;
    float punch[3] = {};
    bool kicked = false; // KickBack ran since the last frame: it's scaled already
};
static RcPlayer g_rcPlayers[65];

static float RcScale() { return g_roomOpts.recoil / 100.0f; }

static void RcKicked(unsigned char* weapon)
{
    __try
    {
        unsigned char* player = *(unsigned char**)(weapon + WPN_PLAYER);
        int i = player ? CwIndex(*(void**)(*(unsigned char**)(player + 8) + EV_CONTAINING_ENTITY)) : 0;
        if (i > 0 && i < 65)
            g_rcPlayers[i].kicked = true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __fastcall HookedKickBack(unsigned char* weapon, void* edx, float up, float side, float upMore, float sideMore,
                                      float upMost, float sideMost, int turn)
{
    float k = RcScale();
    if (k != 1)
    {
        RcKicked(weapon);
        up *= k, side *= k, upMore *= k, sideMore *= k, upMost *= k, sideMost *= k;
    }
    g_rcKickBack(weapon, edx, up, side, upMore, sideMore, upMost, sideMost, turn);
}

static void RcFrame()
{
    static bool tried = false;
    if (!tried && g_mpDelta != 0xffffffff)
    {
        tried = true;
        g_rcKickBack = (RcKickBackFn)DetourChecked(MP_KICKBACK, RC_KICKBACK_CODE, sizeof(RC_KICKBACK_CODE), (void*)HookedKickBack, "recoil");
        Log("recoil: the room's option %s", g_rcKickBack ? "is ready" : "has no effect on the rifles");
    }
    float k = RcScale();
    if (k == 1 || !g_pGlobals || !*g_pGlobals)
        return;
    for (int i = 1; i < 65; i++)
    {
        RcPlayer& s = g_rcPlayers[i];
        void* e = SfPlayerAt(i);
        unsigned char* p = e && Alive(e) ? (unsigned char*)PrivateOf(e) : nullptr;
        unsigned char* w = p && Readable(p, 0x2170) ? ItemHandle(p + PLAYER_ACTIVE_ITEM) : nullptr;
        if (!w || !Readable(w, 0x180))
        {
            s.weapon = nullptr;
            continue;
        }
        float* punch = (float*)(Vars(e) + EV_PUNCHANGLE);
        int clip = *(int*)(w + WPN_CLIP);
        if (w == s.weapon && clip < s.clip && !s.kicked)
            for (int n = 0; n < 2; n++)
                if (fabsf(punch[n]) > fabsf(s.punch[n]) || punch[n] * s.punch[n] < 0) // (not what it goes down by itself)
                    punch[n] = s.punch[n] + (punch[n] - s.punch[n]) * k;
        s.weapon = w;
        s.clip = clip;
        s.kicked = false;
        memcpy(s.punch, punch, sizeof(s.punch));
    }
}

static void SafeRcFrame()
{
    __try
    {
        RcFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("recoil: exception 0x%08lX", GetExceptionCode());
    }
}
