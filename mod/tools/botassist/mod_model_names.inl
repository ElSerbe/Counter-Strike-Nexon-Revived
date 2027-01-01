// ---------------------------------------------------------------- the model of a mod's character reaches the players' PCs
// Which model each player has goes from the server to everybody as a number: hw.dll changes the "model" of a player's info for its
// place in the game's list of characters. A name that isn't in it becomes 0, "urban", so a mod's character was seen as the Seal
// Team 6 (alive and dead), and what goes by that name on each PC (mod_hands.inl, the voices of mod_characters.inl) didn't find it:
// the Postal Dude in cs_assault, 2026-12-23. Nexon's last four characters (new_characters.inl) aren't in it either. The PCs take a
// whole name too (what doesn't start with "!"). There are two messages:
//   - the whole info, 0x02482ad0 (SV_FullClientUpdate): copies it and puts "!<number>" as the model. With one of those
//     characters that isn't done, and the name goes as it is
//   - only the number (svc 0x3c), which 0x0243f7d0 (pfnSetClientKeyValue) asks for when the model changes, with the byte
//     at +0xafb4 of the client. For one of those, the whole info is asked for instead (+0xa398, now: +0xa39c)
// Read in the game: the server had "postal_dude" and the client "urban", with the number 0.
// And the zombie modes (mp 0x10920920, 0x10664120, 0x1089abb0...) compare the player's model with their class's at every frame and
// put the class's back: the mod's character lasted a frame of each quarter of a second, and the class was seen. That one is left out
// while somebody has a mod's character on; any other (a zombie's, another class) goes through. Seen in the game, 2026-12-23.
static const DWORD MMN_SET = 0x02482b74 /* its call to Info_SetValueForKey with "!<number>" */, MMN_VALUE = 0x02426b90, MMN_KEY = 0x0243f7d0, MMN_CLIENTS = 0x042862e4, MMN_MAX = 0x042862e8;
static const int MMN_CLIENT_SIZE = 0xaff0, MMN_NUMBER_WAITS = 0xafb4, MMN_INFO_WAITS = 0xa398, MMN_INFO_AT = 0xa39c;
typedef void(__cdecl* MmnSetFn)(char* info, const char* key, const char* value, int size);
typedef void(__cdecl* MmnKeyFn)(int player, char* info, const char* key, const char* value);
static MmnSetFn g_mmnSet = nullptr;
static MmnKeyFn g_mmnKey = nullptr;
static DWORD g_mmnHw = 0;

static bool MmnNotListed(const char* model)
{
    if (!model || !*model)
        return false;
    for (auto& c : g_nchAll)
        if (c.here && !_stricmp(c.res, model))
            return true;
    if (MzGames(model))
        return true;
    for (auto& d : g_clDefs)
        if (d.kind == CL_CHARACTER && !_stricmp(d.key.c_str(), model))
            return true;
    return false;
}

static void __cdecl MmnSetModel(char* info, const char* key, const char* value, int size)
{
    const char* now = ((const char*(__cdecl*)(const char*, const char*))(MMN_VALUE + g_mmnHw))(info, "model");
    if (MmnNotListed(now))
        return;
    g_mmnSet(info, key, value, size);
}

static bool MmnPutsBack(int player, char* info, const char* value)
{
    if (player < 1 || player > 64 || !info || !value)
        return false;
    const ClPlayer& p = g_clPlayers[player];
    if (p.shownKey.empty() || p.ownKey.empty() || _stricmp(value, p.ownKey.c_str()))
        return false;
    const char* now = ((const char*(__cdecl*)(const char*, const char*))(MMN_VALUE + g_mmnHw))(info, "model");
    return now && !_stricmp(now, p.shownKey.c_str());
}

static void __cdecl HookedMmnKey(int player, char* info, const char* key, const char* value)
{
    if (key && !strcmp(key, "model") && MmnPutsBack(player, info, value))
        return;
    g_mmnKey(player, info, key, value);
    if (!key || strcmp(key, "model") || !MmnNotListed(value) || player < 1 || player > *(int*)(MMN_MAX + g_mmnHw))
        return;
    unsigned char* client = *(unsigned char**)(MMN_CLIENTS + g_mmnHw);
    if (!client || !client[(player - 1) * MMN_CLIENT_SIZE + MMN_NUMBER_WAITS]) // (it had that one already)
        return;
    client += (player - 1) * MMN_CLIENT_SIZE;
    client[MMN_NUMBER_WAITS] = 0;
    *(int*)(client + MMN_INFO_WAITS) = 1;
    *(float*)(client + MMN_INFO_AT) = 0;
}

static void InstallModModelNames()
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw || g_mmnSet)
        return;
    g_mmnHw = VcDelta(hw);
    static const unsigned char call[] = { 0xe8, 0x97, 0x3c, 0xfa, 0xff, 0x83, 0xc4, 0x20 }, // call Info_SetValueForKey; add esp, 20h
        value[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0x88, 0x00, 0x00, 0x00 }, key[] = { 0x55, 0x8b, 0xec, 0x57, 0x8b, 0x7d, 0x0c, 0x81, 0xff },
        number[] = { 0xc6, 0x80, 0xb4, 0xaf, 0x00, 0x00, 0x00 },  // mov byte ptr [eax + 0afb4h], 0
        waits[] = { 0x83, 0xb8, 0x98, 0xa3, 0x00, 0x00, 0x00 };   // cmp dword ptr [eax + 0a398h], 0
    auto is = [](DWORD at, const unsigned char* code, int n) { return Readable((void*)(at + g_mmnHw), n) && !memcmp((void*)(at + g_mmnHw), code, n); };
    DWORD old;
    unsigned char* site = (unsigned char*)(MMN_SET + g_mmnHw);
    bool ok = is(MMN_SET, call, sizeof(call)) && is(MMN_VALUE, value, sizeof(value)) && is(0x02488953, number, sizeof(number)) && is(0x0248895f, waits, sizeof(waits)) &&
              VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
    ok = ok && VcHook(MMN_KEY + g_mmnHw, key, sizeof(key), 7, (void*)HookedMmnKey, (void**)&g_mmnKey);
    if (ok)
    {
        g_mmnSet = (MmnSetFn)(site + 5 + *(int*)(site + 1));
        *(int*)(site + 1) = (int)((unsigned char*)MmnSetModel - (site + 5));
        VirtualProtect(site, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, 5);
    }
    Log("mod models: %s", ok ? "their names go whole to every player" : "hw.dll isn't the expected one: the mods' characters and Nexon's last four look like the Seal Team 6");
}
