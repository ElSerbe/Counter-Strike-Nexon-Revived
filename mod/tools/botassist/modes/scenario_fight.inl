// ---------------------------------------------------------------- the scenario modes: how the bots fight a crowd
// Zombie Scenario (15) and Disaster Zone (59). Measured against people's recordings (2027-01-01, 27 matches, 4 h): with a monster in
// sight people move at 205 u/s and have three or more around them 30 % of the time; the AI players moved at 114 and had them 50 %:
// they stepped straight away from the nearest one, into the next, side-stepped on the spot otherwise, and waited for the empty gun
// with the zombies on them. A team of nine with ordinary guns lasted a minute in Double Gate's third grade.
// Here, in those two modes only:
//   - CfStep: what it keeps its distance from is the whole crowd. Sixteen ways to step, each judged by how much there is around where
//     it leads (and where they'll be in half a second), by what stands on the way, by the room there and beyond, by who it follows or
//     where it was going and by the teammates; it goes on till there's air again. How near they may come: by its gun (CF_BACK), its
//     personality, and more with the gun empty. Who holds a position steps round it, not away from it (CF_HOLD)
//   - CfHands: an empty gun is reloaded at once (the trigger held kept it empty), with a zombie on it the pistol comes out and the
//     main gun back after, and a gun that's low is filled while nothing is near. With no magazines left either, it buys them
//     (CfAmmo), as a person does in the middle of a wave: nobody did, and who ran out stood with an empty gun till the next round
// Not for: who has a saw or a flame (close_guns.inl), flying ones, the ones ordered to run somewhere.
static const float CF_BACK[WT_KINDS] = { 300, 170, 240, 320, 420, 340, 300 }; // none, shotgun, SMG, rifle, sniper, machine gun, pistol
static const float CF_CROWD = 350.0f;   // three this close are a crowd: away from them at any distance of the nearest
static const float CF_SEES = 700.0f;    // the ones that count
static const float CF_STEP = 190.0f;    // how far ahead a way is judged
static const float CF_HOLD = 260.0f;    // how far from the place it holds it may step
static const float CF_PISTOL = 260.0f;  // empty and one this close: the pistol
static const float CF_SAFE = 520.0f;    // nothing this close: fill a gun that's low
static const float CF_LOW = 0.35f;      // low: this part of its magazine
static const int CF_WAYS = 16;

struct CfMon
{
    V3 at, v;
    float half;
};
static std::vector<CfMon> g_cfMons;

struct CfBot
{
    int level = -1;
    float at = 0, next = 0, until = 0, yaw = 0, scale = 1;
    bool on = false;
    float handAt = 0, pistolAt = 0, ammoAt = 0;
    bool pistol = false;
};
static std::map<void*, CfBot> g_cfBots;
static std::map<int, int> g_cfMost; // by item, the most rounds seen in its magazine

static CfBot& CfOf(void* bot, float now)
{
    CfBot& b = g_cfBots[bot];
    if (b.level != g_nav.level || now - b.at > 2.0f || now < b.at)
    {
        b = CfBot();
        b.level = g_nav.level;
        b.scale = 0.88f + Rnd() * 0.24f;
    }
    b.at = now;
    return b;
}

static void CfLook(float now)
{
    static float next = 0;
    if (now < next && next < now + 1.0f)
        return;
    next = now + 0.1f;
    g_cfMons.clear();
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!IsLivingMonster(e) || IsIgnored(ClassName(e)) || HsFlying(e))
            return;
        V3 lo = Vec((float*)(Vars(e) + EV_ABSMIN)), hi = Vec((float*)(Vars(e) + EV_ABSMAX));
        float half = (std::min)(200.0f, ((hi.x - lo.x) + (hi.y - lo.y)) * 0.25f);
        g_cfMons.push_back({ Center(e), Vec((float*)(Vars(e) + EV_VELOCITY)), half });
    });
}

// from a place to the near side of one of them
static float CfGap(const CfMon& m, V3 p) { return (std::max)(1.0f, Len2D(m.at - p) - m.half - 16.0f); }

// a place's danger: one at arm's length counts some twenty times one 300 away
static float CfDanger(const std::vector<const CfMon*>& all, V3 p, float later)
{
    float sum = 0;
    for (const CfMon* m : all)
    {
        float d = (std::max)(45.0f, Len2D(m->at + m->v * later - p) - m->half);
        sum += (200.0f / d) * (200.0f / d);
    }
    return sum;
}

// true: moveYaw is where it steps
static bool CfStep(void* bot, BotState& st, V3 pos, float reach, void* leader, bool going, V3 goal, float& moveYaw, float now)
{
    if (!SsmActive() || reach > 0)
        return false;
    CfLook(now);
    CfBot& b = CfOf(bot, now);
    static std::vector<const CfMon*> all;
    all.clear();
    float nearest = 1e9f;
    int crowd = 0;
    for (auto& m : g_cfMons)
    {
        if (fabsf(m.at.z - pos.z) > 200.0f + m.half)
            continue; // (another floor)
        float d = CfGap(m, pos);
        if (d > CF_SEES)
            continue;
        all.push_back(&m);
        nearest = (std::min)(nearest, d);
        crowd += d < CF_CROWD;
    }
    if (all.empty())
        return b.on = false;
    bool empty = false;
    if (unsigned char* pl = (unsigned char*)PrivateOf(bot))
        if (unsigned char* w = ItemHandle(pl + PLAYER_ACTIVE_ITEM))
            empty = *(int*)(w + 0x160) == 0 || *(int*)(w + 0x174) != 0;
    float back = CF_BACK[WtKindOf(bot)] * b.scale * (1.0f - 0.25f * PsBold(PersonalityOf(bot))) + (empty ? 110.0f : 0.0f);
    bool want = nearest < back || (crowd >= 3 && nearest < CF_CROWD);
    if (!want && !(b.on && (now < b.until || nearest < back * 1.3f)))
        return b.on = false;
    if (want)
        b.until = now + 0.5f;
    if (b.on && now < b.next && b.next < now + 1.0f)
    {
        moveYaw = b.yaw;
        return true;
    }

    const float here = CfDanger(all, pos, 0.25f);
    V3 anchor{};
    float leash = 0;
    if (st.order == ORDER_HOLD)
        anchor = st.holdSpot, leash = CF_HOLD;
    else if (leader && st.ordered && (st.order == ORDER_FOLLOW || st.order == ORDER_ESCORT))
        anchor = Origin(leader), leash = cfg.leash;
    struct Way
    {
        float score, yaw;
        V3 end;
    };
    Way ways[CF_WAYS];
    int n = 0;
    for (int i = 0; i < CF_WAYS; i++)
    {
        float yaw = i * (360.0f / CF_WAYS);
        V3 dir = YawDir(yaw);
        float room = BodyRoom(bot, pos, yaw, CF_STEP);
        if (room < 56.0f)
            continue;
        V3 end = pos + dir * room;
        float score = -CfDanger(all, end, 0.5f) / (here + 1.0f) * 3.0f + room / CF_STEP * 0.8f;
        for (const CfMon* m : all)
        {
            // one standing on the way (a body doesn't go through it), unless it's behind
            V3 to = m->at - pos;
            float along = to.x * dir.x + to.y * dir.y, aside = fabsf(to.x * dir.y - to.y * dir.x);
            if (along > 0 && along < room + m->half && aside < m->half + 24.0f)
                score -= 2.5f;
        }
        if (leash > 0)
        {
            float d = Len2D(end - anchor), was = Len2D(pos - anchor);
            if (d > leash * 0.7f && d > was)
                score -= (d - leash * 0.7f) / leash * 5.0f;
        }
        if (going)
            score += cosf(AngleDiff(yaw, YawOf(goal - pos)) / RAD) * 0.5f;
        if (b.on)
            score += cosf(AngleDiff(yaw, b.yaw) / RAD) * 0.45f; // (not a new way every time)
        if (InHazard(end))
            score -= 4.0f;
        ways[n++] = { score, yaw, end };
    }
    std::sort(ways, ways + n, [](const Way& a, const Way& c) { return a.score > c.score; });
    // the best three: is there a floor, and somewhere to go on from there (a corner is where they all ended)
    const Way* best = nullptr;
    float top = -1e9f;
    for (int i = 0, looked = 0; i < n && looked < 3; i++)
    {
        if (DropAhead(bot, pos, ways[i].yaw, 110.0f, SAFE_DROP))
            continue;
        looked++;
        float beyond = 0;
        for (float t : { 0.0f, 70.0f, -70.0f })
            beyond = (std::max)(beyond, BodyRoom(bot, ways[i].end, ways[i].yaw + t, 200.0f));
        float score = ways[i].score + beyond / 200.0f * 1.2f;
        if (score > top)
            top = score, best = &ways[i];
    }
    if (!best)
        return b.on = false;
    b.on = true;
    b.next = now + 0.2f + Rnd() * 0.1f;
    moveYaw = b.yaw = best->yaw;
    return true;
}

// magazines for a gun that has none left, by the game's own buy and with its own money (Disaster Zone fills them by itself: ZsrBotsAmmo)
static void CfAmmo(void* bot, CfBot& b, unsigned char* pl, bool pistol, int type, float now)
{
    if (now < b.ammoAt && b.ammoAt < now + 20.0f)
        return;
    b.ammoAt = now + 2.0f;
    int *money = (int*)(pl + 0xca8), *has = (int*)(pl + PLAYER_AMMO + 4 * type);
    const int hadMoney = *money, had = *has;
    if (GameMode() != 15 || hadMoney < 60 || !InBuyZone(bot) || !Readable(pl + 0x18b4, 1))
        return;
    __try
    {
        auto buy = (int(__cdecl*)(void*, const char*))(0x113f21a0 + g_mpDelta); // (as ZsrFillAmmo)
        const unsigned char was = pl[0x18b4];
        for (int k = 0; k < 3; k++)
        {
            pl[0x18b4] = 1;
            buy(pl, pistol ? "secammo" : "primammo");
        }
        pl[0x18b4] = was;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    if (*has <= had)
        b.ammoAt = now + 15.0f; // (no money for it)
    static int told = 0;
    if (told++ < 20)
        Log("scenario fight: '%s' was out of magazines: %d -> %d rounds, $%d -> $%d", String(F<int>(Vars(bot), EV_NETNAME)), had, *has, hadMoney, *money);
}

// the gun in its hands. True: no shot this time
static bool CfHands(void* bot, BotState& st, float reach, unsigned short& buttons, float now)
{
    if (!SsmActive() || reach > 0)
        return false;
    unsigned char* pl = (unsigned char*)PrivateOf(bot);
    unsigned char *w = pl ? ItemHandle(pl + PLAYER_ACTIVE_ITEM) : nullptr, *main = pl ? ItemHandle(pl + PLAYER_ITEMS + 16) : nullptr,
                  *second = pl ? ItemHandle(pl + PLAYER_ITEMS + 32) : nullptr;
    if (!w || (w != main && w != second))
        return false;
    CfBot& b = CfOf(bot, now);
    const V3 pos = Origin(bot);
    float nearest = 1e9f;
    for (auto& m : g_cfMons)
        nearest = (std::min)(nearest, CfGap(m, pos) + fabsf(m.at.z - pos.z) * 0.5f);
    auto reserve = [&](unsigned char* it) {
        int type = *(int*)(it + 0x158);
        return type > 0 && type < 0x102 ? *(int*)(pl + PLAYER_AMMO + 4 * type) : 0;
    };
    auto ready = [&](unsigned char* it) { return it && *(int*)(it + 0x160) > 0; };
    if (main && main != second && reserve(main) <= 0 && *(int*)(main + 0x158) > 0 && *(int*)(main + 0x160) >= 0 &&
        *(int*)(main + 0x160) < g_cfMost[*(int*)(main + 0xe4)] * CF_LOW + 1)
        CfAmmo(bot, b, pl, false, *(int*)(main + 0x158), now);
    const int clip = *(int*)(w + 0x160);
    int& most = g_cfMost[*(int*)(w + 0xe4)];
    most = (std::max)(most, clip);
    if (now < b.handAt && b.handAt < now + 3.0f)
        return clip == 0;
    if (w == second && main && main != second && b.pistol)
    {
        // the big gun again: no round left here, or nothing on it any more
        if ((clip == 0 || nearest > CF_PISTOL * 1.5f) && (ready(main) || reserve(main) > 0))
        {
            b.pistol = false;
            b.handAt = now + 0.8f;
            FakeCommand(bot, "slot1");
            return true;
        }
        return false;
    }
    if (clip == 0)
    {
        buttons &= ~IN_ATTACK;
        if (w == main && ready(second) && (nearest < CF_PISTOL || reserve(main) <= 0) && (now - b.pistolAt > 5.0f || now < b.pistolAt))
        {
            b.pistol = reserve(main) > 0;
            b.pistolAt = now;
            b.handAt = now + 0.6f;
            FakeCommand(bot, "slot2");
        }
        else if (reserve(w) > 0)
            buttons |= IN_RELOAD;
        return true;
    }
    if (clip > 0 && clip < most * CF_LOW && nearest > CF_SAFE && reserve(w) > 0 && most >= 5 && !*(int*)(w + 0x174))
    {
        buttons = (unsigned short)((buttons & ~IN_ATTACK) | IN_RELOAD);
        b.handAt = now + 1.2f;
        return true;
    }
    return false;
}
