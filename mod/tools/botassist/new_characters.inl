// ---------------------------------------------------------------- Nexon's last characters: Black Pillar Kai, Tripi, Airi, Midnight Miho
// Their numbers (35-38) are in hw.dll's table of classes already, empty: with their rows filled everything that goes by the
// class (the class menu, the model, the portrait, the hands, "joinclass") takes them as any other. Files, and the tables with
// their rows (emotions, accessories' places, traits, hands), are in Data/newcso.nar (new_content.inl). Three things are in code
// by class number or in lists of a fixed size, and get their part here:
//   - the voices: mp.dll and client.dll turn a class into a "bank" of sentences.json (0-0x42) and hw.dll's LookupVoice gives a
//     sound of it. Theirs are banks after the last one: the last one's sound, from their folder (Nexon records the same files
//     for each character, except the ones about a weapon)
//     (the characters of the mods have theirs after these: mod_characters.inl)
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
    if (i >= 0 && i < NCH_COUNT && GameMode() == 18)
        return nullptr; // (Metal Arena's fighters are of these four numbers: they spoke with these characters' voices)
    return i >= 0 && i < NCH_COUNT && g_nchAll[i].here ? &g_nchAll[i] : nullptr;
}

static DWORD NchDelta(HMODULE m)
{
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)m + ((IMAGE_DOS_HEADER*)m)->e_lfanew);
    return (DWORD)m - nt->OptionalHeader.ImageBase;
}

// ---- the voices
static const char* McVoice(const char* sentence, int bank); // mod_characters.inl: the mods' characters, asked first
static int McServerBank(unsigned char* player);
static int McClientBank();
typedef const char*(__cdecl* NchLookupFn)(const char* sentence, int bank);
static NchLookupFn g_nchLookup;
static const char* __cdecl HookedNchLookup(const char* sentence, int bank)
{
    bank &= 0xff; // (a bank is a byte: one out of the table divides by zero in there)
    if (const char* mod = McVoice(sentence, bank))
        return mod;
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

// These return a whole int, as the game's own do (mov eax, 5 / ret) and as their callers use it. As "unsigned char" only the lowest
// byte was ours and the rest whatever eax had: a bank 0xffffff3e closed the game (hw.dll+0x3c7dda, a division by zero; the
// report's logs of #340, 2026-12-25)
typedef int(__fastcall* NchServerBankFn)(unsigned char* player, void* edx);
static NchServerBankFn g_nchServerBank;
static int __fastcall HookedNchServerBank(unsigned char* player, void* edx)
{
    if (int mod = McServerBank(player))
        return mod & 0xff;
    int bank = g_nchServerBank(player, edx) & 0xff;
    if (bank <= 1) // (the usual man's or woman's: a zombie has its own)
        if (NewCharacter* c = NchFind(*(int*)(player + 0xcd4)))
            return (NCH_BANKS + c->cls - NCH_FIRST) & 0xff;
    return bank;
}

typedef int(__cdecl* NchClientBankFn)();
static NchClientBankFn g_nchClientBank, g_nchOwnBank; // of an animation's sounds, and of all the rest
static const int* g_nchLocal;            // the local player's number
static const unsigned char* g_nchClass;  // and the classes of all, 0x298 bytes each
static int NchClientBank(int bank)
{
    if (bank == 2 || bank == 3) // (a zombie's)
        return bank;
    if (int mod = McClientBank())
        return mod & 0xff;
    if (bank <= 1)
        if (NewCharacter* c = NchFind(*(const int*)(g_nchClass + *g_nchLocal * 0x298)))
            return (NCH_BANKS + c->cls - NCH_FIRST) & 0xff;
    return bank;
}
static int __cdecl HookedNchClientBank() { return NchClientBank(g_nchClientBank() & 0xff); }
static int __cdecl HookedNchOwnBank() { return NchClientBank(g_nchOwnBank() & 0xff); }

static void NchHookLookup() // hw.dll's; with the first library of a match at the latest
{
    static const unsigned char lookup[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 };
    HMODULE hw = GetModuleHandleA("hw.dll");
    static volatile LONG done = 0;
    if (!hw || InterlockedCompareExchange(&done, 1, 0) != 0)
        return;
    unsigned char* fn = (unsigned char*)(0x020c7c30 + NchDelta(hw));
    if (Readable(fn, 10) && !memcmp(fn, lookup, sizeof(lookup)))
        g_nchLookup = (NchLookupFn)DetourCdecl(fn, 10, (void*)HookedNchLookup);
}

static void InstallNewCharacterVoices(HMODULE client)
{
    NchHookLookup();
    if (!g_nchLookup || g_nchClientBank)
        return;
    unsigned char* fn = (unsigned char*)(0x02a35060 + NchDelta(client));
    // imul ecx, [local player], 0x298 / mov eax, [ecx + classes]
    if (Readable(fn, 16) && fn[0] == 0x69 && fn[1] == 0x0d && *(DWORD*)(fn + 6) == 0x298 && fn[10] == 0x8b && fn[11] == 0x81)
    {
        g_nchLocal = *(const int**)(fn + 2);
        g_nchClass = *(const unsigned char**)(fn + 12);
        g_nchClientBank = (NchClientBankFn)DetourCdecl(fn, 10, (void*)HookedNchClientBank);
        unsigned char* own = (unsigned char*)(0x02ab7310 + NchDelta(client));
        // push ebx / push esi / imul esi, [local player], 0x298
        if (Readable(own, 12) && own[0] == 0x53 && own[1] == 0x56 && own[2] == 0x69 && own[3] == 0x35 && *(const int**)(own + 4) == g_nchLocal)
            g_nchOwnBank = (NchClientBankFn)DetourCdecl(own, 12, (void*)HookedNchOwnBank);
    }
    // the two messages with somebody's voice: a bank after the game's (0x43-0xfd) was taken for "the voice of whoever hears it",
    // which is only 0xfe now. lea ecx, [esi - 0x43] / cmp ecx, 0xba / jbe
    int open = 0;
    for (DWORD at : { 0x02aba984, 0x02ab82c5 })
    {
        static const unsigned char is[] = { 0x8d, 0x4e, 0xbd, 0x81, 0xf9, 0xba, 0x00, 0x00, 0x00, 0x76, 0x08 };
        unsigned char* p = (unsigned char*)(at + NchDelta(client));
        DWORD old;
        if (!Readable(p, sizeof(is)) || memcmp(p, is, sizeof(is)) || !VirtualProtect(p + 9, 2, PAGE_EXECUTE_READWRITE, &old))
            continue;
        p[9] = p[10] = 0x90;
        VirtualProtect(p + 9, 2, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p + 9, 2);
        open++;
    }
    Log("new characters: their voices in client.dll: %s, %s, messages %d of 2", g_nchClientBank ? "ok" : "it isn't the expected one, they have the usual ones",
        g_nchOwnBank ? "ok" : "NOT set", open);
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
    NchHookLookup();
    if (g_nchLookup && !g_nchServerBank)
        g_nchServerBank = (NchServerBankFn)DetourChecked(0x114b9160, bank, sizeof(bank), (void*)HookedNchServerBank, "characters' voices");
    if (!g_nchReady)
        return;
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

// mp.dll has a table of its own from the class to its model, and there the four numbers are Metal Arena's soldiers and tanks: Tripi was
// a blue rifleman in third person, for everybody (#326; seen in the game, 2026-12-24). With theirs in every mode but that one (18),
// whose fighters are of those classes. A row: the name, the file (null: the class's sex says which, for the hits), the skin.
static const DWORD MP_CLASS_MODELS = 0x11d3d058;
struct NchModelRow
{
    const char *name, *file;
    int skin;
};
static void NchModels()
{
    static NchModelRow game[NCH_COUNT];
    static int now = -1; // 1: ours are there, 0: the game's; -2: another mp.dll
    if (!g_nchReady || now == -2)
        return;
    int want = GameMode() != 18;
    if (want == now)
        return;
    NchModelRow* rows = (NchModelRow*)(MP_CLASS_MODELS + g_mpDelta) + NCH_FIRST;
    if (now == -1)
    {
        if (!Readable(rows, sizeof(game)) || !Readable(rows[0].name, 16) || strcmp(rows[0].name, "ma_riflemanred"))
        {
            now = -2;
            Log("new characters: mp.dll's models aren't the expected ones: they look like Metal Arena's soldiers in the match");
            return;
        }
        memcpy(game, rows, sizeof(game));
    }
    DWORD old;
    if (!VirtualProtect(rows, sizeof(game), PAGE_READWRITE, &old))
        return;
    for (int i = 0; i < NCH_COUNT; i++)
        rows[i] = want && g_nchAll[i].here ? NchModelRow{ g_nchAll[i].res, nullptr, 0 } : game[i];
    VirtualProtect(rows, sizeof(game), old, &old);
    now = want;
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
        NchHookLookup();
        NchToBots();
    }
    Log("new characters: %d of %d in the game's list of classes, voices %s", n, NCH_COUNT, g_nchLookup ? "ok" : "NOT set");
}
