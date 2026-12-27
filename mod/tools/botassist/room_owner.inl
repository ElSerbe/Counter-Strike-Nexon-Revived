// ---------------------------------------------------------------- the room's owner gives it to another player; the one whose game runs
// the match is told what leaving means
// 1. The right-button menu of a player in the room window (GameUI's CGamePlayerManagerDlg, made at 0x10561cd0) gets "Make room owner",
//    seen by the owner only. It sends CSNZ_Server a room request of ours, 60 {user id} (the kick request's code, hw.dll 0x02667b60,
//    with another number): CRoom::HandOver does the rest and says why when it can't.
// 2. The match runs in the game of one of the players: when they leave it ends for everybody. The others get its results and rewards,
//    they don't (CRoom::OnUserRemoved): the game's "Leave Game Room" question says so to them while there's anybody else in it.
static const DWORD RO_MAKE_CALL = 0x105c90e6, RO_MAKE = 0x10561cd0;                             // (the dialog, its list of players) -> the menu
static const DWORD RO_OPEN_CALLS[] = { 0x105cbafa, 0x105cbb1a }, RO_OPEN = 0x10562f60;          // (the menu), ecx = the dialog
static const DWORD RO_DO_CALL = 0x105ce3b4, RO_DO = 0x10562840;                                 // (the command, the player's row)
static const int RO_START_BUTTON = 0x1b8;                                                       // the dialog's: only the owner has it in sight
static const int RO_VF_VISIBLE = 0xb0 / 4, RO_VF_ADD = 0x29c / 4, RO_VF_SHOW_ITEM = 0x2fc / 4, RO_VF_GETINT = 0x28 / 4;
static const DWORD RO_HW_PACKET = 0x01fd6df0, RO_HW_GROW = 0x01fb4190, RO_HW_SEND = 0x0274e7d0, RO_HW_FREE = 0x0274dfe0;
static const char RO_ITEM[] = "GiveRoom";

typedef int*(__cdecl* RoMakeFn)(void* dialog, void* list);
typedef void(__cdecl* RoDoFn)(const char* command, int* row);
static RoMakeFn g_roMake;
static RoDoFn g_roDo;
static DWORD g_roOpen;

static int* __cdecl RoMake(void* dialog, void* list)
{
    int* menu = g_roMake(dialog, list);
    if (menu)
        ((int(__thiscall*)(int*, const char*, const char*, const char*, void*, void*))(*(void***)menu)[RO_VF_ADD])(menu, RO_ITEM, "Make room owner", RO_ITEM, dialog, nullptr);
    return menu;
}

static void __cdecl RoOpening(char* dialog, int* menu)
{
    __try
    {
        int* start = *(int**)(dialog + RO_START_BUTTON);
        bool owner = start && ((bool(__thiscall*)(int*))(*(void***)start)[RO_VF_VISIBLE])(start);
        if (menu)
            ((void(__thiscall*)(int*, const char*, bool))(*(void***)menu)[RO_VF_SHOW_ITEM])(menu, RO_ITEM, owner);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("room's menu: exception 0x%08lX", GetExceptionCode());
    }
}

static __declspec(naked) void RoOpenStub()
{
    __asm {
        mov eax, [esp + 4]
        push eax
        push ecx
        call RoOpening
        add esp, 8
        jmp dword ptr [g_roOpen]
    }
}

// a room request with one number: what hw.dll's kick request does
static bool RoSend(int request, int number)
{
    HMODULE m = GetModuleHandleA("hw.dll");
    if (!m)
        return false;
    DWORD d = VcDelta(m);
    static const unsigned char start[] = { 0x55, 0x8b, 0xec }, send[] = { 0x56, 0x8b, 0xf1 };
    for (DWORD at : { RO_HW_PACKET, RO_HW_GROW, RO_HW_SEND })
        if (!Readable((void*)(at + d), 3) || memcmp((void*)(at + d), at == RO_HW_SEND ? send : start, 3))
            return false;
    char* text = nullptr; // the game's own string: its length 12 bytes before, how many hold it 4 before
    ((void(__thiscall*)(char**, int))(RO_HW_PACKET + d))(&text, 0x41);
    if (!text)
        return false;
    unsigned char add[5] = { (unsigned char)request };
    memcpy(add + 1, &number, 4);
    int had = *(int*)(text - 12), now = had + (int)sizeof(add);
    ((char*(__thiscall*)(char**, int))(RO_HW_GROW + d))(&text, now);
    memcpy(text + had, add, sizeof(add));
    *(int*)(text - 12) = now;
    text[now] = 0;
    ((void(__thiscall*)(char**))(RO_HW_SEND + d))(&text);
    if (*(int*)(text - 12)) // (it's emptied once sent)
        ((void(__thiscall*)(char**))(RO_HW_SEND + d))(&text);
    if (InterlockedDecrement((volatile LONG*)(text - 4)) <= 0)
        ((void(__cdecl*)(char*))(RO_HW_FREE + d))(text - 12);
    return true;
}

static void __cdecl RoDo(const char* command, int* row)
{
    if (!command || strcmp(command, RO_ITEM))
        return g_roDo(command, row);
    int user = row ? ((int(__thiscall*)(int*, const char*, int))(*(void***)row)[RO_VF_GETINT])(row, "UserID", 0) : 0;
    bool sent = user && RoSend(60, user);
    Log("room: \"Make room owner\" on user %d%s", user, sent ? "" : ": NOT sent");
}

static bool RoCall(DWORD at, DWORD was, void* now)
{
    unsigned char* c = (unsigned char*)(at + g_gameUiDelta);
    DWORD old;
    if (!Readable(c, 5) || c[0] != 0xe8 || (DWORD)(c + 5) + *(int*)(c + 1) != was + g_gameUiDelta || !VirtualProtect(c, 5, PAGE_EXECUTE_READWRITE, &old))
        return false;
    *(int*)(c + 1) = (int)((unsigned char*)now - (c + 5));
    VirtualProtect(c, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), c, 5);
    return true;
}

static void HookRoomOwner()
{
    g_roMake = (RoMakeFn)(RO_MAKE + g_gameUiDelta);
    g_roDo = (RoDoFn)(RO_DO + g_gameUiDelta);
    g_roOpen = RO_OPEN + g_gameUiDelta;
    bool ok = RoCall(RO_DO_CALL, RO_DO, (void*)RoDo) && RoCall(RO_OPEN_CALLS[0], RO_OPEN, (void*)RoOpenStub) && RoCall(RO_OPEN_CALLS[1], RO_OPEN, (void*)RoOpenStub) &&
              RoCall(RO_MAKE_CALL, RO_MAKE, (void*)RoMake);
    Log("room: \"Make room owner\" in the players' right-button menu %s", ok ? "ok" : "NOT hooked");
}

// ---- "Leave Game Room": the text of the question (GameUI 0x10450680, 0x104509c0), by its name
static int RoOthersHere() // people in the match this PC runs, without its own player; 0: it doesn't run one
{
    LONG at = g_hiHostAt;
    if (!at || (int)(GetTickCount() - (DWORD)at) > 5000 || !g_pGlobals || g_edictToVars < 0)
        return 0;
    int people = 0;
    __try
    {
        int most = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
        for (int i = 1; i <= most && i <= 32; i++)
        {
            void* e = SfPlayerAt(i);
            if (e && !*(int*)e && PrivateOf(e) && IsHuman(e))
                people++;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        people = 0;
    }
    return people > 1 ? people - 1 : 0;
}

static const wchar_t* LeaveText(const char* token) // (with or without the "#")
{
    if (!token)
        return nullptr;
    if (*token == '#')
        token++;
    static const char names[] = "CSO_GameLeaveConfimation"; // (_Text, Free_Text, _Penalty_Text, _VIP_Text)
    if (_strnicmp(token, names, sizeof(names) - 1))
        return nullptr;
    int others = RoOthersHere();
    if (!others)
        return nullptr;
    static wchar_t text[400];
    swprintf(text, 400, L"This match runs in your game: if you leave, it ends for everybody (%d other player%ls).\n\nThey get its results and their rewards. You get NO reward for it.", others,
             others == 1 ? L"" : L"s");
    return text;
}
