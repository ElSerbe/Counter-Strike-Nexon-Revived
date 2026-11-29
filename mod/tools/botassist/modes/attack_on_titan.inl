// botassist: Attack on Titan (Zombie Scenario, mode 15, on map at_attack). Included by botassist.cpp at this point (one
// translation unit: it uses the shared helpers defined before it). Only runs on that map: AotActive().
//
// The mode (https://cso.fandom.com/wiki/Attack_On_Titan, Taiwan/China/Japan 2014): a Zombie Scenario map where zombies
// come for the first minutes, then titans (littlegiant, 8500-16000 health) and an Armored Titan (armorgiant, models/
// monster/giant.mdl, 500000 health). Titans only fall to a blade in the nape, reached with the 3D Maneuver Gear (right
// mouse button: a grappling hook that burns gas). The map, its tables and the titans' models are the lost content
// (lost_content.inl: Data/lostcso.nar); the game's scenario rules still run the waves and the titans (maps/ZBS_*_at_attack).
// What the client did for the gear and the giant knife is gone from this client, so botassist does it on the server:
//   - Damage (AotDamage, from weapon_balance.inl's TakeDamage hook on the scenario's monsters): a titan takes a human's hit
//     only from a melee weapon in hand, with the attacker's eye within AOT_NAPE_RANGE of the nape (behind the head, near
//     the top of the body) and not in front of it: then AOT_NAPE_MULT times (at least AOT_NAPE_MIN). Anything else does
//     nothing to a titan; the Armored Titan takes AOT_ARMOR_GUN of other hits (the wiki: guns do a little to it).
//   - The gear (AotFrame, every server frame): a living human holding a melee weapon who holds the right mouse button
//     shoots the hook where the view points (up to AOT_HOOK_RANGE); while it is held the hook pulls at AOT_PULL units/s
//     (the velocity is set each frame, as Opposing Force's grapple did), burning AOT_GAS_USE gas a second. A hook in a
//     titan follows it. Let go, out of gas or the titan dead: released. Gas comes back by itself, faster on the ground.
//     A rope (TE_BEAMPOINTS) shows the line; the gauge is a centre text for each human player.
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
//   - The Snap Blade (AotPatchSnapRow, AotPrecache, AotKnife): item 596 of CSNZ_Server, in the free knife row 23 of
//     mp.dll's and client.dll's knife tables (the standard knife's code, whose animations are in the Snap Blade's order),
//     with the lost content's v_/p_giantknife.mdl. On at_attack every human buys it each life (the game's buy command), its
//     stab off. If the row can't be written, the standard knife wears its models (pev viewmodel 0xcc, weaponmodel 0xd0).
//     Never set on a map they weren't precached for (an unprecached model stops the server).
//   - The rounds and waves (gen_lost_content.py's fixed tables, built into Data/lostcso.nar by the launcher): "roundTime 0"
//     made a one-minute round, the only one (two tests ended 114 s after spawning, before any titan); the waves' rows
//     had a gap at 80-90 s. Now a 20-minute round with no gap; the Armored Titan's death ends it.
// The nape: the top of the titan's box less AOT_NAPE_DOWN of its height, AOT_NAPE_BACK of its radius behind its middle.
// Untested in game: the numbers are guesses (the wiki says "a few hits" for a titan).
static const float AOT_NAPE_RANGE = 110.0f, AOT_NAPE_MULT = 25.0f, AOT_NAPE_MIN = 1500.0f, AOT_ARMOR_GUN = 1.0f;
static const float AOT_NAPE_DOWN = 0.14f, AOT_NAPE_BACK = 0.35f;
static const float AOT_HOOK_RANGE = 2200.0f, AOT_PULL = 900.0f, AOT_HANG = 56.0f, AOT_GAS_USE = 20.0f, AOT_GAS_AIR = 10.0f,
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
    const float littleHull[6] = { -64, -64, -1, 64, 64, 250 }, armorHull[6] = { -80, -80, -49, 80, 80, 420 };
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
    int seq = g_lookupSeq(studio, label);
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

static void AotHookAnimations()
{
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
    bool wasHeld = false;
    std::string ownView; // the melee weapon's own view model, as the game last set it (before the Snap Blade's)
    int buys = 0;        // standard knife buys this life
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

static V3 AotNape(unsigned char* pev, V3* forwardOut = nullptr)
{
    V3 lo = Vec((float*)(pev + EV_ABSMIN)), hi = Vec((float*)(pev + EV_ABSMAX));
    float yaw = ((float*)(pev + EV_ANGLES))[1];
    V3 fw = { cosf(yaw / RAD), sinf(yaw / RAD), 0 };
    if (forwardOut)
        *forwardOut = fw;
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

static const int AOT_EV_VIEWMODEL = 0xcc;
static const char kAotViewKnife[] = "models/v_giantknife.mdl";
static const char kAotPlayerKnife[] = "models/p_giantknife.mdl";
static std::string g_aotKnifeMap; // the map the giant knife's models were precached for

// from the map precache hook (grenade_fixes.inl), every map: the giant knife's models when the map is at_attack
// The Snap Blade as an item of its own (user, 2026-11-29). The original (item 596 "giantknife", InGameID 4032) is gone:
// its knife number has no row left in mp.dll's or client.dll's knife table. Knife index 23 (InGameID 4022, no item in
// today's tables) is a free row: the standard knife's view model, no world model, type "knife", and no knife helper of
// its own registered in mp.dll (0x11096b30 is never called with 0x17), so it plays as the standard knife, whose
// animations are in the Snap Blade's order. botassist writes the Snap Blade's models into that row of both tables
// (mp.dll 0x11c81610, client.dll 0x1bc8e5c from its base; rows of 7 pointers: view, world, women's view, women's world,
// type, 2 floats), and CSNZ_Server's Item.csv has item 596 giantknife with InGameID 4022 (owned by every account,
// ServerConfig AlwaysOwnedItems; texts in GameTexts.json). The rows are written only once the models are in the files
// (Data/lostcso.nar mounted): the world precache (0x11468760) registers every row's models at each map, and the map
// precache hook (AotPrecache) precaches them again, so no map deploys an unprecached model.
static const DWORD MP_KNIFE_TABLE = 0x11c81610, CL_KNIFE_ROW_SNAP_RVA = 0x1bc8e5c;
static const int KNIFE_ROW_SIZE = 0x1c, KNIFE_ROW_SNAP = 23;
static const int AOT_SNAP_BLADE = 596;     // CSNZ_Server Item.csv giantknife (InGameID 4022, knife row 23)
static const int AOT_STANDARD_KNIFE = 161; // Item.csv defaultKnife: the stand-in when the row couldn't be written
static bool g_snapRowMp = false, g_snapRowClient = false;

// one table's row 23 -> the Snap Blade (true when it is, now or already)
static bool AotWriteSnapRow(const char** row, const char* which)
{
    auto str = [](const char* s) -> const char* { return s && Readable(s, 1) ? s : nullptr; };
    if (!Readable(row, KNIFE_ROW_SIZE))
        return false;
    if (row[0] == kAotViewKnife)
        return true;
    const char *v = str(row[0]), *pm = str(row[1]), *vw = str(row[2]), *pw = str(row[3]), *type = str(row[4]);
    if (!v || !pm || !vw || !pw || !type || strcmp(v, "models/v_knife.mdl") || *pm || strcmp(vw, "models/v_knife_w.mdl") ||
        *pw || strcmp(type, "knife"))
    {
        Log("Snap Blade: %s's knife row %d isn't the expected free row: the Snap Blade stays a costume on the standard knife",
            which, KNIFE_ROW_SNAP);
        return false;
    }
    DWORD old;
    if (!VirtualProtect(row, KNIFE_ROW_SIZE, PAGE_READWRITE, &old))
        return false;
    row[0] = row[2] = kAotViewKnife;
    row[1] = row[3] = kAotPlayerKnife;
    VirtualProtect(row, KNIFE_ROW_SIZE, old, &old);
    Log("Snap Blade: %s's knife row %d (item %d, InGameID 4022) now has the Snap Blade's models", which, KNIFE_ROW_SNAP,
        AOT_SNAP_BLADE);
    return true;
}

static bool AotSnapFiles()
{
    return GameFileExists(kAotViewKnife) && GameFileExists(kAotPlayerKnife);
}

// mp.dll's row: when mp.dll loads (before the first map's precache) and again from the map precache hook
static void AotPatchSnapRow(DWORD delta)
{
    if (g_snapRowMp)
        return;
    if (!AotSnapFiles())
    {
        static bool told = false;
        if (!told)
            Log("Snap Blade: its models aren't in the files yet (Data/lostcso.nar): knife row %d left as it is", KNIFE_ROW_SNAP);
        told = true;
        return;
    }
    g_snapRowMp = AotWriteSnapRow((const char**)(MP_KNIFE_TABLE + delta + KNIFE_ROW_SNAP * KNIFE_ROW_SIZE), "mp.dll");
}

// client.dll's row (its own weapon code reads it), after mp.dll's
static void AotPatchSnapRowClient(HMODULE client)
{
    if (g_snapRowClient || !g_snapRowMp || !client)
        return;
    g_snapRowClient = AotWriteSnapRow((const char**)((BYTE*)client + CL_KNIFE_ROW_SNAP_RVA), "client.dll");
}

// from the map precache hook (grenade_fixes.inl), every map
static void AotPrecache(PrecacheFn model)
{
    g_aotKnifeMap.clear();
    AotPatchSnapRow(g_mpDelta);
    bool files = AotSnapFiles();
    if (files && g_snapRowMp)
    {
        model(kAotViewKnife); // the Snap Blade can be anyone's knife on any map
        model(kAotPlayerKnife);
    }
    const char* map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    if (!map || _stricmp(map, "at_attack"))
        return;
    if (!files)
    {
        Log("Attack on Titan: the Snap Blade's models aren't in the files (Data/lostcso.nar): the knife keeps its own");
        return;
    }
    model(kAotViewKnife);
    model(kAotPlayerKnife);
    g_aotKnifeMap = map;
    Log("Attack on Titan: the Snap Blade's models precached (%s)",
        g_snapRowMp ? "item 596, knife row 23" : "as a costume on the standard knife");
}

// Every human's melee weapon on at_attack is the Snap Blade: each life botassist buys it with the game's own buy command
// (item_596; the standard knife dressed as it when the row couldn't be written), once after spawning and again while the
// melee weapon in hand turns out to be another one (the Frostblade in the second test played its animations on the wrong
// buttons). Its stab is off (the wiki: no secondary in Attack on Titan, the right mouse button is the gear's): the knife's
// next secondary attack (weapon +0x13c, gun_fixes.inl) kept ahead.
static const int AOT_KNIFE_BUYS = 3;
// The knife row a player's melee weapon is: player +0x2194 (0x110971a0 reads it for a human; the deploy, 0x110af060 for
// a knife with no helper, takes its models from that row). The game fills it from the loadout the client sends
// (0x114bc290); item 596 came out as row 0, the standard knife (third test: "looks like a normal knife"), since nothing
// turns InGameID 4022 into row 23. So on at_attack botassist sets row 23 itself for every living human and tells that
// player's client, as the game's knife deploys do (message 0x121d2988: byte 0x14, byte the row), then takes the knife out
// once per life (the Snap Blade is what one spawns with in this mode).
static const int PLAYER_KNIFE_ROW = 0x2194;
static const DWORD MP_MSG_KNIFE = 0x121d2988;
static void AotTellKnifeRow(void* e, int row)
{
    int msg = *(int*)(MP_MSG_KNIFE + g_mpDelta);
    if (msg <= 0 || !g_MessageBegin || !g_WriteByte || !g_MessageEnd)
        return;
    g_MessageBegin(1 /* MSG_ONE */, msg, nullptr, e);
    g_WriteByte(0x14);
    g_WriteByte(row);
    g_MessageEnd();
}

static void AotKnife(void* e, unsigned char* v, unsigned char* p, AotHook& h, float now)
{
    if (g_aotKnifeMap.empty())
        return;
    const char* map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    if (!map || _stricmp(map, g_aotKnifeMap.c_str()))
        return;
    const char* name = String(F<int>(v, EV_NETNAME));
    bool melee = AotHoldsMelee(p);
    const char* view = String(F<int>(v, AOT_EV_VIEWMODEL));
    const char* base = *(const char**)((DWORD)*g_pGlobals + GV_STRINGBASE);
    if (g_snapRowMp && Readable(p + PLAYER_KNIFE_ROW, 4))
    {
        int& row = *(int*)(p + PLAYER_KNIFE_ROW);
        if (row != KNIFE_ROW_SNAP)
        {
            static int reports = 0;
            if (reports++ < 40)
                Log("Attack on Titan: '%s' gets the Snap Blade (knife row %d -> %d)", name, row, KNIFE_ROW_SNAP);
            row = KNIFE_ROW_SNAP;
            AotTellKnifeRow(e, KNIFE_ROW_SNAP);
        }
        if (now >= h.buyAt && h.buys == 0)
        {
            h.buys = 1; // once per life: the Snap Blade in hand
            if (!melee)
                FakeCommand(e, "weapon_knife");
        }
    }
    else if ((h.buys == 0 || (melee && !h.ownView.empty() && _stricmp(h.ownView.c_str(), "models/v_knife.mdl"))) &&
             h.buys < AOT_KNIFE_BUYS && now >= h.buyAt)
    {
        // the row couldn't be written: the standard knife (the Snap Blade's animation order), wearing its models below
        h.buys++;
        h.buyAt = now + 1.5f;
        Log("Attack on Titan: '%s' (melee weapon %s): the standard knife bought (try %d)", name,
            h.ownView.empty() ? "not seen yet" : h.ownView.c_str(), h.buys);
        BuyAs(e, AOT_STANDARD_KNIFE);
        return;
    }
    if (view && *view && view != kAotViewKnife && strcmp(view, kAotViewKnife))
        h.ownView = view;
    if (!melee)
        return;
    unsigned char* w = ItemHandle(p + PLAYER_ACTIVE_ITEM);
    if (w && Readable(w + WPN_NEXT_SECONDARY, 4) && *(float*)(w + WPN_NEXT_SECONDARY) < 0.5f)
        *(float*)(w + WPN_NEXT_SECONDARY) = 0.5f; // no stab
    if (view && !strcmp(view, kAotViewKnife))
        return;
    // a knife deployed before its row changed, or the stand-in: the Snap Blade's models on it
    F<int>(v, AOT_EV_VIEWMODEL) = (int)(kAotViewKnife - base);
    F<int>(v, EV_WEAPONMODEL) = (int)(kAotPlayerKnife - base);
    static int reports = 0;
    if (reports++ < 20)
        Log("Attack on Titan: '%s' holds the Snap Blade (its models put on %s)", name, view ? view : "-");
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
    if (!grenade && AotHoldsMelee(ap) && AotAtNape(vpev, Eye(aed)))
    {
        float hit = (std::max)(damage * AOT_NAPE_MULT, AOT_NAPE_MIN);
        static int reports = 0;
        if (reports++ < 40)
            Log("Attack on Titan: '%s' cuts a %s's nape: %.0f damage (health %.0f)", String(F<int>(Vars(aed), EV_NETNAME)),
                kind == 2 ? "Armored Titan" : "titan", hit, *(float*)(vpev + EV_HEALTH));
        return hit;
    }
    return kind == 2 ? damage * AOT_ARMOR_GUN : 0.0f;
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
        h.buys = 0; // the next life gets the knife again
        h.ownView.clear();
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
    AotKnife(e, v, p, h, now);
    if (h.on && (!held || h.gas <= 0 || (h.anchorEnt && !Alive(h.anchorEnt))))
        AotRelease(h);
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
            if (now >= h.ropeAt)
            {
                h.ropeAt = now + 0.1f;
                Beam(me + V3{ 0, 0, 10 }, at, 200, 200, 210, 2);
            }
        }
    }
    else
        h.gas = (std::min)(100.0f, h.gas + (ground ? AOT_GAS_GROUND : AOT_GAS_AIR) * dt);
    if (!fake && (h.on || h.gas < 99.5f) && now >= h.hudAt)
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
    // the perch: on top of the titan's box, just behind the neck. A point behind the neck is inside the box (the hull
    // covers the whole body), so the bots flew face first into the titan and stuck there (third test).
    float top = ((float*)(tv + EV_ABSMAX))[2];
    V3 perch = { nape.x - fw.x * 20.0f, nape.y - fw.y * 20.0f, top + 40.0f };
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
