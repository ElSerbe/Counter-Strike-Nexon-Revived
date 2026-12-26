// ---------------------------------------------------------------- the portrait of a mod's character, at the bottom left of the screen
// client.dll reads it from resource/hud/portrait/hud_<the player's model>, and again only when the number of the class changes. After
// being the Human Hero the class is back at once and the mod's model a moment later, so what was read was the portrait of the class
// it's on (the Seal Team 6), and it stayed until the next change of class (#325). It's read again too when the player's model
// becomes, or stops being, a mod's character, or the Female Normal Zombie's (#340: her class is the ordinary zombie's). Two places do it: 0x02aa5380, the ordinary HUD (the class it was read for at +0xe0; of
// whoever is seen: this PC's player, or the one watched), and 0x0281b770, with the player at +0x6c and the class at +0x70.
static const DWORD MPO_HUD = 0x02aa5380, MPO_ZOMBIE = 0x02aa5d10, MPO_DRAW = 0x0281b770, MPO_MODELS = 0x03de89c8 /* the players' model names, 0x18 bytes each */;
static const DWORD MPO_LOCAL = 0x03b46690, MPO_WATCHING = 0x039e6540, MPO_WATCHED = 0x039e6544;
typedef bool(__fastcall* MpoHudFn)(unsigned char* hud, void* edx, void* name);
typedef void(__fastcall* MpoDrawFn)(unsigned char* hud, void* edx);
static MpoHudFn g_mpoHud = nullptr;
static MpoHudFn g_mpoZombie = nullptr;
static MpoDrawFn g_mpoDraw = nullptr;
static DWORD g_mpoClient = 0;
struct MpoSeen
{
    int who = 0;
    char model[64] = "";
};
static MpoSeen g_mpoSeen[2];

static bool LzLook(const char* model); // female_zombie.inl
static bool MpoOurs(const char* model)
{
    if (LzLook(model))
        return true;
    for (auto& d : g_clDefs)
        if (d.kind == CL_CHARACTER && !_stricmp(d.key.c_str(), model))
            return true;
    return false;
}

static void MpoCheck(MpoSeen& seen, int who, int* readFor)
{
    if (who < 1 || who > 64)
        return;
    const char* model = *(const char**)(MPO_MODELS + g_mpoClient + who * 0x18);
    if (!model || (who == seen.who && !strncmp(seen.model, model, sizeof(seen.model) - 1)))
        return;
    if (who != seen.who || MpoOurs(model) || MpoOurs(seen.model))
        *readFor = -1;
    seen.who = who;
    strncpy_s(seen.model, model, _TRUNCATE);
}

static void SafeMpoCheck(int place, unsigned char* hud)
{
    __try
    {
        if (place)
            MpoCheck(g_mpoSeen[1], *(int*)(hud + 0x6c), (int*)(hud + 0x70));
        else
            MpoCheck(g_mpoSeen[0], *(int*)((*(int*)(MPO_WATCHING + g_mpoClient) ? MPO_WATCHED : MPO_LOCAL) + g_mpoClient), (int*)(hud + 0xe0));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// which picture was asked for (`name`: the client's own std::string, 24 bytes)
static void SafeMpoTell(void* name)
{
    static int told = 0;
    if (told >= 30)
        return;
    __try
    {
        const char* s = *(unsigned*)((char*)name + 20) > 15 ? *(const char**)name : (const char*)name;
        if (told++ < 30)
            Log("portrait: %.100s", s);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static bool __fastcall HookedMpoHud(unsigned char* hud, void* edx, void* name)
{
    SafeMpoCheck(0, hud);
    bool read = g_mpoHud(hud, edx, name);
    if (read)
        SafeMpoTell(name);
    return read;
}

// A zombie's portrait (0x02aa5d10) goes by the zombie's class (at +0xe4), not by the model: the ordinary zombie's is "normalzombie",
// or "normalzombie_host". Hers has her own, with the same two.
static bool SafeMpoLady(unsigned char* hud)
{
    static bool was = false;
    __try
    {
        int who = *(int*)((*(int*)(MPO_WATCHING + g_mpoClient) ? MPO_WATCHED : MPO_LOCAL) + g_mpoClient);
        bool is = who > 0 && who <= 64 && LzLook(*(const char**)(MPO_MODELS + g_mpoClient + who * 0x18));
        if (is != was)
            *(short*)(hud + 0xe4) = -1;
        was = is;
        return is;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void SafeMpoLadyName(void* name)
{
    __try
    {
        unsigned &len = *(unsigned*)((char*)name + 16), most = *(unsigned*)((char*)name + 20);
        char* s = most > 15 ? *(char**)name : (char*)name;
        const char* hers = strstr(s, "_host") ? "resource/Hud/Portrait/hud_ladynormal_host" : "resource/Hud/Portrait/hud_ladynormal";
        size_t n = strlen(hers);
        if (strstr(s, "/hud_normalzombie") && n <= most)
        {
            memcpy(s, hers, n + 1);
            len = (unsigned)n;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static bool __fastcall HookedMpoZombie(unsigned char* hud, void* edx, void* name)
{
    static int there = -1;
    bool hers = SafeMpoLady(hud), read = g_mpoZombie(hud, edx, name);
    if (read && hers)
    {
        if (there < 0)
            there = GameFileExists("resource/hud/portrait/hud_ladynormal.tga");
        if (there)
            SafeMpoLadyName(name);
    }
    if (read)
        SafeMpoTell(name);
    return read;
}

static void __fastcall HookedMpoDraw(unsigned char* hud, void* edx)
{
    SafeMpoCheck(1, hud);
    g_mpoDraw(hud, edx);
}

static void InstallModPortrait(HMODULE client)
{
    if (g_mpoHud || g_mpoDraw)
        return;
    g_mpoClient = VcDelta(client);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 };
    if (!VcHook(MPO_HUD + g_mpoClient, code, sizeof(code), 5, (void*)HookedMpoHud, (void**)&g_mpoHud)
        || !VcHook(MPO_ZOMBIE + g_mpoClient, code, sizeof(code), 5, (void*)HookedMpoZombie, (void**)&g_mpoZombie)
        || !VcHook(MPO_DRAW + g_mpoClient, code, sizeof(code), 5, (void*)HookedMpoDraw, (void**)&g_mpoDraw))
        Log("mod portraits: client.dll isn't the expected one");
}
