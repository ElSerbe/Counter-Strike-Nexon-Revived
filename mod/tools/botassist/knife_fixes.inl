// ---------------------------------------------------------------- melee weapons with no server code
// mp.dll keeps one "knife helper" per knife index (Item.csv InGameID - 4000 + 2; models in the table at 0x11c81610) in a
// std::map filled at start (0x11096b30: registrar, index, helper; map at 0x120bbfcc). A few helpers of this client's
// mp.dll are empty shells: their Deploy (vtable slot 2) is the shared do-nothing 0x106581d0, so the weapon never gets a
// model and never hits (the server code of those weapons was only on Nexon's dedicated servers). Seen 2026-11-20: the
// Miracle Prism Sword (magicknife, index 70) was invisible and silent in every mode, the player's pev viewmodel and
// weaponmodel left empty. Shells: MagicKnife (70), MagicKnifeZF (127, no model in the files), Tyrantmace,
// Y25S1RuneBlade (93, Ice Cream Blade; issue #84).
// A helper is {vtable, its weapon's data (a *_prop object: +0x18 the knife index its models and the client's weapon
// come from), ...}. The fix gives each shell knife a copy of the Frostblade's helper (which shares the same 8 helper
// vtable methods as Runeblade: Deploy 0x10da31b0, attacks 0x10da32c0/0x10da32e0/0x10da3530) whose data copy says that
// knife's index: the server plays the Frostblade/Runeblade attacks with the weapon's own models, and client.dll its
// animations and sounds. If anything doesn't look as expected, the Y25S2 SF Sword's helper is used as it is (works,
// but looks and is named "Beam Sword Universe": first version, seen working in game 2026-11-20).
static const DWORD MP_KNIFE_REGISTER = 0x11096b30, MP_KNIFE_REGISTRAR = 0x11fb95fc, MP_KNIFE_STUB_DEPLOY = 0x106581d0;
static const DWORD MP_HELPER_MAGICKNIFE = 0x11c0fa50, MP_HELPER_Y25S1RUNEBLADE = 0x11c1f3a8;
static const DWORD MP_HELPER_FROSTBLADE = 0x11c11b14, MP_VT_FROSTBLADE = 0x11864abc, MP_VT_FROSTBLADE_PROP = 0x11864a04;
static const DWORD MP_HELPER_SFSWORD25 = 0x11ffb454, MP_VT_SFSWORD25 = 0x1186cddc;
static const int KNIFE_PROP_INDEX = 0x18, KNIFE_PROP_SIZE = 0xba0; // (the Runeblade's data ends where the Frostblade's starts)
static const int KNIFE_VT_SLOTS = 12, KNIFE_VT_PRIMARY = 7;
static const float FROST_PRI_WAIT = 2.0330f, FROST_PRI_HIT = 0.35f;
static const float MK_PRI_WAIT = 0.35f, MK_PRI_HIT = 0.10f; // MAGICKNIFE_prop: PriWaitPriMiss=0.35, Param_2=0.10
static const int MK_WPN_NEXT_PRI = 0x134, MK_WPN_NEXT_PRI_D = 0x138;
static const int MK_WPN_NEXT_SEC = 0x13c, MK_WPN_NEXT_SEC_D = 0x140;
static const int MK_WPN_IDLE = 0x144, MK_WPN_IDLE_D = 0x148, MK_EV_NEXTTHINK = 0x114;
static const float IC_PRI_WAIT = 0.45f, IC_SEC_WAIT = 0.47f, IC_PRI_HIT = 0.12f; // Y25S1RUNEBLADE_prop
static const int IC_WPN_NEXT_PRI = 0x134, IC_WPN_NEXT_PRI_D = 0x138;
static const int IC_WPN_NEXT_SEC = 0x13c, IC_WPN_NEXT_SEC_D = 0x140;
static const int IC_WPN_IDLE = 0x144, IC_WPN_IDLE_D = 0x148, IC_EV_NEXTTHINK = 0x114;
static const DWORD IC_EMIT_SOUND = 0x114fe930;
typedef void*(__fastcall* KnifeRegisterFn)(void* registrar, void* edx, int index, void* helper);
typedef void(__fastcall* KnifePrimaryFn)(void* helper, void* edx, void* weapon);
static KnifePrimaryFn g_frostPrimary;
typedef void (*IcEmitSoundFn)(void* edict, int channel, const char* sample, float vol, float attn, int flags, int pitch);
static KnifePrimaryFn g_frostPrimaryIc;

static void SetKnifePropFloat(BYTE* propObj, int ofs, float* slot)
{
    if (!Readable(propObj + ofs, 0x28))
        return;
    *(float**)(propObj + ofs + 0x1c) = slot;
    *(float**)(propObj + ofs + 0x20) = slot + 1;
    *(float**)(propObj + ofs + 0x24) = slot + 1;
}

static void __fastcall HookedPrismPrimary(void* helper, void* edx, void* weapon)
{
    g_frostPrimary(helper, edx, weapon);
    __try
    {
        unsigned char* w = (unsigned char*)weapon;
        if (!w || !Readable(w, MK_WPN_IDLE_D + 4))
            return;
        // Frostblade's PrimaryAttack (0x10da3530) hardcodes 2.0330 s cooldowns and a 0.35 s hit think;
        // shorten both to MAGICKNIFE_prop's official 0.35 s swing interval and 0.10 s hit delay.
        const float waitDiff = FROST_PRI_WAIT - MK_PRI_WAIT;
        *(float*)(w + MK_WPN_NEXT_PRI) -= waitDiff;
        *(float*)(w + MK_WPN_NEXT_PRI_D) -= waitDiff;
        *(float*)(w + MK_WPN_NEXT_SEC) -= waitDiff;
        *(float*)(w + MK_WPN_NEXT_SEC_D) -= waitDiff;
        const float idleDiff = FROST_PRI_WAIT - 1.35f;
        *(float*)(w + MK_WPN_IDLE) -= idleDiff;
        *(float*)(w + MK_WPN_IDLE_D) -= idleDiff;
        unsigned char* pev = Readable(w + 8, 4) ? *(unsigned char**)(w + 8) : nullptr;
        if (pev && Readable(pev + MK_EV_NEXTTHINK, 4))
            *(float*)(pev + MK_EV_NEXTTHINK) -= (FROST_PRI_HIT - MK_PRI_HIT);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __fastcall HookedIceCreamPrimary(void* helper, void* edx, void* weapon)
{
    g_frostPrimaryIc(helper, edx, weapon);
    __try
    {
        unsigned char* w = (unsigned char*)weapon;
        if (!w || !Readable(w, IC_WPN_IDLE_D + 4))
            return;
        // Frostblade's PrimaryAttack (0x10da3530) hardcodes 2.0330 s cooldowns and a 0.35 s hit think;
        // shorten both to Y25S1RUNEBLADE_prop's official 0.45 s / 0.47 s cooldowns and 0.12 s hit delay.
        const float priDiff = FROST_PRI_WAIT - IC_PRI_WAIT;
        const float secDiff = FROST_PRI_WAIT - IC_SEC_WAIT;
        const float idleDiff = FROST_PRI_WAIT - 1.05f; // matches v_y25s1runeblade.mdl slash1/slash2 (1.03 s)
        *(float*)(w + IC_WPN_NEXT_PRI) -= priDiff;
        *(float*)(w + IC_WPN_NEXT_PRI_D) -= priDiff;
        *(float*)(w + IC_WPN_NEXT_SEC) -= secDiff;
        *(float*)(w + IC_WPN_NEXT_SEC_D) -= secDiff;
        *(float*)(w + IC_WPN_IDLE) -= idleDiff;
        *(float*)(w + IC_WPN_IDLE_D) -= idleDiff;
        unsigned char* pev = Readable(w + 8, 4) ? *(unsigned char**)(w + 8) : nullptr;
        if (pev && Readable(pev + IC_EV_NEXTTHINK, 4))
            *(float*)(pev + IC_EV_NEXTTHINK) -= (FROST_PRI_HIT - IC_PRI_HIT);
        // v_y25s1runeblade.mdl's slash1/slash2 sequences have no embedded sound events; emit its own precached wavs.
        unsigned char* player = Readable(w + 0xd0, 4) ? *(unsigned char**)(w + 0xd0) : nullptr;
        unsigned char* ppev = player && Readable(player + 8, 4) ? *(unsigned char**)(player + 8) : nullptr;
        void* edict = ppev && Readable(ppev + EV_CONTAINING_ENTITY, 4) ? *(void**)(ppev + EV_CONTAINING_ENTITY) : nullptr;
        if (edict)
        {
            int curAnim = Readable(ppev + 0x248, 4) ? *(int*)(ppev + 0x248) : 2;
            const char* wav = curAnim == 3 ? "weapons/y25s1runeblade_slash2.wav" : "weapons/y25s1runeblade_slash1.wav";
            ((IcEmitSoundFn)(IC_EMIT_SOUND + g_mpDelta))(edict, 1 /* CHAN_WEAPON */, wav, 1.0f, 0.8f, 0, 100);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static bool KnifeHelperIsShell(DWORD helper, DWORD delta)
{
    DWORD* obj = (DWORD*)(helper + delta);
    if (!Readable(obj, 4))
        return false;
    DWORD* vt = (DWORD*)*obj;
    return vt && Readable(vt + 2, 4) && vt[2] == MP_KNIFE_STUB_DEPLOY + delta;
}

// a copy of the Frostblade's helper whose data says knife index `index` (nullptr when it isn't as expected)
static void* CloneFrostbladeHelper(DWORD delta, int index)
{
    DWORD* src = (DWORD*)(MP_HELPER_FROSTBLADE + delta);
    if (!Readable(src, 12) || src[0] != MP_VT_FROSTBLADE + delta)
        return nullptr;
    BYTE* data = (BYTE*)src[1];
    if (!data || !Readable(data, KNIFE_PROP_SIZE) || *(DWORD*)data != MP_VT_FROSTBLADE_PROP + delta ||
        *(int*)(data + KNIFE_PROP_INDEX) != 69)
        return nullptr;
    BYTE* copy = (BYTE*)VirtualAlloc(nullptr, KNIFE_PROP_SIZE + 256, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!copy)
        return nullptr;
    memcpy(copy, data, KNIFE_PROP_SIZE);
    int moved = 0; // pointers into the object itself follow the copy
    for (int i = 0; i + 4 <= KNIFE_PROP_SIZE; i += 4)
    {
        DWORD v = *(DWORD*)(copy + i);
        if (v >= (DWORD)data && v < (DWORD)data + KNIFE_PROP_SIZE)
        {
            *(DWORD*)(copy + i) = v - (DWORD)data + (DWORD)copy;
            moved++;
        }
    }
    *(int*)(copy + KNIFE_PROP_INDEX) = index;
    DWORD* helper = (DWORD*)(copy + KNIFE_PROP_SIZE + 16);
    memcpy(helper, src, 12);
    helper[1] = (DWORD)copy;
    if (index == 70)
    {
        // Miracle Prism Sword: wrap PrimaryAttack to use MAGICKNIFE_prop's 0.35 s swing speed (vs Frostblade's
        // hardcoded 2.033 s) and 0.10 s hit delay, and apply its official PriFullDmg / PriFastDmg / PriDist.
        DWORD* srcVt = (DWORD*)(MP_VT_FROSTBLADE + delta);
        if (Readable(srcVt, KNIFE_VT_SLOTS * sizeof(DWORD)))
        {
            DWORD* vtCopy = (DWORD*)(copy + KNIFE_PROP_SIZE + 48);
            memcpy(vtCopy, srcVt, KNIFE_VT_SLOTS * sizeof(DWORD));
            g_frostPrimary = (KnifePrimaryFn)vtCopy[KNIFE_VT_PRIMARY];
            vtCopy[KNIFE_VT_PRIMARY] = (DWORD)(void*)HookedPrismPrimary;
            helper[0] = (DWORD)vtCopy;
        }
        float* vals = (float*)(copy + KNIFE_PROP_SIZE + 112);
        vals[0] = 50.0f;  // MAGICKNIFE_prop::PriFullDmg (0x38)
        vals[1] = 50.0f;  // MAGICKNIFE_prop::PriFastDmg (0x70)
        vals[2] = 115.0f; // MAGICKNIFE_prop::PriDist (0xa8)
        SetKnifePropFloat(copy, 0x38, &vals[0]);
        SetKnifePropFloat(copy, 0x70, &vals[1]);
        SetKnifePropFloat(copy, 0xa8, &vals[2]);
    }
    else if (index == 93)
    {
        // Ice Cream Blade: wrap PrimaryAttack to use Y25S1RUNEBLADE_prop's 0.45 s swing speed and 0.12 s hit delay,
        // and apply its official PriDamage (63.0) and PriAttackDist (165.0).
        DWORD* srcVt = (DWORD*)(MP_VT_FROSTBLADE + delta);
        if (Readable(srcVt, KNIFE_VT_SLOTS * sizeof(DWORD)))
        {
            DWORD* vtCopy = (DWORD*)(copy + KNIFE_PROP_SIZE + 48);
            memcpy(vtCopy, srcVt, KNIFE_VT_SLOTS * sizeof(DWORD));
            g_frostPrimaryIc = (KnifePrimaryFn)vtCopy[KNIFE_VT_PRIMARY];
            vtCopy[KNIFE_VT_PRIMARY] = (DWORD)(void*)HookedIceCreamPrimary;
            helper[0] = (DWORD)vtCopy;
        }
        float* vals = (float*)(copy + KNIFE_PROP_SIZE + 112);
        vals[0] = 63.0f;  // Y25S1RUNEBLADE_prop::PriDamage
        vals[1] = 63.0f;  // priFastDmg
        vals[2] = 165.0f; // Y25S1RUNEBLADE_prop::PriAttackDist
        SetKnifePropFloat(copy, 0x38, &vals[0]);
        SetKnifePropFloat(copy, 0x70, &vals[1]);
        SetKnifePropFloat(copy, 0xa8, &vals[2]);
    }
    Log("melee fix: Frostblade helper copied for knife %d (%d pointers into its data moved)", index, moved);
    return helper;
}

struct ShellKnife
{
    int index;
    DWORD helper;
    const char* name;
    int state; // 0 not yet, 1 the Y25S2 stand-in (retried each frame until the clone works), 2 the clone (or skipped)
};
static ShellKnife g_shellKnives[] = {
    { 70, MP_HELPER_MAGICKNIFE, "Miracle Prism Sword (magicknife)", 0 },
    { 93, MP_HELPER_Y25S1RUNEBLADE, "Ice Cream Blade (y25s1runeblade)", 0 },
};
static float g_knifeFixNext = 0;

// ---------------------------------------------------------------- the Impulse Flail (knife index 129, misrouted by Item.csv)
// Item.csv's InGameID for whipflail (item 9669) is 4125, which resolves to knife index 127 - MagicKnifeZF's
// slot, whose registered helper is a shell (Deploy = the do-nothing stub). The game's OWN registration site
// (0x102c5270: push 0x11c1a670; push 0x81 = 129; mov ecx, 0x11ff121d; call 0x11096b30) and its own model
// table (base 0x11c81610, 28 bytes an entry, calibrated: 69 frostblade, 70 magicknife, 127 magicknifezf,
// 128 skull9zhczf, 129 whipflail) both put the Flail at index 129 with its real helper (CKnifeHelperWhipFlail,
// Deploy 0x10e033c0: real code, and real attack slots - measured 2026-11-30). So the weapon is given, looks
// up 127, finds the shell and comes up an empty hand (the user, 2026-11-30: "nothing visible at all"). The
// old note "127 whipflail" fixed the wrong slot, which is why the botguns clone never showed up.
// Fix: alias knife 127 to the game's own real WhipFlail helper - no clone needed, the game has the code.
static const DWORD MP_WHIPFLAIL_HELPER = 0x11c1a670, MP_VT_WHIPFLAIL = 0x1186a66c, MP_KNIFE_REGISTRAR_FLAIL = 0x11ff121d;
static const DWORD MP_VT_WHIPSWORD = 0x1186acac, MP_WHIPSWORD_DEPLOY = 0x10e0d1f0, MP_WHIPSWORD_POSTFRAME = 0x10e0d3b0;
static int g_flailFix = 0; // 0 not yet (retried), 2 done, -1 impossible
static float g_flailFixNext = 0;

static void FixFlailHelper(DWORD delta)
{
    if (g_flailFix == 2 || g_flailFix == -1)
        return;
    const BYTE expect[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff }; // the register function's start
    BYTE* fn = (BYTE*)(MP_KNIFE_REGISTER + delta);
    DWORD* obj = (DWORD*)(MP_WHIPFLAIL_HELPER + delta);
    if (!Readable(fn, sizeof(expect)) || memcmp(fn, expect, sizeof(expect)) ||
        !Readable(obj, 8) || *obj != MP_VT_WHIPFLAIL + delta)
    {
        Log("flail fix: mp.dll isn't the expected one, the Impulse Flail is left as it is");
        g_flailFix = -1;
        return;
    }
    __try
    {
        ((KnifeRegisterFn)fn)((void*)(MP_KNIFE_REGISTRAR_FLAIL + delta), nullptr, 127, obj);
        g_flailFix = 2;
        Log("flail fix: knife 127 (Item.csv's InGameID 4125 for whipflail) now plays the Impulse Flail's own helper (the game's index-129 one, real Deploy)");
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("flail fix: exception 0x%08lx registering the Flail's helper for knife 127", GetExceptionCode());
    }
}

// 2026-11-30 23:20 probe: a player holding the given Flail reads knife type 129 - the give path resolves to
// the REAL index, so the 127 alias above is moot. The helper is the game's own and most of its vtable slots
// are real code, but its Deploy (slot 2, 0x10e033c0) never calls 0x11524130 - the model/name setter every
// working sibling (WhipSword 0x10e0d1f0, Frostblade 0x10da31b0) calls - so the view model is never set and
// the hand comes up empty. The launcher reference rebuilds exactly this ("Impulse Flail: slash, idle, Impulse
// Swing and Impulse Buster rebuilt"). Fix: overwrite the Flail vtable's gutted slots with the WhipSword's
// real ones - Deploy (slot 2) and the small post-frame check (slot 3). The models still come from the
// player's knife type (129 -> v_whipflail.mdl), so the Flail keeps its own looks.
static void FixFlailDeployVtable(DWORD delta)
{
    DWORD* vt = (DWORD*)(MP_VT_WHIPFLAIL + delta);
    DWORD* wsVt = (DWORD*)(MP_VT_WHIPSWORD + delta);
    if (!Readable(vt, 16) || !Readable(wsVt, 16) || vt[2] == MP_WHIPSWORD_DEPLOY + delta)
        return;
    if (vt[2] != 0x10e033c0 + delta || wsVt[2] != MP_WHIPSWORD_DEPLOY + delta)
    {
        Log("flail fix: the Flail vtable (Deploy %08lx) isn't the expected one, the Deploy swap is skipped",
            vt[2]);
        return;
    }
    DWORD old;
    if (!VirtualProtect(vt + 2, 2 * sizeof(DWORD), PAGE_READWRITE, &old))
        return;
    vt[2] = MP_WHIPSWORD_DEPLOY + delta;     // Deploy: sets the view model from the player's knife type
    vt[3] = MP_WHIPSWORD_POSTFRAME + delta;  // the small post-frame check (both of the Flail's are stubs)
    VirtualProtect(vt + 2, 2 * sizeof(DWORD), old, &old);
    Log("flail fix: the Flail's gutted Deploy replaced with the WhipSword's real one (the model comes from the knife type, so the Flail keeps its own looks)");
}

static void FixShellKnives(DWORD delta)
{
    bool anyPending = false;
    for (auto& k : g_shellKnives)
        if (k.state < 2)
            anyPending = true;
    if (!anyPending)
        return;
    const BYTE expect[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff }; // the register function's start
    BYTE* fn = (BYTE*)(MP_KNIFE_REGISTER + delta);
    if (!Readable(fn, sizeof(expect)) || memcmp(fn, expect, sizeof(expect)))
    {
        Log("melee fix: mp.dll isn't the expected one, shell knives are left as they are");
        for (auto& k : g_shellKnives)
            k.state = 2;
        return;
    }
    for (auto& k : g_shellKnives)
    {
        if (k.state == 2)
            continue;
        if (k.state == 0 && !KnifeHelperIsShell(k.helper, delta))
        {
            Log("melee fix: knife %d, %s, isn't a shell in this mp.dll, left as it is", k.index, k.name);
            k.state = 2;
            continue;
        }
        void* helper = nullptr;
        const char* how = "the Frostblade's attacks, its own models";
        __try { helper = CloneFrostbladeHelper(delta, k.index); } __except (EXCEPTION_EXECUTE_HANDLER) { helper = nullptr; }
        if (!helper && k.state == 1)
            continue; // (the stand-in is already there; the Frostblade's data isn't made yet)
        if (!helper)
        {
            DWORD* sub = (DWORD*)(MP_HELPER_SFSWORD25 + delta);
            if (!Readable(sub, 4) || *sub != MP_VT_SFSWORD25 + delta)
            {
                Log("melee fix: no helper to give knife %d (%s), left as it is", k.index, k.name);
                continue;
            }
            helper = sub;
            how = "the Y25S2 SF Sword (looks and is named Beam Sword Universe)";
        }
        __try
        {
            ((KnifeRegisterFn)fn)((void*)(MP_KNIFE_REGISTRAR + delta), nullptr, k.index, helper);
            k.state = helper == (void*)(MP_HELPER_SFSWORD25 + delta) ? 1 : 2;
            Log("melee fix: knife %d, %s, had no server code: it plays as %s", k.index, k.name, how);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            Log("melee fix: knife %d couldn't be given another helper (exception 0x%08lx)", k.index, GetExceptionCode());
        }
    }
}

// every frame (the frame hook): until the clones are in, tried again every few seconds (the Frostblade's data object is
// made the first time the game asks for it)
static void PrismSwordFrame();
static void KnifeFixFrame()
{
    PrismSwordFrame();
    // the instrument that found the Flail: every player's knife type (+0x2194) and every helper lookup,
    // logged while it isn't understood yet (22:48: the alias at 127 took, but the given weapon still
    // came up empty - so something else asks for its helper, or by another index)
    {
        __try
        {
            auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
            int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
            for (int i = 1; i <= maxClients && i <= 64; i++)
            {
                void* e = entOf(i);
                if (!e)
                    continue;
                if (g_edictToVars < 0)
                    CalibrateEdict(e);
                if (g_edictToVars < 0)
                    break;
                int flags = F<int>(Vars(e), EV_FLAGS);
                if (!(flags & FL_CLIENT) || !PrivateOf(e))
                    continue;
                unsigned char* pl = (unsigned char*)PrivateOf(e);
                if (!Readable(pl + 0x2194, 4))
                    continue;
                int knife = *(int*)(pl + 0x2194);
                static int last[65] = {};
                if (knife != last[i])
                {
                    last[i] = knife;
                    Log("flail probe: player %d knife type %d (0x%x)", i, knife, knife);
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }
    if (g_flailFix != 2 && g_flailFix != -1)
    {
        float now = Now();
        if (now >= g_flailFixNext || now < g_flailFixNext - 10.0f)
        {
            g_flailFixNext = now + 3.0f;
            FixFlailHelper(g_mpDelta);
            __try { FixFlailDeployVtable(g_mpDelta); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        }
    }
    bool anyStandIn = false;
    for (auto& k : g_shellKnives)
        if (k.state == 1)
            anyStandIn = true;
    if (!anyStandIn)
        return;
    float now = Now();
    if (now < g_knifeFixNext && now > g_knifeFixNext - 10.0f)
        return;
    g_knifeFixNext = now + 3.0f;
    FixShellKnives(g_mpDelta);
}

// ---------------------------------------------------------------- the Miracle Prism Sword's animations
// With the Frostblade's helper the server sends the Frostblade's animation numbers (CBasePlayerWeapon::SendWeaponAnim
// 0x1152d030, thiscall weapon, anim, skiplocal: pev weaponanim +0x248 and SVC_WEAPONANIM), and on v_magicknife.mdl
// they're other moves (the user, 2026-11-20: no recovery after a slash, the right click didn't look like the Prism
// Sword). Frostblade (helper 0x11864abc): 0 idle, 1 slash (one swing every 2.03 s), 2 draw; right click held: 9 start,
// 3, 5, 4, 6 the charge steps; released: 7 the charged swing, 8 the full charge's (state 5). v_magicknife.mdl (30 fps):
// 0 idle, 1-4 slash_1..4 (0.53 s), 5 slash_end (0.87 s), 6 draw, 7 charge_start, 8 charge_finish, 9 charge_idle1,
// 10 charge_idle2, 11 charge_attack1, 12 charge_attack2, 13 stab. botassist detours SendWeaponAnim: for a player whose
// view model is v_magicknife.mdl the number is translated; the slashes take turns (1..4) and slash_end follows each
// half a second later, unless something else was played meanwhile.
static const DWORD MP_SEND_WEAPON_ANIM = 0x1152d030;
static const int PL_ACTIVE_ITEM = 0x1024, EV_VIEWMODEL = 0xcc, EV_WEAPONANIM = 0x248, WPN_PLAYER_OFS = 0xd0;
static const int MK_SLASH_END = 5, MK_DRAW = 6;
typedef void(__fastcall* SendWeaponAnimFn)(void* weapon, void* edx, int anim, int skiplocal);
static SendWeaponAnimFn g_sendWeaponAnim;

struct PrismSwing
{
    void* weapon = nullptr;
    int anim = -1;          // the slash sent
    float endAt = 0, lastSlash = -100;
    int combo = 0;
};
static PrismSwing g_prism[33];

static int PrismPlayerIndex(unsigned char* player)
{
    unsigned char* pev = player ? *(unsigned char**)(player + 8) : nullptr;
    if (!pev || !g_IndexOfEdict)
        return -1;
    int i = g_IndexOfEdict(*(void**)(pev + EV_CONTAINING_ENTITY));
    return i >= 1 && i <= 32 ? i : -1;
}

static bool HoldsPrismSword(unsigned char* player)
{
    unsigned char* pev = player && Readable(player + 8, 4) ? *(unsigned char**)(player + 8) : nullptr;
    if (!pev || !Readable(pev + EV_VIEWMODEL, 4))
        return false;
    const char* vm = String(*(int*)(pev + EV_VIEWMODEL));
    return vm && strstr(vm, "v_magicknife.mdl") != nullptr;
}

static int PrismAnim(unsigned char* player, void* weapon, int anim)
{
    static const int map[10] = { 0, 1, MK_DRAW, 9, 10, 8, 10, 11, 12, 7 };
    if (anim < 0 || anim > 9)
        return anim;
    int i = PrismPlayerIndex(player);
    if (anim != 1)
    {
        if (i > 0)
            g_prism[i].weapon = nullptr; // no slash_end after this one
        return map[anim];
    }
    if (i <= 0)
        return 1;
    PrismSwing& s = g_prism[i];
    float now = Now();
    s.combo = (now - s.lastSlash < 2.6f && now >= s.lastSlash) ? s.combo % 4 + 1 : 1;
    s.lastSlash = now;
    s.weapon = weapon;
    s.anim = s.combo;
    s.endAt = now + 0.45f;
    return s.combo;
}

static bool HoldsIceCreamBlade(unsigned char* player)
{
    unsigned char* pev = player && Readable(player + 8, 4) ? *(unsigned char**)(player + 8) : nullptr;
    if (!pev || !Readable(pev + EV_VIEWMODEL, 4))
        return false;
    const char* vm = String(*(int*)(pev + EV_VIEWMODEL));
    return vm && strstr(vm, "v_y25s1runeblade.mdl") != nullptr;
}

// v_y25s1runeblade.mdl has 5 sequences (30 fps): 0 idle (4.03 s), 1 draw (1.03 s), 2 slash1 (1.03 s),
// 3 slash2 (1.03 s), 4 bmode (1.37 s). Frostblade's helper sends 0..9 (1 = slash1, 2 = draw, 3..6/9 = charge hold,
// 7..8 = charge release), which played draw on left-click, slash1 on equip, and out-of-bounds indices on right-click.
static int IceCreamAnim(unsigned char* player, int anim)
{
    static const int map[10] = { 0, 2, 1, 0, 0, 0, 0, 4, 4, 0 };
    static int slashToggle[33] = {};
    if (anim < 0 || anim > 9)
        return 0;
    if (anim == 1)
    {
        int i = PrismPlayerIndex(player);
        if (i <= 0)
            return 2;
        slashToggle[i] ^= 1;
        return slashToggle[i] ? 2 : 3;
    }
    return map[anim];
}

static void __fastcall HookedSendWeaponAnim(void* weapon, void* edx, int anim, int skiplocal)
{
    __try
    {
        unsigned char* player = *(unsigned char**)((unsigned char*)weapon + WPN_PLAYER_OFS);
        if (player && HoldsPrismSword(player))
            anim = PrismAnim(player, weapon, anim);
        else if (player && HoldsIceCreamBlade(player))
            anim = IceCreamAnim(player, anim);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    g_sendWeaponAnim(weapon, edx, anim, skiplocal);
}

// every frame: each slash is followed by slash_end, as long as the sword is still in hand and nothing else was played
static void PrismSwordFrame()
{
    if (!g_sendWeaponAnim)
        return;
    float now = Now();
    for (int i = 1; i <= 32; i++)
    {
        PrismSwing& s = g_prism[i];
        if (!s.weapon)
            continue;
        if (now < s.endAt && now > s.endAt - 5.0f)
            continue;
        void* weapon = s.weapon;
        s.weapon = nullptr;
        __try
        {
            unsigned char* player = *(unsigned char**)((unsigned char*)weapon + WPN_PLAYER_OFS);
            unsigned char* pev = player ? *(unsigned char**)(player + 8) : nullptr;
            if (!pev || ItemHandle(player + PLAYER_ACTIVE_ITEM) != weapon || *(int*)(pev + EV_WEAPONANIM) != s.anim ||
                !HoldsPrismSword(player))
                continue;
            g_sendWeaponAnim(weapon, nullptr, MK_SLASH_END, 0);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }
}

static void FixPrismSwordAnims(DWORD delta)
{
    unsigned char* fn = (unsigned char*)(MP_SEND_WEAPON_ANIM + delta);
    const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0x7d, 0x0c, 0x00 }; // push ebp; mov ebp, esp; cmp [ebp+0xc], 0
    if (!Readable(fn, sizeof(code)) || fn[0] == 0xe9)
        return;
    if (memcmp(fn, code, sizeof(code)))
    {
        Log("Prism Sword animations: mp.dll isn't the expected one, left as they are");
        return;
    }
    g_sendWeaponAnim = (SendWeaponAnimFn)DetourCdecl(fn, sizeof(code), (void*)HookedSendWeaponAnim);
    Log("Prism Sword animations: the Frostblade's moves are played with the Prism Sword's own (4 slashes + recovery, charge)");
}
