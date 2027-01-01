// ---------------------------------------------------------------- a room's password reaches the server (included by botassist.cpp)
// #381: whoever typed the right password of a room was told it's wrong, always. The client doesn't send it: it keeps it
// (CCSOCoreSDM::+0x5c, hw.dll 0x02697220) and asks with 65/23 (level, room, 0) in which server and channel that room is. Nexon's servers
// answered with a SearchRoom packet, the client changed of channel (0x0268ef00), and from there it joined with the other request, 65/1
// (0x026677e0: u16 room, u8, the password kept). Here every room of the list is joined from where one is, so the password goes at once in 65/1,
// which the server reads (CChannelManager::OnJoinRoomRequest). A room without a password goes on as always.
static const DWORD RP_JOIN = 0x02697220, RP_SEND = 0x026677e0, RP_ROOMS = 0x03f26244; // the last: the object that sends the rooms' packets
typedef void(__fastcall* RpJoinFn)(void* self, void* edx, int level, int room, const char* password, int flag);
typedef void(__fastcall* RpSendFn)(void* self, void* edx, int room, int way, const char* password);
static RpJoinFn g_rpJoin = nullptr;
static DWORD g_rpHw = 0;

static void __fastcall HookedRpJoin(void* self, void* edx, int level, int room, const char* password, int flag)
{
    void* rooms = *(void**)(RP_ROOMS + g_rpHw);
    if (!rooms || !password || !*password)
        return g_rpJoin(self, edx, level, room, password, flag);
    ((RpSendFn)(RP_SEND + g_rpHw))(rooms, nullptr, room, 0, password);
}

static void InstallRoomPassword()
{
    static const unsigned char join[] = { 0x55, 0x8b, 0xec, 0x83, 0x3d }, send[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 };
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw || g_rpHw)
        return;
    DWORD delta = VcDelta(hw);
    g_rpHw = delta;
    if (!Readable((void*)(RP_SEND + delta), sizeof(send)) || memcmp((void*)(RP_SEND + delta), send, sizeof(send)) ||
        !VcHook(RP_JOIN + delta, join, sizeof(join), 10, (void*)HookedRpJoin, (void**)&g_rpJoin))
        Log("room password: hw.dll isn't the one known: rooms with a password can't be joined");
}
