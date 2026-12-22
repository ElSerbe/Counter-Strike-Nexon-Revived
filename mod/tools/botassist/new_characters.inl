// ---------------------------------------------------------------- Nexon's last characters: Black Pillar Kai, Tripi, Airi, Midnight Miho
// Their numbers (35-38) are in hw.dll's table of classes already, empty: with their rows filled everything that goes by the
// class (the class menu, the model, the portrait, the hands, "joinclass") takes them as any other. Files, and the tables with
// their rows (emotions, accessories' places, traits, hands), are in Data/newcso.nar (new_content.inl). Three things are in code
// by class number or in lists of a fixed size, and get their part here:
//   - the voices: mp.dll and client.dll turn a class into a "bank" of sentences.json (0-0x42) and hw.dll's LookupVoice gives a
//     sound of it. Theirs are banks after the last one: the last one's sound, from their folder (Nexon records the same files
//     for each character, except the ones about a weapon)
//   - the mark they leave on who they kill: resource/buff/BuffWeapon.cso gives the character's number of it (type 20) and
//     mp.dll has 58 sprites. 58-61 are theirs
// Untested in game (2026-12-23).
struct NewCharacter
{
    int cls, item, team, male, order;
    const char *res, *token, *mark;
    bool here;
};
static NewCharacter g_nchAll[] = {
    { 35, 9920, 1, 1, -73, "buffclasspass26s2tr", "#CSO_buffclasspass26s2tr", "sprites/killmark_pass26s2tr.spr", false },
    { 36, 9956, 2, 0, -74, "buffclass26s3ct", "#CSO_buffclass26s3ct", "sprites/killmark_26s3ct.spr", false },
    { 37, 31110, 1, 0, -76, "buffclass26s4tr", "#CSO_buffclass26s4tr", "sprites/killmark_26s4tr.spr", false },
    { 38, 31071, 2, 0, -75, "buffclasspass26s3ct", "#CSO_buffclasspass26s3ct", "sprites/killmark_pass26s3ct.spr", false },
};
static const int NCH_FIRST = 35, NCH_COUNT = 4;
static const int NCH_BANKS = 0x43;  // banks of the game
static const int NCH_MARKS = 58;    // and its marks
static bool g_nchReady = false;     // one of them at least is in the game's table

static NewCharacter* NchFind(int cls)
{
    int i = cls - NCH_FIRST;
    return i >= 0 && i < NCH_COUNT && g_nchAll[i].here ? &g_nchAll[i] : nullptr;
}

static DWORD NchDelta(HMODULE m)
{
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)m + ((IMAGE_DOS_HEADER*)m)->e_lfanew);
    return (DWORD)m - nt->OptionalHeader.ImageBase;
}

// ---- the voices
typedef const char*(__cdecl* NchLookupFn)(const char* sentence, int bank);
static NchLookupFn g_nchLookup;
static const char* __cdecl HookedNchLookup(const char* sentence, int bank)
{
    NewCharacter* c = bank >= NCH_BANKS ? NchFind(NCH_FIRST + bank - NCH_BANKS) : nullptr;
    if (!c)
        return g_nchLookup(sentence, bank < NCH_BANKS ? bank : 0);
    const char* sound = g_nchLookup(sentence, NCH_BANKS - 1);
    const char* at = sound ? strstr(sound, "buffclass") : nullptr;
    const char* rest = at ? strchr(at, '/') : nullptr;
    if (!rest)
        return sound;
    // (what's handed out has to stay: each name once, and whether it's there is only looked up the first time)
    static std::unordered_map<std::string, std::string> names;
    std::string mine = std::string(sound, at) + c->res + rest;
    auto it = names.find(mine);
    if (it == names.end())
    {
        std::string is = mine;
        size_t flesh = is.find("/f_hit_flesh");
        if (c->male && flesh != std::string::npos)
            is.replace(flesh, 12, "/hit_flesh");
        if (!GameFileExists(("sound/" + is).c_str()))
            is.clear();
        it = names.emplace(mine, is).first;
    }
    return it->second.empty() ? g_nchLookup(sentence, c->male ? 0 : 1) : it->second.c_str();
}

typedef unsigned char(__fastcall* NchServerBankFn)(unsigned char* player, void* edx);
static NchServerBankFn g_nchServerBank;
static unsigned char __fastcall HookedNchServerBank(unsigned char* player, void* edx)
{
    unsigned char bank = g_nchServerBank(player, edx);
    if (bank <= 1) // (the usual man's or woman's: a zombie has its own)
        if (NewCharacter* c = NchFind(*(int*)(player + 0xcd4)))
            return (unsigned char)(NCH_BANKS + c->cls - NCH_FIRST);
    return bank;
}

typedef unsigned char(__cdecl* NchClientBankFn)();
static NchClientBankFn g_nchClientBank;
static const int* g_nchLocal;            // the local player's number
static const unsigned char* g_nchClass;  // and the classes of all, 0x298 bytes each
static unsigned char __cdecl HookedNchClientBank()
{
    unsigned char bank = g_nchClientBank();
    if (bank <= 1)
        if (NewCharacter* c = NchFind(*(const int*)(g_nchClass + *g_nchLocal * 0x298)))
            return (unsigned char)(NCH_BANKS + c->cls - NCH_FIRST);
    return bank;
}

static void InstallNewCharacterVoices(HMODULE client)
{
    if (!g_nchReady || !g_nchLookup || g_nchClientBank)
        return;
    unsigned char* fn = (unsigned char*)(0x02a35060 + NchDelta(client));
    // imul ecx, [local player], 0x298 / mov eax, [ecx + classes]
    if (Readable(fn, 16) && fn[0] == 0x69 && fn[1] == 0x0d && *(DWORD*)(fn + 6) == 0x298 && fn[10] == 0x8b && fn[11] == 0x81)
    {
        g_nchLocal = *(const int**)(fn + 2);
        g_nchClass = *(const unsigned char**)(fn + 12);
        g_nchClientBank = (NchClientBankFn)DetourCdecl(fn, 10, (void*)HookedNchClientBank);
    }
    Log("new characters: their voices in client.dll: %s", g_nchClientBank ? "ok" : "it isn't the expected one, they have the usual ones");
}

// ---- the mark they leave
static unsigned short g_nchMarks[NCH_COUNT];
static const unsigned short* g_nchGameMarks;
static int __cdecl NchMark(int number)
{
    if (number >= NCH_MARKS && number < NCH_MARKS + NCH_COUNT)
        return g_nchMarks[number - NCH_MARKS];
    return number >= 0 && number < NCH_MARKS ? g_nchGameMarks[number] : 0;
}
static __declspec(naked) void NchMarkStub()
{
    __asm {
        push ecx
        push edx
        push edi
        call NchMark
        add esp, 4
        pop edx
        pop ecx
        ret
    }
}

static void InstallNewCharactersServer()
{
    static const unsigned char bank[] = { 0x53, 0x56, 0x8b, 0xf1, 0x80, 0xbe, 0x66, 0x21, 0x00, 0x00, 0x00 };
    if (!g_nchReady)
        return;
    if (g_nchLookup && !g_nchServerBank)
        g_nchServerBank = (NchServerBankFn)DetourChecked(0x114b9160, bank, sizeof(bank), (void*)HookedNchServerBank, "new characters' voices");
    // movzx eax, word ptr [edi*2 + marks]
    unsigned char* at = (unsigned char*)(0x114c197a + g_mpDelta);
    if (!g_nchGameMarks && Readable(at, 8) && at[0] == 0x0f && at[1] == 0xb7 && at[2] == 0x04 && at[3] == 0x7d)
    {
        g_nchGameMarks = *(const unsigned short**)(at + 4);
        DWORD old;
        VirtualProtect(at, 8, PAGE_EXECUTE_READWRITE, &old);
        at[0] = 0xe8;
        *(int*)(at + 1) = (int)((unsigned char*)NchMarkStub - (at + 5));
        at[5] = at[6] = at[7] = 0x90;
        VirtualProtect(at, 8, old, &old);
        FlushInstructionCache(GetCurrentProcess(), at, 8);
    }
    Log("new characters: voices in mp.dll %s, marks %s", g_nchServerBank ? "ok" : "NOT set", g_nchGameMarks ? "ok" : "NOT set");
}

// the bots wear them too
static void NchToBots()
{
    for (auto& c : g_nchAll)
        if (c.here && cfg.characterTeam.emplace(c.item, c.team).second)
        {
            cfg.characters[c.team].push_back(c.item);
            cfg.characterClass[c.item] = c.cls;
        }
}

// with the map's (custom_weapons.inl's CwPrecache does the same for the mods)
static void NchPrecache(PrecacheFn model)
{
    for (int i = 0; i < NCH_COUNT; i++)
        g_nchMarks[i] = g_nchReady && g_nchAll[i].here && GameFileExists(g_nchAll[i].mark) ? (unsigned short)model(g_nchAll[i].mark) : 0;
}

// ---- the game's table of classes. From MountNewContent, with their archive there
struct NchRow // 0x02bfd4a8, by class number
{
    int cls;
    const char *token, *res;
    int male, item, team, order, usual;
};
static void InstallNewCharacters()
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw || g_nchReady)
        return;
    DWORD delta = NchDelta(hw);
    NchRow* rows = (NchRow*)(0x02bfd4a8 + delta);
    if (!Readable(rows, sizeof(NchRow) * 166) || !Readable(rows[165].res, 16) || rows[165].cls != 165 || strcmp(rows[165].res, "buffclass26s2ct"))
    {
        Log("new characters: hw.dll isn't the expected one, left out");
        return;
    }
    int n = 0;
    for (auto& c : g_nchAll)
    {
        NchRow& row = rows[c.cls];
        std::string model = std::string("models/player/") + c.res + "/" + c.res + ".mdl";
        if (row.cls != c.cls || (row.res && *row.res) || !GameFileExists(model.c_str()))
            continue;
        DWORD old;
        if (!VirtualProtect(&row, sizeof(row), PAGE_READWRITE, &old))
            continue;
        row = { c.cls, c.token, c.res, c.male, c.item, c.team, c.order, 0 };
        VirtualProtect(&row, sizeof(row), old, &old);
        c.here = true;
        n++;
    }
    g_nchReady = n > 0;
    if (g_nchReady)
    {
        static const unsigned char lookup[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 };
        unsigned char* fn = (unsigned char*)(0x020c7c30 + delta);
        if (Readable(fn, 10) && !memcmp(fn, lookup, sizeof(lookup)))
            g_nchLookup = (NchLookupFn)DetourCdecl(fn, 10, (void*)HookedNchLookup);
        NchToBots();
    }
    Log("new characters: %d of %d in the game's list of classes, voices %s", n, NCH_COUNT, g_nchLookup ? "ok" : "NOT set");
}
