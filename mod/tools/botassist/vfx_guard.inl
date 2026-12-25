// ---------------------------------------------------------------- "VFX Setting" and the graphics drivers (#339)
// The game has two renderers. Options > Video > VFX ("hwadvanced" beside "hwaccel" in its settings, on by default with 2 GB of
// card memory and OpenGL 4.6) is deferred shading with shadows and light, and only works on the maps with a materials/maps/<map>.json:
// cs_italy, cs_assault, de_dust, dm_skygarden, ZM_abyss2... Its shaders are compiled as the map is seen for the first time. On a
// Radeon RX 9060 XT (driver 32.0.32031.5009) AMD's driver reads address 0x10 while it does (atioglxx.dll+0xae6fcf, in a thread of
// its own): every match on those maps closed the game in its first seconds, and none on the others did.
// Nothing of ours is in that call, so: whether the map uses them is noted here, crash_watch.inl writes it in the crash's report,
// and the launcher offers to turn VFX off when the crash was inside the driver (launcher/Vfx.cs).
static const DWORD VFX_LOAD = 0x022b8d90 - 0x01d00000;  // (map's name): reads its materials, called as the map is loaded
static const DWORD VFX_ACCEL = 0x0111552c, VFX_FLAGS = 0x0122c230; // r_hwaccel's value; AccelFlag: 1-8 the simple one, 0x10 VFX
static char g_vfxMap[64]; // the map in use, when it's drawn with VFX

typedef void(__cdecl* VfxLoadFn)(const char* map);
static VfxLoadFn g_vfxLoad;

static void __cdecl HookVfxLoad(const char* map)
{
    g_vfxMap[0] = 0;
    char* hw = (char*)GetModuleHandleA("hw.dll");
    if (hw && map && Readable(map, 1) && *map && strlen(map) < sizeof(g_vfxMap) - 1)
    {
        bool can = GameFileExists(("materials/maps/" + std::string(map) + ".json").c_str());
        bool on = *(float*)(hw + VFX_ACCEL) != 0 && (*(unsigned*)(hw + VFX_FLAGS) & 0x10);
        if (can && on)
            strcpy_s(g_vfxMap, map); // (before the call: the shaders are compiled from there on)
        Log("VFX: %s has %s", map, !can ? "none" : on ? "them, and they're on" : "them, and they're off");
    }
    g_vfxLoad(map);
}

static void InstallVfxGuard()
{
    static bool done = false;
    unsigned char* fn = (unsigned char*)GetModuleHandleA("hw.dll");
    if (done || !fn)
        return;
    done = true;
    fn += VFX_LOAD;
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff }; // push ebp; mov ebp, esp; push -1
    if (!Readable(fn, sizeof(code)) || memcmp(fn, code, sizeof(code)))
    {
        Log("VFX: hw.dll isn't the expected one, the reports won't say whether a map uses them");
        return;
    }
    g_vfxLoad = (VfxLoadFn)DetourCdecl(fn, sizeof(code), (void*)HookVfxLoad);
}

// ---- an OpenGL error with the VFX on
// The engine's check after its OpenGL calls (0x022b7440) throws TurnOffDeferred at any error while the VFX are on: most of that
// renderer is inside a "catch" for it, which goes back to the simple renderer. But the check is also called from places with no
// catch above (a texture or a sprite read while the map loads, the window's own drawing), and there the exception closed the game:
// 0xE06D7363 from 0x022b74f6, on Windows in the logs of #340 and on Linux in #242 (WineGlErrors, crash_watch.inl). Here it's only
// thrown when some function on the stack has a catch for it; otherwise the check returns the error, as with the VFX off.
static const DWORD VFX_THROW = 0x022b74d1 - 0x01d00000, VFX_THROW_ON = 0x022b74db - 0x01d00000, VFX_THROW_NOT = 0x022b74ca - 0x01d00000,
                   VFX_THROW_INFO = 0x02d5da1c - 0x01d00000; // (its ThrowInfo: the types a catch may be for)
static DWORD g_vfxThrowOn, g_vfxThrowNot;

// whether the function of an exception registration (MSVC's: next, handler, state) is inside a try with a catch for it
static bool VfxCatches(const DWORD* frame, const char* hw)
{
    const unsigned char* at = (const unsigned char*)frame[1];
    DWORD state = frame[2];
    if (!Readable(at, 64))
        return false;
    for (int i = 0; i < 58; i++, at++) // mov eax, <the function's table> / jmp __CxxFrameHandler3
        if (at[0] == 0xb8 && at[5] == 0xe9)
            break;
    const DWORD* info = at[0] == 0xb8 && at[5] == 0xe9 ? *(const DWORD* const*)(at + 1) : nullptr;
    if (!info || !Readable(info, 20) || (info[0] & 0x1ffffff0) != 0x19930520 || !info[3] || !Readable((void*)info[4], info[3] * 20))
        return false;
    const DWORD* types = *(const DWORD* const*)(hw + VFX_THROW_INFO + 12); // the count, then one table per type
    for (DWORD t = 0; t < info[3]; t++)
    {
        const DWORD* block = (const DWORD*)info[4] + t * 5; // first and last state, the catches' last, how many, their table
        if (state < block[0] || state > block[1] || !Readable((void*)block[4], block[3] * 16))
            continue;
        for (DWORD c = 0; c < block[3]; c++)
        {
            DWORD type = ((const DWORD*)block[4])[c * 4 + 1]; // (0: catch (...))
            for (DWORD k = 0; k < types[0]; k++)
                if (!type || type == ((const DWORD*)types[1 + k])[1])
                    return true;
        }
    }
    return false;
}

static bool __cdecl VfxCaught()
{
    static LONG said = 0;
    __try
    {
        const char* hw = (const char*)GetModuleHandleA("hw.dll");
        const NT_TIB* tib = (const NT_TIB*)NtCurrentTeb();
        const DWORD* frame = (const DWORD*)tib->ExceptionList;
        for (int n = 0; n < 200 && frame >= tib->StackLimit && frame + 3 <= tib->StackBase; n++, frame = (const DWORD*)frame[0])
            if (VfxCatches(frame, hw))
                return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return true; // as the game does
    }
    if (InterlockedIncrement(&said) <= 5)
        Log("VFX: an OpenGL error (in Error.log) where nothing expected it: the game goes on");
    return false;
}

static __declspec(naked) void VfxThrowStub()
{
    __asm {
        pushad
        call VfxCaught
        test al, al
        popad
        jz nobody
        xorps xmm0, xmm0 // the replaced instructions
        mov dword ptr [ebp - 4], 0
        jmp dword ptr [g_vfxThrowOn]
    nobody:
        jmp dword ptr [g_vfxThrowNot]
    }
}

static void InstallVfxErrors()
{
    static bool done = false;
    char* hw = (char*)GetModuleHandleA("hw.dll");
    if (done || !hw)
        return;
    done = true;
    unsigned char* site = (unsigned char*)hw + VFX_THROW;
    static const unsigned char code[] = { 0x0f, 0x57, 0xc0, 0xc7, 0x45, 0xfc, 0, 0, 0, 0 }; // xorps xmm0, xmm0; mov [ebp-4], 0
    DWORD old;
    if (!Readable(site, sizeof(code)) || memcmp(site, code, sizeof(code)) || !VirtualProtect(site, sizeof(code), PAGE_EXECUTE_READWRITE, &old))
    {
        Log("VFX: hw.dll's OpenGL check isn't the expected one, left alone");
        return;
    }
    g_vfxThrowOn = (DWORD)hw + VFX_THROW_ON;
    g_vfxThrowNot = (DWORD)hw + VFX_THROW_NOT;
    site[0] = 0xe9;
    *(int*)(site + 1) = (int)((unsigned char*)VfxThrowStub - (site + 5));
    memset(site + 5, 0x90, 5);
    VirtualProtect(site, sizeof(code), old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, sizeof(code));
    Log("VFX: an OpenGL error outside their own drawing doesn't close the game");
}
