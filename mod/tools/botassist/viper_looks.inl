// ---------------------------------------------------------------- Demonic Viper: the Frost Viper's code in its own colours
// Nexon's Demonic Viper and its LE (mods/nexon_weapons, on weapon_frostbite) do what the Frost Viper does (frostbite_fixes.inl):
// the special ammo that charges by itself, the orb (10), the ray (30), the coil, the barrier and the armor. Nexon's texts, their
// JSON and the clip of the shop say the same of both. Their effects and sounds are others, under the same names with "ex"/"exle":
//   - what the server puts in the world: FvArt() gives the name for the weapon it comes from;
//   - what each PC draws by itself (the ray, the shots' sounds, the mark over an enemy, the barrier and its bar): client.dll names
//     them in its code. Those places read our buffers instead (g_vlSites), filled before each use for the player it's about, who's
//     known by the model in the hands (p_frostbiteex*.mdl): so it works for hosts and guests alike.
// The bar under the crosshair is the time the barrier has left, as in Nexon's clip: full when special ammo is used, and down from there.
// The special ammo is the second number of the ammunition.
static const char* const FV_LOOK_NAMES[3] = { "frostbite", "frostbiteex", "frostbiteexle" };

static const char* FvArt(int look, const char* base)
{
    static std::map<std::string, std::string> known[3]; // (the engine keeps the pointers)
    if (look < 1 || look > 2)
        return base;
    auto it = known[look].find(base);
    if (it != known[look].end())
        return it->second.c_str();
    std::string name = base;
    bool sound = !_strnicmp(base, "weapons/", 8);
    size_t at = name.find("frostbite");
    if (at != std::string::npos)
        name.replace(at, 9, FV_LOOK_NAMES[sound ? 1 : look]); // (the LE sounds as the other)
    if ((at = name.find("_fx_loop_end")) != std::string::npos)
        name.replace(at, 12, "_fx_end");
    else if (sound && (at = name.find("_idle.wav")) != std::string::npos)
        name.replace(at, 9, "_idle1.wav");
    if (!GameFileExists(((sound ? "sound/" : "") + name).c_str()))
        name = base; // (Nexon made none: the sounds of the orb's hit)
    return known[look].emplace(base, name).first->second.c_str();
}

static void FvLooksPrecache(PrecacheFn model, PrecacheFn sound)
{
    for (int look = 1; look < 3; look++)
    {
        if (!GameFileExists((std::string("models/ef_") + FV_LOOK_NAMES[look] + "_projectile.mdl").c_str()))
            continue;
        for (const char* m : { "models/ef_frostbite_Amode.mdl", "models/ef_frostbite_projectile.mdl", "models/ef_frostbite_skill.mdl",
                               "models/ef_frostbite_shield.mdl", "models/ef_frostbite_shield02.mdl", "models/ef_frostbite_shoot_c.mdl",
                               "models/ef_frostbite_shoot_c02.mdl", "sprites/ef_frostbite_laser.spr", "sprites/ef_frostbite_debuff_exp.spr",
                               "sprites/ef_frostbite_bmode_exp.spr", "sprites/frostbite_attack.spr" })
        {
            const char* own = FvArt(look, m);
            if (own != m)
                model(own);
        }
        for (const char* s : { "weapons/frostbite-1.wav", "weapons/frostbite-2.wav", "weapons/frostbite-3.wav", "weapons/frostbite_idle.wav",
                               "weapons/frostbite_fx_loop.wav", "weapons/frostbite_fx_loop_end.wav", "weapons/frostbite_fx_exp.wav" })
        {
            const char* own = FvArt(look, s);
            if (own != s)
                sound(own);
        }
    }
}

// ---- this PC's drawing (client.dll, base 0x01900000)
struct VlSite { DWORD at; const char* base; }; // where the code has the name's address
static const VlSite g_vlSites[] = {
    { 0x204a683, "sprites/ef_frostbite_charge.spr" }, { 0x204a550, "weapons/frostbite_idle.wav" },
    { 0x25cae2a, "models/ef_frostbite_shield02.mdl" }, { 0x25cb5b2, "models/ef_frostbite_shield02.mdl" },
    { 0x25cbdf0, "sprites/ef_frostbite_laser.spr" }, { 0x25cbf3f, "models/ef_frostbite_shoot_c.mdl" },
    { 0x25cbf46, "models/ef_frostbite_shoot_c02.mdl" }, { 0x25cb44e, "sprites/frostbite_attack.spr" },
    { 0x25cb4db, "sprites/frostbite_attack.spr" }, { 0x25cb0dc, "weapons/frostbite-1.wav" }, { 0x25cb991, "weapons/frostbite-1.wav" },
    { 0x25cb1df, "weapons/frostbite-2.wav" }, { 0x25cbaa3, "weapons/frostbite-2.wav" }, { 0x25cbde0, "weapons/frostbite-3.wav" },
    { 0x25cabb8, "weapons/frostbite_fx_loop.wav" }, { 0x25cac23, "weapons/frostbite_fx_loop.wav" },
    { 0x25cb6c9, "weapons/frostbite_fx_loop_end.wav" }, { 0x25cb76b, "weapons/frostbite_fx_loop_end.wav" },
    { 0x29b3350, "sprites/frostbite_loop.webm" },
};
static const int VL_SITES = sizeof(g_vlSites) / sizeof(g_vlSites[0]);
static char g_vlLive[VL_SITES][64];
static DWORD g_vlDelta = 0;
static int g_vlNow = 0, g_vlGauge = 0, g_vlAimLook = 0, g_vlShield[65];
static unsigned char* g_vlAim = nullptr; // the crosshairs' owner
// #353: the brackets around the crosshair's circle are white pictures that the code tints blue, and each shot's sparks are the blue of
// the engine's palette (14). Theirs are the colour of the circle Nexon drew for each: orange, and violet the LE's
static const unsigned char VL_COLOURS[3][3] = { { 0, 0xcc, 0xff }, { 235, 181, 65 }, { 128, 78, 255 } };
static DWORD g_vlBrackets = 0xffffcc00; // (the crosshair's code reads it: red, green, blue, solid)
static const int VL_SPARKS = 24;        // two places of the palette nobody uses (white, the last of the 31), for the two
static const DWORD VL_PALETTE = 0x2e16cd0; // hw.dll (base 0x01d00000): three bytes a colour
typedef void(__cdecl* VlSparksFn)(float* pos, float* dir, int colour, int count, float speed, int low, int high);
static VlSparksFn g_vlSparksWas = nullptr;
static int g_vlSparksOf = 0;
static void __cdecl VlSparks(float* pos, float* dir, int colour, int count, float speed, int low, int high)
{
    g_vlSparksWas(pos, dir, colour == 14 && g_vlSparksOf ? VL_SPARKS + g_vlSparksOf - 1 : colour, count, speed, low, high);
}

// (once, and only when they're the white ones expected)
static bool VlPalette()
{
    static int ready = 0;
    if (!ready)
    {
        ready = -1;
        HMODULE hw = GetModuleHandleA("hw.dll");
        unsigned char* p = hw ? (unsigned char*)hw - 0x1d00000 + VL_PALETTE : nullptr;
        static const unsigned char blue[] = { 0, 170, 255, 255, 255, 255 }, white[] = { 255, 255, 255, 255, 255, 255 };
        DWORD old;
        if (p && Readable(p, 31 * 3) && !memcmp(p + 14 * 3, blue, 6) && !memcmp(p + VL_SPARKS * 3, white, 6) &&
            VirtualProtect(p + VL_SPARKS * 3, 6, PAGE_READWRITE, &old))
        {
            memcpy(p + VL_SPARKS * 3, VL_COLOURS[1], 6);
            ready = 1;
        }
        else
            Log("viper looks: the engine's palette isn't the one known: the Demonic Viper's sparks stay blue");
    }
    return ready > 0;
}
typedef void(__fastcall* VlEventFn)(void* manager, void* edx, void* args);
typedef int(__cdecl* VlMessageFn)(const char* name, int size, void* data);
typedef void(__cdecl* VlShieldFn)(void* effect, float frame, float now);
typedef void(__fastcall* VlMethodFn)(void* self);
static const DWORD VL_EVENT = 0x25caf30, VL_MESSAGE = 0x25cc440, VL_SHIELD = 0x25ca080, VL_FRAME = 0x25cc030, VL_DEPLOY = 0x25caed0,
                   VL_AIM = 0x2ac5950, VL_AIM_SLOT = 0x316a634, VL_MANAGER = 0x36d8080, VL_SURFACE = 0x2c7ce00;

static int VlModelIndex(const char* name)
{
    unsigned char* api = *(unsigned char**)(0x3a83aec + g_vlDelta);
    int(__cdecl * find)(const char*) = api ? *(int(__cdecl**)(const char*))(api + 0xc) : nullptr;
    return find ? find(name) : 0;
}

// what a player's Viper is, by the model others see in the hands (curstate.weaponmodel, 0x394)
static int VlLookOf(int player)
{
    unsigned char* (__cdecl * get)(int) = *(unsigned char*(__cdecl**)(int))(0x3a83a70 + g_vlDelta);
    unsigned char* e = get && player > 0 && player < 65 ? get(player) : nullptr;
    int model = e && Readable(e + 0x394, 4) ? *(int*)(e + 0x394) : 0;
    if (model > 0)
        for (int look = 1; look < 3; look++)
            if (VlModelIndex(look == 1 ? "models/p_frostbiteex.mdl" : "models/p_frostbiteexle.mdl") == model)
                return look;
    return 0;
}

static int VlMe()
{
    unsigned char* (__cdecl * local)() = *(unsigned char*(__cdecl**)())(0x3a83a68 + g_vlDelta);
    unsigned char* e = local ? local() : nullptr;
    return e ? *(int*)e : 0;
}

// The help at the side of the screen is of the weapon the Viper is made on: with a Demonic Viper in the hands of who plays here, the
// Frost Viper's texts are asked for by its own number
static bool FvGuideToken(std::string& key) // lower case, without "#"
{
    static const char FROST[] = "cso_combo_9214_";
    if (key.compare(0, sizeof(FROST) - 1, FROST) || !g_vlDelta || VlLookOf(VlMe()) <= 0)
        return false;
    key.replace(10, 4, "9950");
    return true;
}

static void VlUse(int look)
{
    if (look == g_vlNow)
        return;
    g_vlNow = look;
    for (int k = 0; k < VL_SITES; k++)
    {
        const char* name = FvArt(look, g_vlSites[k].base);
        size_t n = strlen(name);
        bool world = n > 4 && (!strcmp(name + n - 4, ".mdl") || !strcmp(name + n - 4, ".spr")) && !strstr(name, "_charge");
        if (n >= sizeof(g_vlLive[k]) || (look && world && !VlModelIndex(name)))
            name = g_vlSites[k].base; // (a host without it)
        strcpy_s(g_vlLive[k], name);
    }
}

// (a method of the manager, "ret 4": as a cdecl it left the stack one argument off, and the game crashed at the first shot of any
// Viper, the game's own too, 2026-12-23)
static void __fastcall VlEvent(void* manager, void* edx, void* args)
{
    int look = VlLookOf(*(int*)((unsigned char*)args + 4));
    VlUse(look);
    // the sparks of its bullets: the effects' table has ours while it draws
    unsigned char* api = look ? *(unsigned char**)(0x3a83ae8 + g_vlDelta) : nullptr;
    VlSparksFn* slot = api && Readable(api + 0xac, 4) && VlPalette() ? (VlSparksFn*)(api + 0xac) : nullptr;
    if (slot)
    {
        g_vlSparksWas = *slot;
        g_vlSparksOf = look;
        *slot = VlSparks;
    }
    ((VlEventFn)(VL_EVENT + g_vlDelta))(manager, edx, args);
    if (slot)
        *slot = g_vlSparksWas;
}

// 0, 1: the mark over an enemy, to its owner; 2-4: somebody's barrier (the second byte)
static int VlMessage(const char* name, int size, void* data)
{
    const unsigned char* b = (const unsigned char*)data;
    int player = b && size >= 2 && b[0] >= 2 ? b[1] : 0;
    int look = player ? VlLookOf(player) : VlLookOf(VlMe());
    if (player > 0 && player < 65)
    {
        if (b[0] == 3)
            g_vlShield[player] = look;
        look = g_vlShield[player]; // (it ends with what it began, whatever is in the hands by then)
    }
    VlUse(look);
    return ((VlMessageFn)(VL_MESSAGE + g_vlDelta))(name, size, data);
}

static void VlShield(void* effect, float frame, float now)
{
    int player = *(short*)((unsigned char*)effect + 0x3c);
    VlUse(player > 0 && player < 65 ? g_vlShield[player] : 0);
    ((VlShieldFn)(VL_SHIELD + g_vlDelta))(effect, frame, now);
}

static void __fastcall VlDeploy(void* manager)
{
    ((VlMethodFn)(VL_DEPLOY + g_vlDelta))(manager);
    VlUse(VlLookOf(VlMe())); // (the sound it hums with is asked for next)
}

// each frame with a Viper in the hands: the bar's pictures and the crosshair's
static void VlPictures(void* manager, int look)
{
    typedef void(__fastcall * SetImageFn)(void* image, void* edx, const char* name, int length);
    typedef void*(__cdecl * SurfaceFn)();
    typedef void(__fastcall * SetTextureFn)(void* surface, void* edx, int id, const char* name, int filter, int again, int, int); // (without "again" one that has a picture keeps it)
    auto picture = [&](const char* base) -> const char* {
        static std::map<std::string, std::string> names;
        std::string own = base;
        own.replace(own.find("frostbite"), 9, FV_LOOK_NAMES[look]);
        if (look && !GameFileExists((own + ".tga").c_str()))
            own = base;
        return names.emplace(own, own).first->second.c_str();
    };
    unsigned char* panel = manager ? *(unsigned char**)((unsigned char*)manager + 4) : nullptr;
    if (panel && g_vlGauge != look)
    {
        g_vlGauge = look;
        static const struct { int at; const char* name; } parts[] = { { 0xb8, "sprites/frostbite_gauge_bg" }, { 0xbc, "sprites/frostbite_gauge_bg2" },
                                                                      { 0xc4, "sprites/frostbite_gauge" } };
        for (auto& p : parts)
            if (void* image = *(void**)(panel + p.at))
            {
                const char* name = picture(p.name);
                ((SetImageFn)(*(void***)image)[0x280 / 4])(image, nullptr, name, (int)strlen(name));
            }
    }
    if (g_vlAim && g_vlAimLook != look)
    {
        g_vlAimLook = look;
        if (void* surface = ((SurfaceFn)(VL_SURFACE + g_vlDelta))())
            ((SetTextureFn)(*(void***)surface)[0x128 / 4])(surface, nullptr, *(int*)(g_vlAim + 0x28), picture("sprites/frostbite_aim_default1"), 1, 1, 0, 1);
    }
}

static void __fastcall VlFrame(void* manager)
{
    int look = VlLookOf(VlMe());
    VlUse(look);
    g_vlBrackets = 0xff000000 | VL_COLOURS[look][2] << 16 | VL_COLOURS[look][1] << 8 | VL_COLOURS[look][0];
    __try { VlPictures(manager, look); }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static bool told = false;
        if (!told)
            Log("viper looks: exception 0x%08lX with the bar's pictures", GetExceptionCode());
        told = true;
    }
    ((VlMethodFn)(VL_FRAME + g_vlDelta))(manager);
}

static void __fastcall VlAim(void* self)
{
    ((VlMethodFn)(VL_AIM + g_vlDelta))(self);
    g_vlAim = (unsigned char*)self;
    g_vlAimLook = 0;
}

static void FixViperClient(HMODULE client)
{
    DWORD delta = (DWORD)client - 0x1900000;
    struct Patch { DWORD at, was, now; };
    std::vector<Patch> patches;
    for (int k = 0; k < VL_SITES; k++)
        if (!Readable((void*)(g_vlSites[k].at + delta), 4) || !Readable(*(void**)(g_vlSites[k].at + delta), 48) ||
            strcmp(*(const char**)(g_vlSites[k].at + delta), g_vlSites[k].base))
        {
            Log("viper looks: client.dll isn't the one known at 0x%08lX: the Demonic Viper keeps the Frost Viper's effects", g_vlSites[k].at);
            return;
        }
        else
            patches.push_back({ g_vlSites[k].at, *(DWORD*)(g_vlSites[k].at + delta), (DWORD)g_vlLive[k] });
    auto call = [&](DWORD at, DWORD fn, void* ours) { patches.push_back({ at + 1, fn - (at + 5), (DWORD)ours - (at + delta + 5) }); };
    call(0x2052970, VL_EVENT, (void*)VlEvent);
    call(0x204a5e2, VL_FRAME, (void*)VlFrame);
    call(0x204a537, VL_DEPLOY, (void*)VlDeploy);
    for (DWORD at : { 0x25ca534UL, 0x25cc4e8UL })
        patches.push_back({ at, VL_MESSAGE + delta, (DWORD)VlMessage });
    for (DWORD at : { 0x25caec4UL, 0x25cb64fUL })
        patches.push_back({ at, VL_SHIELD + delta, (DWORD)VlShield });
    patches.push_back({ VL_AIM_SLOT, VL_AIM + delta, (DWORD)VlAim });
    // the brackets' colour (0x02ac1030). Was: mov [ebp-10h],0ffffcc00h; mov ecx,0fff13ae6h; cmove ecx,[ebp-10h] (the second colour
    // is for when it's on somebody). Now the first one is read from here
    unsigned char now[16] = { 0xb9, 0xe6, 0x3a, 0xf1, 0xff, 0x0f, 0x44, 0x0d, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90 };
    static const unsigned char was[16] = { 0xc7, 0x45, 0xf0, 0x00, 0xcc, 0xff, 0xff, 0xb9, 0xe6, 0x3a, 0xf1, 0xff, 0x0f, 0x44, 0x4d, 0xf0 };
    *(DWORD*)(now + 8) = (DWORD)&g_vlBrackets;
    for (int k = 0; k < 16; k += 4)
        patches.push_back({ 0x2ac1136UL + k, *(const DWORD*)(was + k), *(DWORD*)(now + k) });
    for (auto& p : patches)
        if (!Readable((void*)(p.at + delta), 4) || *(DWORD*)(p.at + delta) != p.was)
        {
            Log("viper looks: client.dll isn't the one known at 0x%08lX: the Demonic Viper keeps the Frost Viper's effects", p.at);
            return;
        }
    g_vlDelta = delta;
    g_vlNow = -1;
    for (int k = 0; k < VL_SITES; k++)
        strcpy_s(g_vlLive[k], g_vlSites[k].base);
    g_vlNow = g_vlGauge = 0;
    g_vlAim = nullptr;
    for (auto& p : patches)
    {
        DWORD old;
        if (VirtualProtect((void*)(p.at + delta), 4, PAGE_EXECUTE_READWRITE, &old))
        {
            *(DWORD*)(p.at + delta) = p.now;
            VirtualProtect((void*)(p.at + delta), 4, old, &old);
        }
    }
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    Log("viper looks: the Demonic Viper draws its own effects");
}
