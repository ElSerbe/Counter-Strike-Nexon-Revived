// ---------------------------------------------------------------- the effect channel probe (sf_effect_test)
// Task 1 of docs/superpowers/plans/2026-11-30-perbaikan-senjata-epik.md: measure WHICH channels this client
// actually draws before any weapon effect code is written. The "log sehat, layar kosong" failure (info_target
// entities that never drew) cost three rounds of failed fixes; this probe settles the question once.
//
// Recipes measured from CSOLatam's launcher (E:\Games\CSNZ\Bin\csolauncher.exe, Ghidra, 2026-11-30):
//  - Its "client temp model" IS an info_target (CPointEntity, vtable 0x117cbb50) created through mp.dll's
//    5-arg factory 0x113e6940 (cdecl: const char* classname, const float* origin, const float* angles,
//    void* owner, int 0; returns CBaseEntity*, +8 = pev, [0] = vtable), then MOVETYPE_NOCLIP, SOLID_NOT,
//    model + render fields, and the game's OWN UTIL_SetOrigin 0x11519ec0 (pev, &origin) - the LINK step
//    SfFxSpawn never does (it writes EV_ORIGIN raw). Launcher functions: FUN_004465e0, FUN_00446850,
//    FUN_004467c0. The game's own callers of the factory push (name, &origin, &angles, owner, 0).
//  - Its pulse-ring fallback (when the flat sprite is missing) is temp entity type 0x11:
//    MessageBegin(1 /*MSG_ONE*/, 23 /*SVC_TEMPENTITY*/, 0, player); WriteByte(0x11); 3x WriteCoord;
//    WriteShort(spriteIndex); WriteByte(scale); WriteByte(0xff); MessageEnd (FUN_00464000). EXACTLY two
//    bytes after the sprite - TE 3 (explosion) takes four, and a wrong count drops the client
//    ("CL_ParseServerMessage: Bad server message").
//
// VERDICT (the user's own probe session, 2026-11-30 20:49, all four confirmed visible in-game):
//   1 (TE 0x11 sprite): DRAWS (the launcher's fallback format - adopted as SfTeSprite in scifi_weapons.inl)
//   2 (TE 3 explosion): DRAWS (botassist's existing GunBlast/SfLsgSprite pattern)
//   3 (entity + UTIL_SetOrigin): DRAWS (CPointEntity via the 5-arg factory - adopted as the new SfFxSpawn)
//   4 (entity, raw origin): DRAWS TOO - the link was never the differentiator; the old failures were the
//       CreateNamed/offset creation path and the missing MOVETYPE_NOCLIP, both fixed in SfFxSpawn
// Consequence: every entity effect (projectile, rings, landing, Wingman) went visible with the SfFxSpawn
// rewrite; sprite-on-entity is still belt-and-braced with a TE 0x11 copy where it matters (pulse ring).

static const DWORD SF_VT_CPOINTENTITY = 0x117cbb50;  // info_target's vtable (RTTI-verified 2026-11-30)
static const int SF_EV_VIEW_OFS = 0x198;             // entvars view_ofs (mp.dll's save table)

// an entity the way the launcher makes its "client temp models": info_target through the game's own
// factory, NOCLIP, model, render fields - and (link=true) the game's UTIL_SetOrigin, or the old
// SfFxSpawn way (raw EV_ORIGIN write, link=false) as the control. Registered in scifi's g_sfFx so its
// expiry loop (FL_KILLME) removes it; level 5 s.
static void SfProbeEntity(const char* model, const float* at, bool link)
{
    static const char kClass[] = "info_target";
    float zero[3] = { 0, 0, 0 };
    __try
    {
        void* obj = ((SfCreate5Fn)(MP_ENTITY_CREATE5 + g_mpDelta))(kClass, at, zero, nullptr, 0);
        if (!obj || !Readable((unsigned char*)obj, 12))
        {
            Log("sf probe: the factory gave no entity");
            return;
        }
        bool vtOk = *(void**)obj == (void*)(SF_VT_CPOINTENTITY + g_mpDelta);
        unsigned char* pev = *(unsigned char**)((unsigned char*)obj + 8);
        if (!pev || !Readable(pev, 0x260))
        {
            Log("sf probe: the entity has no pev");
            return;
        }
        void* edict = *(void**)(pev + EV_CONTAINING_ENTITY);
        if (!edict)
        {
            Log("sf probe: the pev has no edict");
            return;
        }
        (*(SfSetModelFn*)(MP_SET_MODEL + g_mpDelta))(edict, model);
        F<int>(pev, EV_MOVETYPE) = 8;             // MOVETYPE_NOCLIP, the launcher's temp models
        F<int>(pev, EV_SOLID_OFS) = 0;            // SOLID_NOT
        F<int>(pev, SF_EV_SEQUENCE) = 0;
        F<float>(pev, SF_EV_FRAME) = 0;
        F<float>(pev, SF_EV_ANIMTIME) = Now();
        F<float>(pev, SF_EV_FRAMERATE) = 1.0f;
        F<float>(pev, SF_EV_SCALE) = 1.0f;
        F<int>(pev, SF_EV_RENDERMODE) = 5;        // kRenderTransAdd
        F<float>(pev, SF_EV_RENDERAMT) = 255.0f;
        if (link)
            ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(pev, at);
        else
        {
            float* o = (float*)(pev + EV_ORIGIN);
            o[0] = at[0], o[1] = at[1], o[2] = at[2];
        }
        g_sfFx.push_back({ edict, PrivateOf(edict), Now() + 5.0f, g_nav.level });
        Log("sf probe: entity %s (vtable %s, %s)", model, vtOk ? "CPointEntity" : "OTHER",
            link ? "linked with UTIL_SetOrigin" : "raw origin write (the old way)");
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("sf probe: entity exception 0x%08lX", GetExceptionCode());
    }
}

// the launcher's sprite temp entity (type 0x11): exactly two bytes after the sprite
static void SfProbeTe11(int spriteIndex, void* playerEdict, const float* at)
{
    if (!g_MessageBegin || !g_WriteByte || !g_WriteShort || !g_WriteCoord || !g_MessageEnd)
    {
        Log("sf probe: no message functions");
        return;
    }
    g_MessageBegin(1 /* MSG_ONE, the launcher's own choice */, 23 /* SVC_TEMPENTITY */, nullptr, playerEdict);
    g_WriteByte(0x11);
    g_WriteCoord(at[0]);
    g_WriteCoord(at[1]);
    g_WriteCoord(at[2]);
    g_WriteShort(spriteIndex);
    g_WriteByte(10);   // scale, tenths
    g_WriteByte(0xff); // alpha
    g_MessageEnd();
    Log("sf probe: TE 0x11 sent, sprite %d at (%.0f %.0f %.0f)", spriteIndex, at[0], at[1], at[2]);
}

// the explosion temp entity exactly the way GunBlast/SfLsgSprite writes it (four bytes after the sprite)
static void SfProbeTe3(int spriteIndex, const float* at)
{
    if (!g_MessageBegin || !g_WriteByte || !g_WriteShort || !g_WriteCoord || !g_MessageEnd)
    {
        Log("sf probe: no message functions");
        return;
    }
    g_MessageBegin(4 /* MSG_PVS */, 23 /* SVC_TEMPENTITY */, at, nullptr);
    g_WriteByte(3); // TE_EXPLOSION
    g_WriteCoord(at[0]);
    g_WriteCoord(at[1]);
    g_WriteCoord(at[2]);
    g_WriteShort(spriteIndex);
    g_WriteByte(10);  // scale
    g_WriteByte(15);  // framerate
    g_WriteByte(0);   // flags
    g_WriteByte(0);   // CSO's TE_EXPLOSION takes one more byte than Half-Life's (the drums' blast)
    g_MessageEnd();
    Log("sf probe: TE 3 sent, sprite %d at (%.0f %.0f %.0f)", spriteIndex, at[0], at[1], at[2]);
}

// sf_effect_test <1|2|3|4>: 1 TE 0x11 sprite, 2 TE 3 explosion, 3 entity + UTIL_SetOrigin, 4 entity raw.
// Everything lands 200 units in front of your eyes, logged with the `sf probe:` prefix.
static void CmdSfEffectTest()
{
    void* e = YourEdict();
    if (!e || !g_mpDelta || !g_pGlobals)
    {
        Con("sf_effect_test: no player yet\n");
        return;
    }
    const char* a = g_CmdArgv(1);
    int ch = a && *a ? atoi(a) : 0;
    if (ch < 1 || ch > 4)
    {
        Con("usage: sf_effect_test <1 TE 0x11 sprite | 2 TE explosion | 3 entity + UTIL_SetOrigin | 4 entity raw origin>\n");
        return;
    }
    int sprite = g_lsgSprite[0][LSG_FX_HIT]; // the Gravity Repulsor's hit sprite, precached with the drums
    if (!sprite || !SfLsgFxReady())
    {
        Con("sf_effect_test: this map's fx are not precached (load a map after botassist started, or restart it)\n");
        Log("sf probe: precache missing (sprite %d, ready %d)", sprite, SfLsgFxReady() ? 1 : 0);
        return;
    }
    unsigned char* pev = Vars(e);
    const float* org = (const float*)(pev + EV_ORIGIN);
    const float* eyeOfs = (const float*)(pev + SF_EV_VIEW_OFS);
    const float* fwd = (const float*)((DWORD)*g_pGlobals + 0x28); // gpGlobals->v_forward
    float at[3] = { org[0] + eyeOfs[0] + fwd[0] * 200.0f,
                    org[1] + eyeOfs[1] + fwd[1] * 200.0f,
                    org[2] + eyeOfs[2] + fwd[2] * 200.0f };
    switch (ch)
    {
    case 1: SfProbeTe11(sprite, e, at); break;
    case 2: SfProbeTe3(sprite, at); break;
    case 3: SfProbeEntity("models/ef_leapstrikegun_landing.mdl", at, true); break;
    case 4: SfProbeEntity("models/ef_leapstrikegun_landing.mdl", at, false); break;
    }
    Log("sf probe: channel %d at (%.0f %.0f %.0f), sprite %d", ch, at[0], at[1], at[2], sprite);
}

static void SfFxProbeCommands()
{
    if (auto add = (AddServerCommandFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_ADDSERVERCOMMAND])
    {
        bool have = false;
        int m = 0;
        for (CmdFunction* c = *(CmdFunction**)(g_hwLo + HW_CMD_LIST); c && m < 4096; c = c->next, m++)
        {
            if (!Readable(c, sizeof(*c)) || !Readable(c->name, 1))
                break;
            have |= !_stricmp(c->name, "sf_effect_test");
        }
        if (!have)
        {
            add("sf_effect_test", CmdSfEffectTest);
            // (v0.60: said only when the command is really added - this ran on every 2 s check,
            // 65 lines in one session, and told nothing new)
            Log("sf effects probe v1: sf_effect_test 1 (TE 0x11 sprite) 2 (TE explosion) 3 (entity + UTIL_SetOrigin) "
                "4 (entity raw origin)");
        }
    }
}
