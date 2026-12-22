// botassist: Attack on Titan (Zombie Scenario, mode 15, on map at_attack). Included by botassist.cpp at this point (one
// translation unit: it uses the shared helpers defined before it). Only runs on that map: AotActive().
//
// The mode (https://cso.fandom.com/wiki/Attack_On_Titan, Taiwan/China/Japan 2014): a Zombie Scenario map where zombies
// come for the first minutes, then titans (littlegiant, 8500-16000 health) and an Armored Titan (armorgiant, models/
// monster/giant.mdl, 500000 health). Titans only fall to a blade in the nape, reached with the 3D Maneuver Gear (right
// mouse button: a grappling hook that burns gas). The map, its tables and the titans' models are the lost content
// (lost_content.inl: Data/lostcso.nar); the game's scenario rules still run the waves and the titans (maps/ZBS_*_at_attack).
// What the client did for the gear and the giant knife is gone from this client, so botassist does it on the server:
//   - Damage (AotDamage, from weapon_balance.inl's TakeDamage hook on the scenario's monsters). A cut in the nape: a
//     melee weapon in hand, the attacker's eye within AOT_NAPE_RANGE of the nape (behind the head, near the top of the
//     body) and not in front of it. It kills a titan (2014's videos: "Normal Titan can be easily killed by being slashed
//     in its nape") and takes AOT_ARMOR_CUT of the Armored Titan's health. Anything else does AOT_LITTLE_GUN of its
//     damage to a titan ("normal weaponries will do chip damage") and nothing to the Armored Titan (the user, who
//     played it: the boss can't be hurt with weapons, the normal titans can).
//   - The gear (AotFrame, every server frame): a living human holding a melee weapon who holds the right mouse button
//     shoots the hook where the view points (up to AOT_HOOK_RANGE); while it is held the hook pulls at AOT_PULL units/s
//     (the velocity is set each frame, as Opposing Force's grapple did), burning AOT_GAS_USE gas a second (2014's video:
//     95, 88, 81, 74 a second apart). A hook in a titan follows it. Let go, out of gas or the titan dead: released. Gas
//     comes back by itself, faster on the ground. Two ropes (TE_BEAMPOINTS), one from each hand, meet at the hook, as the
//     videos show; the hook's shot and the gas sound (giant_sounds/wire_shoot.wav, gas.wav: the lost content's, precached
//     with the Snap Blade). The gauge is a centre text for each human player.
//   - Bots (AotDriveBot, from the bot hook after the scenario's driving): with a titan around and no zombie close, a bot
//     takes its knife, hooks to a point behind the titan's nape, and slashes when it gets there. Low on gas it backs off
//     on foot until the gauge is up again. Zombies are left to the scenario's driving (it shoots them).
//   - The titans' looks (AotPatchAppearances, when mp.dll loads): the scenario's monsters take their model, hull and death
//     sound from a fixed table of mp.dll (0x11d170e8, 139 entries of 0x3c bytes: name, model, hull min/max, 3 floats, a
//     float, death sound, 2 ints, the last 1 for big ones; CZombiBaseData vfunc 0x24 finds a name, 0x28 gives the model).
//     "littlegiant" and "armorgiant" are no longer in it: the first test crashed while precaching (vfunc 0x24 returns -1,
//     the model of entry -1 is junk, hw.dll+0x740f1b). Entries 97 and 98 repeat 21 and 22 (stamper_zombi_host/origin:
//     the search stops at the first), so nothing reaches them: they become littlegiant and armorgiant, with the hull of
//     the big bosses (zbs_bossL_big02, entry 18) and the titans' models and death sounds from the lost content.
//   - The Snap Blade (AotKnife): a custom weapon (custom_weapons.inl, mods/attack_on_titan/mod.json) given to every
//     human each life and put in hand: the lost content's v_/p_giantknife.mdl, slashes played by botassist (left
//     button), no stab.
//   - The rounds and waves (gen_lost_content.py's fixed tables, built into Data/lostcso.nar by the launcher): "roundTime 0"
//     made a one-minute round, the only one (two tests ended 114 s after spawning, before any titan); the waves' rows
//     had a gap at 80-90 s. Now a 20-minute round with no gap; the Armored Titan's death ends it.
// The nape: the titans' models have it, hit group 9 of their hitboxes (littlegiant's hitbox 9, giant's 4: on the bone
// "Bip01 Neck", its back; every other hitbox is group 0). A blade's cut counts at the nape when its trace hits group 9 (the
// engine traces a monster's hitboxes for a line); a trace that brings no hit group counts when it struck within
// AOT_NAPE_HIT of the nape's middle, not in front of it. The nape's middle is the neck bone (engine GetBonePosition, slot
// 82: the server's bones at the titan's frame) AOT_NAPE_UP higher (the hitbox's middle in idle, walk and attacks: 20-25
// units above the bone). The neck moves a lot (in front of the body's middle, down to 20 units high in an attack): the box's
// top and middle, used before, were far from it (fifth test: bots slashed the air over the titans' heads). Without the
// bone (another model), the box's top as before.
// Untested in game: the numbers are guesses (the wiki says "a few hits" for a titan).
static const float AOT_NAPE_RANGE = 140.0f, AOT_ARMOR_CUT = 0.01f, AOT_LITTLE_GUN = 0.15f;
static const float AOT_NAPE_DOWN = 0.14f, AOT_NAPE_BACK = 0.35f, AOT_NAPE_UP = 22.0f, AOT_NAPE_HIT = 48.0f;
static const int AOT_ENG_GETBONEPOSITION = 82, AOT_NECK_BONE = 5, AOT_NAPE_GROUP = 9;
static bool AotHudShown(void* e); // modes/attack_on_titan_hud.inl
static void AotHudInstall();
static const float AOT_HOOK_RANGE = 2200.0f, AOT_PULL = 900.0f, AOT_HANG = 56.0f, AOT_GAS_USE = 7.0f, AOT_GAS_AIR = 10.0f,
                   AOT_GAS_GROUND = 30.0f, AOT_GAS_MIN = 8.0f;
static const float AOT_BOT_RANGE = 2600.0f, AOT_BOT_ZOMBIE_NEAR = 450.0f, AOT_BOT_GAS_BACK = 18.0f,
                   AOT_BOT_GAS_GO = 65.0f;
static const int AOT_EV_BUTTON = 0x1a4, AOT_IN_ATTACK2 = 0x800, AOT_EV_MODEL = 0xc8, AOT_KNIFE_SLOT = 0xfb8 + 16 * 3;

static const DWORD MP_ZOMBIE_LOOKS = 0x11d170e8;
static const int AOT_LOOK_SIZE = 0x3c, AOT_LOOK_BIG = 18, AOT_LOOK_LITTLE = 97, AOT_LOOK_ARMOR = 98;

static void AotPatchAppearances(DWORD delta)
{
    unsigned char* table = (unsigned char*)(MP_ZOMBIE_LOOKS + delta);
    unsigned char* little = table + AOT_LOOK_LITTLE * AOT_LOOK_SIZE;
    unsigned char* armor = table + AOT_LOOK_ARMOR * AOT_LOOK_SIZE;
    unsigned char* big = table + AOT_LOOK_BIG * AOT_LOOK_SIZE;
    auto name = [](unsigned char* e) -> const char* {
        const char* n = Readable(e, 4) ? *(const char**)e : nullptr;
        return n && Readable(n, 4) ? n : "";
    };
    if (!strcmp(name(little), "littlegiant") && !strcmp(name(armor), "armorgiant"))
        return; // done already (mp.dll loaded again)
    if (strcmp(name(little), "stamper_zombi_host") || strcmp(name(armor), "stamper_zombi_origin") ||
        strcmp(name(big), "zbs_bossL_big02") || strcmp(name(table + 21 * AOT_LOOK_SIZE), "stamper_zombi_host"))
    {
        Log("Attack on Titan: mp.dll's monster table isn't the expected one: titans not added (at_attack would crash)");
        return;
    }
    static const char* kLittle = "littlegiant";
    static const char* kArmor = "armorgiant";
    static const char* kLittleModel = "models/monster/littlegiant.mdl";
    static const char* kArmorModel = "models/monster/giant.mdl";
    static const char* kLittleDie = "zombi/littlegiant/die.wav";
    static const char* kArmorDie = "zombi/giant/die.wav";
    DWORD old;
    if (!VirtualProtect(little, AOT_LOOK_SIZE * 2, PAGE_READWRITE, &old))
        return;
    memcpy(little, big, AOT_LOOK_SIZE);
    memcpy(armor, big, AOT_LOOK_SIZE);
    ((const char**)little)[0] = kLittle;
    ((const char**)little)[1] = kLittleModel;
    ((const char**)little)[12] = kLittleDie;
    ((const char**)armor)[0] = kArmor;
    ((const char**)armor)[1] = kArmorModel;
    ((const char**)armor)[12] = kArmorDie;
    // the hull from the models' own boxes (their idle and walk animations): the feet at the hull's bottom. The big boss's
    // hull (-32..160) left the little titan, whose feet are at height 0 of its model, 32 units in the air (third test).
    float* lh = (float*)(little + 8);
    float* ah = (float*)(armor + 8);
    // (littlegiant's top lowered to 235: its head is at 210-235 in idle and walk, the neck under it; the bots stand on top)
    const float littleHull[6] = { -64, -64, -1, 64, 64, 235 }, armorHull[6] = { -80, -80, -49, 80, 80, 420 };
    memcpy(lh, littleHull, sizeof(littleHull));
    memcpy(ah, armorHull, sizeof(armorHull));
    lh[8] = 240.0f; // (the big boss's 160: a height near the top, as the zombies' 30)
    ah[8] = 400.0f;
    VirtualProtect(little, AOT_LOOK_SIZE * 2, old, &old);
    Log("Attack on Titan: littlegiant and armorgiant added to mp.dll's monster table (entries %d and %d)", AOT_LOOK_LITTLE,
        AOT_LOOK_ARMOR);
}

// The titans' animations. Today's scenario monsters look their animations up by name (0x113cc530 caches zbs_idle1,
// zbs_walk, zbs_run, zbs_attack1_run, death1..., through 0x113d6170 -> 0x113d8490, cdecl (studiohdr, name), -1 when the
// model has none); the titans' models are older and name them idle, walk, attack1-3, die (the Armored Titan's skills,
// zbs_sk_at_attack, already use its own names). Not found, they stood in their first pose, and stayed up when they died
// (third test). The lookup is hooked: for a model whose name has "littlegiant" or "monster/giant" and a name it hasn't,
// the titan's own name is tried.
static const DWORD MP_LOOKUP_SEQUENCE = 0x113d8490;
typedef int(__cdecl* LookupSeqFn)(void* studio, const char* label);
static LookupSeqFn g_lookupSeq;

static const char* AotTitanSequence(const char* label, bool armored)
{
    if (!label)
        return nullptr;
    if (!_stricmp(label, "zbs_idle1") || !_stricmp(label, "zbs_idle") || !_stricmp(label, "turnL") || !_stricmp(label, "turnR"))
        return "idle";
    if (!_strnicmp(label, "zbs_walk", 8) || !_strnicmp(label, "zbs_run", 7) || !_stricmp(label, "zbs_attack_walk") ||
        !_strnicmp(label, "zbs_skill1_", 11) || !_stricmp(label, "zbs_climb") || !_stricmp(label, "zbs_skill_dash"))
        return "walk";
    if (!_strnicmp(label, "zbs_attack1", 11))
        return "attack1";
    if (!_strnicmp(label, "zbs_attack2", 11))
        return "attack2";
    if (!_strnicmp(label, "zbs_attack3", 11))
        return armored ? "attack_combo" : "attack3";
    if (!_strnicmp(label, "death", 5) || !_stricmp(label, "gutshot"))
        return "die";
    return nullptr;
}

static int __cdecl HookedLookupSequence(void* studio, const char* label)
{
    int seq = CeSequence(studio, label, g_lookupSeq(studio, label)); // (the mods' enemies)
    if (seq != -1 || !studio || !Readable((char*)studio + 8, 64))
        return seq;
    const char* model = (const char*)studio + 8; // studiohdr_t name
    bool little = strstr(model, "littlegiant") != nullptr, armored = !little && strstr(model, "monster/giant") != nullptr;
    if (!little && !armored)
        return seq;
    const char* own = AotTitanSequence(label, armored);
    if (!own)
        return seq;
    seq = g_lookupSeq(studio, own);
    static int reports = 0;
    if (reports++ < 30)
        Log("Attack on Titan: %s has no '%s': its '%s' (%d) instead", little ? "a titan" : "the Armored Titan", label, own, seq);
    return seq;
}

static void AotHookTitans(); // modes/attack_on_titan_titans.inl
static void AotHookAnimations()
{
    AotHookTitans();
    if (g_lookupSeq)
        return;
    const unsigned char pre[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x40 }; // push ebp; mov ebp, esp; sub esp, 0x40
    g_lookupSeq = (LookupSeqFn)DetourChecked(MP_LOOKUP_SEQUENCE, pre, sizeof(pre), (void*)HookedLookupSequence,
                                             "Attack on Titan animations");
    Log("Attack on Titan: the titans' animations %s", g_lookupSeq ? "found by their own names" : "left as they are");
}

struct AotHook
{
    bool on = false, botHold = false;
    void* anchorEnt = nullptr; // a titan the hook is in (it follows it), else the world
    V3 anchor = { 0, 0, 0 };   // world point, or offset from anchorEnt's origin
    float gas = 100.0f, lastFrame = 0, ropeAt = 0, hudAt = 0;
    bool wasHeld = false, wasOn = false;
    float gasSoundAt = 0;
    bool given = false; // the Snap Blade, this life
    float buyAt = 0;
    bool wasAlive = false;
};
static AotHook g_aot[65];

static bool AotActive()
{
    if (GameMode() != 15 || !g_pGlobals || !*g_pGlobals)
        return false;
    const char* map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    return map && !_stricmp(map, "at_attack");
}

// 0 not a titan, 1 a titan, 2 the Armored Titan
static int AotTitanKind(unsigned char* pev)
{
    if (!pev || !Readable(pev + AOT_EV_MODEL, 4) || !(*(int*)(pev + EV_FLAGS) & FL_MONSTER))
        return 0;
    const char* model = String(*(int*)(pev + AOT_EV_MODEL));
    if (!model)
        return 0;
    if (strstr(model, "littlegiant"))
        return 1;
    return strstr(model, "monster/giant") ? 2 : 0;
}

typedef void (*GetBonePositionFn)(void* edict, int bone, float* origin, float* angles);

// the titan's neck bone, where the server has it now; false when it can't be had or is out of the titan's box
static bool AotNeck(unsigned char* pev, V3& out)
{
    void* edict = Readable(pev + EV_CONTAINING_ENTITY, 4) ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    auto bone = (GetBonePositionFn)((void**)(MP_ENGFUNCS + g_mpDelta))[AOT_ENG_GETBONEPOSITION];
    if (!edict || !bone)
        return false;
    float o[3] = { 0, 0, 0 };
    __try
    {
        bone(edict, AOT_NECK_BONE, o, nullptr);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
    V3 lo = Vec((float*)(pev + EV_ABSMIN)), hi = Vec((float*)(pev + EV_ABSMAX));
    out = { o[0], o[1], o[2] };
    return out.x > lo.x - 150 && out.x < hi.x + 150 && out.y > lo.y - 150 && out.y < hi.y + 150 && out.z > lo.z - 50 &&
           out.z < hi.z + 100;
}

static V3 AotNape(unsigned char* pev, V3* forwardOut = nullptr)
{
    V3 lo = Vec((float*)(pev + EV_ABSMIN)), hi = Vec((float*)(pev + EV_ABSMAX));
    float yaw = ((float*)(pev + EV_ANGLES))[1];
    V3 fw = { cosf(yaw / RAD), sinf(yaw / RAD), 0 };
    if (forwardOut)
        *forwardOut = fw;
    V3 neck;
    if (AotNeck(pev, neck))
        return V3{ neck.x, neck.y, neck.z + AOT_NAPE_UP };
    float radius = (std::max)(hi.x - lo.x, hi.y - lo.y) * 0.5f;
    V3 mid = (lo + hi) * 0.5f;
    return V3{ mid.x - fw.x * radius * AOT_NAPE_BACK, mid.y - fw.y * radius * AOT_NAPE_BACK, hi.z - (hi.z - lo.z) * AOT_NAPE_DOWN };
}

static bool AotHoldsMelee(unsigned char* player)
{
    if (!player || !Readable(player + AOT_KNIFE_SLOT + 8, 4))
        return false;
    unsigned char* held = ItemHandle(player + PLAYER_ACTIVE_ITEM);
    return held && held == ItemHandle(player + AOT_KNIFE_SLOT);
}

// The Snap Blade is every human's weapon on at_attack, the one they spawn with: a custom weapon (custom_weapons.inl)
// from the mod shipped in Bin/botassist_mods/attack_on_titan/mod.json, with the lost content's models and sounds. It
// rides on the standard knife without taking anything over (knife row 23, which looked free, is Beast mode's Yeti
// claws: the user, 2026-11-29); botassist plays its slashes, animations and sounds on the server, and it has no stab
// (the wiki: no secondary attack in Attack on Titan, the right mouse button is the gear's).
static const char kAotBlade[] = "snapblade";

static void AotKnife(void* e, AotHook& h, float now)
{
    if (h.given || now < h.buyAt)
        return;
    h.given = true;
    if (CwGive(e, kAotBlade, true))
        return;
    static int reports = 0;
    if (reports++ < 3)
        Log("Attack on Titan: the Snap Blade isn't ready on this map (its mod.json, or the lost content's files, are "
            "missing): the knife stays the knife");
}

// is that eye at the nape: close, and behind or above the head rather than in front of the face
static bool AotAtNape(unsigned char* titanPev, V3 eye)
{
    V3 fw;
    V3 nape = AotNape(titanPev, &fw);
    V3 to = eye - nape;
    if (Len(to) > AOT_NAPE_RANGE)
        return false;
    return to.x * fw.x + to.y * fw.y < 25.0f || to.z > 30.0f;
}

static float AotDamage(void* self, void* inflictor, void* attacker, float damage)
{
    if (damage <= 0 || !AotActive() || !attacker || !Readable(attacker, EV_CONTAINING_ENTITY + 4))
        return damage;
    unsigned char* victim = (unsigned char*)self;
    unsigned char* vpev = Readable(victim + 8, 4) ? *(unsigned char**)(victim + 8) : nullptr;
    int kind = AotTitanKind(vpev);
    if (!kind)
        return damage;
    void* aed = *(void**)((unsigned char*)attacker + EV_CONTAINING_ENTITY);
    unsigned char* ap = aed ? (unsigned char*)PrivateOf(aed) : nullptr;
    if (!ap || !(F<int>(Vars(aed), EV_FLAGS) & FL_CLIENT) || !Readable(ap, 0x2170))
        return damage; // a titan's roar hurting another titan, a map hazard...: the game's
    bool grenade = false;
    if (inflictor && inflictor != attacker && Readable(inflictor, 4))
    {
        const char* icls = String(*(int*)inflictor);
        grenade = icls && strstr(icls, "grenade");
    }
    bool nape = false;
    if (!grenade && AotHoldsMelee(ap))
    {
        if (g_cwHitgroup == AOT_NAPE_GROUP)
            nape = true;
        else if (g_cwHitgroup >= 0)
        {
            // the Snap Blade's trace brought another group (or none): where it struck
            V3 fw;
            V3 to = g_cwHitPos - AotNape(vpev, &fw);
            nape = g_cwHitgroup == 0 && Len(to) < AOT_NAPE_HIT && to.x * fw.x + to.y * fw.y < 20.0f;
        }
        else
            nape = AotAtNape(vpev, Eye(aed)); // another knife: its own hit, no trace here
    }
    if (nape)
    {
        float maxHealth = (std::max)(1.0f, *(float*)(vpev + 0x1dc /* max_health */));
        float hit = kind == 1 ? (std::max)(maxHealth, *(float*)(vpev + EV_HEALTH)) + 1.0f : maxHealth * AOT_ARMOR_CUT;
        static int reports = 0;
        if (reports++ < 40)
            Log("Attack on Titan: '%s' cuts a %s's nape: %.0f damage (health %.0f; hit group %d)",
                String(F<int>(Vars(aed), EV_NETNAME)), kind == 2 ? "Armored Titan" : "titan", hit, *(float*)(vpev + EV_HEALTH),
                g_cwHitgroup);
        return hit;
    }
    return kind == 1 ? damage * AOT_LITTLE_GUN : 0.0f;
}

// No fall damage for humans on at_attack (weapon_balance.inl's TakeDamage hook on players; CBasePlayer's PostThink deals
// it with DMG_FALL): the gear flies everyone high and fast, and letting go over a titan killed you as a suicide when
// you landed on it (the user, 2026-11-30).
static bool AotNoFall(void* self, int bits)
{
    if (!(bits & 0x20 /* DMG_FALL */) || !AotActive())
        return false;
    unsigned char* p = (unsigned char*)self;
    unsigned char* pev = Readable(p, 0x2170) ? *(unsigned char**)(p + 8) : nullptr;
    if (!pev || !Readable(pev, 0x240) || !(F<int>(pev, EV_FLAGS) & FL_CLIENT) || p[0x2166])
        return false;
    static int reports = 0;
    if (reports++ < 10)
        Log("Attack on Titan: '%s' lands without fall damage (the gear's mode)", String(F<int>(pev, EV_NETNAME)));
    return true;
}

static bool SafeAotNoFall(void* self, int bits)
{
    __try
    {
        return AotNoFall(self, bits);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static float SafeAotDamage(void* self, void* inflictor, void* attacker, float damage)
{
    __try
    {
        return AotDamage(self, inflictor, attacker, damage);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return damage;
    }
}

static V3 AotAnchorPoint(AotHook& h)
{
    if (h.anchorEnt)
        return Origin(h.anchorEnt) + h.anchor;
    return h.anchor;
}

static void AotSound(void* e, const char* sample, int channel)
{
    const char* snd = CwModeSound(kAotBlade, sample);
    if (!snd)
        return;
    __try
    {
        ((EmitSoundFn)(MP_EMIT_SOUND + g_mpDelta))(e, channel, snd, 1.0f, 0.8f, 0, 100);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void AotRelease(AotHook& h)
{
    h.on = false;
    h.botHold = false;
    h.anchorEnt = nullptr;
}

// the hook shot from an eye along a view: true when it caught something
static bool AotShoot(void* player, AotHook& h, V3 eye, float yaw, float pitch)
{
    V3 dir = { cosf(yaw / RAD) * cosf(pitch / RAD), sinf(yaw / RAD) * cosf(pitch / RAD), -sinf(pitch / RAD) };
    TraceResult tr;
    Trace(eye, eye + dir * AOT_HOOK_RANGE, player, 0, tr);
    if (tr.flFraction >= 1.0f || tr.fStartSolid)
        return false;
    V3 end = Vec(tr.vecEndPos);
    h.anchorEnt = nullptr;
    h.anchor = end;
    if (tr.pHit && AotTitanKind(Vars(tr.pHit)) && Alive(tr.pHit))
    {
        h.anchorEnt = tr.pHit;
        h.anchor = end - Origin(tr.pHit);
    }
    h.on = true;
    return true;
}

// one player's gear this frame (players and bots alike)
static void AotGear(void* e, int idx, float now)
{
    AotHook& h = g_aot[idx];
    float dt = h.lastFrame > 0 && now > h.lastFrame ? (std::min)(now - h.lastFrame, 0.1f) : 0.0f;
    h.lastFrame = now;
    unsigned char* v = Vars(e);
    unsigned char* p = (unsigned char*)PrivateOf(e);
    bool alive = Alive(e) && p && Readable(p, 0x2170) && !p[0x2166];
    bool fake = (F<int>(v, EV_FLAGS) & FL_FAKECLIENT) != 0;
    bool held = alive && (fake ? h.botHold : (F<int>(v, AOT_EV_BUTTON) & AOT_IN_ATTACK2) && AotHoldsMelee(p));
    if (!alive)
    {
        AotRelease(h);
        h.gas = 100.0f;
        h.wasHeld = false;
        h.given = false; // the next life gets the Snap Blade again
        h.wasAlive = false;
        return;
    }
    if (held && !h.on && !h.wasHeld && !fake && h.gas >= AOT_GAS_MIN)
    {
        float* va = (float*)(v + EV_VANGLE);
        AotShoot(e, h, Eye(e), va[1], va[0]);
    }
    h.wasHeld = held;
    if (!h.wasAlive)
    {
        h.wasAlive = true;
        h.buyAt = now + 1.0f; // the knife a second after spawning
    }
    AotKnife(e, h, now);
    if (h.on && (!held || h.gas <= 0 || (h.anchorEnt && !Alive(h.anchorEnt))))
        AotRelease(h);
    if (h.on && !h.wasOn)
    {
        AotSound(e, "giant_sounds/wire_shoot.wav", 3 /* CHAN_ITEM */);
        h.gasSoundAt = now + 0.15f;
    }
    h.wasOn = h.on;
    bool ground = (F<int>(v, EV_FLAGS) & 0x200 /* FL_ONGROUND */) != 0;
    if (h.on)
    {
        V3 me = Origin(e), at = AotAnchorPoint(h);
        V3 to = at - me;
        float d = Len(to);
        if (d > AOT_HOOK_RANGE + 400.0f)
            AotRelease(h);
        else
        {
            V3* vel = (V3*)(v + EV_VELOCITY);
            if (d > AOT_HANG)
                *vel = to * (AOT_PULL / d);
            else
                *vel = to * 4.0f; // hanging at the hook: held there
            F<int>(v, EV_FLAGS) &= ~0x200; // off the floor, so the engine doesn't stop the pull with friction
            h.gas = (std::max)(0.0f, h.gas - AOT_GAS_USE * dt);
            if (d > AOT_HANG && now >= h.gasSoundAt)
            {
                h.gasSoundAt = now + 1.5f;
                AotSound(e, "giant_sounds/gas.wav", 4 /* CHAN_BODY */);
            }
            if (now >= h.ropeAt)
            {
                // a rope from each hand (the gear's two hooks), meeting at the hook
                h.ropeAt = now + 0.1f;
                float yaw = ((float*)(v + EV_VANGLE))[1] / RAD;
                V3 right = { sinf(yaw), -cosf(yaw), 0 };
                Beam(me + right * 14.0f + V3{ 0, 0, 6 }, at, 200, 200, 210, 2);
                Beam(me - right * 14.0f + V3{ 0, 0, 6 }, at, 200, 200, 210, 2);
            }
        }
    }
    else
        h.gas = (std::min)(100.0f, h.gas + (ground ? AOT_GAS_GROUND : AOT_GAS_AIR) * dt);
    if (!fake && (h.on || h.gas < 99.5f) && now >= h.hudAt && !AotHudShown(e))
    {
        h.hudAt = now + 0.25f;
        char bar[64];
        int n = (int)(h.gas / 10.0f + 0.5f);
        snprintf(bar, sizeof(bar), "GAS [%.*s%.*s] %d%%", n, "||||||||||", 10 - n, "..........", (int)h.gas);
        ShPrintAs(e, 4 /* HUD_PRINTCENTER */, bar);
    }
}

static void AotFrame()
{
    static bool was = false;
    bool active = AotActive();
    if (active != was)
    {
        was = active;
        for (auto& h : g_aot)
            h = AotHook();
        if (active)
            Log("Attack on Titan: at_attack in Zombie Scenario: titans only take a blade in the nape, the 3D Maneuver Gear is on "
                "(right mouse button with a melee weapon)");
    }
    if (!active)
        return;
    AotHudInstall();
    float now = Now();
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int maxClients = g_pGlobals && *g_pGlobals ? *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS) : 32;
    for (int i = 1; i <= maxClients && i < 65; i++)
    {
        void* e = entOf ? entOf(i) : nullptr;
        if (!e || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
        {
            g_aot[i] = AotHook();
            continue;
        }
        AotGear(e, i, now);
    }
}

static void SafeAotFrame()
{
    __try
    {
        AotFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("Attack on Titan: exception 0x%08lX in the frame (ignored)", GetExceptionCode());
    }
}

// a bot's titan job: true when it drives the bot this frame (aim: pitch, yaw)
static bool AotDriveBot(void* bot, BotState& st, float* aim, float& fwd, float& side, unsigned short& buttons)
{
    if (!AotActive())
        return false;
    int idx = g_IndexOfEdict ? g_IndexOfEdict(bot) : 0;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (idx < 1 || idx > 64 || !p || !Readable(p, 0x2170) || p[0x2166] || !Alive(bot))
        return false;
    AotHook& h = g_aot[idx];
    V3 me = Origin(bot), eye = Eye(bot);
    void* titan = nullptr;
    float best = AOT_BOT_RANGE;
    bool zombieClose = false;
    ForEntitiesNear(me, AOT_BOT_RANGE, [&](void* e) {
        unsigned char* v = Vars(e);
        if (!(F<int>(v, EV_FLAGS) & FL_MONSTER) || !Alive(e))
            return;
        float d = Len(Origin(e) - me);
        if (!AotTitanKind(v))
        {
            if (d < AOT_BOT_ZOMBIE_NEAR)
                zombieClose = true;
            return;
        }
        if (d < best)
        {
            best = d;
            titan = e;
        }
    });
    if (!titan || zombieClose)
    {
        if (h.botHold)
            AotRelease(h);
        return false;
    }
    float now = Now();
    static std::map<void*, float> knifeAt;
    if (!AotHoldsMelee(p) && now >= knifeAt[bot])
    {
        // "slot3" left them with their guns (third test); the weapon's name works, as Bazooka Battle's weapon_bazooka
        knifeAt[bot] = now + 0.5f;
        FakeCommand(bot, "weapon_knife");
        static int reports = 0;
        if (reports++ < 20)
            Log("Attack on Titan: '%s' takes the Snap Blade out for a titan", String(F<int>(Vars(bot), EV_NETNAME)));
    }
    V3 fw;
    unsigned char* tv = Vars(titan);
    V3 nape = AotNape(tv, &fw);
    // the perch: just over the nape (the neck bone's, it follows the titan's moves), standing on the titan's box. A point
    // behind the neck is inside the box (the hull covers the whole body), so the bots flew face first into the titan and
    // stuck there (third test).
    float top = ((float*)(tv + EV_ABSMAX))[2];
    V3 perch = { nape.x - fw.x * 15.0f, nape.y - fw.y * 15.0f, (std::max)(top + 40.0f, nape.z + 50.0f) };
    if (AotHoldsMelee(p) && AotAtNape(tv, eye))
    {
        // there: keep hanging behind the neck and slash it
        h.botHold = true;
        if (!h.on || h.anchorEnt != titan)
        {
            h.on = true;
            h.anchorEnt = titan;
        }
        h.anchor = perch - Origin(titan);
        aim[1] = YawOf(nape - eye);
        aim[0] = PitchOf(nape - eye);
        buttons |= IN_ATTACK;
        fwd = side = 0;
        return true;
    }
    if (h.gas < AOT_BOT_GAS_BACK || (!h.on && h.gas < AOT_BOT_GAS_GO))
    {
        // out of gas: away from the titan on foot until the gauge is up again
        AotRelease(h);
        V3 away = me - Origin(titan);
        aim[1] = YawOf(away);
        aim[0] = 0;
        fwd = 250.0f;
        side = 0;
        if (Len2D(away) > 900.0f)
            fwd = 0;
        return true;
    }
    // on the way: the hook in the titan, aimed at the perch behind its neck
    h.botHold = true;
    h.on = true;
    h.anchorEnt = titan;
    h.anchor = perch - Origin(titan);
    aim[1] = YawOf(nape - eye);
    aim[0] = PitchOf(nape - eye);
    fwd = side = 0;
    return true;
}

#include "attack_on_titan_titans.inl" // the titans played again: chasing, turning, attacks, the Armored Titan's skills
#include "attack_on_titan_hud.inl"    // the gear's gas gauge on this PC's HUD
