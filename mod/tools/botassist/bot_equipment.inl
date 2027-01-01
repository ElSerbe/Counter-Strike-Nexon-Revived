// ---------------------------------------------------------------- the AI players' own equipment and tastes
// The host picks a grenade for an AI player (room or "My AI players": "equipment"; 0 the game's own, -1 none), and what it
// fights with ("likes"): its main gun, pistols (no primary) or its melee weapon (no guns). Among the ones with random guns, a
// few have a taste of their own (room option "botTastes", of 100); a name always has the same one.
// The game's AI throws a grenade very seldom, and never in the scenario modes. Here a bot with one in its slot 4 throws it:
//  - at people: where an enemy it was fighting went out of sight a moment ago, or at two of them together;
//  - at zombies and monsters: at a group coming, or at a big one.
// The throw is the game's own (WeaponIdle 0x11050a10, as in Counter-Strike): the view's pitch p gives the pitch thrown, p * 8/9 - 10
// upwards and p * 10/9 - 10 downwards, the speed (90 - that) * 6 up to 750 plus the thrower's, and the grenade falls at 0.55 of
// the gravity (0x1148b520) for 1.5 s. The bot takes the pitch whose arc ends nearest to the target with nothing in its way.
static const float BE_NEAR = 280.0f, BE_FAR = 1000.0f, BE_FUSE = 1.5f;

// "likes" and the tastes, on what the server sent (FetchMatchBots)
static void BeTastes(MatchBot& m, int share, int mode)
{
    bool people = mode >= 0 && mode <= 7;
    bool random = !m.own && !m.primary && !m.secondary && !m.melee && m.allowPrimary.empty() && m.allowSecondary.empty() && m.allowMelee.empty();
    if (!m.likes && random && share > 0)
    {
        unsigned h = 2166136261u;
        for (unsigned char c : m.name)
            h = (h ^ c) * 16777619u;
        h ^= h >> 13;
        // (against zombies and in the scenarios a pistol is a poor friend: half as many, and nobody with a knife alone)
        if ((int)(h % 100) < (people ? share : (share + 1) / 2))
            m.likes = people && (h / 100) % 5 == 0 ? 2 : 1;
    }
    if (!m.likes)
        return;
    auto apply = [&](int& primary, int& secondary, int& melee) {
        primary = -1;
        if (m.likes == 1 && secondary < 0)
            secondary = 0;
        if (m.likes == 2)
            secondary = -1, melee = melee < 0 ? 0 : melee;
    };
    apply(m.primary, m.secondary, m.melee);
    for (auto& s : m.side)
        apply(s.primary, s.secondary, s.melee);
    static int reports = 0;
    if (reports++ < 80)
        Log("  '%s' fights with %s", m.name.c_str(), m.likes == 1 ? "pistols" : "its melee weapon");
}

// what it buys besides its guns: its grenade
static int BeGrenade(MatchBot* m) { return m && m->equipment > 0 && RoomGradeOk(m->equipment) && ArmsListHas(m->equipment, (int)g_roomWeaponLimit) != 0 ? m->equipment : 0; }

struct BeBot
{
    int stage = 0; // 0 none, 1 taking it out, 2 trigger held, 3 thrown
    float stageAt = 0, next = 0, noneAt = 0, seenAt = -100;
    V3 seen = { 0, 0, 0 }, target = { 0, 0, 0 };
    float yaw = 0, pitch = 0;
};
static std::map<void*, BeBot> g_beBots;
static int g_beLevel = -1;

// the grenade in slot 4 with one to throw at least; `take`: none is left with any (the room said None)
static unsigned char* BeCarried(void* bot, bool take)
{
    __try
    {
        unsigned char* pl = (unsigned char*)PrivateOf(bot);
        unsigned char* it = pl ? ItemHandle(pl + PLAYER_ITEMS + 16 * 4) : nullptr;
        for (int guard = 0; it && guard < 8; guard++)
        {
            int type = *(int*)(it + 0x158);
            unsigned char* pev = *(unsigned char**)(it + 8);
            const char* name = pev && Readable(pev, 4) ? String(*(int*)pev) : nullptr;
            if (type > 0 && type < 0x102 && *(int*)(pl + PLAYER_AMMO + 4 * type) > 0 && name)
            {
                if (take)
                    *(int*)(pl + PLAYER_AMMO + 4 * type) = 0;
                else if (!strcmp(name, "weapon_hegrenade"))
                    return it;
            }
            it = ItemHandle(it + ITEM_NEXT);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return nullptr;
}

static bool BeInHand(void* bot, unsigned char* item)
{
    unsigned char* pl = (unsigned char*)PrivateOf(bot);
    return pl && item && ItemHandle(pl + PLAYER_ACTIVE_ITEM) == item;
}

// the pitch to look at to land it by `at`; false: no arc gets there
static bool BeArc(void* bot, V3 at, float& yaw, float& pitch)
{
    V3 eye = Eye(bot), to = at - eye;
    float flat = Len2D(to), g = g_CVarGetFloat("sv_gravity") * 0.55f, best[3] = { 1e9f, 1e9f, 1e9f }, view[3] = { 0, 0, 0 };
    yaw = YawOf(to);
    if (g <= 0)
        return false;
    auto start = [&](float p, float& vx, float& vz) {
        float x = p < 0 ? p * 8 / 9 - 10 : p * 10 / 9 - 10, v = (std::min)(750.0f, (90 - x) * 6);
        vx = cosf(x / RAD) * v;
        vz = -sinf(x / RAD) * v;
    };
    for (float p = -45; p <= 25; p += 2.5f)
    {
        float vx, vz;
        start(p, vx, vz);
        float t = (flat - 16) / vx;
        if (t > BE_FUSE - 0.05f)
            continue;
        float off = fabsf(vz * t - g * t * t / 2 - to.z);
        for (int i = 0; i < 3; i++)
            if (off < best[i])
            {
                for (int j = 2; j > i; j--)
                    best[j] = best[j - 1], view[j] = view[j - 1];
                best[i] = off, view[i] = p;
                break;
            }
    }
    for (int i = 0; i < 3 && best[i] < 90; i++)
    {
        float vx, vz;
        start(view[i], vx, vz);
        float c = cosf(yaw / RAD), s = sinf(yaw / RAD), end = (flat - 16) / vx;
        V3 from = eye;
        bool open = true;
        for (int k = 1; k <= 5 && open; k++)
        {
            float t = end * k / 5, d = 16 + vx * t;
            V3 p = eye + V3{ c * d, s * d, vz * t - g * t * t / 2 };
            TraceResult tr;
            open = Trace(from, p, bot, 1, tr) || (k == 5 && Len(at - from) * (1 - tr.flFraction) < 80);
            from = p;
        }
        if (open)
        {
            pitch = view[i];
            return true;
        }
    }
    return false;
}

// where to throw it now
static bool BeTarget(void* bot, BeBot& b, bool scenario, float now, V3& at)
{
    V3 me = Origin(bot), eye = Eye(bot);
    unsigned char* mine = (unsigned char*)PrivateOf(bot);
    int mode = GameMode();
    bool zombies = ZombieMode(mode), ffa = mode == 1 || mode == 4;
    struct Foe
    {
        void* e;
        V3 at;
        float d;
    };
    std::vector<Foe> foes;
    std::vector<V3> mates;
    ForEntitiesNear(me, BE_FAR, [&](void* e) {
        if (e == bot)
            return;
        bool player = (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) != 0;
        if (scenario)
        {
            if (!player && IsLivingMonster(e))
                foes.push_back({ e, Origin(e), Len(Origin(e) - me) });
            return;
        }
        if (!player || !Alive(e))
            return;
        unsigned char* q = (unsigned char*)PrivateOf(e);
        if (!q || !Readable(q, 0x2200))
            return;
        bool enemy = zombies ? q[0x2166] != mine[0x2166] : KfEnemy(bot, e, ffa);
        if (enemy)
            foes.push_back({ e, Origin(e), Len(Origin(e) - me) });
        else
            mates.push_back(Origin(e));
    });
    std::sort(foes.begin(), foes.end(), [](const Foe& x, const Foe& y) { return x.d < y.d; });
    if (!foes.empty() && foes[0].d < BE_NEAR * 0.8f && CanSee(bot, eye, foes[0].e))
        return false; // (somebody that near: no time for it)
    bool sees = false, got = false;
    int looks = 0;
    for (size_t i = 0; i < foes.size() && looks < 5 && !got; i++)
    {
        const Foe& f = foes[i];
        if (f.d < BE_NEAR)
            continue;
        looks++;
        if (!CanSee(bot, eye, f.e))
            continue;
        sees = true;
        b.seen = f.at;
        b.seenAt = now;
        int with = 0;
        for (const Foe& o : foes)
            with += o.e != f.e && Len(o.at - f.at) < 220;
        bool big = (scenario || zombies) && F<float>(Vars(f.e), EV_HEALTH) > 3000;
        if (with >= (scenario || zombies ? 2 : 1) || (big && Rnd() < 0.4f))
            at = f.at, got = true;
    }
    // the one it was fighting is behind something: out it comes, or not
    if (!got && !sees && !scenario && !zombies && now - b.seenAt > 0.4f && now - b.seenAt < 4.0f && Rnd() < 0.5f)
        at = b.seen, got = true;
    float d = got ? Len(at - me) : 0;
    if (!got || d < BE_NEAR || d > BE_FAR)
        return false;
    for (V3 m : mates)
        if (Len(m - at) < 260)
            return false;
    return true;
}

// true: the view and the trigger are the grenade's
static bool BeStep(void* bot, BotState& st, float* aim, float& fwd, float& side, unsigned short& buttons, bool scenario)
{
    int mode = GameMode();
    if (g_beLevel != g_nav.level)
        g_beLevel = g_nav.level, g_beBots.clear();
    if ((mode > 7 && !ZombieMode(mode) && !scenario) || g_omWeapons || OmDriven(bot) || KnifeRoom())
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    float now = Now();
    BeBot& b = g_beBots[bot];
    if (!p || !Readable(p, 0x2200) || p[0x2166] || !Alive(bot) || (mode == MODE_HIDDEN && HdOwns(bot)))
    {
        b.stage = 0;
        return false;
    }
    MatchBot* rb = RoomBotOf(bot, st);
    if (rb && rb->equipment < 0)
    {
        if (now >= b.noneAt || b.noneAt > now + 5)
            b.noneAt = now + 1, BeCarried(bot, true);
        return false;
    }
    if (!b.stage)
    {
        if (now < b.next && now > b.next - 60)
            return false;
        b.next = now + 0.35f + Rnd() * 0.2f;
        if ((buttons & 32 /* IN_USE */) || F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f || F<int>(Vars(bot), EV_MOVETYPE) == MOVETYPE_FLY || F<int>(Vars(bot), 0x1f0 /* waterlevel */) > 1)
            return false;
        if (!BeCarried(bot, false) || !BeTarget(bot, b, scenario, now, b.target))
            return false;
        if (ZombieMode(mode) && now >= g_zf[bot].nearLast && now - g_zf[bot].nearLast < 1.5f)
            return false; // (one of them is on top of it: no time for that)
        if (!BeArc(bot, b.target, b.yaw, b.pitch))
        {
            b.next = now + 1.5f;
            return false;
        }
        b.stage = 1;
        b.stageAt = now;
        FakeCommand(bot, "weapon_hegrenade");
    }
    float in = now - b.stageAt;
    unsigned char* item = BeCarried(bot, false);
    bool holding = BeInHand(bot, item);
    if (in < 0)
        b.stage = 0;
    else if (b.stage == 1 && holding && in > 0.6f)
        b.stage = 2, b.stageAt = now;
    else if ((b.stage == 1 && in > 1.4f) || (b.stage == 2 && !holding)) // (the game's AI wanted its gun)
    {
        b.stage = 0;
        b.next = now + 6;
        FakeCommand(bot, SlotClass(bot, 1).empty() ? SlotClass(bot, 2).empty() ? "slot3" : "slot2" : "slot1");
        return false;
    }
    else if (b.stage == 2 && in > 0.6f)
        b.stage = 3, b.stageAt = now;
    else if (b.stage == 3 && in > 0.5f)
    {
        b.stage = 0;
        b.next = now + 5 + Rnd() * 6;
        FakeCommand(bot, SlotClass(bot, 1).empty() ? SlotClass(bot, 2).empty() ? "slot3" : "slot2" : "slot1");
        static int reports = 0;
        if (reports++ < 60)
            Log("bot '%s' threw %s, %.0f u away, pitch %.0f%s", String(F<int>(Vars(bot), EV_NETNAME)),
                rb && rb->equipment > 0 ? ("its item_" + std::to_string(rb->equipment)).c_str() : "a grenade", Len(b.target - Origin(bot)), b.pitch,
                item ? " (it still has one)" : "");
        return false;
    }
    if (!b.stage)
        return false;
    if (b.stage == 2 && in < 0.4f) // (it walks while it aims: the arc again)
    {
        float y, a;
        if (BeArc(bot, b.target, y, a))
            b.yaw = y, b.pitch = a;
    }
    // the way it was going stays; only the eyes and the hand are for the grenade
    float turn = AngleDiff(aim[1], b.yaw) / RAD, f = fwd, s = side;
    fwd = f * cosf(turn) + s * sinf(turn);
    side = s * cosf(turn) - f * sinf(turn);
    if (b.stage >= 2)
        fwd *= 0.4f, side *= 0.4f;
    buttons &= ~(IN_ATTACK | IN_JUMP | 2048 | 0x2000 | 8 | 16 | 512 | 1024);
    buttons |= (fwd > 10 ? 8 : fwd < -10 ? 16 : 0) | (side > 10 ? 1024 : side < -10 ? 512 : 0);
    if (b.stage == 2)
        buttons |= IN_ATTACK;
    aim[0] = b.pitch;
    aim[1] = AngleDiff(b.yaw, 0.0f);
    return true;
}
