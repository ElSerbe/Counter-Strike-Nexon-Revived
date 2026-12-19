// ---------------------------------------------------------------- the lobby's Add/Accept Friend and My Ban List (#156)
// The lobby panel's commands (GameUI 0x1059d150): "FriendDlg" asks the engine's CFriendManager, whose list and requests were
// Nexon Messenger's (nmcogame.dll, its servers are gone), and "BanList" a panel (+0x210) this client never makes: both did
// nothing. They open CSNZ_Server's friends page (web/friends: friends, requests, blocked players; manager/friendnet.cpp).
static const DWORD GAMEUI_FRIENDDLG = 0x1059d18c; // mov eax, [the interfaces] (5 bytes, the address moves with the dll)
static const DWORD GAMEUI_BANLIST = 0x1059d1fc;   // mov ecx, [edi + 0x210] (6 bytes)
static const DWORD GAMEUI_LOBBYCMD_END = 0x1059d20e; // pop edi / pop esi / pop ebp / ret 4
static DWORD g_lobbyCmdEnd;

static void __cdecl OnFriendButton() { OpenWebView("friends"); }
static void __cdecl OnBanListButton() { OpenWebView("blocked"); }

static __declspec(naked) void FriendStub()
{
    __asm {
        pushad
        call OnFriendButton
        popad
        jmp dword ptr [g_lobbyCmdEnd]
    }
}

static __declspec(naked) void BanListStub()
{
    __asm {
        pushad
        call OnBanListButton
        popad
        jmp dword ptr [g_lobbyCmdEnd]
    }
}

static void HookFriendButtons()
{
    unsigned char* f = (unsigned char*)(GAMEUI_FRIENDDLG + g_gameUiDelta);
    unsigned char* b = (unsigned char*)(GAMEUI_BANLIST + g_gameUiDelta);
    unsigned char* end = (unsigned char*)(GAMEUI_LOBBYCMD_END + g_gameUiDelta);
    static const unsigned char friendNext[] = { 0x8b, 0x80, 0x00, 0x03, 0x00, 0x00, 0xff, 0xd0 };
    static const unsigned char ban[] = { 0x8b, 0x8f, 0x10, 0x02, 0x00, 0x00, 0x85, 0xc9 };
    static const unsigned char tail[] = { 0x5f, 0x5e, 0x5d, 0xc2, 0x04, 0x00 };
    if (!Readable(f, 13) || !Readable(b, 24) || f[0] == 0xe9)
        return;
    if (f[0] != 0xa1 || memcmp(f + 5, friendNext, sizeof(friendNext)) || memcmp(b, ban, sizeof(ban)) || memcmp(end, tail, sizeof(tail)))
    {
        Log("GameUI's lobby buttons have unexpected code: Add/Accept Friend and My Ban List are left as they are");
        return;
    }
    g_lobbyCmdEnd = (DWORD)end;
    struct { unsigned char* at; void* to; } jumps[] = { { f, (void*)FriendStub }, { b, (void*)BanListStub } };
    for (auto& j : jumps)
    {
        DWORD old;
        if (!VirtualProtect(j.at, 5, PAGE_EXECUTE_READWRITE, &old))
            return;
        j.at[0] = 0xe9;
        *(int*)(j.at + 1) = (int)((unsigned char*)j.to - (j.at + 5));
        VirtualProtect(j.at, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), j.at, 5);
    }
    Log("lobby: Add/Accept Friend and My Ban List open the friends page (#156)");
}
