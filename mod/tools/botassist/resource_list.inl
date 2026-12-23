// ---------------------------------------------------------------- the list of a map's files has room for all of them
// When a map starts, hw.dll writes the list of every file it has precached (sounds, models, sprites) for the players who come in:
// 0x02489a70, into 65536 bytes, packed after that (0x01faf8a0, LZF) and sent with its two sizes in 16 bits each. The files the game
// knows take 5 bytes there; any other (Nexon's last weapons, Attack on Titan, the mods) its whole name, 40 or 50. With enough of
// them the list doesn't fit and the game closes while it loads the map: "Fatal Error: SZ_GetSpace: overflow without
// FSB_ALLOWOVERFLOW set on SendResources". Seen on fun_playroom4 (Hide-Out), 2026-12-23. A player who comes in has the same
// 65536 bytes to unpack it (0x023c17c0).
// Both get 512 KB here. The size before packing goes in 16 bits as before: its low half when it's more, and whoever unpacks it
// compares that half. A PC without this comes in as always while the list is under 65536 bytes; over it, it's told "wrong data
// size" (the host's game used to close there).
static const int RL_ROOM = 0x80000;
static unsigned char* g_rlHost = nullptr, * g_rlGuest = nullptr;
typedef int(__cdecl* RlPackFn)(const void* from, int size, void* to, int room);
static RlPackFn g_rlPack = nullptr, g_rlUnpackGame = nullptr;
static DWORD g_rlHw = 0;

static int __cdecl RlPack(const void* from, int size, void* to, int room)
{
    *(int*)(0x03fa5ec0 + g_rlHw) = size & 0xffff;
    int packed = g_rlPack(from, size, to, (std::min)(room, 0xffff));
    Log("resource list: %d files, %d bytes, sent as %d%s", *(int*)(0x0418dc28 + g_rlHw), size, packed,
        packed <= 0 ? " (it couldn't be packed: nobody else can come in)" : size > 0xffff ? " (more than the game's own place for it)" : "");
    return packed;
}

static int __cdecl RlUnpack(const void* from, int size, void* to, int room)
{
    int n = g_rlUnpackGame(from, size, to, room);
    Log("resource list: %d bytes from the host, %d unpacked", size, n);
    return n;
}

// in the place of the guest's call: ebp and edi are its own, and edi, the size it was told, is compared with the answer
static __declspec(naked) void RlUnpackCall()
{
    __asm
    {
        push dword ptr [esp + 16]
        push dword ptr [esp + 16]
        push dword ptr [esp + 16]
        push dword ptr [esp + 16]
        call RlUnpack
        add esp, 16
        mov ecx, eax
        xor ecx, edi
        test ecx, 0xffff
        jnz differs
        mov edi, eax
    differs:
        ret
    }
}

static void InstallResourceList()
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw || g_rlPack)
        return;
    g_rlHw = VcDelta(hw);
    struct Site { DWORD at, was; int kind; }; // 0 the host's place, 1 the guest's, 2 the size of either, 3 the call to pack, 4 to unpack
    static const Site sites[] = {
        { 0x02480e04, 0x03e0ff68, 0 }, { 0x02480e71, 0x03e0ff68, 0 }, { 0x02480e12, 0x10000, 2 }, { 0x02480e7f, 0x10000, 2 },
        { 0x02480e32, 0x01faf8a0, 3 }, { 0x02480e9f, 0x01faf8a0, 3 },
        { 0x023c1822, 0x02f58118, 1 }, { 0x023c1864, 0x02f58118, 1 }, { 0x023c181d, 0x10000, 2 }, { 0x023c186e, 0x10000, 2 },
        { 0x023c182d, 0x01fafc10, 4 },
    };
    bool ok = true;
    for (auto& s : sites)
    {
        DWORD at = s.at + g_rlHw;
        ok = ok && Readable((void*)at, 4) && *(DWORD*)at == (s.kind == 2 ? s.was : s.kind < 2 ? s.was + g_rlHw : s.was - (s.at + 4));
    }
    g_rlHost = ok ? (unsigned char*)VirtualAlloc(nullptr, RL_ROOM * 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE) : nullptr;
    if (!g_rlHost)
    {
        Log("resource list: hw.dll isn't the expected one: it keeps its 64 KB");
        return;
    }
    g_rlGuest = g_rlHost + RL_ROOM;
    g_rlPack = (RlPackFn)(0x01faf8a0 + g_rlHw);
    g_rlUnpackGame = (RlPackFn)(0x01fafc10 + g_rlHw);
    for (auto& s : sites)
    {
        DWORD at = s.at + g_rlHw, old,
              now = s.kind == 0 ? (DWORD)g_rlHost : s.kind == 1 ? (DWORD)g_rlGuest : s.kind == 2 ? (DWORD)RL_ROOM :
                    (s.kind == 3 ? (DWORD)RlPack : (DWORD)RlUnpackCall) - (at + 4);
        VirtualProtect((void*)at, 4, PAGE_EXECUTE_READWRITE, &old);
        *(DWORD*)at = now;
        VirtualProtect((void*)at, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), (void*)at, 4);
    }
    Log("resource list: room for %d KB of file names", RL_ROOM / 1024);
}
