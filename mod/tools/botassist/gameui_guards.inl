// ---------------------------------------------------------------- GameUI: a bad picture doesn't crash the game
// The game crashed at the end of a Zombie Hero Classic match (2026-11-19, crash dump): a list of the results window
// (its layout 0x10737c20, a cell's picture from the column's map) gave an image panel an image pointer that was text
// ("anel", 0x6c656e61), and the panel's SetImage (0x10711d70, thiscall image, ret 4; image + 0xb8, then the image's
// vfunc 0x10 for its size) called through it. SetImage now gets no image instead of one that isn't an object: its
// pointer and its vtable must be readable and the vtable inside a loaded module. The cell shows no picture.
static const DWORD GAMEUI_IMAGEPANEL_SETIMAGE = 0x10711d70;
typedef void(__fastcall* SetImageFn)(void* self, void* edx, void* image);
static SetImageFn g_setImageTramp = nullptr;

static bool GuiObjectLooksValid(void* object)
{
    __try
    {
        if (!Readable(object, 4))
            return false;
        void** vt = *(void***)object;
        if (!Readable(vt, 0x18))
            return false;
        HMODULE m = nullptr;
        if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                (LPCSTR)vt, &m) || !m)
            return false;
        // the slots SetImage and painting call (size 0x10, 0x14) point into code of a module too
        HMODULE f = nullptr;
        return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                  (LPCSTR)vt[4], &f) && f;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void __fastcall GuardedSetImage(void* self, void* edx, void* image)
{
    if (image && !GuiObjectLooksValid(image))
    {
        static int reports = 0;
        if (reports++ < 20)
        {
            HMODULE ui = GetModuleHandleA("GameUI.dll");
            DWORD from = (DWORD)_ReturnAddress();
            Log("GameUI: an image panel was given a bad picture (0x%08lX) from 0x%08lX: shown without it (no crash)",
                (DWORD)image, ui ? from - (DWORD)ui + 0x10000000 : from);
        }
        image = nullptr;
    }
    g_setImageTramp(self, edx, image);
}

static void GuardGameUiImages(HMODULE gameUi)
{
    unsigned char* fn = (unsigned char*)(GAMEUI_IMAGEPANEL_SETIMAGE - 0x10000000 + (DWORD)gameUi);
    // push ebp; mov ebp, esp; push ecx; push esi (5 bytes, no relative jumps)
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x51, 0x56, 0x8b, 0xf1 };
    if (!Readable(fn, sizeof(code)) || memcmp(fn, code, sizeof(code)))
    {
        Log("GameUI: unexpected code in the image panel's SetImage: no bad-picture guard");
        return;
    }
    g_setImageTramp = (SetImageFn)DetourCdecl(fn, 5, (void*)GuardedSetImage);
    Log("GameUI: image panels refuse bad pictures %s", g_setImageTramp ? "(no crash at the results window)" : "(NOT hooked)");
}

// ---------------------------------------------------------------- GameUI: a random map with no map to draw
// The game crashed choosing Zombie Shelter in a room of 32 (2026-11-19, crash dump: integer divide by zero at
// 0x105d82ce). GameUI's random map pick (0x105d8130(mode, ...): the MapList maps of the mode's column whose
// max_player (column 28) is at least the room's players, then rand() % count) found none: the mode's maps are for
// 4 or 8 players and room bots count as players. With none it now returns -1, what it returns when the map table
// isn't loaded (0x105d82ef): the random tile has no map instead of crashing the game.
static const DWORD GAMEUI_RANDOMMAP_COUNT = 0x105d82a7; // 8b 7d d4 8b 4d d0: mov edi, [ebp-0x2c]; mov ecx, [ebp-0x30]
static const DWORD GAMEUI_RANDOMMAP_DRAW = 0x105d82ad;  // sub edi, ecx (the count, then the draw)
static const DWORD GAMEUI_RANDOMMAP_NONE = 0x105d82ef;  // or eax, -1 and the function's end
static DWORD g_randomMapDraw, g_randomMapNone;
static volatile LONG g_randomMapEmpty;

static void __cdecl RandomMapNone()
{
    if (InterlockedIncrement(&g_randomMapEmpty) <= 10)
        Log("GameUI: the random map pick found no map for this mode and room size: no random map (no crash)");
}

static __declspec(naked) void RandomMapStub()
{
    __asm {
        mov edi, dword ptr [ebp - 0x2c] // the replaced instructions: the candidates' end and begin
        mov ecx, dword ptr [ebp - 0x30]
        cmp edi, ecx
        je none
        jmp dword ptr [g_randomMapDraw]
    none:
        pushad
        call RandomMapNone
        popad
        jmp dword ptr [g_randomMapNone] // (nothing was added: the list never allocated)
    }
}

static void GuardGameUiRandomMap(HMODULE gameUi)
{
    DWORD delta = (DWORD)gameUi - 0x10000000;
    unsigned char* site = (unsigned char*)(GAMEUI_RANDOMMAP_COUNT + delta);
    static const unsigned char code[] = { 0x8b, 0x7d, 0xd4, 0x8b, 0x4d, 0xd0, 0x2b, 0xf9 };
    if (!Readable(site, sizeof(code)) || memcmp(site, code, sizeof(code)))
    {
        Log("GameUI: unexpected code in the random map pick: no empty-list guard");
        return;
    }
    g_randomMapDraw = GAMEUI_RANDOMMAP_DRAW + delta;
    g_randomMapNone = GAMEUI_RANDOMMAP_NONE + delta;
    DWORD old;
    VirtualProtect(site, 6, PAGE_EXECUTE_READWRITE, &old);
    site[0] = 0xe9;
    *(int*)(site + 1) = (int)((unsigned char*)RandomMapStub - (site + 5));
    site[5] = 0x90;
    VirtualProtect(site, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 6);
    Log("GameUI: the random map pick survives a mode with no map for the room's size");
}

// ---------------------------------------------------------------- GameUI: the parts on a weapon's hover card (#409)
// The card that comes up over a weapon of the inventory has two places for parts, always empty. They aren't the parts it has on: it's
// CTooltipPartsPreference, the ones most people put on that weapon (Item's vfunc 0x1a8, field +0x80), which Nexon's servers counted.
// Nobody sends that here, so it asks for the weapon's own (vfunc 0x1a0, field +0x78: what the inventory's cells draw): one byte.
static const DWORD GAMEUI_CARD_PARTS = 0x10492d26;

static void ShowGameUiCardParts(HMODULE gameUi)
{
    unsigned char* site = (unsigned char*)(GAMEUI_CARD_PARTS + (DWORD)gameUi - 0x10000000);
    static const unsigned char code[] = { 0x8b, 0x91, 0xa8, 0x01, 0x00, 0x00 }; // mov edx, [ecx + 0x1a8]
    DWORD old;
    if (!Readable(site, sizeof(code)) || memcmp(site, code, sizeof(code)) || !VirtualProtect(site, 6, PAGE_EXECUTE_READWRITE, &old))
    {
        Log("GameUI: unexpected code in the weapons' hover card: its parts stay empty");
        return;
    }
    site[2] = 0xa0;
    VirtualProtect(site, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 6);
    Log("GameUI: a weapon's hover card shows the parts it has on");
}

// ---------------------------------------------------------------- GameUI: choosing a recipe of Craft's Fusion tab (#410)
// A double click on a recipe (Awakening Gear into the Class Awakening materials) did nothing: no materials, "0 / 0". The right list's
// two handlers (0x1054dfa0, 0x105411d0) ask the inventory for the thing in the place numbered as the chosen row before they hand it to
// the left side (0x10541550). That's right in the other tabs, whose rows are things you own, but in this one the row's number is the
// recipe's, and there's nothing in that place. While the Fusion panel (left side +0x160) is the one on show the answer is yes:
// 0x10541550 looks the recipe up by itself.
static const DWORD GAMEUI_CRAFT_LOOKUPS[] = { 0x1054dfe9, 0x10541206 }, GAMEUI_CRAFT_ROOT = 0x10b8aac0;
static DWORD g_craftRoot = 0;

static DWORD __fastcall CraftRowExists(DWORD inventory, void*, int row)
{
    DWORD item = ((DWORD(__thiscall*)(DWORD, int))*(DWORD*)(*(DWORD*)inventory + 0x28))(inventory, row);
    if (item)
        return item;
    DWORD root = *(DWORD*)g_craftRoot, left = root ? *(DWORD*)(root + 0x140) : 0, fusion = left ? *(DWORD*)(left + 0x160) : 0;
    return fusion && ((unsigned char(__thiscall*)(DWORD))*(DWORD*)(*(DWORD*)fusion + 0xb0))(fusion); // IsVisible
}

static void FixGameUiFusion(HMODULE gameUi)
{
    DWORD delta = (DWORD)gameUi - 0x10000000, old;
    static const unsigned char code[] = { 0x8b, 0x51, 0x28, 0x8b, 0xce, 0xff, 0xd2 }; // mov edx, [ecx + 0x28]; mov ecx, esi; call edx
    for (DWORD at : GAMEUI_CRAFT_LOOKUPS)
        if (!Readable((void*)(at + delta), sizeof(code)) || memcmp((void*)(at + delta), code, sizeof(code)))
        {
            Log("GameUI: unexpected code in Craft's list at 0x%08x: the Fusion tab stays as it is", at);
            return;
        }
    g_craftRoot = GAMEUI_CRAFT_ROOT + delta;
    for (DWORD at : GAMEUI_CRAFT_LOOKUPS)
    {
        unsigned char* p = (unsigned char*)(at + delta);
        if (!VirtualProtect(p, 7, PAGE_EXECUTE_READWRITE, &old))
            continue;
        p[0] = 0x8b, p[1] = 0xce; // mov ecx, esi
        p[2] = 0xe8;
        *(int*)(p + 3) = (int)((unsigned char*)CraftRowExists - (p + 7));
        VirtualProtect(p, 7, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p, 7);
    }
    Log("GameUI: a double click chooses a recipe in Craft's Fusion tab");
}

// ---------------------------------------------------------------- GameUI: the second Sonya's Secret Box
// The game crashed after choosing a card of Sonya's Secret Box (#275, #294, crash dump: a call through text, 0x656d6568, from
// 0x103362c3). RewardItemPopupMgr keeps every window of cards (CHiddenItemAcceptDlg) in a list (+0xb4 begin, +0xb8 end; pushed at
// 0x10330630) and never takes one out, not even when it's closed and freed. When the cards' contents come (UMsg 68), 0x10336270 looks
// for the first window with their reward number (+0x1f8). A box's number is always the same, so from the second box of a session on
// it could find an old one. Now the freed ones and the older ones with the same number leave the list first: nothing else reads it.
static const DWORD GAMEUI_CARDS_REVEAL = 0x10336270, GAMEUI_CARDS_VTABLE = 0x108e1434;
typedef void(__fastcall* CardsRevealFn)(void* mgr, void* edx, void* reward);
static CardsRevealFn g_cardsRevealTramp = nullptr;
static DWORD g_cardsVtable = 0;

static int CleanCardWindows(unsigned char* mgr, unsigned char* reward)
{
    __try
    {
        DWORD** begin = *(DWORD***)(mgr + 0xb4);
        DWORD**& end = *(DWORD***)(mgr + 0xb8);
        DWORD number = *(DWORD*)(reward + 0xc);
        DWORD** newest = nullptr;
        for (DWORD** w = begin; w < end; w++)
            if (Readable(*w, 0x1fc) && **w == g_cardsVtable && (*w)[0x1f8 / 4] == number)
                newest = w;
        DWORD** to = begin;
        for (DWORD** w = begin; w < end; w++)
            if (Readable(*w, 0x1fc) && **w == g_cardsVtable && ((*w)[0x1f8 / 4] != number || w == newest))
                *to++ = *w;
        int gone = (int)(end - to);
        end = to;
        return gone;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }
}

static void __fastcall GuardedCardsReveal(void* mgr, void* edx, void* reward)
{
    int gone = CleanCardWindows((unsigned char*)mgr, (unsigned char*)reward);
    if (gone)
        Log("GameUI: %d closed windows of cards were still in the list: taken out", gone);
    if (gone >= 0)
        g_cardsRevealTramp(mgr, edx, reward);
}

static void GuardGameUiCards(HMODULE gameUi)
{
    unsigned char* fn = (unsigned char*)(GAMEUI_CARDS_REVEAL - 0x10000000 + (DWORD)gameUi);
    // push ebp; mov ebp, esp; push esi; mov esi, ecx (6 bytes, no relative jumps); mov ecx, [...]
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x56, 0x8b, 0xf1, 0x8b, 0x0d };
    if (!Readable(fn, sizeof(code)) || memcmp(fn, code, sizeof(code)))
    {
        Log("GameUI: unexpected code in the windows of cards: no guard for closed ones");
        return;
    }
    g_cardsVtable = GAMEUI_CARDS_VTABLE - 0x10000000 + (DWORD)gameUi;
    g_cardsRevealTramp = (CardsRevealFn)DetourCdecl(fn, 6, (void*)GuardedCardsReveal);
    Log("GameUI: closed windows of cards are forgotten %s", g_cardsRevealTramp ? "(no crash with a second box)" : "(NOT hooked)");
}

// ---------------------------------------------------------------- GameUI: the window to transfer crafting items
// Opening it closed the game (#443, the Crafting Item Duffle Bag): the code gives its two texts the name first and then how many
// (Korean's order), and the English ones say "%d %s": the 1 was read as the name's address. Each %s gets the next name
// and each %d the next number, in whatever order the language has them.
static const DWORD GAMEUI_TRANSFER_CALLS[] = { 0x105e4e0d, 0x105e2278 }; // call sprintf(out, format, name, 1[, name, how many])
static const DWORD GAMEUI_SPRINTF = 0x10171b80;

static int __cdecl TransferText(char* out, const char* format, const char* name1, int count1, const char* name2, int count2)
{
    static const size_t ROOM = 512;
    const char* names[] = { name1, name2 };
    const int counts[] = { count1, count2 };
    int n = 0, c = 0;
    std::string text;
    for (const char* p = format; p && *p; p++)
    {
        if (p[0] == '%' && p[1] == 's' && n < 2)
            text += Readable(names[n], 1) ? names[n] : "", n++, p++;
        else if (p[0] == '%' && p[1] == 'd' && c < 2)
            text += std::to_string(counts[c++]), p++;
        else
            text += *p;
    }
    strncpy(out, text.c_str(), ROOM - 1);
    out[ROOM - 1] = 0;
    return (int)text.size();
}

static void GuardGameUiTransfer(HMODULE gameUi)
{
    const DWORD delta = (DWORD)gameUi - 0x10000000;
    int done = 0;
    for (DWORD at : GAMEUI_TRANSFER_CALLS)
    {
        unsigned char* p = (unsigned char*)(at + delta);
        if (!Readable(p, 5) || *p != 0xe8 || (DWORD)p + 5 + *(DWORD*)(p + 1) != GAMEUI_SPRINTF + delta)
            continue;
        DWORD old;
        if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old))
            continue;
        *(DWORD*)(p + 1) = (DWORD)TransferText - ((DWORD)p + 5);
        VirtualProtect(p, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p, 5);
        done++;
    }
    Log("GameUI: the window to transfer crafting items: %d of 2 texts in any language's order", done);
}
