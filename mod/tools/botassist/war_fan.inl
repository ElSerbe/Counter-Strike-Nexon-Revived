// ---------------------------------------------------------------- War Fan Mountainscape (issue #183)
// War Fan Mountainscape (item 9426, y25s3ironfan, knife index 105: models/v_y25s3ironfan.mdl) only idled: left and
// right click did nothing. Its helper (CKnifeHelperY25S3IronFan, vtable 0x1186cfb0, object 0x11c20838, registered for
// 0x69 at 0x102d7a40) is a half-stripped copy of the War Fan's (CKnifeHelperIronFan, vtable 0x11861eac, knife 49):
// the same 37 slots, but its attacks are gone - slot 7 (primary: 0x10d4a960 only looks up the knife data), slot 8
// (secondary: 0x10e2df10 only sets the delay), slots 9 and 10 (the swing's state machine and the hit, the War Fan's
// 0x10d7f4f0 / 0x10d7f7e0) are the do-nothing 0x10657840, and its Deploy and knockback slots (2, 13, 14, 17) read
// their values through a stripped getter (0x106444d0(0)) instead of the knife data. The War Fan's slots read
// everything through the weapon: its knife index (0x110974b0) for the models, sounds and animations, and that index's
// knife data (the interface at [0x121d3cfc], vfunc +0x1e8) for the damage, knockback and timings. So the Mountainscape's
// vtable gets the War Fan's slots 2, 7-10, 13, 14 and 17: it plays the War Fan's moves with its own models. Done only
// when the game has knife data for index 105 (else those slots would read a null pointer), and only when both vtables
// are the expected ones. Slot 30 (its data maker, "Y25S3IRONFAN") stays its own.
static const DWORD MP_VT_IRONFAN = 0x11861eac, MP_VT_Y25S3IRONFAN = 0x1186cfb0, MP_KNIFE_DATA_IFACE = 0x121d3cfc;
static const int WF_INDEX = 105, WF_BASE_INDEX = 49, WF_DATA_VFUNC = 0x1e8;
static const int WF_SLOTS[] = { 2, 7, 8, 9, 10, 13, 14, 17 };
static const DWORD WF_EXPECT_Y25S3[] = { 0x10e2de40, 0x10d4a960, 0x10e2df10, 0x10657840, 0x10657840, 0x10e2df50, 0x10e2e050, 0x10e2e100 };
static const DWORD WF_EXPECT_IRONFAN[] = { 0x10d7f130, 0x10d7f230, 0x10d7f380, 0x10d7f4f0, 0x10d7f7e0, 0x10d7f7f0, 0x10d7f8b0, 0x10d7f940 };
static int g_warFanFix = 0; // 0 not yet (retried), 2 done, -1 left as it is
static int g_warFanTries = 0;
static float g_warFanNext = 0;

typedef void*(__cdecl* WfIfaceFn)();
typedef void*(__fastcall* WfKnifeDataFn)(void* iface, void* edx, int index);

// the game's knife data for a knife index (what the War Fan's slots read), nullptr if none
static unsigned char* WfKnifeData(DWORD delta, int index)
{
    WfIfaceFn get = *(WfIfaceFn*)(MP_KNIFE_DATA_IFACE + delta);
    if (!get || !Readable((void*)get, 1))
        return nullptr;
    void* iface = get();
    if (!iface || !Readable(iface, 4))
        return nullptr;
    DWORD* vt = *(DWORD**)iface;
    if (!vt || !Readable(vt + WF_DATA_VFUNC / 4, 4))
        return nullptr;
    return (unsigned char*)((WfKnifeDataFn)vt[WF_DATA_VFUNC / 4])(iface, nullptr, index);
}

static void FixWarFan(DWORD delta)
{
    DWORD* vt = (DWORD*)(MP_VT_Y25S3IRONFAN + delta);
    DWORD* base = (DWORD*)(MP_VT_IRONFAN + delta);
    if (!Readable(vt, 0x50) || !Readable(base, 0x50))
    {
        g_warFanFix = -1;
        return;
    }
    if (vt[WF_SLOTS[1]] == base[WF_SLOTS[1]])
    {
        g_warFanFix = 2; // (already done)
        return;
    }
    for (int i = 0; i < (int)(sizeof(WF_SLOTS) / sizeof(WF_SLOTS[0])); i++)
        if (vt[WF_SLOTS[i]] != WF_EXPECT_Y25S3[i] + delta || base[WF_SLOTS[i]] != WF_EXPECT_IRONFAN[i] + delta)
        {
            Log("War Fan Mountainscape: the helpers' vtables aren't the expected ones (slot %d: %08lx / %08lx), left as it is",
                WF_SLOTS[i], vt[WF_SLOTS[i]] - delta, base[WF_SLOTS[i]] - delta);
            g_warFanFix = -1;
            return;
        }
    unsigned char* data = WfKnifeData(delta, WF_INDEX);
    unsigned char* baseData = WfKnifeData(delta, WF_BASE_INDEX);
    if (!data || !Readable(data, 0xa4))
    {
        if (++g_warFanTries >= 40)
        {
            Log("War Fan Mountainscape: the game has no knife data for index %d (War Fan's: %s), left as it is", WF_INDEX,
                baseData ? "there" : "none either");
            g_warFanFix = -1;
        }
        return;
    }
    DWORD old;
    if (!VirtualProtect(vt, 0x50, PAGE_READWRITE, &old))
    {
        g_warFanFix = -1;
        return;
    }
    // The War Fan's slots read its own fields: damage and reach of the first blow (+0x4, +0xc), its width (+0x7c), the knockbacks
    // (+0x84 to +0x90) and the second blow (+0x94, +0x98, +0x9c). Index 105's have other values there (3.5, 11.2, 1.0 where the War
    // Fan has 10, 3, 18; what the rest held is in the log line below), so it takes the War Fan's (#376). Untested in game (2026-12-28).
    static const int fields[] = { 0x4, 0xc, 0x7c, 0x84, 0x88, 0x8c, 0x90, 0x94, 0x98, 0x9c };
    float was[10] = {}, is[10] = {};
    if (baseData && Readable(baseData, 0xa4))
        for (int k = 0; k < 10; k++)
        {
            was[k] = *(float*)(data + fields[k]), is[k] = *(float*)(baseData + fields[k]);
            DWORD o;
            if (VirtualProtect(data + fields[k], 4, PAGE_READWRITE, &o))
                *(float*)(data + fields[k]) = is[k];
        }
    Log("War Fan Mountainscape: its data at 4, c, 7c, 84-9c was %g %g %g %g %g %g %g %g %g %g, now the War Fan's %g %g %g %g %g %g %g %g %g %g", was[0], was[1],
        was[2], was[3], was[4], was[5], was[6], was[7], was[8], was[9], is[0], is[1], is[2], is[3], is[4], is[5], is[6], is[7], is[8], is[9]);
    for (int s : WF_SLOTS)
        vt[s] = base[s];
    VirtualProtect(vt, 0x50, old, &old);
    g_warFanFix = 2;
    auto f = [](unsigned char* d, int ofs) { return d && Readable(d + ofs, 4) ? *(float*)(d + ofs) : -1.0f; };
    Log("War Fan Mountainscape: plays the War Fan's attacks with its own models (slots 2, 7-10, 13, 14, 17); knife data "
        "105: %d / %.2f %.2f %.2f %.2f, War Fan's 49: %d / %.2f %.2f %.2f %.2f",
        *(int*)(data + 0x38), f(data, 0x84), f(data, 0x88), f(data, 0x8c), f(data, 0x90),
        baseData && Readable(baseData + 0x38, 4) ? *(int*)(baseData + 0x38) : -1, f(baseData, 0x84), f(baseData, 0x88),
        f(baseData, 0x8c), f(baseData, 0x90));
}

// every frame (KnifeFixFrame): tried every 3 s until done (the knife data may be made after mp.dll loads)
static void WarFanFrame()
{
    if (g_warFanFix == 2 || g_warFanFix == -1 || !g_mpDelta)
        return;
    float now = Now();
    if (now < g_warFanNext && now > g_warFanNext - 10.0f)
        return;
    g_warFanNext = now + 3.0f;
    __try
    {
        FixWarFan(g_mpDelta);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("War Fan Mountainscape: exception 0x%08lx, left as it is", GetExceptionCode());
        g_warFanFix = -1;
    }
}
