// ---------------------------------------------------------------- the mods' weapons by their name in a kill's panel
// "Enemy Death: Kofi / Distance 1m / *Damage (Seal Knife): 102": client.dll writes it when the KillInfo message comes (0x02a5d9e0), with
// the names of the weapons the message says, and a mod's weapon travels as its carrier (Viper Fang was a "Seal Knife"). While that
// message is read, the two questions it asks are answered here: the name of the weapon of this PC's player (vtable +0x90 of the
// object of 0x03a83bdc) and the item of who killed them (+0x10 of the one of 0x03a83bf0), whose name is asked to the item.
static const DWORD KP_MESSAGE = 0x02a5d9e0, KP_NAMES = 0x03a83bdc, KP_ITEMS = 0x03a83bf0;
typedef int(__cdecl* KpMessageFn)(const char* name, int size, void* data);
typedef const wchar_t*(__fastcall* KpNameFn)(void* self, void* edx, int weapon);
typedef void*(__fastcall* KpItemFn)(void* self, void* edx, int weapon);
static KpMessageFn g_kpMessage;
static KpNameFn g_kpName;
static KpItemFn g_kpItem;
static int g_kpOther = 0; // while the message is read: the other player
static bool g_kpIn = false;
static wchar_t g_kpMine[64], g_kpTheirs[64];

// the mod's weapon among those carried that travels as that number: the client's of the weapon, or its item's
static const MiItem* KpFind(const std::map<int, const MiItem*>& carried, int number)
{
    for (auto& c : carried)
        if (number > 0 && (c.first == number || c.second->base == number || c.second->weapon == number))
            return c.second;
    return nullptr;
}

static bool KpTitle(const MiItem* m, wchar_t* out)
{
    return m && MultiByteToWideChar(CP_UTF8, 0, Utf8Cut(m->title, 60).c_str(), -1, out, 63) > 0;
}

static const wchar_t* KpMineName(int weapon)
{
    const MiItem* m = KpFind(g_mpMine, weapon);
    static int told = 0;
    if (told < 5 && !g_mpMine.empty())
        told++, Log("kill panel: this player's weapon %d: %s", weapon, m ? m->title.c_str() : "the game's own");
    return KpTitle(m, g_kpMine) ? g_kpMine : nullptr;
}

static bool KpTheirName(int weapon)
{
    const MiItem* m = nullptr;
    if (MpHosted())
    {
        std::map<int, const MiItem*> carried;
        MpCarriedBy(g_kpOther, carried);
        m = KpFind(carried, weapon);
    }
    else if ((m = MpInHands(g_kpOther)) && MpClientId(*m) != weapon && m->base != weapon)
        m = nullptr;
    static int told = 0;
    if (told < 5 && m)
        told++, Log("kill panel: weapon %d of player %d: %s", weapon, g_kpOther, m->title.c_str());
    return KpTitle(m, g_kpTheirs);
}

static const wchar_t* __fastcall HookedKpName(void* self, void* edx, int weapon)
{
    if (g_kpIn)
        __try
        {
            if (const wchar_t* name = KpMineName(weapon))
                return name;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    return g_kpName(self, edx, weapon);
}

// what stands for the item of a mod's weapon there: only its name is asked (+0xc), with the paint and the enhancement (+8: which one)
static int __fastcall KpZero(void*, void*)
{
    return 0;
}
static const wchar_t* __fastcall KpItemName(void*, void*, void*)
{
    return g_kpTheirs;
}
static void* g_kpFakeTable[4] = { (void*)KpZero, (void*)KpZero, (void*)KpZero, (void*)KpItemName };
static void* g_kpFake[4] = { g_kpFakeTable };

static void* __fastcall HookedKpItem(void* self, void* edx, int weapon)
{
    if (g_kpIn)
        __try
        {
            if (KpTheirName(weapon))
                return g_kpFake;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    return g_kpItem(self, edx, weapon);
}

static bool KpSlot(DWORD getter, int offset, void* hook, void** original)
{
    void*(__cdecl * get)() = *(void*(__cdecl**)())(getter + g_mpClient);
    void** object = get ? (void**)get() : nullptr;
    DWORD old;
    if (!object || !Readable(object, 4) || !Readable(*object, offset + 4))
        return false;
    void** slot = (void**)((char*)*object + offset);
    if (*slot == hook)
        return true;
    if (!VirtualProtect(slot, 4, PAGE_EXECUTE_READWRITE, &old))
        return false;
    *original = *slot;
    *slot = hook;
    VirtualProtect(slot, 4, old, &old);
    return true;
}

static int __cdecl HookedKpMessage(const char* name, int size, void* data)
{
    static int ready = 0; // (the two objects are there by the first message)
    const unsigned char* b = (const unsigned char*)data;
    if (b && size >= 7 && b[0] != 1 && b[0] != 2 && MiAny())
    {
        if (!ready)
        {
            ready = KpSlot(KP_NAMES, 0x90, (void*)HookedKpName, (void**)&g_kpName) && KpSlot(KP_ITEMS, 0x10, (void*)HookedKpItem, (void**)&g_kpItem) ? 1 : -1;
            Log("kill panel: %s", ready > 0 ? "the mods' weapons go by their name" : "the client's names aren't where they were");
        }
        g_kpOther = (b[1] & 0x1f) + 1;
        g_kpIn = ready > 0;
    }
    int got = g_kpMessage(name, size, data);
    g_kpIn = false;
    return got;
}

static void InstallKillPanel(DWORD delta) // (from InstallModPictures, with client.dll known)
{
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 };
    if (!g_kpMessage && Readable((void*)(KP_MESSAGE + delta), 6) && !memcmp((void*)(KP_MESSAGE + delta), code, 6))
        VcHook(KP_MESSAGE + delta, code, sizeof(code), 5, (void*)HookedKpMessage, (void**)&g_kpMessage);
}
