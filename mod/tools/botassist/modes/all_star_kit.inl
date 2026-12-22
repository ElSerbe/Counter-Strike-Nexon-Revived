// All Star (mode 40): what the characters carry. Included by modes/all_star.inl.
//
// - The chicken's eggs. The game already has it lay a grenade where it stands (grenade kind 0xe, 0x11050670; "Lay a powerful grenade instead of an
//   egg"), but it looked like any frag grenade and did 125 damage among characters of 1000 to 4500 health. Now it's an egg (the game's models/egg.mdl)
//   and the blast is as strong as the other characters' skills. A new one comes every few seconds for as long as the chicken lives (gen_all_star.py).
// - Bots use the rest of what their character carries: the soldiers' grenades, the light zombie's two bombs, the Battle Rush soldier's C4.
static const char* const AS_EGG_MODEL = "models/egg.mdl";
static const int AS_HERO = 1, AS_HEROINE = 2, AS_BATTLE_RUSH = 6, AS_DMG_BLAST = 1 << 6;
static const float AS_EGG_SCALE = 4.0f, AS_EGG_DAMAGE = 1200.0f, AS_EGG_RADIUS = 220.0f, AS_EGG_LOST = 5.0f;
static const float AS_THROW_FIRST = 4.0f, AS_THROW_EVERY = 10.0f, AS_THROW_FROM = 300.0f, AS_THROW_TO = 900.0f, AS_THROW_DRAW = 0.9f, AS_THROW_HOLD = 0.3f;
static const float AS_THROW_AFTER = 0.8f, AS_THROW_LIFT = 60.0f, AS_C4_QUIET = 4.0f, AS_C4_PLANT = 4.5f;

struct AsEgg
{
    void *edict, *priv, *owner, *ownerPriv;
    float at; // when its fuse ends
    V3 where;
};
static std::vector<AsEgg> g_asEggs;
static std::string g_asEggMap; // the map its model was loaded for: naming one that wasn't stops the server

static int g_asC4Failed; // plants that came to nothing: after a few, not on this map

static void AsPrecache(PrecacheFn model)
{
    g_asEggMap.clear();
    g_asEggs.clear();
    g_asC4Failed = 0;
    if (GameMode() != MODE_ALLSTAR || !GameFileExists(AS_EGG_MODEL))
        return;
    model(AS_EGG_MODEL);
    g_asEggMap = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
}

// from the grenades' throw (grenade_fixes.inl): `grenade` is what the game just made
static void AsEggLaid(DWORD grenade, DWORD ownerPev)
{
    if (!grenade || GameMode() != MODE_ALLSTAR)
        return;
    unsigned char *v = *(unsigned char**)(grenade + 8), *o = (unsigned char*)ownerPev;
    void *edict = v ? *(void**)(v + EV_CONTAINING_ENTITY) : nullptr, *owner = o ? *(void**)(o + EV_CONTAINING_ENTITY) : nullptr;
    if (!edict || !owner)
        return;
    const char* map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    if (map && g_asEggMap == map)
    {
        (*(SfSetModelFn*)(MP_SET_MODEL + g_mpDelta))(edict, AS_EGG_MODEL);
        F<float>(v, SF_EV_SCALE) = AS_EGG_SCALE;
        F<int>(v, SF_EV_SEQUENCE) = 0; // it has only one; the grenade picked one of its tumbles
    }
    g_asEggs.push_back({ edict, PrivateOf(edict), owner, PrivateOf(owner), F<float>(v, SF_EV_DMGTIME), Origin(edict) });
    static int reports = 0;
    if (reports++ < 10)
        Log("All Star: an egg laid at %.0f %.0f %.0f, goes off in %.1f s", Origin(edict).x, Origin(edict).y, Origin(edict).z, F<float>(v, SF_EV_DMGTIME) - Now());
}

static void AsEggs(float now)
{
    for (size_t i = 0; i < g_asEggs.size();)
    {
        AsEgg& egg = g_asEggs[i];
        bool there = *(int*)egg.edict == 0 && PrivateOf(egg.edict) == egg.priv;
        if (there)
            egg.where = Origin(egg.edict);
        if (there && now < egg.at && egg.at - now < AS_EGG_LOST)
        {
            i++;
            continue;
        }
        AsEgg done = egg;
        g_asEggs.erase(g_asEggs.begin() + i);
        // gone before its time (a new round): no blast. The owner left: nobody to give the kills to
        if (now < done.at || now - done.at > 1.0f || *(int*)done.owner != 0 || PrivateOf(done.owner) != done.ownerPriv)
            continue;
        SfBlast(done.where + V3{ 0, 0, 8.0f }, done.owner, AS_EGG_DAMAGE, AS_EGG_RADIUS, AS_DMG_BLAST);
    }
}

// ---- the bots' grenades, zombie bombs and C4
struct AsKit
{
    int character = 0, stage = 0, c4Tries = 0; // stage: 0 nothing, 1 drawing, 2 holding, 3 thrown; 4 drawing the C4, 5 planting
    float at = 0, next = 0, quietSince = 0;
    const char* back = nullptr;
};
static std::map<void*, AsKit> g_asKits;

static const char* AsMainWeapon(int character)
{
    switch (character)
    {
    case AS_HERO: return "weapon_svdex";
    case AS_HEROINE: return "weapon_qbarrel";
    case AS_BATTLE_RUSH: return "weapon_xm8A";
    case AS_ZOMBIE3: return "weapon_knife";
    }
    return nullptr;
}

static void AsKitNew(void* e, float now, int character)
{
    AsKit& k = g_asKits[e];
    k = AsKit();
    k.character = character;
    k.back = AsMainWeapon(character);
    k.next = now + AS_THROW_FIRST + Rnd() * AS_THROW_EVERY;
    k.quietSince = now;
}

// true: its hands are busy with it, the weapon's trigger stays quiet. `still`: it has to stay where it is
static bool AsUseKit(void* e, ZgPlayer& z, float now, int character, bool seen, bool facing, float d, unsigned short& buttons, bool& still)
{
    AsKit& k = g_asKits[e];
    if (k.character != character || k.next - now > AS_THROW_FIRST + AS_THROW_EVERY * 2.0f)
        AsKitNew(e, now, character);
    if (!k.back)
        return false;
    if (seen)
        k.quietSince = now;
    switch (k.stage)
    {
    case 0:
        if (now < k.next)
            return false;
        if (seen && facing && d > AS_THROW_FROM && d < AS_THROW_TO)
        {
            k.next = now + AS_THROW_EVERY * (0.7f + Rnd() * 0.6f);
            std::string grenade = SlotClass(e, 4);
            if (grenade.empty())
                return false;
            FakeCommand(e, grenade.c_str());
            k.stage = 1;
            k.at = now + AS_THROW_DRAW;
            return true;
        }
        if (character == AS_BATTLE_RUSH && !seen && now - k.quietSince > AS_C4_QUIET && !k.c4Tries && g_asC4Failed < 3 && (F<int>(Vars(e), EV_FLAGS) & SF_FL_ONGROUND) &&
            SlotClass(e, 5) == "weapon_c4")
        {
            k.c4Tries++;
            FakeCommand(e, "weapon_c4");
            k.stage = 4;
            k.at = now + AS_THROW_DRAW;
            still = true;
            return true;
        }
        return false;
    case 1: // in its hand
        if (now >= k.at)
        {
            k.stage = 2;
            k.at = now + AS_THROW_HOLD;
        }
        return true;
    case 2: // pulls the pin, and lets go when the time is up
        buttons |= IN_ATTACK;
        if (d > AS_THROW_FROM)
            z.pitch -= min(d / AS_THROW_LIFT, 12.0f) * 0.4f; // over the ground between them (the aim pulls 0.4 of the way back each frame)
        if (now >= k.at)
        {
            k.stage = 3;
            k.at = now + AS_THROW_AFTER;
        }
        return true;
    case 3:
        if (now >= k.at)
        {
            FakeCommand(e, k.back);
            k.stage = 0;
        }
        return true;
    }
    // 4 and 5, the C4
    bool planted = SlotClass(e, 5) != "weapon_c4";
    if (!planted && !seen && k.stage == 4 && now >= k.at)
    {
        k.stage = 5;
        k.at = now + AS_C4_PLANT;
    }
    if (!planted && !seen && now < k.at)
    {
        still = true;
        if (k.stage == 5)
            buttons |= IN_ATTACK;
        return true;
    }
    if (planted)
        g_asC4Failed = 0;
    else if (!seen)
        g_asC4Failed++;
    static int reports = 0;
    if (reports++ < 20)
        Log("All Star: '%s' %s", z.name.c_str(), planted ? "planted its C4" : seen ? "left the C4: an enemy" : "couldn't plant its C4 here");
    FakeCommand(e, k.back);
    k.stage = 0;
    k.next = now + 2.0f;
    return false;
}
