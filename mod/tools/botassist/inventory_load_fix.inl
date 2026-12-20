// Crash dump cstrike-online.exe.3852.dmp, 2026-11-27: map-load inventory
// enumeration (mp 0x113f5cad) checks weapon 358. hw BuyMenuMgr::Find
// returns -1, then 0x0254363c calls Record(-1), reading table - 48 and
// faulting at 0x02541eb7. Use the enclosing function's existing false-return
// path for absent records. Valid records execute the displaced code exactly.
static DWORD g_inventoryRecord = 0, g_inventoryContinue = 0, g_inventoryReject = 0;
static volatile LONG g_inventoryMissing = 0;

__declspec(naked) static void InventoryRecordGuard()
{
    __asm
    {
        test eax, eax
        js missing
        push eax
        mov ecx, ebx
        call dword ptr [g_inventoryRecord]
        jmp dword ptr [g_inventoryContinue]
    missing:
        inc dword ptr [g_inventoryMissing]
        jmp dword ptr [g_inventoryReject]
    }
}

static void FixInventoryLoadCrash()
{
    static bool checked = false;
    static LONG reported = 0;
    if (g_inventoryMissing != reported)
    {
        if (reported < 4)
            Log("inventory: skipped missing buy-menu record during availability check (%ld total)", g_inventoryMissing);
        reported = g_inventoryMissing;
    }
    if (checked)
        return;
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw)
        return;
    checked = true;
    DWORD delta = (DWORD)hw - 0x01d00000;
    unsigned char* site = (unsigned char*)(0x02543639 + delta);
    const unsigned char expected[] = { 0x50, 0x8b, 0xcb, 0xe8, 0x4f, 0xe8, 0xff, 0xff };
    const unsigned char reject[] = { 0x5f, 0x5e, 0x32, 0xc0, 0x5b, 0x8b, 0xe5, 0x5d, 0xc2, 0x08, 0x00 };
    unsigned char* find = (unsigned char*)(0x02543634 + delta);
    if (!Readable(site, sizeof(expected)) || memcmp(site, expected, sizeof(expected)) ||
        !Readable((void*)(0x025434f7 + delta), sizeof(reject)) ||
        memcmp((void*)(0x025434f7 + delta), reject, sizeof(reject)) ||
        !Readable(find, 5) || find[0] != 0xe8 ||
        (DWORD)(find + 5) + *(DWORD*)(find + 1) != 0x02542650 + delta)
    {
        Log("inventory: map-load guard not installed (unsupported hw.dll)");
        return;
    }
    DWORD old;
    if (!VirtualProtect(site, sizeof(expected), PAGE_EXECUTE_READWRITE, &old))
    {
        Log("inventory: map-load guard cannot write the availability check");
        return;
    }
    g_inventoryRecord = 0x02541e90 + delta;
    g_inventoryContinue = 0x02543641 + delta;
    g_inventoryReject = 0x025434f7 + delta;
    site[0] = 0xe9;
    *(DWORD*)(site + 1) = (DWORD)InventoryRecordGuard - (DWORD)(site + 5);
    memset(site + 5, 0x90, sizeof(expected) - 5);
    FlushInstructionCache(GetCurrentProcess(), site, sizeof(expected));
    VirtualProtect(site, sizeof(expected), old, &old);
    Log("inventory: map-load crash guard installed (missing buy-menu records return unavailable)");
}
