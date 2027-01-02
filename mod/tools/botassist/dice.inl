// ---------------------------------------------------------------- dice and events (the room's Extra Settings, "Dice and events")
// Asked for by the user (2026-12-25), after the "Roll the Dice" plugins of Counter-Strike 1.6. In every mode, for people and bots:
//  - dice: 0 off, 1 whoever writes !rtd in the chat rolls, 2 everybody's dice roll by themselves. diceEvery: seconds between two rolls
//    of a player. diceLasts: seconds an effect lasts. diceLuck: 0 good and bad, 1 only good, 2 only bad. diceBots: the AI players too.
//  - events: something happens to the whole room. 0 off, else seconds between two of them; -1: 1 to 5 minutes, at random.
//    eventLasts: seconds each one lasts; 0: until the next one.
//  - in the console, with sv_cheats 1: dice_give and event_start.
//  - diceBan, eventBan: the ones that can't come up, a bit each in the order of the tables below (web/room/dice.js has the same).
// A player has one effect of the dice at a time, and the room one event; both count. What they change (speed, gravity, how one looks)
// is written over whatever the game gives and put back when they end, unless the game changed it meanwhile. They end with a death, an
// infection or a new map. Where a mode is about moving (a race, a climb) nobody gets speed or somebody else's place.
static const int DC_PLAYERS = 33;
static const float DC_NEVER = 1e9f;

enum DcKind
{
    DC_SPEED, DC_MOON, DC_HEALTH, DC_REGEN, DC_SHIELD, DC_DOUBLE, DC_VAMPIRE, DC_GHOST, DC_AMMO, DC_WEAPON,                       // good
    DC_SLOW, DC_FROZEN, DC_FIRE, DC_BOMB, DC_HALF, DC_DIZZY, DC_SHAKY, DC_SLAPS, DC_GLOW, DC_HEAVY, DC_EMPTY,                      // bad
    DC_SWAP, DC_KINDS
};
struct DcText { const char *name, *what; float most; }; // most: the longest it lasts whatever the room says (0: it's done at once)
static const DcText DC_DICE[DC_KINDS] = {
    { "Speed", "You run much faster", 999 }, { "Moon boots", "You jump very high", 999 }, { "Extra health", "Twice the health", 0 },
    { "Regeneration", "Your wounds close by themselves", 999 }, { "Shield", "Nobody can hurt you", 12 }, { "Double damage", "Your weapons hurt twice as much", 999 },
    { "Vampire", "Half of the damage you do heals you", 999 }, { "Ghost", "You are almost invisible", 999 }, { "Endless ammo", "You never have to reload", 999 },
    { "A gift", "A weapon chosen at random", 0 },
    { "Heavy legs", "You can only walk", 999 }, { "Frozen", "You can't move", 4 }, { "On fire", "You're burning! It won't kill you", 10 },
    { "Time bomb", "You blow up in 10 seconds. Run to your enemies!", 10 }, { "Half health", "Half of your health is gone", 0 }, { "Dizzy", "Your head goes round and round", 999 },
    { "Shaky hands", "Your aim jumps about", 999 }, { "Slaps", "An invisible hand keeps hitting you", 999 }, { "Lit up", "You glow, and everybody sees you", 999 },
    { "Heavy", "You can barely jump", 999 }, { "Empty guns", "Your magazines are empty", 0 }, { "Somebody else's place", "You change places with another player", 0 },
};

enum DcEvent
{
    DE_MOON, DE_RUSH, DE_DOUBLE, DE_VAMPIRES, DE_AMMO, DE_REGEN, DE_GHOSTS, DE_QUAKE, DE_NIGHT, DE_METEORS, DE_TRAMPOLINE, DE_PLACES, DE_GIFTS, DE_KINDS
};
static const DcText DC_EVENTS[DE_KINDS] = {
    { "Low gravity", "Everybody jumps very high", 999 }, { "Rush", "Everybody runs faster", 999 }, { "Double damage", "Every weapon hurts twice as much", 999 },
    { "Vampires", "Half of the damage you do heals you", 999 }, { "Endless ammo", "Nobody has to reload", 999 }, { "Regeneration", "Everybody's wounds close by themselves", 999 },
    { "Ghosts", "Everybody is almost invisible", 999 }, { "Earthquake", "The ground shakes", 999 }, { "Blackout", "The lights are out", 999 },
    { "Meteors", "Look out for the red lights! They don't kill, but they hurt", 999 }, { "Trampoline", "The floor throws everybody up", 999 },
    { "Musical chairs", "Everybody is in somebody else's place", 0 }, { "Gifts", "A weapon chosen at random for everybody", 0 },
};

static void SafeDcFrame();

struct DcPlayer
{
    void* priv = nullptr;
    int kind = -1, last = -1, count = 0;   // the effect of the dice, the one before, how many seconds of it have gone
    float until = 0, tick = 0, shake = 0;  // the effect's end, its next second, its next jolt
    float rolledAt = -DC_NEVER, botRoll = 0;
    bool alive = false, zombie = false, told = false;
    float unit = 100;                      // what its health is measured by: 100 for a person, thousands for a zombie
    float speed = 0, ownSpeed = 0, gravity = 0, ownGravity = 0; // what we set, and what it replaces (0: nothing set)
    bool looks = false;
    int ownMode = 0, ownFx = 0; float ownAmount = 0; V3 ownColor{};
    void* gun = nullptr; int clip = 0;
};
static DcPlayer g_dc[DC_PLAYERS];
static int g_dcEvent = -1, g_dcLastEvent = -1;
static float g_dcEventUntil = 0, g_dcEventNext = 0, g_dcEventTick = 0, g_dcRollNext = 0, g_dcNoFallUntil = 0;
static bool g_dcTold = false, g_dcRunning = false; // running: something may be on (the damage hook looks here first)
static bool g_dcByHand = false;                    // the console started something in a room without them
static const char* g_dcLights = nullptr;           // the map's own light while it's a blackout
struct DcMeteor { V3 at; float when; };
static std::vector<DcMeteor> g_dcMeteors;

static bool DcOn() { return g_roomOpts.dice || g_roomOpts.events || g_dcByHand; }

static void* DcEdict(int i)
{
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int most = (std::min)(DC_PLAYERS - 1, *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS));
    void* e = entOf && i >= 1 && i <= most ? entOf(i) : nullptr;
    return e && !*(int*)e && PrivateOf(e) && (F<int>(Vars(e), EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT)) ? e : nullptr;
}

template <class Fn> static void DcEveryone(Fn fn) // those alive
{
    for (int i = 1; i < DC_PLAYERS; i++)
        if (void* e = g_dc[i].alive ? DcEdict(i) : nullptr)
            fn(i, e);
}

// ---- what is said

// a text on the screen (TE_TEXTMESSAGE, as the plugins' show_hudmessage); player null: everybody
static void DcScreen(void* player, int channel, float y, int r, int g, int b, float hold, const std::string& text)
{
    if (!g_MessageBegin || !g_WriteByte || !g_WriteShort || !g_WriteString || !g_MessageEnd)
        return;
    for (int i = 1; i < DC_PLAYERS; i++)
    {
        void* e = DcEdict(i);
        if (!e || (player && e != player) || !IsHuman(e))
            continue;
        g_MessageBegin(1 /* MSG_ONE */, 23 /* SVC_TEMPENTITY */, nullptr, e);
        g_WriteByte(29); // TE_TEXTMESSAGE
        g_WriteByte(channel);
        g_WriteShort(-8192); // in the middle
        g_WriteShort((int)(y * 8192));
        g_WriteByte(0);
        for (int k = 0; k < 2; k++)
        {
            g_WriteByte(r);
            g_WriteByte(g);
            g_WriteByte(b);
            g_WriteByte(0);
        }
        g_WriteShort((int)(0.1f * 256));
        g_WriteShort((int)(0.4f * 256));
        g_WriteShort((int)(hold * 256));
        g_WriteString(text.c_str());
        g_MessageEnd();
    }
}

static void DcChat(void* player, const std::string& text) // player null: everybody
{
    for (int i = 1; i < DC_PLAYERS; i++)
        if (void* e = DcEdict(i))
            if ((!player || e == player) && IsHuman(e))
                ShPrintAs(e, 3 /* HUD_PRINTTALK */, (text + "\n").c_str());
}

static const char* DC_SOUNDS[] = { "buttons/bell1.wav", "buttons/button10.wav", "buttons/blip1.wav" }; // good or neither, bad, a beep
static bool g_dcSounds[3];
static void DcPrecache(PrecacheFn sound) // (every map, on or not: the room's options come later than this)
{
    static bool looked = false;
    for (int i = 0; i < 3; i++)
    {
        if (!looked && !(g_dcSounds[i] = GameFileExists((std::string("sound/") + DC_SOUNDS[i]).c_str())))
            Log("dice: the game has no sound/%s", DC_SOUNDS[i]);
        if (g_dcSounds[i])
            sound(DC_SOUNDS[i]);
    }
    looked = true;
}
static void DcSound(void* e, int i)
{
    if (e && g_dcSounds[i])
        SfSound(e, DC_SOUNDS[i]);
}

static std::string DcSeconds(float s)
{
    char t[24];
    snprintf(t, sizeof(t), " (%d s)", (int)(s + 0.5f));
    return t;
}

// ---- which ones can come up here

static bool DcAboutMoving() // the plugins' modes with a course
{
    static const char* const which[] = { "other_climb", "other_surf", "other_race", "other_death_race", "other_deathrun", "other_hide_and_seek" };
    for (auto w : which)
        if (g_omPlaying && g_omId == w)
            return true;
    return false;
}

static bool DcWeaponsHere() // whether a weapon as a gift makes sense: not where the mode hands them out
{
    int m = GameMode();
    return !g_omWeapons && !KnifeRoom() && !g_roomWeaponType && m != 28 && m != 37 && m != 49 && ((m >= 0 && m <= 7) || ZombieMode(m) || CoopMode());
}

static bool DcCan(int kind, void* e)
{
    bool zombie = CgIsZombie(e);
    if (g_roomOpts.diceBan >> kind & 1)
        return false;
    if (kind == DC_WEAPON)
        return !zombie && DcWeaponsHere();
    if (kind == DC_AMMO || kind == DC_EMPTY)
        return !zombie && !KnifeRoom();
    if (kind == DC_SPEED || kind == DC_MOON || kind == DC_SWAP || kind == DC_SHIELD)
        return !DcAboutMoving();
    if (kind == DC_GHOST || kind == DC_GLOW)
        return GameMode() != 49; // (Prop Hunt: people are things there)
    if (kind == DC_DIZZY)
        return IsHuman(e);
    return true;
}

static bool DcEventCan(int kind)
{
    if (g_roomOpts.eventBan >> kind & 1)
        return false;
    if (kind == DE_GIFTS)
        return DcWeaponsHere();
    if (kind == DE_AMMO)
        return !KnifeRoom();
    if (kind == DE_MOON || kind == DE_RUSH || kind == DE_PLACES || kind == DE_TRAMPOLINE)
        return !DcAboutMoving();
    if (kind == DE_GHOSTS)
        return GameMode() != 49;
    return true;
}

// ---- what they do

static void DcHeal(void* e, float amount, float most)
{
    float& h = F<float>(Vars(e), EV_HEALTH);
    if (h < most)
        h = (std::min)(most, h + amount);
}

static void DcHurt(void* e, float amount) // (never to death: nobody would be the killer)
{
    float& h = F<float>(Vars(e), EV_HEALTH);
    h = (std::max)(1.0f, h - amount);
}

static bool DcGift(void* e)
{
    if (g_gdmAll.empty()) // (Gun Deathmatch's list: guns that are known to work)
        GdmLoadPool();
    std::vector<int> all;
    for (auto& w : g_gdmAll)
        if (RoomGradeOk(w.id))
            all.push_back(w.id);
    for (int k = 0; k < 6 && !all.empty(); k++)
    {
        int item = all[rand() % all.size()];
        if (GiveItemNumber(PrivateOf(e), item))
        {
            ZsrFillAmmo((unsigned char*)PrivateOf(e));
            Log("dice: '%s' gets item %d", String(F<int>(Vars(e), EV_NETNAME)), item);
            return true;
        }
    }
    return false;
}

static void DcEmptyGuns(void* e)
{
    for (int slot = 1; slot <= 2; slot++)
    {
        unsigned char* w = ItemHandle((unsigned char*)PrivateOf(e) + PLAYER_ITEMS + 4 * slot * 4);
        if (w && Readable(w + WPN_CLIP, 4) && *(int*)(w + WPN_CLIP) > 0)
            *(int*)(w + WPN_CLIP) = 0;
    }
}

static bool DcStands(void* e) { return !(F<int>(Vars(e), EV_FLAGS) & 0x4000 /* FL_DUCKING */); }

static void DcPlaces(void* one) // one: that player with somebody at random; null: everybody
{
    std::vector<void*> who;
    DcEveryone([&](int, void* e) { if (e != one && DcStands(e)) who.push_back(e); });
    for (size_t i = who.size(); i > 1; i--)
        std::swap(who[i - 1], who[rand() % i]);
    if (one)
    {
        if (who.empty() || !DcStands(one))
            return;
        who.resize(1);
        who.push_back(one);
    }
    std::vector<V3> at;
    for (void* e : who)
        at.push_back(Origin(e));
    for (size_t i = 0; i < who.size(); i++)
        if (who.size() > 1)
        {
            SoSetOrigin(who[i], at[(i + 1) % who.size()]);
            F<V3>(Vars(who[i]), EV_VELOCITY) = V3{ 0, 0, 0 };
        }
}

// a color over the screen for a moment
static void DcTint(void* e, float seconds, int r, int g, int b, int a)
{
    int id = *(int*)(0x121d2838 + g_mpDelta); // ScreenFade
    if (id <= 0 || !IsHuman(e) || !g_MessageBegin)
        return;
    g_MessageBegin(1, id, nullptr, e);
    g_WriteShort((int)(seconds * 4096));
    g_WriteShort(0);
    g_WriteShort(0); // (from the color to nothing)
    g_WriteByte(r);
    g_WriteByte(g);
    g_WriteByte(b);
    g_WriteByte(a);
    g_MessageEnd();
}

static void DcShake(void* e, float how, float seconds)
{
    int id = *(int*)(0x121d2834 + g_mpDelta); // ScreenShake
    if (id <= 0 || !IsHuman(e) || !g_MessageBegin)
        return;
    g_MessageBegin(1, id, nullptr, e);
    g_WriteShort((int)(how * 4096));
    g_WriteShort((int)(seconds * 4096));
    g_WriteShort((int)(6 * 256));
    g_MessageEnd();
}

static void DcJolt(void* e, float how) // the view, and with it the aim
{
    float* punch = (float*)(Vars(e) + EV_PUNCHANGLE);
    punch[0] += (Rnd() * 2 - 1) * how;
    punch[1] += (Rnd() * 2 - 1) * how;
}

static void DcThrow(void* e, float about, float up)
{
    V3& v = F<V3>(Vars(e), EV_VELOCITY);
    v.x += (Rnd() * 2 - 1) * about;
    v.y += (Rnd() * 2 - 1) * about;
    v.z = (std::max)(v.z, up);
}

static void DcBlowUp(int i, void* e)
{
    V3 at = Origin(e);
    float point[3] = { at.x, at.y, at.z };
    GunExplosion(point, 30);
    std::vector<std::pair<void*, float>> hit;
    ForEntitiesNear(at, 350.0f, [&](void* o) {
        if (o != e && SfEnemy(o, e))
            hit.push_back({ o, 1.0f - 0.7f * Len(Origin(o) - at) / 350.0f });
    });
    for (auto& h : hit)
        SfHurt(h.first, e, (CgIsZombie(h.first) ? 1800.0f : 180.0f) * (std::max)(0.2f, h.second), 0x40 /* DMG_BLAST */);
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    g_dc[i].kind = -1; // (before the damage: nothing of ours is on it any more)
    if (void* world = entOf ? entOf(0) : nullptr)
        SfHurt(e, world, 1e5f, 0x40);
    if (Alive(e))
        ((EdictFn)(MP_CLIENTKILL + g_mpDelta))(e);
    Log("dice: '%s' blows up, %d near", String(F<int>(Vars(e), EV_NETNAME)), (int)hit.size());
}

// the light of the map (style 0). The engine keeps the text's address, so the map's own one is put back as it was
static const DWORD DC_HW_LIGHTSTYLE = 0x740a50, DC_HW_STYLES = 0x256dc38;
static const int DC_ENG_LIGHTSTYLE = 46;
static const char DC_DARK[] = "f", DC_DARKER[] = "a"; // (m is the map's light as it is, a none at all; the second when the map is dark already: darkness.inl)
static bool DcLights(bool out)
{
    typedef void(__cdecl * LightFn)(int style, const char* light);
    unsigned char* hw = (unsigned char*)GetModuleHandleA("hw.dll");
    LightFn fn = (LightFn)((void**)(MP_ENGFUNCS + g_mpDelta))[DC_ENG_LIGHTSTYLE];
    if (!hw || (unsigned char*)fn != hw + DC_HW_LIGHTSTYLE)
        return false;
    const char** style = (const char**)(hw + DC_HW_STYLES);
    if (out && !g_dcLights)
    {
        if (!*style || !Readable((void*)*style, 1))
            return false;
        g_dcLights = *style;
        fn(0, g_dcLights[0] > DC_DARK[0] + 1 ? DC_DARK : DC_DARKER);
    }
    else if (!out && g_dcLights)
    {
        if (*style == DC_DARK || *style == DC_DARKER) // (the mode didn't change it meanwhile)
            fn(0, g_dcLights);
        g_dcLights = nullptr;
    }
    return true;
}

static void DcRedLight(V3 at)
{
    g_MessageBegin(0, 23, nullptr, nullptr);
    g_WriteByte(27); // TE_DLIGHT
    g_WriteCoord(at.x);
    g_WriteCoord(at.y);
    g_WriteCoord(at.z + 16);
    g_WriteByte(18);
    g_WriteByte(255);
    g_WriteByte(40);
    g_WriteByte(20);
    g_WriteByte(11);
    g_WriteByte(0);
    g_MessageEnd();
}

static void DcMeteors(float now)
{
    std::vector<void*> who;
    DcEveryone([&](int, void* e) { who.push_back(e); });
    if (!who.empty() && now >= g_dcEventTick)
    {
        g_dcEventTick = now + 0.5f;
        void* e = who[rand() % who.size()];
        float turn = Rnd() * 6.2832f, far_ = 60 + Rnd() * 380;
        V3 eye = Eye(e), to = eye + V3{ cosf(turn) * far_, sinf(turn) * far_, 0 };
        TraceResult tr;
        Trace(eye, to, e, 1, tr);
        V3 at = Vec(tr.vecEndPos) - V3{ cosf(turn), sinf(turn), 0 } * 12.0f;
        Trace(at, at - V3{ 0, 0, 1500 }, e, 1, tr);
        at = Vec(tr.vecEndPos);
        DcRedLight(at);
        g_dcMeteors.push_back({ at, now + 1.1f });
    }
    for (size_t k = 0; k < g_dcMeteors.size();)
    {
        if (now < g_dcMeteors[k].when)
        {
            k++;
            continue;
        }
        V3 at = g_dcMeteors[k].at + V3{ 0, 0, 24 };
        g_dcMeteors.erase(g_dcMeteors.begin() + k);
        float point[3] = { at.x, at.y, at.z };
        GunExplosion(point, 22);
        DcEveryone([&](int i, void* e) {
            float away = Len(Origin(e) - at);
            if (away > 190.0f)
                return;
            if (g_dc[i].kind != DC_SHIELD)
                DcHurt(e, g_dc[i].unit * 0.3f * (1.0f - away / 250.0f));
            SfKnock(e, at, 260.0f, 220.0f);
        });
    }
}

// ---- the dice of one player

static void DcEnd(int i, void* e, bool say)
{
    DcPlayer& p = g_dc[i];
    int kind = p.kind;
    p.kind = -1;
    if (kind < 0 || !e)
        return;
    if (kind == DC_DIZZY)
        ((float*)(Vars(e) + EV_PUNCHANGLE))[2] = 0;
    if (say && Alive(e))
        DcScreen(e, 3, 0.64f, 190, 190, 190, 1.2f, std::string(DC_DICE[kind].name) + ": over");
}

static bool DcRoll(int i, void* e, float now, bool typed, int which = -1)
{
    DcPlayer& p = g_dc[i];
    std::vector<int> can;
    int from = g_roomOpts.diceLuck == 2 ? DC_SLOW : 0, to = g_roomOpts.diceLuck == 1 ? DC_SLOW : g_roomOpts.diceLuck == 2 ? DC_SWAP : DC_KINDS;
    for (int k = from; k < to; k++)
        if (DcCan(k, e) && k != p.last)
            can.push_back(k);
    if (can.empty() && p.last >= from && p.last < to && DcCan(p.last, e))
        can.push_back(p.last); // (the only one left)
    p.rolledAt = now;
    if (can.empty() && which < 0)
        return false;
    DcEnd(i, e, false);
    int kind = p.last = which >= 0 ? which : can[rand() % can.size()];
    const DcText& t = DC_DICE[kind];
    float lasts = (std::min)(t.most, (float)g_roomOpts.diceLasts);
    unsigned char* v = Vars(e);
    if (kind == DC_HEALTH)
        F<float>(v, EV_HEALTH) += p.zombie ? p.unit * 0.5f : p.unit;
    else if (kind == DC_HALF)
        F<float>(v, EV_HEALTH) = (std::max)(1.0f, floorf(F<float>(v, EV_HEALTH) * 0.5f));
    else if (kind == DC_WEAPON)
        DcGift(e);
    else if (kind == DC_EMPTY)
        DcEmptyGuns(e);
    else if (kind == DC_SWAP)
        DcPlaces(e);
    if (kind == DC_BOMB)
        lasts = 10;
    if (lasts > 0)
        p.kind = kind, p.until = now + lasts, p.tick = now + 1.0f, p.shake = now, p.count = 0, p.gun = nullptr;
    bool good = kind < DC_SLOW, bad = !good && kind < DC_SWAP;
    if (IsHuman(e))
    {
        if (kind == DC_FROZEN)
            DcTint(e, lasts, 60, 140, 255, 80);
        DcScreen(e, 3, 0.64f, good ? 90 : 255, good ? 255 : bad ? 90 : 220, good ? 120 : 80, 3.5f,
                 std::string("The dice: ") + t.name + "\n" + t.what + (lasts > 0 && kind != DC_BOMB ? DcSeconds(lasts) : ""));
        DcSound(e, bad ? 1 : 0);
        if (typed)
            DcChat(nullptr, std::string("[Dice] ") + String(F<int>(v, EV_NETNAME)) + ": " + t.name);
    }
    static int reports = 0;
    if (reports++ < 200)
        Log("dice: '%s' rolls \"%s\"%s", String(F<int>(v, EV_NETNAME)), t.name, lasts > 0 ? DcSeconds(lasts).c_str() : "");
    return true;
}

// "!rtd" in the chat (OnPlayerCommand). True: it was for us, nobody else reads it
static bool DcSaid(void* player, const std::string& said)
{
    if (said != "rtd" && said != "rollthedice" && said != "dice")
        return false;
    int i = CwIndex(player);
    if (i < 1 || i >= DC_PLAYERS)
        return false;
    float now = Now(), left = g_dc[i].rolledAt + g_roomOpts.diceEvery - now;
    if (!g_roomOpts.dice)
        DcChat(player, "[Dice] They are off in this room. The host turns them on in Extra Settings, Dice and events.");
    else if (g_roomOpts.dice == 2)
        DcChat(player, "[Dice] In this room they roll by themselves, every " + std::to_string(g_roomOpts.diceEvery) + " seconds.");
    else if (!g_dc[i].alive || !Alive(player))
        DcChat(player, "[Dice] You have to be alive to roll.");
    else if (left > 0 && left <= g_roomOpts.diceEvery)
        DcChat(player, "[Dice] You can roll again in " + std::to_string((int)ceilf(left)) + " seconds.");
    else if (!DcRoll(i, player, now, true))
        DcChat(player, "[Dice] None of the effects this room allows can be used here.");
    return true;
}

// ---- the damage (weapon_balance.inl's hook, every player and monster)

static int DcIndexOf(void* pev) // of a player by its entvars, 0: it isn't one
{
    if (!pev || !Readable((unsigned char*)pev, 0x240) || !(F<int>((unsigned char*)pev, EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT)))
        return 0;
    void* e = F<void*>((unsigned char*)pev, EV_CONTAINING_ENTITY);
    int i = e ? CwIndex(e) : 0;
    return i > 0 && i < DC_PLAYERS && g_dc[i].alive ? i : 0;
}

static void* DcEntity(void* self)
{
    void* pev = *(void**)((unsigned char*)self + 8);
    return pev ? F<void*>((unsigned char*)pev, EV_CONTAINING_ENTITY) : nullptr;
}

// the hits the game doesn't get to hear of (in the zombie modes one of no damage would infect all the same)
static bool DcBlocks(void* self, void* attacker, int bits)
{
    void* pev = *(void**)((unsigned char*)self + 8);
    int victim = DcIndexOf(pev);
    if (!victim)
        return false;
    int kind = g_dc[victim].kind;
    if (bits & 0x20 /* DMG_FALL */)
        return kind == DC_SHIELD || kind == DC_MOON || kind == DC_SLAPS || Now() < g_dcNoFallUntil;
    // (somebody's: a map's traps and pits go on)
    return kind == DC_SHIELD && attacker && attacker != pev && (F<int>((unsigned char*)attacker, EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT | FL_MONSTER));
}

static float DcDamage(void* self, void* attacker, float damage)
{
    void* pev = *(void**)((unsigned char*)self + 8);
    int by = attacker && attacker != pev ? DcIndexOf(attacker) : 0;
    if (!by || damage <= 0)
        return damage;
    if (g_dc[by].kind == DC_DOUBLE || g_dcEvent == DE_DOUBLE)
        damage *= 2;
    if (g_dc[by].kind == DC_VAMPIRE || g_dcEvent == DE_VAMPIRES)
    {
        void *e = DcEdict(by), *hit = DcEntity(self);
        if (e && hit && Alive(e) && Alive(hit) && SfEnemy(hit, e))
            DcHeal(e, (std::min)(g_dc[by].unit * 0.25f, damage * 0.5f), g_dc[by].unit * 1.5f);
    }
    return damage;
}

static bool SafeDcBlocks(void* self, void* attacker, int bits)
{
    if (!g_dcRunning)
        return false;
    __try
    {
        return DcBlocks(self, attacker, bits);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static float SafeDcDamage(void* self, void* attacker, float damage)
{
    if (!g_dcRunning)
        return damage;
    __try
    {
        return DcDamage(self, attacker, damage);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return damage;
    }
}

// ---- every frame

static void DcSetSpeed(DcPlayer& p, unsigned char* v, float times)
{
    float& now = F<float>(v, EV_MAXSPEED);
    if (times == 1.0f)
    {
        if (p.speed && now == p.speed)
            now = p.ownSpeed;
        p.speed = 0;
        return;
    }
    if (!p.speed || now != p.speed) // the game's: another weapon, a slow of a weapon...
        p.ownSpeed = now;
    if (p.ownSpeed <= 1.0f) // (held still by the game: before a round)
    {
        p.speed = 0;
        return;
    }
    now = p.speed = (std::max)(1.0f, (std::min)(700.0f, p.ownSpeed * times));
}

static void DcSetGravity(DcPlayer& p, unsigned char* v, float times)
{
    float& now = F<float>(v, SF_EV_GRAVITY);
    if (times == 1.0f)
    {
        if (p.gravity && now == p.gravity)
            now = p.ownGravity;
        p.gravity = 0;
        return;
    }
    if (!p.gravity || now != p.gravity)
        p.ownGravity = now;
    now = p.gravity = (p.ownGravity ? p.ownGravity : 1.0f) * times; // (0 is the engine's "as usual")
}

static void DcSetLooks(DcPlayer& p, unsigned char* v, bool ghost, bool glow)
{
    static const int COLOR = 0x168, FX = 0x174;
    bool on = ghost || glow;
    if (on && !p.looks)
    {
        p.ownMode = F<int>(v, SF_EV_RENDERMODE);
        p.ownAmount = F<float>(v, SF_EV_RENDERAMT);
        p.ownFx = F<int>(v, FX);
        p.ownColor = F<V3>(v, COLOR);
    }
    if (on)
    {
        F<int>(v, SF_EV_RENDERMODE) = ghost ? 4 : 0; // see-through / as usual
        F<float>(v, SF_EV_RENDERAMT) = ghost ? 28.0f : 24.0f;
        F<int>(v, FX) = ghost ? 0 : 19; // a shell of light
        F<V3>(v, COLOR) = ghost ? V3{ 0, 0, 0 } : V3{ 255, 210, 40 };
    }
    else if (p.looks)
    {
        F<int>(v, SF_EV_RENDERMODE) = p.ownMode;
        F<float>(v, SF_EV_RENDERAMT) = p.ownAmount;
        F<int>(v, FX) = p.ownFx;
        F<V3>(v, COLOR) = p.ownColor;
    }
    p.looks = on;
}

static void DcFullClip(DcPlayer& p, void* e)
{
    unsigned char* w = CustomActiveItem((unsigned char*)PrivateOf(e));
    if (!w || !Readable(w + WPN_CLIP, 4))
        return;
    int& clip = *(int*)(w + WPN_CLIP);
    if (p.gun != w || clip > p.clip)
        p.gun = w, p.clip = clip;
    else if (p.clip > 0)
        clip = p.clip;
}

static void DcSecond(int i, void* e, DcPlayer& p, float now) // once a second of an effect
{
    p.count++;
    if (p.kind == DC_FIRE)
    {
        DcHurt(e, p.unit * 0.05f);
        DcJolt(e, 1.0f);
        DcTint(e, 0.9f, 255, 90, 0, 55);
    }
    else if (p.kind == DC_SLAPS && p.count % 2)
    {
        DcHurt(e, p.unit * 0.02f);
        DcThrow(e, 320, 260);
        DcJolt(e, 6);
    }
    else if (p.kind == DC_DIZZY)
        DcTint(e, 1.3f, p.count % 3 ? 90 : 200, p.count % 2 ? 200 : 60, 200, 55);
    else if (p.kind == DC_SHAKY)
        DcShake(e, 3, 1.1f);
    else if (p.kind == DC_BOMB)
    {
        int left = 10 - p.count;
        DcSound(e, 2);
        if (left > 0)
            DcScreen(e, 3, 0.64f, 255, 90, 80, 0.7f, "You blow up in " + std::to_string(left));
    }
}

static void DcPlayerFrame(int i, void* e, float now)
{
    DcPlayer& p = g_dc[i];
    unsigned char* v = Vars(e);
    if (p.kind >= 0 && now >= p.tick)
        p.tick = now + 1.0f, DcSecond(i, e, p, now);
    if (p.kind == DC_BOMB && p.count >= 10)
    {
        DcBlowUp(i, e);
        return;
    }
    if (p.kind >= 0 && p.kind != DC_BOMB && now >= p.until)
        DcEnd(i, e, true);
    bool ghosts = p.kind == DC_GHOST || g_dcEvent == DE_GHOSTS;
    DcSetSpeed(p, v, p.kind == DC_FROZEN ? 0.0f : (p.kind == DC_SPEED ? 1.45f : p.kind == DC_SLOW ? 0.5f : 1.0f) * (g_dcEvent == DE_RUSH ? 1.4f : 1.0f));
    DcSetGravity(p, v, (p.kind == DC_MOON ? 0.4f : p.kind == DC_HEAVY ? 2.2f : 1.0f) * (g_dcEvent == DE_MOON ? 0.4f : 1.0f));
    if (ghosts || p.kind == DC_GLOW || p.looks)
        DcSetLooks(p, v, ghosts && p.kind != DC_GLOW, p.kind == DC_GLOW);
    if (p.kind == DC_AMMO || g_dcEvent == DE_AMMO)
        DcFullClip(p, e);
    else
        p.gun = nullptr;
    if (p.kind == DC_DIZZY) // (the view turns over from side to side: the aim stays where it was)
        ((float*)(v + EV_PUNCHANGLE))[2] = sinf((now - p.until) * 2.2f) * 32.0f;
    if (p.kind == DC_FROZEN)
    {
        V3& vel = F<V3>(v, EV_VELOCITY);
        vel.x = vel.y = 0;
        vel.z = (std::min)(vel.z, 0.0f);
    }
    if ((p.kind == DC_SHAKY || g_dcEvent == DE_QUAKE) && now >= p.shake)
        p.shake = now + 0.2f, DcJolt(e, p.kind == DC_SHAKY ? 2.6f : 1.2f);
}

static void DcEventSecond(float now)
{
    static int beat;
    beat++;
    DcEveryone([&](int i, void* e) {
        DcPlayer& p = g_dc[i];
        bool ground = (F<int>(Vars(e), EV_FLAGS) & 0x200 /* FL_ONGROUND */) != 0;
        if (g_dcEvent == DE_QUAKE)
        {
            DcShake(e, 5, 1.2f);
            if (ground && beat % 4 == 0)
                DcThrow(e, 160, 180);
        }
        else if (g_dcEvent == DE_TRAMPOLINE && ground && beat % 3 == 0)
            DcThrow(e, 90, 520);
    });
    if (g_dcEvent == DE_TRAMPOLINE || g_dcEvent == DE_MOON)
        g_dcNoFallUntil = now + 4.0f;
}

static void DcEndEvent(bool say)
{
    int kind = g_dcEvent;
    g_dcEvent = -1;
    g_dcMeteors.clear();
    if (g_dcLights)
        DcLights(false);
    if (say && kind >= 0)
        DcScreen(nullptr, 2, 0.2f, 190, 190, 190, 1.5f, std::string(DC_EVENTS[kind].name) + ": over");
}

static float DcNextEvent()
{
    return g_roomOpts.events < 0 ? 60.0f + Rnd() * 240.0f : (float)g_roomOpts.events;
}

static void DcStartEvent(float now, int which = -1)
{
    std::vector<int> can;
    for (int k = 0; k < DE_KINDS; k++)
        if (k != g_dcLastEvent && DcEventCan(k))
            can.push_back(k);
    if (can.empty() && g_dcLastEvent >= 0 && DcEventCan(g_dcLastEvent))
        can.push_back(g_dcLastEvent);
    DcEndEvent(false);
    float next = g_roomOpts.events ? DcNextEvent() : 0;
    g_dcEventNext = now + next;
    g_dcTold = false;
    if (can.empty() && which < 0)
        return;
    int kind = g_dcLastEvent = which >= 0 ? which : can[rand() % can.size()];
    const DcText& t = DC_EVENTS[kind];
    float lasts = t.most <= 0 ? 0 : g_roomOpts.eventLasts ? (float)g_roomOpts.eventLasts : DC_NEVER;
    if (kind == DE_PLACES)
        DcPlaces(nullptr);
    else if (kind == DE_GIFTS)
        DcEveryone([](int, void* e) { if (!CgIsZombie(e)) DcGift(e); });
    else if (kind == DE_NIGHT && !DcLights(true))
        lasts = 0;
    if (lasts > 0)
        g_dcEvent = kind, g_dcEventUntil = now + lasts, g_dcEventTick = now + 1.0f;
    DcScreen(nullptr, 2, 0.2f, 255, 170, 40, 4.5f, std::string("Event: ") + t.name + "\n" + t.what + (lasts > 0 && lasts < DC_NEVER ? DcSeconds(lasts) : ""));
    DcEveryone([](int, void* e) { if (IsHuman(e)) DcSound(e, 0); });
    Log("room event: \"%s\"%s, the next one in %.0f s", t.name, lasts <= 0 ? "" : lasts < DC_NEVER ? DcSeconds(lasts).c_str() : " (until the next one)", next);
}

static void DcFrame()
{
    static int level = -1;
    static float last = 0;
    if (!DcOn() && !g_dcRunning)
        return;
    float now = Now();
    if (level != g_nav.level || now < last - 1.0f)
    {
        level = g_nav.level;
        g_dcByHand = false;
        for (auto& p : g_dc)
            p = DcPlayer();
        g_dcEvent = g_dcLastEvent = -1;
        g_dcLights = nullptr; // (the new map set its own)
        g_dcMeteors.clear();
        g_dcEventNext = g_dcRollNext = 0;
        g_dcNoFallUntil = 0;
        g_dcTold = false;
        static int reports = 0;
        if (DcOn() && reports++ < 40)
            Log("dice: %s, every %d s, %d s each, %s, bots %s; events %d s apart (-1: at random), %d s each (0: until the next one)",
                g_roomOpts.dice == 0 ? "off" : g_roomOpts.dice == 1 ? "with !rtd" : "by themselves", g_roomOpts.diceEvery, g_roomOpts.diceLasts,
                g_roomOpts.diceLuck == 1 ? "only good" : g_roomOpts.diceLuck == 2 ? "only bad" : "good and bad", g_roomOpts.diceBots ? "too" : "don't",
                g_roomOpts.events, g_roomOpts.eventLasts);
    }
    last = now;
    g_dcRunning = DcOn();
    int people = 0;
    for (int i = 1; i < DC_PLAYERS; i++)
    {
        DcPlayer& p = g_dc[i];
        void* e = DcEdict(i);
        void* priv = e ? PrivateOf(e) : nullptr;
        int team = e ? TeamOf(e) : 0;
        bool alive = e && Alive(e) && (team == 1 || team == 2), zombie = alive && CgIsZombie(e);
        if (priv != p.priv) // somebody else
            p = DcPlayer(), p.priv = priv;
        if (!alive || (p.alive && zombie != p.zombie))
        {
            if (p.alive && e)
            {
                DcEnd(i, e, false);
                DcSetSpeed(p, Vars(e), 1);
                DcSetGravity(p, Vars(e), 1);
                if (p.looks)
                    DcSetLooks(p, Vars(e), false, false);
            }
            p.speed = p.gravity = 0;
        }
        if (alive && (!p.alive || zombie != p.zombie))
        {
            float most = F<float>(Vars(e), 0x1dc), has = F<float>(Vars(e), EV_HEALTH); // (max_health)
            p.unit = (std::max)(100.0f, (std::max)(has, most < 20000.0f ? most : 0.0f));
            p.botRoll = now + g_roomOpts.diceEvery * (0.3f + Rnd());
            if (!p.told && IsHuman(e) && g_roomOpts.dice == 1)
                DcChat(e, "[Dice] Write !rtd to roll the dice, once every " + std::to_string(g_roomOpts.diceEvery) + " seconds.");
            p.told = true;
        }
        p.alive = alive;
        p.zombie = zombie;
        if (alive && IsHuman(e))
            people++;
    }
    if (g_roomOpts.dice == 2 && people)
    {
        if (!g_dcRollNext)
            g_dcRollNext = now + (std::min)(20.0f, (float)g_roomOpts.diceEvery);
        if (now >= g_dcRollNext)
        {
            g_dcRollNext = now + g_roomOpts.diceEvery;
            DcEveryone([&](int i, void* e) { if (g_roomOpts.diceBots || IsHuman(e)) DcRoll(i, e, now, false); });
        }
    }
    else if (g_roomOpts.dice == 1 && g_roomOpts.diceBots)
        DcEveryone([&](int i, void* e) {
            if (!IsHuman(e) && now >= g_dc[i].botRoll)
                g_dc[i].botRoll = now + g_roomOpts.diceEvery * (1.0f + Rnd()), DcRoll(i, e, now, false);
        });
    if (g_roomOpts.events && people && !CsoMatchOver())
    {
        if (!g_dcEventNext)
            g_dcEventNext = now + (g_roomOpts.events < 0 ? 30.0f + Rnd() * 90.0f : (std::min)(60.0f, (float)g_roomOpts.events));
        if (!g_dcTold && now >= g_dcEventNext - 5.0f)
        {
            g_dcTold = true;
            DcScreen(nullptr, 2, 0.2f, 255, 220, 120, 3.0f, "Something is about to happen...");
        }
        if (now >= g_dcEventNext)
            DcStartEvent(now);
    }
    if (g_dcEvent >= 0)
    {
        if (now >= g_dcEventUntil)
            DcEndEvent(true);
        else if (g_dcEvent == DE_METEORS)
            DcMeteors(now);
        else if (now >= g_dcEventTick)
            g_dcEventTick = now + 1.0f, DcEventSecond(now);
    }
    static float healAt = 0;
    bool heal = now >= healAt || healAt > now + 2.0f;
    if (heal)
        healAt = now + 1.0f;
    DcEveryone([&](int i, void* e) {
        if (heal && (g_dc[i].kind == DC_REGEN || g_dcEvent == DE_REGEN))
            DcHeal(e, g_dc[i].unit * 0.05f, g_dc[i].unit);
        DcPlayerFrame(i, e, now);
    });
}

// the console, with sv_cheats 1: dice_give <what> [name|all] gives one of the dice's effects, event_start <what> starts an event
template <size_t N> static int DcFind(const DcText (&all)[N], const char* command)
{
    const char* a = g_CmdArgv(1);
    std::string want = GdmLower(a ? a : "");
    for (size_t i = 0; i < N && !want.empty(); i++)
        if (GdmLower(all[i].name).find(want) != std::string::npos || want == std::to_string(i))
            return (int)i;
    Con("%s, one of:\n", command);
    for (size_t i = 0; i < N; i++)
        Con("  %2d %s: %s\n", (int)i, all[i].name, all[i].what);
    return -1;
}

static void DcByHand() // (a room without dice nor events: who is alive isn't known until the next frame)
{
    if (DcOn() && g_dcRunning)
        return;
    g_dcByHand = true;
    SafeDcFrame();
    g_dcByHand = true; // (its first frame in a map forgets it)
    SafeDcFrame();
}

static void CmdDiceGive()
{
    void* me = DebugConsoleTarget(true);
    int kind = me ? DcFind(DC_DICE, "dice_give <what> [name|all]") : -1;
    if (kind < 0)
        return;
    DcByHand();
    const char* a = g_CmdArgv(2);
    std::string who = GdmLower(a ? a : "");
    int n = 0;
    DcEveryone([&](int i, void* e) {
        if (who.empty() ? e == me : who == "all" || GdmLower(String(F<int>(Vars(e), EV_NETNAME))).find(who) != std::string::npos)
            DcRoll(i, e, Now(), false, kind), n++;
    });
    Con("%s: %d players\n", DC_DICE[kind].name, n);
}

static void CmdEventStart()
{
    int kind = DebugConsoleTarget(true) ? DcFind(DC_EVENTS, "event_start <what>") : -1;
    if (kind < 0)
        return;
    DcByHand();
    DcStartEvent(Now(), kind);
}

static void SafeDcFrame()
{
    __try
    {
        DcFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("dice: exception 0x%08lX in a frame", GetExceptionCode());
    }
}
