// ---------------------------------------------------------------- guns on the ground: shared by Fight Yard and Sudden Death
// Both modes give a knife only (CSOGameRulesIceWorld 0x1082cff0, CSOGameRulesSuddenDeath 0x10851900) and put the guns on the
// floor as weaponbox3 entities (CWeaponBox3 vtable 0x117bcb14): the weapon's in-game id is a short at +0xb8, and touching it
// (0x11531c30) gives it with full ammo when the slot it goes to is empty (a bot picks it up like anyone); it's gone then.
// Here: finding one, walking to it, the knife until then. With a gun the game's AI aims and shoots, each mode's file moves.
static const int MP_BOX3_WEAPON = 0xb8;
static const float GG_STAB = 62.0f, GG_SLASH = 84.0f, GG_RUN = 190.0f;

struct GgBot
{
    float lastAlive = -100, bornAt = 0, pickAt = 0, boxUntil = 0, boxNearAt = 0, drawAt = 0, stabAt = 0, weaveAt = 0, weave = 0;
    float driveAt = -100, reportAt = 0, frameAt = 0, viewYaw = 0;
    void* box = nullptr;
    void *middle = nullptr, *kit = nullptr; // Sudden Death: its arena's weapon spawner and health kit, looked up now and then
    float placesAt = 0;
    int boxId = 0, gunSlot = 0;
    bool viewSet = false;
    std::map<void*, float> skip;
};
static std::map<void*, GgBot> g_ggBots;
static int g_ggLevel = -1;

static bool GgPistol(int id)
{
    return id == 1 || id == 10 || id == 11 || id == 16 || id == 17 || id == 26 || id == 46 || id == 114 || id == 173 || id == 251 ||
           id == 260 || id == 283 || id == 313; // (from 46: the Standard Issue pass's)
}

// the weapon of a box on the floor: its id, 0 for a dropped weapon (weaponbox: not known), -1 when it isn't one
static int GgBoxId(void* e)
{
    const char* cls = e ? ClassName(e) : nullptr;
    if (!cls || strncmp(cls, "weaponbox", 9))
        return -1;
    if (!cls[9])
        return 0;
    if (strcmp(cls, "weaponbox3"))
        return -1; // (the spawner of Sudden Death, weaponbox2)
    unsigned char* p = (unsigned char*)PrivateOf(e);
    return p && Readable(p + MP_BOX3_WEAPON, 2) ? *(short*)(p + MP_BOX3_WEAPON) : -1;
}

// how much a gun is worth a longer walk (units)
static float GgWorth(int id)
{
    switch (id)
    {
    case 22: case 28: return 300; // M4A1, AK-47
    case 8: case 27: return 260;  // AUG, SG552
    case 30: case 20: return 220; // P90, M249
    case 18: return 200;          // AWP
    case 5: case 19: return 160;  // XM1014, MP5
    case 21: return 100;          // M3
    case 0: return -150;          // what somebody dropped
    default: return 40;
    }
}

// the slot of a gun with rounds: 1, 2, or 0 (dry: clip and reserve empty)
static int GgGun(void* bot)
{
    for (int slot = 1; slot <= 2; slot++)
    {
        int clip = 0, reserve = 0, type = 0;
        if (MaGun(bot, slot, &clip, &reserve, &type) && (clip > 0 || reserve > 0))
            return slot;
    }
    return 0;
}

// that weapon in hand (the game's AI keeps the knife at times)
static void GgDraw(void* bot, GgBot& b, const char* cls, float now)
{
    const char* held = MaHeldClass(bot);
    if (!cls || !*cls || now < b.drawAt || (held && !strcmp(held, cls)))
        return;
    if (held && !strncmp(held, "weapon_", 7) && strcmp(held, "weapon_knife") && !strcmp(cls, "weapon_knife"))
        return;
    b.drawAt = now + 0.8f;
    FakeCommand(bot, cls);
}

// the state of a bot this frame; false when it can't play now
static bool GgBegin(void* bot, BotState& st, GgBot*& out, float now)
{
    if (!g_nav.ok || !Alive(bot) || (st.ordered && st.order != ORDER_INDEPENDENT))
        return false;
    if (g_ggLevel != g_nav.level)
    {
        g_ggLevel = g_nav.level;
        g_ggBots.clear();
    }
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2170))
        return false;
    GgBot& b = g_ggBots[bot];
    out = &b;
    if (now - b.lastAlive > 1.0f || now < b.lastAlive)
    {
        b = GgBot(); // a new life
        b.bornAt = now;
        GdmBot& z = g_gdmBots[bot];
        z.target = nullptr;
        z.hasVia = false;
    }
    b.lastAlive = now;
    g_gdmBots[bot].team = *(int*)(p + 0x6c);
    if (F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f || (F<int>(Vars(bot), EV_FLAGS) & FL_FROZEN))
    {
        st.lastPos = Origin(bot);
        st.lastProgress = now;
        b.bornAt = now;
        return false;
    }
    return true;
}

// picks a gun on the floor: near, worth it, and not one that closer bots already go for (`crowd` of them at most).
// `ok(e, id)`: whether the mode wants that one
template <class Ok> static void GgPickBox(void* bot, GgBot& b, V3 me, float now, float range, int crowd, Ok ok)
{
    if (b.box && (GgBoxId(b.box) != b.boxId || !ok(b.box, b.boxId)))
        b.box = nullptr; // somebody took it
    if (b.box && now >= b.boxUntil)
    {
        b.skip[b.box] = now + 12.0f; // not reached in time
        b.box = nullptr;
    }
    if (b.box && now < b.pickAt)
        return;
    if (now < b.pickAt && b.pickAt - now < 1.0f)
        return;
    b.pickAt = now + 0.4f;
    float best = 1e9f;
    void* box = nullptr;
    int boxId = 0;
    ForEntitiesNear(me, range, [&](void* e) {
        int id = GgBoxId(e);
        if (id < 0 || !ok(e, id))
            return;
        auto s = b.skip.find(e);
        if (s != b.skip.end() && now < s->second)
            return;
        V3 at = Origin(e);
        float d = Len(at - me);
        int closer = 0;
        for (auto& kv : g_ggBots)
            if (kv.first != bot && kv.second.box == e && now - kv.second.lastAlive < 0.5f && Len(Origin(kv.first) - at) < d + 1.0f)
                closer++;
        if (closer >= crowd)
            return;
        float score = d - GgWorth(id) - (e == b.box ? 150.0f : 0.0f);
        if (score < best)
        {
            best = score;
            box = e;
            boxId = id;
        }
    });
    if (box && box != b.box)
    {
        b.boxUntil = now + Len(Origin(box) - me) / GG_RUN * 1.6f + 4.0f;
        b.boxNearAt = 0;
    }
    b.box = box;
    b.boxId = boxId;
}

// on the box and it's still there: it can't have it
static void GgBoxRefused(GgBot& b, V3 me, float now)
{
    if (!b.box || Len2D(Origin(b.box) - me) > 28.0f)
    {
        b.boxNearAt = 0;
        return;
    }
    if (!b.boxNearAt)
        b.boxNearAt = now;
    else if (now - b.boxNearAt > 0.8f)
    {
        b.skip[b.box] = now + 12.0f;
        b.box = nullptr;
        b.boxNearAt = 0;
    }
}

// one step to a goal by the mesh, `weave` degrees off its line (0: straight). Jump links and the narrow ways next to a pit are
// walked straight at the waypoint: GdmWalk keeps 72 units away from any fall. moveYaw: the way it goes
static bool GgWalk(void* bot, BotState& st, GdmBot& z, V3 me, float now, V3 goal, float weave, float viewYaw, float& fwd, float& side,
                   unsigned short& buttons, float& moveYaw)
{
    V3 wp, vel = Vec((float*)((unsigned char*)Vars(bot) + EV_VELOCITY));
    if (!(F<int>(Vars(bot), EV_FLAGS) & 0x200 /* on ground */) && now - st.gapJumpAt < 1.2f && now >= st.gapJumpAt && Len2D(vel) > 60.0f)
    {
        // over a gap: on with the jump. A new path from mid-air would turn it towards the pit
        moveYaw = YawOf(V3{ vel.x, vel.y, 0 });
        float rel = AngleDiff(moveYaw, viewYaw) / RAD;
        fwd = cosf(rel) * 400.0f;
        side = -sinf(rel) * 400.0f;
        return true;
    }
    if (!NextWaypoint(bot, st, me, goal, 24.0f, wp))
        wp = goal;
    float wayYaw = YawOf(wp - me);
    moveYaw = wayYaw;
    bool link = false;
    for (size_t i = st.pathIndex; i < st.path.size() && i <= st.pathIndex + 1; i++)
        if (i < st.pathFlags.size() && st.pathFlags[i] >= NAV_LINK_FLAG && (i == st.pathIndex || Len2D(wp - me) < 160.0f))
            link = true;
    bool straight = link;
    if (!link)
    {
        float maxDrop = ZCON_FREE_DROP;
        if (me.z - 36.0f - wp.z + 32.0f > maxDrop)
            maxDrop = min(me.z - 36.0f - wp.z + 32.0f, HURT_DROP_MAX);
        bool turned = false;
        float v = viewYaw;
        z.lastSeen = now; // (its view stays this file's)
        GdmWalk(bot, st, z, me, now, wayYaw + (Len2D(wp - me) > 150.0f ? weave : 0.0f), wayYaw, maxDrop, v, turned, fwd, side, buttons);
        if (fabsf(fwd) < 1.0f && fabsf(side) < 1.0f)
            straight = Len2D(wp - me) > 8.0f && FloorAlong(bot, me, V3{ wp.x, wp.y, me.z });
        else
            moveYaw = viewYaw + atan2f(-side, fwd) * RAD;
    }
    else
        buttons &= ~(IN_JUMP | IN_DUCK); // (NavTraverse jumps)
    if (straight)
    {
        float rel = AngleDiff(wayYaw, viewYaw) / RAD;
        fwd = cosf(rel) * 400.0f;
        side = -sinf(rel) * 400.0f;
        moveYaw = wayYaw;
    }
    return true;
}

// the same movement seen from another view
static void GgTurnMoves(float from, float to, float& fwd, float& side)
{
    float move = from + atan2f(-side, fwd) * RAD, speed = sqrtf(fwd * fwd + side * side);
    if (speed < 1.0f)
        return;
    float rel = AngleDiff(move, to) / RAD;
    fwd = cosf(rel) * speed;
    side = -sinf(rel) * speed;
}

static float GgFrame(GgBot& b, float now)
{
    float dt = now - b.frameAt;
    b.frameAt = now;
    return dt > 0 && dt < 0.1f ? dt : 0.016f;
}

// knife in hand: to a goal (a gun, a place, an enemy), its view where it walks, or on an enemy near enough, whom it stabs.
// The whole command is botassist's
static bool GgKnifeRun(void* bot, BotState& st, GgBot& b, V3 me, float now, V3 goal, void* enemy, bool seen, float& yaw, float& pitch,
                       float& fwd, float& side, unsigned short& buttons)
{
    GdmBot& z = g_gdmBots[bot];
    float dt = GgFrame(b, now);
    buttons &= ~IN_ATTACK;
    GgDraw(bot, b, "weapon_knife", now);
    if (!b.viewSet)
        b.viewYaw = yaw, b.viewSet = true;
    float d = enemy ? Len(Origin(enemy) - me) : 1e9f;
    if (now >= b.weaveAt)
    {
        b.weaveAt = now + 0.35f + Rnd() * 0.4f;
        b.weave = (Rnd() - 0.5f) * 80.0f;
    }
    // somebody with a gun looks at it from afar: not a straight line
    float weave = enemy && seen && d > 220.0f && GgGun(enemy) ? b.weave : 0.0f;
    float moveYaw = b.viewYaw;
    GgWalk(bot, st, z, me, now, goal, weave, b.viewYaw, fwd, side, buttons, moveYaw);
    float want = moveYaw, wantPitch = 0;
    bool face = enemy && seen && d < 260.0f;
    if (face)
    {
        V3 to = Center(enemy) - Eye(bot);
        want = YawOf(to);
        wantPitch = PitchOf(to);
    }
    float old = b.viewYaw;
    b.viewYaw = Approach(b.viewYaw, want, (face ? 720.0f : 420.0f) * dt);
    GgTurnMoves(old, b.viewYaw, fwd, side);
    if (face && now >= b.stabAt && fabsf(AngleDiff(want, b.viewYaw)) < 30.0f && d < GG_SLASH)
    {
        // the second attack (the stab: more damage, shorter) when it reaches
        buttons |= d < GG_STAB && rand() % 2 ? 0x800 /* IN_ATTACK2 */ : IN_ATTACK;
        b.stabAt = now + 0.45f + Rnd() * 0.25f;
    }
    yaw = AngleDiff(b.viewYaw, 0.0f);
    pitch = wantPitch;
    b.driveAt = now;
    return true;
}

// this bot is played by its mode's knife driver this frame
static bool GgDriven(void* bot)
{
    auto it = g_ggBots.find(bot);
    return it != g_ggBots.end() && it->second.driveAt == Now();
}
