// The bomb goes to a player, not a bot (players' requests, 2026-12-15). In the bomb modes (Original 0, Original with
// bots 3, Official 6/7) the game gives the C4 to a random terrorist when a round starts, bots included. When a bot got it
// and a person plays on its team, botassist has the bot drop it ("drop weapon_c4", the game's own drop: the bomb's
// weaponbox) and puts that weaponbox at the feet of that team's nearest living person, who picks it up as usual.
// A person who wants a bot to carry it drops it (G): the game's AI terrorists go and get a loose bomb, and this only
// looks at the first moments of a bot's life (the round's own C4), so it doesn't take the bomb back from that bot.
// botassist.ini [BotAssist] BombToPlayers=0 turns it off.

static int g_bombToPlayers = -1;
struct BombLife
{
    float since = 0;
    bool done = false;
};
static std::map<void*, BombLife> g_bombLives;

static bool BombToPlayersMode()
{
    int m = GameMode();
    if (m != 0 && m != 3 && m != 6 && m != 7)
        return false;
    if (g_bombToPlayers < 0)
    {
        char ini[MAX_PATH];
        snprintf(ini, sizeof(ini), "%sbotassist.ini", g_dir);
        g_bombToPlayers = GetPrivateProfileIntA("BotAssist", "BombToPlayers", 1, ini) != 0;
    }
    return g_bombToPlayers == 1;
}

// the nearest living person (not a bot) of a team
static void* BombNearestPerson(V3 from, int team)
{
    void* best = nullptr;
    float bestDist = 1e18f;
    ForEntitiesNear(from, 1e6f, [&](void* e) {
        int flags = F<int>(Vars(e), EV_FLAGS);
        if (!(flags & FL_CLIENT) || (flags & FL_FAKECLIENT) || !Alive(e) || TeamOf(e) != team)
            return;
        float d = Len(Origin(e) - from);
        if (d < bestDist)
            best = e, bestDist = d;
    });
    return best;
}

static bool BombMoveBox(void* box, const float* o)
{
    __try
    {
        float* vel = (float*)(Vars(box) + EV_VELOCITY);
        vel[0] = vel[1] = vel[2] = 0;
        ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(Vars(box), o);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// UpdateBuying, each frame of a bot (newLife: it just spawned)
static void BombToPlayersThink(void* bot, bool newLife)
{
    if (!BombToPlayersMode())
        return;
    float now = Now();
    BombLife& life = g_bombLives[bot];
    if (newLife || now < life.since)
        life = { now, false };
    if (life.done || !Alive(bot))
        return;
    float age = now - life.since;
    if (age < 0.2f)
        return;
    if (age > 2.5f) // only the round's own C4 (given at the spawn)
    {
        life.done = true;
        return;
    }
    if (SlotClass(bot, 5) != "weapon_c4")
        return;
    life.done = true;
    void* person = BombNearestPerson(Origin(bot), TeamOf(bot));
    if (!person || !g_ClientCommandTrampoline)
        return;
    std::vector<void*> before;
    V3 me = Origin(bot);
    ForEntitiesNear(me, 400.0f, [&](void* e) {
        const char* c = ClassName(e);
        if (c && !strcmp(c, "weaponbox"))
            before.push_back(e);
    });
    FakeCommand(bot, "drop", "weapon_c4");
    void* box = nullptr;
    ForEntitiesNear(me, 400.0f, [&](void* e) {
        const char* c = ClassName(e);
        if (!box && c && !strcmp(c, "weaponbox") && std::find(before.begin(), before.end(), e) == before.end())
            box = e;
    });
    const char* who = String(F<int>(Vars(person), EV_NETNAME));
    if (!box)
    {
        Log("bomb: bot '%s' got the C4 but couldn't drop it for %s (%s)", String(F<int>(Vars(bot), EV_NETNAME)),
            who ? who : "a player", SlotClass(bot, 5).empty() ? "it's gone, no weaponbox seen" : "still carries it");
        return;
    }
    // at the person's feet (the weaponbox falls and is picked up when it lands: CWeaponBox::Touch wants it on the ground)
    V3 to = Origin(person);
    float o[3] = { to.x, to.y, to.z - 20.0f };
    if (!BombMoveBox(box, o))
    {
        Log("bomb: exception moving the C4 to %s", who ? who : "a player");
        return;
    }
    Log("bomb: bot '%s' got the C4: given to %s", String(F<int>(Vars(bot), EV_NETNAME)), who ? who : "a player");
}
