// ---------------------------------------------------------------- weapons/*.json without an "ingameID" (#416)
// As the game starts, hw.dll (0x025a7130) reads every weapons/*.json there is in any of its folders and archives, and asks each
// for its "ingameID". The files that are only for the help panel say "comboGuideOnly" and are left before that. One with neither
// (a copy of the game whose weapon_dvhammer.json is another version's, a file of a mod) makes jsoncons throw "Key not found",
// nobody catches it, and the game closes a few seconds after its window appears, every time.
// Here such a file is skipped the way the game skips the ones of a weapon it doesn't know (0x025a9b22), and named in the log.
static const DWORD WJ_AT_CALL = 0x025a7530 - 0x01d00000, WJ_AT = 0x01fdbf70 - 0x01d00000, WJ_HAS = 0x01ebc1d0 - 0x01d00000,
    WJ_NEXT = 0x025a9b22 - 0x01d00000;
static DWORD g_wjAt, g_wjHas, g_wjNext;

static void __cdecl WjSkipped(const char* text) // the frame's std::string with the file's name
{
    const char* name = *(const unsigned*)(text + 0x14) > 15 ? *(const char* const*)text : text;
    Log("weapon files: %.120s has no \"ingameID\": left out (the game would have closed here)", Readable(name, 16) ? name : "one");
}

static __declspec(naked) void WjAt() // thiscall, json.at("ingameID")
{
    __asm
    {
        push ecx
        push dword ptr [esp + 8]
        call dword ptr [g_wjHas]     // thiscall, takes its parameter away
        pop ecx
        test al, al
        jz missing
        jmp dword ptr [g_wjAt]
    missing:
        lea eax, [ebp - 0xa8]
        push eax
        call WjSkipped
        add esp, 12                  // its parameter, the return address and at()'s own parameter
        jmp dword ptr [g_wjNext]
    }
}

static void InstallWeaponJsonGuard()
{
    static bool done = false;
    unsigned char* hw = (unsigned char*)GetModuleHandleA("hw.dll");
    if (done || !hw)
        return;
    done = true;
    unsigned char* call = hw + WJ_AT_CALL;
    static const unsigned char next[] = { 0x8d, 0x8d, 0x4c, 0xfc, 0xff, 0xff }; // lea ecx, [ebp - 0x3b4]
    if (!Readable(call, 5) || call[0] != 0xe8 || call + 5 + *(int*)(call + 1) != hw + WJ_AT || memcmp(hw + WJ_NEXT, next, sizeof(next)))
    {
        Log("weapon files: the game's reader isn't the known one, left as it is");
        return;
    }
    g_wjAt = (DWORD)(hw + WJ_AT);
    g_wjHas = (DWORD)(hw + WJ_HAS);
    g_wjNext = (DWORD)(hw + WJ_NEXT);
    DWORD old;
    if (!VirtualProtect(call + 1, 4, PAGE_EXECUTE_READWRITE, &old))
        return;
    *(int*)(call + 1) = (int)((unsigned char*)WjAt - (call + 5));
    VirtualProtect(call + 1, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), call, 5);
}
