// ---------------------------------------------------------------- a zombie's traps on the floor (#393)
// The Heavy Zombie's trap (CZombiTrap "zombitrap") holds whoever of the other side comes within 40 u for three or four seconds. People
// see it on the floor; no AI player did, and they walked into it one after another. They go around it now: the direction they were
// going to walk in is turned to the free side, and one who is nearly on it steps back. Every mode with those zombies, bots of the
// game's AI and ours alike (it's done to the finished command). Who is already held can't walk, and shoots on.
static const float TS_NEAR = 170, TS_CLEAR = 66;
struct TsTrap
{
    V3 at;
    int team;
};
static std::vector<TsTrap> g_tsTraps;
static float g_tsLooked = -1;
static int g_tsLevel = -1, g_tsTurns = 0;

static void TsLook(float now)
{
    if (g_tsLevel == g_nav.level && now - g_tsLooked < 0.3f && now >= g_tsLooked)
        return;
    if (g_tsLevel != g_nav.level)
        g_tsTurns = 0;
    g_tsLevel = g_nav.level;
    g_tsLooked = now;
    g_tsTraps.clear();
    auto find = (void*(__cdecl*)(void*, const char*))(MP_UTIL_FIND_ENTITY_BY_CLASSNAME + g_mpDelta);
    unsigned char* p = nullptr;
    for (int k = 0; k < 64 && (p = (unsigned char*)find(p, "zombitrap")) != nullptr && Readable(p, 0x70); k++)
    {
        unsigned char* v = *(unsigned char**)(p + 8);
        if (v && Readable(v, 0x240) && !(F<int>(v, EV_FLAGS) & FL_KILLME_FLAG))
            g_tsTraps.push_back(TsTrap{ Vec((float*)(v + 8)), *(int*)(p + 0x6c) });
    }
}

static void TrapStep(void* bot, const float* aim, float& fwd, float& side, unsigned short& buttons, float now)
{
    if (!ZombieMode(GameMode()) || !g_TraceHull)
        return;
    TsLook(now);
    if (g_tsTraps.empty())
        return;
    unsigned char* pl = *(unsigned char**)((unsigned char*)bot + 0x80);
    if (!pl || !Readable(pl + 0x2166, 1) || pl[0x2166] || !Alive(bot))
        return;
    int team = *(int*)(pl + 0x6c);
    V3 me = Origin(bot);
    float speed = sqrtf(fwd * fwd + side * side);
    for (const TsTrap& t : g_tsTraps)
    {
        V3 d = t.at - me;
        float away = Len2D(d);
        if (t.team == team || away > TS_NEAR || fabsf(d.z) > 80)
            continue;
        float wish = aim[1] - atan2f(side, fwd) * 57.29578f, to = atan2f(d.y, d.x) * 57.29578f, off = AngleDiff(wish, to);
        float turn;
        if (away < TS_CLEAR - 14)
            turn = to + 180; // nearly on it: back
        else
        {
            if (speed < 30)
                continue;
            float need = asinf((std::min)(1.0f, TS_CLEAR / away)) * 57.29578f;
            if (fabsf(off) >= need)
                continue; // (it goes past)
            float best = -1;
            turn = wish;
            for (int s = off >= 0 ? 1 : -1, k = 0; k < 2; k++, s = -s) // the side it's nearer to, then the other
            {
                float yaw = (to + s * (need + 4)) / 57.29578f;
                V3 end = me + V3{ cosf(yaw) * 110, sinf(yaw) * 110, 0 };
                TraceResult tr;
                memset(&tr, 0, sizeof(tr));
                float a[3] = { me.x, me.y, me.z + 18 }, b[3] = { end.x, end.y, end.z + 18 };
                g_TraceHull(a, b, 1, (F<int>(Vars(bot), EV_FLAGS) & 0x4000 /* FL_DUCKING */) ? 3 : 1, bot, &tr);
                if (!tr.fStartSolid && tr.flFraction > best + 0.15f)
                    best = tr.flFraction, turn = yaw * 57.29578f;
            }
            if (best < 0.35f)
                turn = to + 180; // no way past here: it doesn't step on it
        }
        float r = (aim[1] - turn) / 57.29578f, go = (std::max)(speed, 220.0f);
        fwd = cosf(r) * go, side = sinf(r) * go;
        buttons = (unsigned short)((buttons & ~(0x8 | 0x10 | 0x200 | 0x400)) | (fwd > 0 ? 0x8 : 0x10)); // forward, back
        if (++g_tsTurns <= 3)
            Log("traps: '%s' goes around a zombie's trap (%.0f u)", String(F<int>(Vars(bot), EV_NETNAME)), away);
        return;
    }
}
