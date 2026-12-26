// ---------------------------------------------------------------- the inventory's [Extend] button (#355)
// The game has a button in the inventory that spends Item Extension Coupons (item 676, a day each) on something with days
// left, and "Make Perm" when they're enough for that. It only showed it for the 180 oldest weapons: those with a coupon in the
// item table's CanExtend column. Here the coupons come from taking apart anything (Craft), so whatever is worn or carried
// for some days can be extended: weapons, characters and accessories. What has no days, boxes and passes stay without it.
// The server does the rest (CItemManager::UseItem, item 676).
static const DWORD IX_SLOT = 0x02c02984 + 0xa8, IX_CAN_EXTEND = 0x02562270; // hw.dll, ItemTableRecordImpl's vtable
static const int IX_FLAG = 0x198, IX_CATEGORY = 0x3c;                       // in the record: CanExtend, Category

static bool __fastcall IxCanExtend(unsigned char* record)
{
    int category = *(int*)(record + IX_CATEGORY);
    // 1-6 guns and grenades, 7 characters, 11 knives, 12 accessories and zombies' looks
    return record[IX_FLAG] || (category >= 1 && category <= 7) || category == 11 || category == 12;
}

static void InstallItemExtend()
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw)
        return;
    DWORD delta = (DWORD)hw - HW_IMAGE_BASE;
    DWORD* slot = (DWORD*)(IX_SLOT + delta);
    static const unsigned char code[] = { 0x8a, 0x81, 0x98, 0x01, 0, 0, 0xc3 }; // mov al, [ecx + 0x198]; ret
    if (!Readable(slot, 4) || *slot != IX_CAN_EXTEND + delta || memcmp((void*)*slot, code, sizeof(code)))
    {
        Log("item extension: hw.dll isn't the known one, only the oldest weapons have the button");
        return;
    }
    DWORD old;
    VirtualProtect(slot, 4, PAGE_EXECUTE_READWRITE, &old);
    *slot = (DWORD)IxCanExtend;
    VirtualProtect(slot, 4, old, &old);
    Log("item extension: any weapon, character or accessory with days left can be extended with coupons");
}
