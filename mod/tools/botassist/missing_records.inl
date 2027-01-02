// ---------------------------------------------------------------- records the game reads without checking they're there
// Three crashes from the crash logs kept (2026-12-22), each a table's entry that isn't there:
//   hw.dll+0x841eb7    the buy menu's prices worked out again when the player's money changes (0x2547530): it reads the
//                      record of each place of the menu, and an empty place's is -1. The menu's other readers check for -1
//                      (0x2542a80); an empty place is skipped here too. (apply_patches.py's _BUYREC_SITES are other calls
//                      of the same function: the item checks as a match begins.)
//   GameUI.dll+0x5c189f  a room made in a mode that has no map: the first of an empty list. The map is "none" (-1) now, and
//                      the game goes on to its own check of the players the map takes.
//   mp.dll+0x125509d   a Studio weapon's draw (weapon_vxl..., 0x11255060) sets a field of its item's data, which a
//                      weapon the item table doesn't have hasn't got.
//   hw.dll 0x25a9b1a   as it starts, the game reads every weapons/*.json there is (0x25a7130), and one of a weapon its tables don't
//                      have closed it: "Not Enabled weapon_automagw.json." (#458: a file of Nexon's last weapons in one of the
//                      game's archives; loose ones aren't read). What comes after the error is the same cleaning as after any other file, so
//                      the file is left out and the game goes on.
static void __cdecl MrWeaponFile(const char*, const char* name)
{
    static int told = 0;
    if (told++ < 40)
        Log("missing records: weapons/%s is of a weapon this game doesn't have: left out (it used to close the game)", name ? name : "?");
}

static void GuardWeaponFiles() // as soon as hw.dll is there: the game reads them before its window
{
    unsigned char* hw = (unsigned char*)GetModuleHandleA("hw.dll");
    static bool done = false;
    if (!hw || done)
        return;
    done = true;
    unsigned char* at = hw + (0x025a9b1a - HW_IMAGE_BASE);
    static const unsigned char code[] = { 0xe8, 0xa1, 0xed, 0xee, 0xff, 0x83, 0xc4, 0x08 }; // call FatalError; add esp, 8
    if (!Readable(at, sizeof(code)) || memcmp(at, code, sizeof(code)))
    {
        Log("missing records: hw.dll isn't the known one, a weapon's file it doesn't know still closes the game");
        return;
    }
    DWORD old;
    VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old);
    *(DWORD*)(at + 1) = (DWORD)MrWeaponFile - (DWORD)(at + 5);
    VirtualProtect(at, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 5);
    Log("missing records: a weapon's file the game doesn't know no longer closes it");
}

static DWORD g_mrPriceRecord, g_mrPriceBack, g_mrPriceNext, g_mrMapBack, g_mrMapEnd, g_mrVxlBack;

__declspec(naked) static void MrPriceStub()
{
    __asm
    {
        mov eax, [ecx + 0x18] // the place's record
        test eax, eax
        js none
        push eax
        mov ecx, esi
        call dword ptr [g_mrPriceRecord]
        jmp dword ptr [g_mrPriceBack]
    none:
        jmp dword ptr [g_mrPriceNext]
    }
}

__declspec(naked) static void MrMapStub()
{
    __asm
    {
        cmp ecx, edx // the list's start and end
        je none
        mov edi, [ecx]
        mov eax, edx
        sub eax, ecx
        jmp dword ptr [g_mrMapBack]
    none:
        or edi, -1
        jmp dword ptr [g_mrMapEnd]
    }
}

__declspec(naked) static void MrVxlStub()
{
    __asm
    {
        test eax, eax
        je none
        mov dword ptr [eax + 8], 0
    none:
        jmp dword ptr [g_mrVxlBack]
    }
}

static bool MrPatch(DWORD at, const unsigned char* code, int len, void* stub, const char* what)
{
    unsigned char* site = (unsigned char*)at;
    if (!Readable(site, len) || memcmp(site, code, len))
    {
        Log("missing records: unexpected code at %s, left as it is", what);
        return false;
    }
    DWORD old;
    if (!VirtualProtect(site, len, PAGE_EXECUTE_READWRITE, &old))
        return false;
    unsigned char jump[16];
    memset(jump, 0x90, sizeof(jump));
    jump[0] = 0xe9;
    *(int*)(jump + 1) = (int)((unsigned char*)stub - (site + 5));
    memcpy(site, jump, len);
    VirtualProtect(site, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, len);
    return true;
}

static void GuardGameUiNoMaps(HMODULE gameUi)
{
    DWORD delta = (DWORD)gameUi - 0x10000000;
    static const unsigned char code[] = { 0x8b, 0x39, 0x8b, 0xc2, 0x2b, 0xc1 }; // mov edi,[ecx]; mov eax,edx; sub eax,ecx
    g_mrMapBack = 0x105c18a5 + delta;
    g_mrMapEnd = 0x105c18e2 + delta;
    if (MrPatch(0x105c189f + delta, code, sizeof(code), (void*)MrMapStub, "the room's map"))
        Log("missing records: a room in a mode without maps no longer closes the game");
}

static void GuardMissingRecords(HMODULE mp) // Watcher thread, once mp.dll is hooked
{
    static HMODULE done = nullptr;
    static bool menu = false;
    if (done != mp)
    {
        done = mp;
        DWORD delta = (DWORD)mp - 0x10000000;
        static const unsigned char code[] = { 0xc7, 0x40, 0x08, 0, 0, 0, 0 }; // mov dword [eax+8], 0
        g_mrVxlBack = 0x112550a4 + delta;
        if (MrPatch(0x1125509d + delta, code, sizeof(code), (void*)MrVxlStub, "the Studio weapons' draw"))
            Log("missing records: a Studio weapon without its item's data can be drawn");
    }
    HMODULE hw = menu ? nullptr : GetModuleHandleA("hw.dll");
    if (!hw)
        return;
    menu = true;
    DWORD delta = (DWORD)hw - 0x01d00000;
    // push [ecx+0x18]; mov ecx, esi; call Record
    static const unsigned char code[] = { 0xff, 0x71, 0x18, 0x8b, 0xce, 0xe8, 0x33, 0xa8, 0xff, 0xff };
    g_mrPriceRecord = 0x02541e90 + delta;
    g_mrPriceBack = 0x0254765d + delta;
    g_mrPriceNext = 0x025476c4 + delta;
    if (MrPatch(0x02547653 + delta, code, sizeof(code), (void*)MrPriceStub, "the buy menu's prices"))
        Log("missing records: the buy menu's prices skip its empty places");
}
