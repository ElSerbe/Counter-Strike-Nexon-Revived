// ---------------------------------------------------------------- more blood (Extra Settings > Blood)
// Asked for in the plugins' thread (#314) and one of the things Loner-Strike has; written for this game. Every wound splashes and
// leaves a stain on the wall or the floor behind, a death leaves a pool, and a head shot goes on for a second. They're the messages
// of the game's own blood, so whoever comes in to the room sees it without having anything. Off unless the room turns it on.
// mp.dll: byte 0xe54 of a player says that a head shot killed them (the death message's). The messages are as this engine reads them
// (hw.dll 0x023c9dd0), which isn't always Half-Life's way: one byte more or less closes the match with "Illegible server message".
static const int GR_HEADSHOT = 0xe54, GR_RED = 70;

struct GrPlayer
{
    void* edict = nullptr;
    float health = 0;
    bool alive = false;
    DWORD next = 0, spurtAt = 0;
    int spurts = 0;
    V3 spurtFrom = { 0, 0, 0 };
};

static bool GrReady()
{
    return g_MessageBegin && g_WriteByte && g_WriteShort && g_WriteCoord && g_MessageEnd && g_TraceLine;
}

static void GrSplash(V3 at, float size)
{
    g_MessageBegin(4 /* MSG_PVS */, 23 /* SVC_TEMPENTITY */, (float*)&at, nullptr);
    g_WriteByte(115); // TE_BLOODSPRITE
    g_WriteCoord(at.x);
    g_WriteCoord(at.y);
    g_WriteCoord(at.z);
    g_WriteByte((int)(std::max)(3.0f, (std::min)(16.0f, size))); // (only its size in this engine: Half-Life's has the sprites and the colour before)
    g_MessageEnd();
}

static void GrStream(V3 at, V3 to, int speed)
{
    g_MessageBegin(4 /* MSG_PVS */, 23 /* SVC_TEMPENTITY */, (float*)&at, nullptr);
    g_WriteByte(103); // TE_BLOOD (the stream, 101, comes out orange)
    g_WriteCoord(at.x);
    g_WriteCoord(at.y);
    g_WriteCoord(at.z);
    g_WriteCoord(to.x);
    g_WriteCoord(to.y);
    g_WriteCoord(to.z);
    g_WriteByte(GR_RED);
    g_WriteByte(speed);
    g_MessageEnd();
}

// a stain on the first wall or floor that way (the world's only: a decal on a door needs the door)
static void GrStain(void* player, V3 from, V3 dir, float reach, bool big)
{
    static int stains[8], pools[2], known = 0;
    if (!known)
    {
        known = 1;
        char name[16];
        for (int i = 0; i < 8; i++)
        {
            sprintf_s(name, "{blood%d", i + 1);
            stains[i] = g_DecalIndex ? g_DecalIndex(name) : -1;
        }
        for (int i = 0; i < 2; i++)
        {
            sprintf_s(name, "{bigblood%d", i + 1);
            pools[i] = g_DecalIndex ? g_DecalIndex(name) : -1;
        }
        Log("blood: stains %d to %d, pools %d and %d", stains[0], stains[7], pools[0], pools[1]);
    }
    TraceResult tr;
    if (Trace(from, from + dir * reach, player, 1, tr) || tr.fStartSolid || !tr.pHit || (g_IndexOfEdict && g_IndexOfEdict(tr.pHit)))
        return;
    int decal = big ? pools[(int)SgRand(0, 1.99f)] : -1;
    if (decal <= 0)
        decal = stains[(int)SgRand(0, 7.99f)];
    if (decal <= 0)
        return;
    V3 at = { tr.vecEndPos[0], tr.vecEndPos[1], tr.vecEndPos[2] };
    g_MessageBegin(4 /* MSG_PVS */, 23 /* SVC_TEMPENTITY */, (float*)&at, nullptr);
    g_WriteByte(116); // TE_WORLDDECAL: here the decal has two bytes, and there is no TE_WORLDDECALHIGH (a message this engine can't read)
    g_WriteCoord(at.x);
    g_WriteCoord(at.y);
    g_WriteCoord(at.z);
    g_WriteShort(decal);
    g_MessageEnd();
}

static V3 GrAround(float up)
{
    float a = SgRand(0, 6.283f);
    return { cosf(a), sinf(a), up };
}

static void GoreFrame()
{
    static GrPlayer players[DC_PLAYERS];
    static int level = -1;
    if (!g_roomOpts.moreBlood || !GrReady())
        return;
    if (level != g_nav.level)
    {
        level = g_nav.level;
        for (auto& p : players)
            p = GrPlayer();
    }
    DWORD now = GetTickCount() | 1;
    for (int i = 1; i < DC_PLAYERS; i++)
    {
        GrPlayer& p = players[i];
        void* e = DcEdict(i);
        if (!e)
        {
            p = GrPlayer();
            continue;
        }
        float health = F<float>(Vars(e), EV_HEALTH);
        bool alive = Alive(e);
        if (p.spurts > 0 && !alive && (int)(now - p.spurtAt) >= 0)
        {
            p.spurts--;
            p.spurtAt = now + 110;
            GrStream(p.spurtFrom, GrAround(SgRand(1.5f, 3.0f)), 90 + p.spurts * 12);
        }
        if (p.edict == e && p.alive)
        {
            V3 chest = Origin(e) + V3{ 0, 0, 12 };
            float hurt = p.health - health;
            if (!alive)
            {
                unsigned char* player = (unsigned char*)PrivateOf(e);
                bool head = player && player[GR_HEADSHOT];
                V3 at = head ? Origin(e) + V3{ 0, 0, 26 } : chest;
                GrSplash(at, 14);
                GrStain(e, chest, { 0, 0, -1 }, 120, true);
                for (int k = 0; k < (head ? 6 : 4); k++)
                    GrStain(e, at, GrAround(SgRand(-0.9f, 0.3f)), 140, false);
                p.spurts = head ? 9 : 3;
                p.spurtAt = now;
                p.spurtFrom = at;
            }
            else if (hurt >= 5 && (int)(now - p.next) >= 0)
            {
                p.next = now + 120;
                GrSplash(chest + V3{ SgRand(-6, 6), SgRand(-6, 6), SgRand(-8, 10) }, 4 + hurt / 8);
                GrStain(e, chest, GrAround(SgRand(-1.2f, 0.2f)), 130, false);
            }
        }
        p.edict = e;
        p.health = health;
        p.alive = alive;
    }
}

static void SafeGoreFrame()
{
    __try
    {
        GoreFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int reports = 0;
        if (reports++ < 3)
            Log("blood: an error in the frame");
    }
}
