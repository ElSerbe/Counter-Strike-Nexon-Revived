// ---------------------------------------------------------------- the Female Normal Zombie's voice (item 9989, #340)
// The look "ladynormal" of Nexon's last updates came with eight sounds of her own (sound/zombi/ladynormal_*.wav, in
// Data/newcso.nar), and nothing in this game's code names them: a zombie's sounds go by its class, and the look doesn't change
// it, so she hurt, died and healed with the man's voice.
//   - hurt, dying, idle and catching somebody: mp.dll says them with the engine's EmitSound (its g_engfuncs, 31). The one of
//     somebody whose "model" is hers is changed there for hers, for everybody who hears it
//   - healing: client.dll plays it by itself for the zombie of this PC (0x02a463d0, 0x02a476a0), with the engine's
//     PlaySoundByName (its table at 0x03a83b88)
// Without the files (Nexon's content not downloaded yet) the game's are heard, as before.
// Her pictures came too: the portrait at the bottom left (mod_portrait.inl) and the one of the zombie menu and of the row of abilities.
// The client asks for this one by the class (resource/zombi/ZombieType_defaultzb), once, before anybody has logged in, and keeps it:
// so it's the asking (the fifth of vgui's image manager, client's 0x03e3b380) that's answered with hers, for whoever wears the
// look: the server says who does (GET /api/moditems, "skins"), and their model once they're one.
static const int LZ_EMIT = 31; // pfnEmitSound in enginefuncs_t
static const DWORD LZ_CLIENT_PLAY = 0x03a83b88;
static const struct { const char *game, *hers; } LZ_VOICE[] = {
    { "zombi/Zombi_Hurt_01.wav", "zombi/ladynormal_hurt1.wav" },         { "zombi/Zombi_Hurt_02.wav", "zombi/ladynormal_hurt2.wav" },
    { "zombi/Zombi_Death_1.wav", "zombi/ladynormal_death1.wav" },        { "zombi/Zombi_Death_2.wav", "zombi/ladynormal_death2.wav" },
    { "zombi/Zombi_Pre_idle_1.wav", "zombi/ladynormal_pre_idle_1.wav" }, { "zombi/Zombi_Pre_idle_2.wav", "zombi/ladynormal_pre_idle_2.wav" },
    { "zombi/Zombi_Pressure.wav", "zombi/ladynormal_pressure.wav" },
};
static bool g_lzReady = false; // this map's: they're among its sounds
static EmitSoundFn g_lzEmit;
typedef void(__cdecl* LzPlayFn)(const char* sound, float volume, int pitch);
static LzPlayFn g_lzPlay;

static bool LzLook(const char* model) { return model && !_strnicmp(model, "ladynormal", 10); }

static std::mutex g_lzLock;
static std::set<std::string> g_lzWearers; // their names
static const int LZ_ITEM = 9989;

static bool LzLocalLook() // this PC's player has her model on
{
    __try
    {
        const char* model = *(const char**)(MPO_MODELS + g_mpoClient + *(int*)(MPO_LOCAL + g_mpoClient) * 0x18);
        return g_mpoClient && LzLook(model);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static const DWORD LZ_IMAGES = 0x03e3b380;
static const int LZ_GET_IMAGE = 5;
typedef void*(__fastcall* LzImageFn)(void* self, void* edx, const char* name, int filtered, int other);
static LzImageFn g_lzImage;
static bool LzIcon(const char* name);

static void* __fastcall HookedLzImage(void* self, void* edx, const char* name, int filtered, int other)
{
    return g_lzImage(self, edx, name && LzIcon(name) ? "resource/zombi/ZombieType_ladynormal" : name, filtered, other);
}

static void LzHookImages()
{
    HMODULE client = GetModuleHandleA("client.dll");
    if (g_lzImage || !client || !g_mpoHud /* (it's the client we know) */)
        return;
    __try
    {
        void*** images = *(void****)(LZ_IMAGES + VcDelta(client));
        DWORD old;
        if (!images || !VirtualProtect(&(*images)[LZ_GET_IMAGE], sizeof(void*), PAGE_EXECUTE_READWRITE, &old))
            return;
        g_lzImage = (LzImageFn)(*images)[LZ_GET_IMAGE];
        (*images)[LZ_GET_IMAGE] = (void*)HookedLzImage;
        VirtualProtect(&(*images)[LZ_GET_IMAGE], sizeof(void*), old, &old);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("female zombie: the client's pictures aren't where they were");
    }
}

// from the watcher
static void LzAsk()
{
    static DWORD next = 0;
    LzHookImages();
    if ((int)(GetTickCount() - next) < 0 || !g_mhHw)
        return;
    next = GetTickCount() + 20000;
    std::string text = HttpGet(L"/api/moditems");
    Jv root;
    const char* at = text.c_str();
    const Jv* list = JvParse(at, text.c_str() + text.size(), root, 0) ? root.get("players") : nullptr;
    if (!list)
        return;
    std::set<std::string> names;
    for (auto& p : list->a)
        if (const Jv* all = p.get("skins"))
            for (auto& n : all->a)
                if ((int)n.n == LZ_ITEM)
                    names.insert(p.str("name"));
    std::lock_guard<std::mutex> hold(g_lzLock);
    g_lzWearers.swap(names);
}

// the picture of the ordinary zombie, asked for by somebody who wears hers
static bool LzIcon(const char* name)
{
    size_t n = strlen(name);
    if (n < 20 || _stricmp(name + n - 20, "zombietype_defaultzb") || !g_mhHw)
        return false;
    static int there = -1;
    if (there < 0)
        there = GameFileExists("resource/zombi/zombietype_ladynormal.tga");
    if (!there)
        return false;
    int who = MhHw<int>(MH_LOCAL);
    if (who < 0 || who >= 64)
        return false;
    const char* me = (const char*)(0x0621acc0 + g_mhHw) + who * MH_PLAYER_SIZE; // cl.players[].name
    std::lock_guard<std::mutex> hold(g_lzLock);
    bool hers = LzLocalLook() || (memchr(me, 0, 64) && g_lzWearers.count(me));
    static int told = 0;
    if (told++ < 6)
        Log("zombie menu: the ordinary zombie's picture asked for (%s)", hers ? "the female one's given" : g_lzWearers.empty() ? "nobody wears the female one's look" : "this player doesn't wear the female one's look");
    return hers;
}

static bool LzHers(void* e)
{
    __try
    {
        ClInfoValueFn value = *(ClInfoValueFn*)(CL_INFO_VALUE + g_mpDelta);
        if (!e || *(int*)e || !value || !g_GetInfoKeyBuffer || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
            return false;
        char* info = g_GetInfoKeyBuffer(e);
        return info && LzLook(value(info, "model"));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void HookedLzEmit(void* edict, int channel, const char* sample, float vol, float attn, int flags, int pitch)
{
    if (g_lzReady && sample && !strncmp(sample, "zombi/Zombi_", 12))
        for (auto& v : LZ_VOICE)
            if (!strcmp(sample, v.game))
            {
                if (LzHers(edict))
                {
                    static bool told = false;
                    if (!told)
                        Log("female zombie: her own voice (%s)", v.hers);
                    told = true;
                    sample = v.hers;
                }
                break;
            }
    g_lzEmit(edict, channel, sample, vol, attn, flags, pitch);
}

// from the map's precache (custom_weapons.inl). A new sound after the map's start stops the server: `again` only says the same ones
static void LzPrecache(PrecacheFn sound, bool again)
{
    if (!again)
    {
        g_lzReady = ZombieMode(GameMode()) || GameMode() == 14 || GameMode() == 30;
        for (auto& v : LZ_VOICE)
            g_lzReady = g_lzReady && GameFileExists((std::string("sound/") + v.hers).c_str());
    }
    if (g_lzReady)
        for (auto& v : LZ_VOICE)
            sound(v.hers);
}

static void InstallFemaleZombieServer()
{
    void** slot = &((void**)(MP_ENGFUNCS + g_mpDelta))[LZ_EMIT];
    DWORD old;
    if (!Readable(slot, 4) || !*slot || *slot == (void*)HookedLzEmit || !VirtualProtect(slot, 4, PAGE_READWRITE, &old))
        return;
    g_lzEmit = (EmitSoundFn)*slot;
    *slot = (void*)HookedLzEmit;
    VirtualProtect(slot, 4, old, &old);
}

static void __cdecl HookedLzPlay(const char* sound, float volume, int pitch)
{
    if (sound && !strncmp(sound, "zombi/Zombi_Heal", 16) && (!strcmp(sound + 16, ".wav") || !strcmp(sound + 16, "_Female.wav")))
    {
        int who = g_mhHw ? MhHw<int>(MH_LOCAL) : -1;
        const char* model = who >= 0 && who < 64 ? &MhHw<char>(MH_MODEL) + who * MH_PLAYER_SIZE : nullptr;
        static int there = -1;
        if (model && LzLook(model))
        {
            if (there < 0)
                there = GameFileExists("sound/zombi/ladynormal_heal.wav");
            if (there)
            {
                static bool told = false;
                if (!told)
                    Log("female zombie: her own healing sound");
                told = true;
                sound = "zombi/ladynormal_heal.wav";
            }
        }
    }
    g_lzPlay(sound, volume, pitch);
}

static void InstallFemaleZombieClient(HMODULE client)
{
    void** slot = client ? (void**)(LZ_CLIENT_PLAY + VcDelta(client)) : nullptr;
    DWORD old;
    bool ok = slot && !g_lzPlay && Readable(slot, 4) && *slot && VirtualProtect(slot, 4, PAGE_READWRITE, &old);
    if (ok)
    {
        g_lzPlay = (LzPlayFn)*slot;
        *slot = (void*)HookedLzPlay;
        VirtualProtect(slot, 4, old, &old);
    }
    Log("female zombie: the healing sound %s", ok ? "ok" : "NOT set");
}
