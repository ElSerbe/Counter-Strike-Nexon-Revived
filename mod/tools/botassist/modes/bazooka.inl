// botassist: Bazooka Battle (mode 21; rules CSOGameRulesBazooka, vtable 0x119602e4, made by the rules factory's case 21 at
// mp 0x1141311b). Included by botassist.cpp at this point (one translation unit: it uses the shared helpers defined before
// it). Only runs in its own mode: DriveBazooka returns false unless GameMode() == MODE_BAZOOKA.
//
// The mode (https://cso.fandom.com/wiki/Bazooka_Battle, the game's texts CSO_MaploadingTip_BK): rounds of annihilation,
// everybody gets a Bazooka (70 rockets) and a knife, runs 15% faster with 200 health; most objects of the map break. The
// map is bk_blackout (MapList id 111). GameUI's mode -> MapList column table (0x109753c8) gives mode 21 column 62,
// map_FunMode, which every fun map has: the first test (2026-11-29) got fun_checkmate, Item Battle's map. BzMapColumn
// points mode 21 at column 69 instead (map_BattleRush: mode 25, which has no row), where only bk_blackout is marked.
// The mode had no row in GameModeList.csv: CSNZ_Server's has one now.
//
// The game has no AI for the bazooka (bots are stock CCSBots, which shoot it like a rifle at the body, and a rocket that
// misses by a hair does nothing), so botassist drives them:
//   - Targets and routes: Gun Deathmatch's (GdmPickTarget spreads a team over the enemies, GdmPickVia/GdmWalk walk there).
//   - Aim: at the feet (a rocket that hits the floor next to someone still hurts), leading a running target by the time the
//     rocket takes to get there (BZ_ROCKET_SPEED, a guess: not read from the game), a little off by skill.
//   - Fire: one press, then the bazooka's reload (BZ_FIRE_EVERY); not when the blast would reach itself (BZ_SELF_RANGE).
//   - Moving: away from an enemy that is too close, strafing at fighting range, a jump now and then while an enemy looks
//     at it (the wiki's tip: a rocket aimed at the feet misses a jumping player).
//   - Weapons: botassist's room weapons stay out of this mode (UpdateBuying, OnBotCommand): the bazooka is the mode.
//     The rules' spawn equipment (slot 0x188, 0x114253a0: knife, then "bazooka" through the buy code 0x113f21a0 and
//     50 at4rocket) left everyone without it in the first test, so BzFrame gives weapon_bazooka with GiveNamedItem and
//     the rockets with GiveAmmo (player vfunc 0x80, as that function does) to anyone alive without one.
//     Second test: the bots had it but the stock AI kept the knife out (it doesn't know the weapon), so DriveBazooka
//     takes the bazooka out (weapon_bazooka) whenever the hand holds something else, and tops its rockets up.
static const float BZ_ROCKET_SPEED = 1400.0f, BZ_FIRE_EVERY = 1.25f, BZ_SELF_RANGE = 190.0f, BZ_FAR = 1800.0f;
static const float BZ_BACK_OFF = 320.0f, BZ_JUMP_EVERY = 1.6f, BZ_REACT = 0.35f;

static const DWORD GAMEUI_MODE_MAP_COLUMNS = 0x109753c8;
static const int BZ_MAP_COLUMN = 69, BZ_GIVE_AMMO_VFUNC = 0x80;

// GameUI's map list for mode 21: column 69 (only bk_blackout) instead of 62 (every fun map)
static void BzMapColumn(HMODULE ui)
{
    int* entry = (int*)(GAMEUI_MODE_MAP_COLUMNS - 0x10000000 + (DWORD)ui) + MODE_BAZOOKA;
    if (!Readable(entry, 4) || (*entry != 62 && *entry != BZ_MAP_COLUMN))
    {
        Log("Bazooka Battle: GameUI's map column table isn't the expected one: its map list left as it is");
        return;
    }
    DWORD old;
    if (VirtualProtect(entry, 4, PAGE_READWRITE, &old))
    {
        *entry = BZ_MAP_COLUMN;
        VirtualProtect(entry, 4, old, &old);
        Log("Bazooka Battle: the create-room map list of mode 21 reads MapList column %d (bk_blackout)", BZ_MAP_COLUMN);
    }
}

static bool BzGive(void* player)
{
    __try
    {
        ((GiveNamedItemFn)(MP_GIVENAMEDITEM + g_mpDelta))(player, nullptr, "weapon_bazooka", 1);
        typedef int(__thiscall * GiveAmmoFn)(void*, int, const char*, int);
        ((GiveAmmoFn)(*(void***)player)[BZ_GIVE_AMMO_VFUNC / 4])(player, 70, "at4rocket", 70);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// everyone alive gets the bazooka (and its rockets) if they have none
static void BzFrame()
{
    if (GameMode() != MODE_BAZOOKA || !g_pGlobals || !*g_pGlobals)
        return;
    static float nextAt = 0;
    float now = Now();
    if (now < nextAt - 5.0f)
        nextAt = 0; // a new map
    if (now < nextAt)
        return;
    nextAt = now + 0.5f;
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    for (int i = 1; i <= maxClients && i < 65 && entOf; i++)
    {
        void* e = entOf(i);
        if (!e || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
            continue;
        std::string primary = SlotClass(e, 1);
        if (primary.find("bazooka") != std::string::npos)
            continue;
        void* pl = PrivateOf(e);
        if (!pl || !Readable(pl, 0x2170))
            continue;
        if (!primary.empty())
            CallDropSlot(pl, 1);
        bool ok = BzGive(pl);
        if (F<int>(Vars(e), EV_FLAGS) & FL_FAKECLIENT)
            FakeCommand(e, "slot1");
        static int reports = 0;
        if (reports++ < 40)
            Log("Bazooka Battle: '%s' had %s: weapon_bazooka given%s", String(F<int>(Vars(e), EV_NETNAME)),
                primary.empty() ? "no primary" : primary.c_str(), ok ? "" : " (FAILED: exception)");
    }
}

// rockets up to 70 (GiveAmmo caps it)
static void BzAmmo(void* player)
{
    __try
    {
        typedef int(__thiscall * GiveAmmoFn)(void*, int, const char*, int);
        ((GiveAmmoFn)(*(void***)player)[BZ_GIVE_AMMO_VFUNC / 4])(player, 10, "at4rocket", 70);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

struct BzBot
{
    float lastAlive = 0, fireAt = 0, seenSince = 0, jumpAt = 0, missYaw = 0, missPitch = 0, missAt = 0, switchAt = 0, ammoAt = 0;
    int switches = 0;
    void* seenTarget = nullptr;
};
static std::map<void*, BzBot> g_bzBots;

// is that player's view on me (within ~12 degrees)?
static bool BzAimedAt(void* enemy, V3 me)
{
    float* va = (float*)((unsigned char*)Vars(enemy) + EV_VANGLE);
    V3 to = me - Eye(enemy);
    float dy = fabsf(AngleDiff(YawOf(to), va[1]));
    float dp = fabsf(PitchOf(to) - va[0]);
    return dy < 12.0f && dp < 15.0f;
}

static bool DriveBazooka(void* bot, BotState& st, float& yaw, float& pitch, float& fwd, float& side, unsigned short& buttons)
{
    if (GameMode() != MODE_BAZOOKA || (st.ordered && st.order != ORDER_INDEPENDENT))
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2170) || !g_nav.ok)
        return false;
    GdmBot& z = g_gdmBots[bot];
    BzBot& b = g_bzBots[bot];
    float now = Now();
    V3 me = Origin(bot), eye = Eye(bot);
    int team = *(int*)(p + 0x6c);
    z.team = team;
    if (F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f || (F<int>(Vars(bot), EV_FLAGS) & FL_FROZEN))
    {
        st.lastPos = me;
        st.lastProgress = now;
        return false;
    }
    if (now - b.lastAlive > 1.0f)
    {
        // a new life (or round): a route of its own
        z.hasVia = false;
        z.viaAt = now + (rand() % 3 ? 0.0f : 4.0f);
        b.fireAt = now + 0.5f;
        b.seenTarget = nullptr;
    }
    b.lastAlive = now;
    // the bazooka in hand, rockets in it (the stock AI takes the knife out)
    {
        unsigned char* it = ItemHandle(p + PLAYER_ACTIVE_ITEM);
        unsigned char* ipev = it && Readable(it + 8, 4) ? *(unsigned char**)(it + 8) : nullptr;
        const char* held = ipev && Readable(ipev, 4) ? String(*(int*)ipev) : nullptr;
        if ((!held || !strstr(held, "bazooka")) && now >= b.switchAt && SlotClass(bot, 1).find("bazooka") != std::string::npos)
        {
            b.switchAt = now + 0.6f;
            FakeCommand(bot, "weapon_bazooka");
            if (b.switches++ % 20 == 0)
            {
                static int reports = 0;
                if (reports++ < 30)
                    Log("Bazooka Battle: '%s' held %s: the bazooka taken out (%d times)", String(F<int>(Vars(bot), EV_NETNAME)),
                        held ? held : "nothing", b.switches);
            }
        }
        if (now >= b.ammoAt)
        {
            b.ammoAt = now + 5.0f;
            BzAmmo(p);
        }
    }
    if (now >= z.retargetAt || !z.target)
    {
        z.retargetAt = now + GDM_RETARGET;
        GdmPickTarget(bot, z, me, eye, team);
    }
    if (z.target && (!(F<int>(Vars(z.target), EV_FLAGS) & FL_CLIENT) || !Alive(z.target)))
        z.target = nullptr;
    bool seen = false, aimed = false;
    float d = 1e9f;
    V3 at = me;
    if (z.target)
    {
        at = Origin(z.target);
        d = Len(at - me);
        seen = d < BZ_FAR && CanSee(bot, eye, z.target);
    }
    if (seen)
    {
        if (b.seenTarget != z.target)
        {
            b.seenTarget = z.target;
            b.seenSince = now; // a moment to react before the first shot
        }
        z.lastSeen = now;
        // the feet (origin is the body's middle, 36 over the floor standing), where the target will be when the rocket lands
        V3 vel = *(V3*)((unsigned char*)Vars(z.target) + EV_VELOCITY);
        float t = d / BZ_ROCKET_SPEED;
        V3 aim = at + V3{ vel.x * t, vel.y * t, 0 };
        bool airborne = !(F<int>(Vars(z.target), EV_FLAGS) & 0x200 /* FL_ONGROUND */);
        aim.z -= airborne ? 0.0f : 30.0f; // in the air: the body (the floor under it is too far below)
        if (now >= b.missAt)
        {
            // the aim wanders a little: nobody lands every rocket on the toes
            b.missAt = now + 0.6f + Rnd() * 0.6f;
            b.missYaw = (Rnd() - 0.5f) * 3.0f;
            b.missPitch = (Rnd() - 0.5f) * 2.0f;
        }
        yaw = YawOf(aim - eye) + b.missYaw;
        pitch = PitchOf(aim - eye) + b.missPitch;
        aimed = true;
        if (d > BZ_SELF_RANGE && now >= b.fireAt && now - b.seenSince > BZ_REACT)
        {
            buttons |= IN_ATTACK;
            b.fireAt = now + BZ_FIRE_EVERY * (0.9f + Rnd() * 0.4f);
        }
    }
    else
        b.seenTarget = nullptr;

    // where to go: away from someone too close, sideways at fighting range, else hunting
    V3 goal = at;
    bool go = z.target != nullptr;
    if (seen && d < GDM_ENGAGE)
    {
        if (now >= z.strafeAt)
        {
            z.strafeAt = now + GDM_STRAFE * (0.6f + Rnd() * 0.8f);
            z.strafe = rand() % 2 ? 1 : -1;
        }
        float away = YawOf(me - at);
        float around = d < BZ_BACK_OFF ? away + z.strafe * 30.0f : YawOf(at - me) + z.strafe * 90.0f;
        goal = me + V3{ cosf(around / RAD), sinf(around / RAD), 0 } * 140.0f;
        if (BzAimedAt(z.target, me) && now - b.jumpAt > BZ_JUMP_EVERY && rand() % 3 == 0)
        {
            b.jumpAt = now;
            buttons |= IN_JUMP;
        }
    }
    else if (z.target)
    {
        if (!z.hasVia && now >= z.viaAt)
            GdmPickVia(bot, z, me, at);
        if (z.hasVia && (Len2D(z.via - me) < GDM_VIA_REACHED || now >= z.viaUntil))
        {
            z.hasVia = false;
            z.viaAt = now + 3.0f + Rnd() * 7.0f;
        }
        if (z.hasVia)
            goal = z.via;
    }
    if (!go)
        return aimed;
    V3 wp;
    if (!NextWaypoint(bot, st, me, goal, 32.0f, wp))
        wp = goal;
    float wayYaw = YawOf(wp - me), maxDrop = ZCON_FREE_DROP;
    if (me.z - 36.0f - wp.z + 32.0f > maxDrop)
        maxDrop = min(me.z - 36.0f - wp.z + 32.0f, HURT_DROP_MAX);
    bool setView = false;
    float view = yaw;
    bool walked = GdmWalk(bot, st, z, me, now, wayYaw, wayYaw, maxDrop, view, setView, fwd, side, buttons);
    if (setView && !aimed)
    {
        yaw = view;
        pitch = 0;
    }
    if (z.stuckNow && z.stuck >= 4)
    {
        z.hasVia = false;
        z.target = nullptr;
        static int reports = 0;
        if (reports++ < 30)
            Log("Bazooka Battle: '%s' stuck at %.0f %.0f %.0f going to %.0f %.0f %.0f", String(F<int>(Vars(bot), EV_NETNAME)),
                me.x, me.y, me.z, goal.x, goal.y, goal.z);
    }
    return walked || aimed;
}
